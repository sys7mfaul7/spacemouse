# Pointer mode (Wayland)

spacenavd can emulate a pointer under X11. That path does not work on a
Wayland compositor such as bspwm-wl. This repository's helper reads the
spacenavd socket and writes a virtual mouse through `/dev/uinput`.

## Controls

Tilt the cap to move the cursor. Twist it to scroll. Slide and push are
ignored. Horizontal scroll is not used. The two side buttons are left- and
right-click (`swap-buttons=1` swaps them for right-hand puck use).

On a SpaceMouse Wireless, spacenavd's "swap y-z" device flags change what
the rotation axes mean: the axis that reads as **rz** is side tilt, and
**ry** is twist. The working mapping in `config/pointer.conf` is therefore:

| Action | Config | Axis (as reported) |
|---|---|---|
| Cursor left / right | `cursor-x-axis=rz` | side tilt |
| Cursor up / down | `cursor-y-axis=rx` | tilt forward / back |
| Scroll | `scroll-axis=ry` | twist |
| (ignored) | — | slide (`x`, `y`) and push (`z`) |

`invert-x=0`, `invert-y=0`, `invert-scroll=1` match that mapping. If a
different model does not use "swap y-z", pick axes with
`spacemouse-pointer test` (it prints `x y z rx ry rz` as the daemon
reports them) and set `cursor-x-axis`, `cursor-y-axis` and `scroll-axis`
to `x`, `y`, `z`, `rx`, `ry` or `rz`.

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

## Configuration

Tuning lives in `~/.config/spnav/pointer.conf` (see `config/pointer.conf`).
The helper applies a dead zone, then a gentle power curve, so small
motions near centre stay fine-grained.

| Key | What | Notes |
|---|---|---|
| `cursor-x-axis` | Axis that moves the cursor horizontally | `x` `y` `z` `rx` `ry` `rz` |
| `cursor-y-axis` | Axis that moves the cursor vertically | same names |
| `scroll-axis` | Axis that scrolls | same names; no horizontal scroll |
| `deadzone` | Cursor dead zone (0–350) | default 40 |
| `scroll-deadzone` | Twist dead zone (0–350) | code default 120; the sample conf uses 160 |
| `sensitivity` | Cursor gain |  |
| `scroll-sensitivity` | Scroll gain | `0` turns scrolling off; the sample conf uses 0.3 |
| `invert-x` | Flip cursor X | `0` or `1` |
| `invert-y` | Flip cursor Y | `0` or `1` |
| `invert-scroll` | Flip scroll direction | `0` or `1` |
| `swap-buttons` | Swap the two side buttons | repo default `0`; `1` suits right-hand puck use |

## Tuning tips

- If twisting also nudges the cursor, or tilting also scrolls, raise
  `scroll-deadzone` (and `deadzone` if the cursor creeps when you let go).
- If motion is sluggish or twitchy, change `sensitivity` /
  `scroll-sensitivity` (`0` disables scroll).
- If a direction is reversed, flip the matching `invert-*` key.
- Config is read when the helper starts. After editing, reload pointer
  mode with **Super+Alt+M** twice (toggle off, then on), or run
  `spacemouse-pointer stop` then `spacemouse-pointer start`.

While pointer mode is on, 3D apps that are also connected to spacenavd still
see the same motion. Turn pointer mode off when you want the puck only for CAD.

## Permissions

The helper needs write access to `/dev/uinput` (udev rule plus membership in
the `input` group) and a running spacenavd with `/var/run/spnav.sock`. If
start fails with `Permission denied` on `/dev/uinput`, retrigger the node
(`sudo udevadm trigger --action=change --name-match=uinput`) and log out
and back in if needed. State and logs are
`~/.local/state/spacemouse-pointer.pid` and
`~/.local/state/spacemouse-pointer.log`.
