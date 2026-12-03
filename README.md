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

## Troubleshooting highlights

- **Wayland / XOpenDisplay (suspected):** build spacenavd with
  `--disable-x11`, or the root service can hang in `XOpenDisplay` after
  binding the socket. Clients then connect but receive no handshake and no
  events. This is the suspected cause until confirmed on a rebuilt daemon.
- **Power switch:** the puck can enumerate on USB while switched off and
  will send no motion until it is switched on. The cable does carry 6DoF.
- **Plug the receiver, then restart:** after plugging a wireless or
  Universal Receiver, run `sudo herd restart spacenavd` so it opens the new
  evdev node.
- **Event node changes:** do not hard-code `eventN`.
- **Late handshake:** an older helper could mis-parse a late 4-byte
  protocol reply as the start of an event. The client in this repo frames
  that reply whenever it arrives.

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
