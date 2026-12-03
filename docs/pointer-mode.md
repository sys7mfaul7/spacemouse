# Pointer mode (Wayland)

spacenavd can emulate a pointer under X11. That path does not work on a
Wayland compositor such as bspwm-wl. This repository's helper reads the
spacenavd socket and writes a virtual mouse through `/dev/uinput`.

## Commands

```sh
spacemouse-pointer start      # inject a virtual mouse
spacemouse-pointer stop
spacemouse-pointer toggle     # start if stopped, stop if running
spacemouse-pointer status
spacemouse-pointer test       # print motion/button events; no uinput
spacemouse-pointer diagnose   # 20s hex dump of the spacenavd socket
```

Pointer mode is **not** started with the session. Bind a key if you want a
toggle; a bspwm-wl example is in `config/bspwm-wl-keybind.snippet`:

```
K 'super + alt + m'          'spacemouse-pointer toggle'   # SpaceMouse: pointer mode on/off
```

Reload the compositor config after adding the bind.

## Motion mapping

| Device | Pointer |
|---|---|
| Push / tilt in X and Y | Move the cursor |
| Lift / push (Z) and tilt-Y (ry) | Vertical scroll |
| Tilt-X (rx) | Horizontal scroll |
| Button 0 | Left click |
| Button 1 | Right click |

Tuning lives in `~/.config/spnav/pointer.conf` (see `config/pointer.conf`):

```
sensitivity=1.0
scroll-sensitivity=1.0
invert-x=0
invert-y=1
invert-scroll=0
scroll-axis=both          # z, ry, or both
```

While pointer mode is on, 3D apps that are also connected to spacenavd still
see the same motion. Turn pointer mode off when you want the puck only for CAD.

## Permissions

The helper needs write access to `/dev/uinput` (udev rule plus membership in
the `input` group) and a running spacenavd with `/var/run/spnav.sock`. If
start fails with `Permission denied` on `/dev/uinput`, reload udev and log
out and back in. State and logs are `~/.local/state/spacemouse-pointer.pid`
and `~/.local/state/spacemouse-pointer.log`.
