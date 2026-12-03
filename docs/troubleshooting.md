# Troubleshooting

## The daemon's socket exists, but clients get no motion

Several independent causes showed up while bringing a SpaceMouse Wireless up
on a Wayland Guix system. Work through them in order.

### 1. On Wayland, build spacenavd without X11 (suspected)

**Suspected, not yet confirmed.** spacenavd binds `/var/run/spnav.sock` and
then calls `XOpenDisplay` in `init_x11()`. Under a Wayland compositor there
may be no X display for a root Shepherd service. If `XOpenDisplay` blocks,
the socket is left listening (clients can connect) but the process never
enters its accept/select loop, so it sends no protocol handshake and no
events. Default verbosity also does not log a successful AF_UNIX accept.

This package therefore configures spacenavd with `--disable-x11`. Rebuild and
reconfigure, then `sudo herd restart spacenavd` and try
`spacemouse-pointer diagnose` again. If you still run a self-built or
distro spacenavd, pass `--disable-x11` at configure time.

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
the `input` group. Reload rules, trigger, and log out and back in:

```sh
sudo udevadm control --reload-rules && sudo udevadm trigger
```

## Hash mismatch when building the package

The nix-base32 value in a Guix `sha256` field is a bit-order conversion of
the tarball's sha256, not a truncated hex string. If Guix reports a
different `1…` hash, use the value it printed after a fresh download of the
upstream release tarball, not a hand-converted one.
