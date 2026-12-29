# LevitateOS desktop apps

Four windows for looking after a LevitateOS or AcornOS computer without a terminal. They use the system's own command-line tools and show what those answer, so the window and the command agree.

| App | What you do with it | Program | Folder |
|---|---|---|---|
| Recipe | Find software, read what a recipe does and may use, install, update and remove it | `recipe-gui` | [`recipe/`](recipe/) |
| Recab | On a computer with two root partitions, A and B: see how they differ, copy one to the other, start the other, install a system release | `recab-gui` | [`recab/`](recab/) |
| Updater | On a computer with one root: check for a system release and install it | `updater-gui` | [`updater/`](updater/) |
| Recdirstat | See what fills the disk, find what can go, compare the two roots | `disk-gui` | [`disk/`](disk/) |

Recab and Updater also have a Firewall page where `recfirewall` is installed. When something fails, "Copy for agent" puts the facts on the clipboard, for the assistant or person you ask for help. The apps contact no AI service themselves.

LevitateOS and AcornOS come with the apps that fit the installation, so there you do not need to build them. On another Linux they build, but Recipe, Recab and Updater need [`recipe`](https://github.com/LevitateOS/recipe), [`recab`](https://github.com/LevitateOS/recab) and [`recupdate`](https://github.com/LevitateOS/recupdate). Recdirstat's disk pages need none of them.

## Building

You need CMake 3.21, a C++20 compiler, Ninja and Qt 6.5 or later with Widgets and Svg (Recipe alone builds with Qt 6.4). On Fedora:

```sh
sudo dnf install cmake gcc-c++ ninja-build qt6-qtbase-devel qt6-qtsvg-devel
git clone --recurse-submodules https://github.com/LevitateOS/LevitateOS.git
cd LevitateOS/tools/gui
cmake -S . -B build -G Ninja -DLEVITATE_STORIES=OFF
cmake --build build
./build/disk/disk-gui
sudo cmake --install build --prefix /usr/local
```

One app alone: `cmake -S recipe -B build/recipe -G Ninja && cmake --build build/recipe`.

On BLOODLOSS the apps have a look of their own: add `-DLEVITATE_BLOODLOSS=ON` (see [`kit/`](kit/README.md#the-bloodloss-look)).

## Work on the apps

Each folder has a README with its settings and source files. To try a window without touching your computer, use the stand-ins in its `fixtures/` folder (the Updater also uses those in `kit/fixtures/`): small programs that answer like the real tools. With `LEVITATE_STORIES` on (the default) an app also has `--shots FOLDER`, which walks its pages and saves pictures; use it only with the settings its README gives. Shared parts are in [`kit/`](kit/).

## Package

[recab/recab-gui.rhai](recab/recab-gui.rhai) and [updater/updater-gui.rhai](updater/updater-gui.rhai) are the Recipe packages of those two apps. Their source is the desktop apps' prebuilt archive of the system's C library (`prebuilt publish desktop-apps`), whose tree is laid out as it is installed; each recipe takes its app's program, polkit action, menu entry and icon, and the licences and Qt notice.

## License

[MIT](LICENSE-MIT) or [Apache-2.0](LICENSE-APACHE), whichever you prefer. The programs link Qt 6 (LGPL-3.0-only) dynamically, from the system's own Qt; see [`NOTICE`](NOTICE).
