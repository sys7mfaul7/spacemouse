# spacemouse

Guix packages, a system service, and a Wayland pointer helper for
[3Dconnexion](https://3dconnexion.com/us/) 6DOF mice (SpaceMouse,
SpaceNavigator, and related devices), driven by the free
[spacenavd](https://spacenav.sourceforge.net/) stack.

This repository does **not** vendor spacenavd or spnavcfg (those are
upstream GPL-3.0-or-later). It packages them for GNU Guix, adds udev and
Shepherd wiring, and ships a small MIT-licensed helper that turns the puck
into a regular pointer on Wayland.

Developed against a SpaceMouse Wireless on a Guix System / Wayland
(bspwm-wl) host.

## Supported devices

| USB ID | Device |
|---|---|
| `256f:c62e` | SpaceMouse Wireless, cabled (6DoF; not charge-only) |
| `256f:c62f` | SpaceMouse Wireless dedicated receiver |
| `256f:c652` | 3Dconnexion Universal Receiver |
| `046d:c626` | Classic wired SpaceNavigator |

Vendor `256f` is 3Dconnexion after the Logitech era. The udev rules in this
repo match every `256f` event/hidraw/js node, plus the classic `046d:c626`.
spacenavd 1.4 already knows these IDs.

The evdev node letter (`event6`, `event3`, …) can change after a plug or
unplug. Always re-read `/proc/bus/input/devices`.

## Contents

| Path | What |
|---|---|
| `guix/spacemouse/packages.scm` | Guix module `(spacemouse packages)`: spacenavd 1.4, spnavcfg 1.3 |
| `guix/spacemouse/spnavrc` | Template installed into the spacenavd package |
| `guix/system-snippets.scm` | udev, uinput module, and Shepherd service (copy-paste) |
| `config/70-spacenav.rules` | The same udev rules as a standalone file |
| `config/spnavrc`, `config/pointer.conf` | Daemon and pointer-mode defaults |
| `src/spacemouse-pointer.c` | Wayland pointer daemon (uinput, no libspnav needed to build) |
| `bin/spacemouse-pointer` | Wrapper: start, stop, toggle, status, test, diagnose |
| `config/bspwm-wl-keybind.snippet` | Super+Alt+M toggle for bspwm-wl |
| `docs/install-guix.md` | Full Guix install steps |
| `docs/pointer-mode.md` | Cursor mapping and keybind |
| `docs/troubleshooting.md` | Issues found while bringing a device up |

## Quick start (Guix System)

```sh
# Build the packages
guix build -L ./guix spacenavd
guix build -L ./guix spnavcfg

# Then merge guix/system-snippets.scm into your operating-system,
# add spacenavd and spnavcfg as package variables (not specifications),
# put your user in the input group, and reconfigure with -L ./guix.
# Details: docs/install-guix.md

sudo herd status spacenavd
sudo udevadm control --reload-rules && sudo udevadm trigger

# Optional: Wayland pointer helper
make && make install && make install-config
spacemouse-pointer test          # nudge the puck, Ctrl-C to quit
spacemouse-pointer start         # cursor mode
```

A sample compositor bind is Super+Alt+M → `spacemouse-pointer toggle`.

## Test and diagnose

`spacemouse-pointer test` prints decoded motion and button events.
`spacemouse-pointer diagnose` runs for 20 seconds, hex-dumps every socket
read, and reports the negotiated protocol. You should see `protocol v1`
and `motion x=…` lines when the puck moves.

To confirm the device itself (the evdev node letter will vary):

```sh
grep -A8 -E '3Dconnexion|Vendor=256f' /proc/bus/input/devices
sudo od -An -tx1 -v /dev/input/eventN | head
```

Bytes should stream when you move the puck. If they do, but the helper stays
quiet, see [docs/troubleshooting.md](docs/troubleshooting.md).

3D apps (OpenSCAD, FreeCAD, SolveSpace, and others built with libspnav) talk
to `/var/run/spnav.sock` directly and do not need the pointer helper. Turn
pointer mode off when you want the puck only for CAD.

## Pointer mode

Tilt the cap to move the cursor; twist to scroll. Slide and push are
ignored, and there is no horizontal scroll. On a SpaceMouse Wireless,
spacenavd's "swap y-z" flags mean **rz** is side tilt and **ry** is twist,
so the working mapping is `cursor-x-axis=rz`, `cursor-y-axis=rx`,
`scroll-axis=ry`, with `invert-scroll=1`. Full key list, defaults, and
tuning tips (including reloading with Super+Alt+M twice) are in
[docs/pointer-mode.md](docs/pointer-mode.md). The sample
`config/pointer.conf` uses `scroll-deadzone=160` and
`scroll-sensitivity=0.3`; `swap-buttons` defaults to `0` in the repo
(`1` suits right-hand puck use).

## Troubleshooting highlights

- **Wayland / XOpenDisplay:** build spacenavd with `--disable-x11`, or the
  root service can hang in `XOpenDisplay` after binding the socket. Clients
  then connect but receive no handshake and no events. This package already
  does that, and that build has been shown to run.
- **Virtual device vendor ID:** the pointer helper's uinput mouse must
  **not** use vendor `256f` (or a SpaceMouse product ID). spacenavd will
  treat it as a second 6DoF device, grab it, and log
  `BUG: Tried to add 6dof device flags to a device with 4 axes`. This helper
  uses vendor/product `0x0000`.
- **Power switch:** the puck can enumerate on USB while switched off and
  will send no motion until it is switched on. The cable does carry 6DoF.
- **Plug the receiver, then restart:** after plugging a wireless or
  Universal Receiver, run `sudo herd restart spacenavd` so it opens the new
  evdev node. Ctrl-C any foreground `spacenavd` first, or the service will
  fail with "already running" and Shepherd may disable it; then
  `sudo herd enable spacenavd` before starting it again.
- **Event node changes:** do not hard-code `eventN`.
- **`/dev/uinput` group:** after installing the udev rule, run
  `sudo udevadm trigger --action=change --name-match=uinput` so the node
  is group `input`.
- **Late handshake:** an older helper could mis-parse a late 4-byte
  protocol reply as the start of an event. The client in this repo frames
  that reply whenever it arrives.
- **Diagnose `(at rest)`:** all-zero motion lines are normal while the puck
  is sitting still.
- **Tilt vs slide:** pointer mode is driven by tilt and twist, not slide.
  If twist also scrolls while you tilt, raise `scroll-deadzone` and reload
  with Super+Alt+M twice.

Full write-up: [docs/troubleshooting.md](docs/troubleshooting.md).

## License

- Original code in this repository (the pointer helper, wrapper, Guix
  packaging, udev rules, and documentation): [MIT](LICENSE).
- spacenavd and spnavcfg (downloaded by the Guix recipes, not vendored
  here): GPL-3.0-or-later, [FreeSpacenav](https://github.com/FreeSpacenav).
- libspnav is already in official Guix.

## See also

- <https://spacenav.sourceforge.net/>
- <https://spacemice.org/index.php?title=3DConnexion>
- <https://en.wikipedia.org/wiki/3Dconnexion>
