/* spacemouse-pointer-daemon — SpaceMouse -> virtual mouse via uinput.
 *
 * Reads the spacenavd AF_UNIX protocol at /var/run/spnav.sock (or $SPNAV_SOCKET)
 * and emits a virtual relative mouse, which works on Wayland (bspwm-wl).
 * spacenavd's own X11 pointer emulation does not.
 *
 * Usage: spacemouse-pointer-daemon [--test|--diagnose] [--config FILE]
 *
 * --test     print motion/button events (no uinput)
 * --diagnose hex-dump every socket read and decoded frames (no uinput)
 *
 * Protocol: events are 8 native int32 values.  Protocol v0 sends them as
 * soon as the client connects.  Protocol v1 (libspnav 1.x) starts with a
 * 4-byte REQ_CHANGE_PROTO reply.  The daemon may accept the connection in
 * one select() iteration and only read the handshake in the next, or it
 * may emit a motion event first if the puck is already moving.  Incoming
 * bytes are therefore framed: a 4-byte REQ_CHANGE_PROTO word at a frame
 * boundary is always consumed as a handshake, never as an event type.
 */

#define _GNU_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <linux/uinput.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <sys/un.h>
#include <unistd.h>

#ifndef SPNAV_SOCK_PATH
#define SPNAV_SOCK_PATH "/var/run/spnav.sock"
#endif

enum { UEV_MOTION, UEV_PRESS, UEV_RELEASE, UEV_DEV, UEV_CFG, UEV_RAWAXIS, UEV_RAWBUTTON };

#define REQ_TAG          0x7faa0000
#define REQ_CHANGE_PROTO 0x5500
#define MAX_PROTO_VER    1
#define EVENT_BYTES      (8 * (int)sizeof(int32_t))
#define HS_MAGIC         (REQ_TAG | REQ_CHANGE_PROTO)

static volatile sig_atomic_t g_stop;
static int g_uinput = -1;
static int g_test;
static int g_diagnose;
static int g_proto = -1; /* -1 unknown, 0 v0, >0 negotiated */
static double g_sens = 1.0;
static double g_scroll_sens = 1.0;
static int g_inv_x;
static int g_inv_y = 1;
static int g_inv_scroll;
static int g_scroll_z = 1;
static int g_scroll_ry = 1;
static unsigned g_n_motion, g_n_button, g_n_other, g_n_zero_motion;

static void on_signal(int sig) { (void)sig; g_stop = 1; }

static const char *sock_path(void)
{
	const char *path = getenv("SPNAV_SOCKET");
	if (!path || !path[0])
		path = SPNAV_SOCK_PATH;
	return path;
}

static void hexdump_bytes(const char *tag, const unsigned char *p, size_t n)
{
	size_t i;
	printf("%s (%zu bytes):", tag, n);
	for (i = 0; i < n; i++)
		printf(" %02x", p[i]);
	printf("\n");
	fflush(stdout);
}

static void emit(int fd, uint16_t type, uint16_t code, int32_t value)
{
	struct input_event ev;
	memset(&ev, 0, sizeof ev);
	gettimeofday(&ev.time, NULL);
	ev.type = type;
	ev.code = code;
	ev.value = value;
	if (write(fd, &ev, sizeof ev) != (ssize_t)sizeof ev)
		perror("uinput write");
}

static int setup_uinput(void)
{
	int fd = open("/dev/uinput", O_WRONLY | O_NONBLOCK);
	if (fd < 0) {
		perror("open /dev/uinput");
		fprintf(stderr, "Need write access to /dev/uinput (input group, udev 70-spacenav.rules).\n");
		return -1;
	}
	ioctl(fd, UI_SET_EVBIT, EV_KEY);
	ioctl(fd, UI_SET_KEYBIT, BTN_LEFT);
	ioctl(fd, UI_SET_KEYBIT, BTN_RIGHT);
	ioctl(fd, UI_SET_KEYBIT, BTN_MIDDLE);
	ioctl(fd, UI_SET_EVBIT, EV_REL);
	ioctl(fd, UI_SET_RELBIT, REL_X);
	ioctl(fd, UI_SET_RELBIT, REL_Y);
	ioctl(fd, UI_SET_RELBIT, REL_WHEEL);
	ioctl(fd, UI_SET_RELBIT, REL_HWHEEL);
	ioctl(fd, UI_SET_EVBIT, EV_SYN);

	struct uinput_setup usetup;
	memset(&usetup, 0, sizeof usetup);
	usetup.id.bustype = BUS_VIRTUAL;
	usetup.id.vendor  = 0x256f;
	usetup.id.product = 0xc62e;
	snprintf(usetup.name, sizeof usetup.name, "SpaceMouse pointer");
	if (ioctl(fd, UI_DEV_SETUP, &usetup) < 0) {
		perror("UI_DEV_SETUP");
		close(fd);
		return -1;
	}
	if (ioctl(fd, UI_DEV_CREATE) < 0) {
		perror("UI_DEV_CREATE");
		close(fd);
		return -1;
	}
	usleep(200000);
	return fd;
}

static int connect_spnav(void)
{
	const char *path = sock_path();
	int s = socket(AF_UNIX, SOCK_STREAM, 0);
	if (s < 0) {
		perror("socket");
		return -1;
	}
	struct sockaddr_un addr;
	memset(&addr, 0, sizeof addr);
	addr.sun_family = AF_UNIX;
	snprintf(addr.sun_path, sizeof addr.sun_path, "%s", path);
	if (connect(s, (struct sockaddr *)&addr, sizeof addr) < 0) {
		fprintf(stderr, "connect %s: %s\n", path, strerror(errno));
		fprintf(stderr, "Is spacenavd running? (sudo herd status spacenavd)\n");
		close(s);
		return -1;
	}
	return s;
}

/* Send the libspnav 1.x protocol request.  Do not wait here: the reply may
 * arrive after a motion event, or after our old 500 ms timeout. */
static int send_handshake(int s)
{
	int32_t cmd = REQ_TAG | REQ_CHANGE_PROTO | MAX_PROTO_VER;
	if (write(s, &cmd, sizeof cmd) != (ssize_t)sizeof cmd) {
		fprintf(stderr, "handshake write: %s\n", strerror(errno));
		return -1;
	}
	return 0;
}

static void announce_proto(int ver, const char *how)
{
	if (g_test || g_diagnose) {
		printf("protocol v%d (%s)\n", ver, how);
		fflush(stdout);
	}
}

static void handle_event(const int32_t data[8]);

/* Consume handshake replies at frame boundaries, then complete 32-byte events. */
static void feed_bytes(const unsigned char *src, size_t n)
{
	static unsigned char buf[256];
	static size_t len;

	if (n > sizeof buf - len) {
		/* drop oldest if a huge burst arrives; should not happen */
		len = 0;
	}
	memcpy(buf + len, src, n);
	len += n;

	for (;;) {
		if (len >= 4) {
			int32_t word;
			memcpy(&word, buf, 4);
			if ((word & 0xffffff00) == HS_MAGIC) {
				int ver = word & 0xff;
				memmove(buf, buf + 4, len - 4);
				len -= 4;
				g_proto = ver;
				announce_proto(ver, "REQ_CHANGE_PROTO reply");
				if (g_diagnose)
					hexdump_bytes("handshake", (unsigned char *)&word, 4);
				continue;
			}
		}
		if (len < (size_t)EVENT_BYTES)
			return;
		{
			int32_t data[8];
			memcpy(data, buf, EVENT_BYTES);
			memmove(buf, buf + EVENT_BYTES, len - (size_t)EVENT_BYTES);
			len -= (size_t)EVENT_BYTES;
			if (g_proto < 0) {
				g_proto = 0;
				announce_proto(0, "first data was an event, no handshake reply yet");
			}
			if (g_diagnose)
				hexdump_bytes("event", (unsigned char *)data, EVENT_BYTES);
			handle_event(data);
		}
	}
}

static void handle_event(const int32_t data[8])
{
	if (data[0] == UEV_MOTION) {
		int32_t x = data[1], y = data[2], z = data[3];
		int32_t rx = data[4], ry = data[5], rz = data[6];
		g_n_motion++;
		if (!x && !y && !z && !rx && !ry && !rz)
			g_n_zero_motion++;
		if (g_test || g_diagnose) {
			printf("motion  x=%d y=%d z=%d  rx=%d ry=%d rz=%d%s\n",
			       x, y, z, rx, ry, rz,
			       (x || y || z || rx || ry || rz) ? "" : "  (all zero — dead-zone or ABS range?)");
			fflush(stdout);
			return;
		}
		if (g_inv_x) x = -x;
		if (g_inv_y) y = -y;
		{
			static double acc_x, acc_y, acc_w, acc_hw;
			const double move_div = 50.0;
			const double scroll_div = 120.0;
			int dx, dy, dw, dhw;
			double scroll = 0, hscroll = 0;
			acc_x += (double)x * g_sens / move_div;
			acc_y += (double)y * g_sens / move_div;
			dx = (int)acc_x;
			dy = (int)acc_y;
			acc_x -= dx;
			acc_y -= dy;
			if (dx) emit(g_uinput, EV_REL, REL_X, dx);
			if (dy) emit(g_uinput, EV_REL, REL_Y, dy);
			if (g_scroll_z)
				scroll += (double)z;
			if (g_scroll_ry)
				scroll += (double)ry;
			hscroll += (double)rx;
			if (g_inv_scroll) {
				scroll = -scroll;
				hscroll = -hscroll;
			}
			acc_w  += scroll  * g_scroll_sens / scroll_div;
			acc_hw += hscroll * g_scroll_sens / scroll_div;
			dw  = (int)acc_w;
			dhw = (int)acc_hw;
			acc_w  -= dw;
			acc_hw -= dhw;
			if (dw)  emit(g_uinput, EV_REL, REL_WHEEL, dw);
			if (dhw) emit(g_uinput, EV_REL, REL_HWHEEL, dhw);
			if (dx || dy || dw || dhw)
				emit(g_uinput, EV_SYN, SYN_REPORT, 0);
		}
	} else if (data[0] == UEV_PRESS || data[0] == UEV_RELEASE) {
		int press = (data[0] == UEV_PRESS);
		int bnum = data[1];
		g_n_button++;
		if (g_test || g_diagnose) {
			printf("button %d %s\n", bnum, press ? "press" : "release");
			fflush(stdout);
			return;
		}
		{
			int code = BTN_LEFT;
			if (bnum == 1) code = BTN_RIGHT;
			else if (bnum >= 2) code = BTN_MIDDLE;
			emit(g_uinput, EV_KEY, code, press ? 1 : 0);
			emit(g_uinput, EV_SYN, SYN_REPORT, 0);
		}
	} else {
		g_n_other++;
		if (g_test || g_diagnose) {
			printf("event type=%d  %d %d %d %d %d %d %d\n",
			       data[0], data[1], data[2], data[3],
			       data[4], data[5], data[6], data[7]);
			fflush(stdout);
		}
	}
}

static void load_config(const char *path)
{
	FILE *f = fopen(path, "r");
	if (!f)
		return;
	char line[256];
	while (fgets(line, sizeof line, f)) {
		char *p = line;
		while (*p == ' ' || *p == '\t') p++;
		if (*p == '#' || *p == '\n' || *p == '\0')
			continue;
		char key[64], val[64];
		if (sscanf(p, " %63[^= \t] = %63s", key, val) != 2 &&
		    sscanf(p, " %63[^= \t]=%63s", key, val) != 2)
			continue;
		if (!strcmp(key, "sensitivity"))
			g_sens = atof(val);
		else if (!strcmp(key, "scroll-sensitivity"))
			g_scroll_sens = atof(val);
		else if (!strcmp(key, "invert-x"))
			g_inv_x = atoi(val) != 0;
		else if (!strcmp(key, "invert-y"))
			g_inv_y = atoi(val) != 0;
		else if (!strcmp(key, "invert-scroll"))
			g_inv_scroll = atoi(val) != 0;
		else if (!strcmp(key, "scroll-axis")) {
			if (!strcmp(val, "z")) { g_scroll_z = 1; g_scroll_ry = 0; }
			else if (!strcmp(val, "ry")) { g_scroll_z = 0; g_scroll_ry = 1; }
			else { g_scroll_z = 1; g_scroll_ry = 1; }
		}
	}
	fclose(f);
}

int main(int argc, char **argv)
{
	const char *cfg = NULL;
	const char *home = getenv("HOME");
	char defcfg[256];
	int diagnose_secs = 20;
	if (home)
		snprintf(defcfg, sizeof defcfg, "%s/.config/spnav/pointer.conf", home);
	else
		defcfg[0] = 0;
	cfg = defcfg[0] ? defcfg : NULL;

	for (int i = 1; i < argc; i++) {
		if (!strcmp(argv[i], "--test"))
			g_test = 1;
		else if (!strcmp(argv[i], "--diagnose"))
			g_diagnose = 1;
		else if (!strcmp(argv[i], "--config") && i + 1 < argc)
			cfg = argv[++i];
		else if (!strcmp(argv[i], "-h") || !strcmp(argv[i], "--help")) {
			fprintf(stderr, "usage: %s [--test|--diagnose] [--config FILE]\n", argv[0]);
			return 0;
		} else {
			fprintf(stderr, "unknown option: %s\n", argv[i]);
			return 2;
		}
	}
	if (cfg && !g_diagnose)
		load_config(cfg);

	if (g_test || g_diagnose)
		setvbuf(stdout, NULL, _IOLBF, 0);

	signal(SIGINT, on_signal);
	signal(SIGTERM, on_signal);

	if (!g_test && !g_diagnose) {
		g_uinput = setup_uinput();
		if (g_uinput < 0)
			return 1;
	}

	int sock = -1;
	struct timeval start;
	gettimeofday(&start, NULL);

	while (!g_stop) {
		if (g_diagnose && sock >= 0) {
			struct timeval now;
			gettimeofday(&now, NULL);
			if (now.tv_sec - start.tv_sec >= diagnose_secs)
				break;
		}

		if (sock < 0) {
			sock = connect_spnav();
			if (sock < 0) {
				if (g_test || g_diagnose)
					return 1;
				sleep(1);
				continue;
			}
			if (send_handshake(sock) < 0) {
				close(sock);
				sock = -1;
				if (g_test || g_diagnose)
					return 1;
				sleep(1);
				continue;
			}
			if (g_test || g_diagnose) {
				printf("connected to %s, sent REQ_CHANGE_PROTO, waiting for events\n",
				       sock_path());
				if (g_diagnose)
					printf("DIAGNOSE: move the puck and press both buttons for the next %d seconds (Ctrl-C to stop early).\n",
					       diagnose_secs);
				fflush(stdout);
			}
			gettimeofday(&start, NULL);
		}

		{
			fd_set rfds;
			struct timeval tv;
			int r;
			FD_ZERO(&rfds);
			FD_SET(sock, &rfds);
			tv.tv_sec = 1;
			tv.tv_usec = 0;
			r = select(sock + 1, &rfds, NULL, NULL, &tv);
			if (r < 0) {
				if (errno == EINTR)
					continue;
				fprintf(stderr, "select: %s\n", strerror(errno));
				break;
			}
			if (r == 0)
				continue;
		}

		{
			unsigned char chunk[256];
			ssize_t n = read(sock, chunk, sizeof chunk);
			if (n < 0) {
				if (errno == EINTR)
					continue;
				if (g_test || g_diagnose) {
					fprintf(stderr, "spacenavd socket read: %s\n", strerror(errno));
					fflush(stderr);
				}
				close(sock);
				sock = -1;
				if (g_test || g_diagnose)
					break;
				sleep(1);
				continue;
			}
			if (n == 0) {
				if (g_test || g_diagnose) {
					fprintf(stderr, "spacenavd socket closed\n");
					fflush(stderr);
				}
				close(sock);
				sock = -1;
				if (g_test || g_diagnose)
					break;
				sleep(1);
				continue;
			}
			if (g_diagnose)
				hexdump_bytes("recv", chunk, (size_t)n);
			feed_bytes(chunk, (size_t)n);
		}
	}

	if (g_diagnose) {
		printf("summary: protocol=%d  motion=%u (of which all-zero=%u)  button=%u  other=%u\n",
		       g_proto, g_n_motion, g_n_zero_motion, g_n_button, g_n_other);
		if (g_n_motion == 0 && g_n_button == 0)
			printf("No input events were decoded. If recv lines also showed no 20-byte+ packets,\n"
			       "spacenavd accepted the socket but did not send events (check the log for grab\n"
			       "errors, and that /var/log/spacenavd.log still names this event node).\n"
			       "If recv showed bytes but nothing decoded, paste this output.\n"
			       "If every motion was all-zero, evdev ABS ranges may collapse values into the dead zone.\n");
		fflush(stdout);
	}

	if (sock >= 0)
		close(sock);
	if (g_uinput >= 0) {
		ioctl(g_uinput, UI_DEV_DESTROY);
		close(g_uinput);
	}
	return 0;
}
