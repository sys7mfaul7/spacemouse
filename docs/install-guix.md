# Install on GNU Guix

This repo packages **spacenavd 1.4** and **spnavcfg 1.3**. Official Guix already
has **libspnav**, and the Guix builds of OpenSCAD, FreeCAD and SolveSpace list
it as an input.

Upstream spacenavd and spnavcfg are GPL-3.0-or-later. This repository does not
vendor their sources; the package recipes download the release tarballs.

## 1. Build the packages

From a checkout of this repository:

```sh
guix build -L ./guix spacenavd
guix build -L ./guix spnavcfg
```

`./guix` must be on the load path so Guix can see the `(spacemouse packages)`
module in `guix/spacemouse/packages.scm`.

The spacenavd recipe replaces the upstream configure script's default `CC=cc`
(Guix's build environment only provides `gcc`) and passes `--disable-x11`.
See [troubleshooting.md](troubleshooting.md) for why both matter.

## 2. Add the packages, udev rules and service to your system

Copy the snippets in [`guix/system-snippets.scm`](../guix/system-snippets.scm)
into your `operating-system`. In short:

- Import `(spacemouse packages)`.
- Add `spacenavd` and `spnavcfg` as **variables** in the `packages` field,
  not as strings in `specifications->packages`. Name lookup only sees official
  Guix packages, so a local `-L` module is invisible there. `libspnav` *can*
  be a specification, because it is already in Guix.
- Add the `70-spacenav.rules` udev service (a ready-to-drop file is also in
  `config/70-spacenav.rules`).
- Load the `uinput` kernel module.
- Add your login user to the `input` group.
- Install the Shepherd `spacenavd` service. Config is kept at
  `/var/lib/spacenavd/spnavrc` because Guix's `/etc` is in the store.

Then, from a system configuration that uses `-L` for both this repo and
any other local package path you already have:

```sh
guix system build -L /path/to/spacemouse/guix -L /path/to/your-packages your-config.scm
sudo guix system reconfigure -L /path/to/spacemouse/guix -L /path/to/your-packages your-config.scm
```

After reconfigure:

```sh
sudo herd status spacenavd
sudo udevadm control --reload-rules && sudo udevadm trigger
ls -l /var/run/spnav.sock /var/lib/spacenavd/spnavrc
```

If the device was already plugged in, unplug and replug it (or the wireless
receiver) and run `sudo herd restart spacenavd` so the daemon re-scans evdev
nodes. Log out and back in if `/dev/uinput` is still not writable.

A template `spnavrc` is in `config/spnavrc`. The service copies it to
`/var/lib/spacenavd/spnavrc` only if that file does not already exist.
Interactive tweaks go through `spnavcfg` and write the live file.

## 3. Install the Wayland pointer helper

This step is optional. 3D applications talk to spacenavd through libspnav and
do not need the helper.

```sh
make
make install
make install-config
```

That installs:

| Path | What |
|---|---|
| `~/.local/libexec/spacemouse-pointer-daemon` | compiled daemon |
| `~/.local/bin/spacemouse-pointer` | `start` / `stop` / `toggle` / `status` / `test` / `diagnose` |
| `~/.local/src/spacemouse-pointer/spacemouse-pointer.c` | source, so the wrapper can rebuild if it is newer than the binary |
| `~/.config/spnav/pointer.conf` | axis mapping, dead zones and invert flags (created only if missing) |

`~/.local/bin` should be on your `PATH`. A sample bspwm-wl keybind for
Super+Alt+M is in `config/bspwm-wl-keybind.snippet`.

## 4. 3D applications

Once spacenavd is running, apps that were built with libspnav should see the
device. On Guix, OpenSCAD, FreeCAD and SolveSpace list libspnav as an input;
confirm a given binary was actually linked against it. Flatpak builds need a
filesystem override for `/var/run/spnav.sock` or they will not connect.
