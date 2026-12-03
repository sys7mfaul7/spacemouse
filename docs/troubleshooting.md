# Troubleshooting

## The daemon's socket exists, but clients get no motion

Several independent causes showed up while bringing a SpaceMouse Wireless up
on a Wayland Guix system. Work through them in order.

### 1. On Wayland, build spacenavd without X11

spacenavd binds `/var/run/spnav.sock` and then calls `XOpenDisplay` in
`init_x11()`. Under a Wayland compositor a root Shepherd service may have no
X display. If `XOpenDisplay` blocks, the socket is left listening (clients
can connect) but the process never enters its accept/select loop, so it
sends no protocol handshake and no events. Default verbosity also does not
log a successful AF_UNIX accept.

This package therefore configures spacenavd with `--disable-x11`. That build
has been reconfigured and the service runs. If you still run a self-built or
distro spacenavd, pass `--disable-x11` at configure time.

If clients can connect but still get no motion after this build, also check
the later items (especially the virtual-device vendor ID in section 5).

### 2. The puck's power switch is off

A SpaceMouse Wireless can enumerate on USB and appear in
`/proc/bus/input/devices` with the cable plugged in, even when the power
switch is off. In that state it sends no motion. Switch the puck on. The
cable itself does carry 6DoF; the wireless receiver is not required for
motion, but it is the usual way the device is used.

### 3. Restart spacenavd after plugging the receiver

spacenavd remembers the evdev node it opened at start. If you later plug in
the dedicated receiver (`256f:c62f`) or the Universal Receiver (`256f:c652`),
the interesting node may change (for example from `event6` to `event3`) while
the daemon stays attached to the old cabled device. After a plug or unplug:

```sh
sudo herd restart spacenavd
sleep 2
sudo tail -n 20 /var/log/spacenavd.log
grep -A8 -E '3Dconnexion|Vendor=256f' /proc/bus/input/devices
```

The log should name the device you are actually using. Always re-read
`/proc/bus/input/devices`; do not hard-code `eventN`.

### 4. Late protocol handshake (fixed in this helper)

libspnav protocol v1 starts with a 4-byte `REQ_CHANGE_PROTO` reply. If a
client times out and falls back to v0, a late handshake can be mis-read as
the start of an 8-int event, and every later motion frame is decoded wrong
(or not at all). `spacemouse-pointer` now frames the socket: a handshake
word at a frame boundary is always consumed as a handshake, even if it
arrives late or after the first motion event.

```sh
spacemouse-pointer diagnose    # 20s hex dump; look for "protocol v1" and motion lines
spacemouse-pointer test        # decoded events only
```

If `od` or a raw evdev dump on `/dev/input/eventN` shows bytes when you move
the puck, but `diagnose` shows a connect and no `recv` payloads, the problem
is between the daemon and the client (often cause 1 or 3). If `recv` shows
bytes but nothing decodes, paste the diagnose output.

### 5. Do not give the virtual mouse vendor `256f`

`spacemouse-pointer` creates a uinput virtual mouse. If that device is
tagged with the 3Dconnexion vendor and product (`0x256f` / `0xc62e`, or any
other 256f SpaceMouse ID), spacenavd treats it as a second 6DoF device and
grabs it. The log then shows the virtual device being added and removed,
often with `BUG: Tried to add 6dof device flags to a device with 4 axes`.
Pointer mode fights itself, or the real puck disappears from the daemon.

This helper now uses vendor `0x0000` and product `0x0000` with
`BUS_VIRTUAL`. Do not reuse a 3Dconnexion USB ID on the virtual device.

### 6. All-zero diagnose lines are normal at rest

`spacemouse-pointer diagnose` (and `test`) prints `motion ... (at rest)`
when every axis is zero. spacenavd sends those frames while the puck is
sitting still. That is not a dead-zone or ABS-range failure.

## Shepherd disabled spacenavd after respawn failures

If a foreground test copy of spacenavd is already running (for example
`spacenavd -d -v ...` in a terminal), starting the service fails with
`Spacenav daemon already running ... Aborting`. Shepherd can then disable
the service after repeated respawn failures. Ctrl-C the foreground copy
first, then:

```sh
sudo herd enable spacenavd
sudo herd start spacenavd
sudo herd status spacenavd
```

`herd restart` is not enough while the service is disabled, and it will
also fail while the leftover process still holds the device or pidfile.

## `/dev/uinput` permissions did not apply until a targeted trigger

After the udev rule is installed, `/dev/uinput` may still be root-only until
the node is retriggered. A broad `udevadm trigger` may not be enough; this
was what applied the `input` group:

```sh
sudo udevadm trigger --action=change --name-match=uinput
ls -l /dev/uinput    # should be group input, mode 0660
```

Log out and back in if your session still cannot open it.

## Configure fails with "failed to compile test program"

spacenavd's hand-written configure script defaults to `CC=cc`. Guix's build
environment only has `gcc`, so the first test compile fails. The package in
this repo sets `CC` to `cc-for-target` and invokes `./configure` with only
`--prefix`, `--cfgdir=/etc` and `--disable-x11`. Unknown flags such as
`--enable-fast-install` are ignored by that script and are not the cause.

## `spacenavd: unknown package` during `guix system build`

`specifications->packages` only looks up official Guix packages. Local
packages from `-L` must be referenced as Scheme variables in the
`operating-system` `packages` field. See [install-guix.md](install-guix.md).

## `open /dev/uinput: Permission denied`

The udev rule has not taken effect in this session, or the user is not in
the `input` group. Reload rules and retrigger the uinput node, then log out
and back in if needed:

```sh
sudo udevadm control --reload-rules
sudo udevadm trigger --action=change --name-match=uinput
ls -l /dev/uinput
```

## Hash mismatch when building the package

The nix-base32 value in a Guix `sha256` field is a bit-order conversion of
the tarball's sha256, not a truncated hex string. If Guix reports a
different `1…` hash, use the value it printed after a fresh download of the
upstream release tarball, not a hand-converted one.
