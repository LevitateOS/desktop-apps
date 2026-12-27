# updater-gui

The desktop window "Updater", for **mutable installs only** (one root, no A/B). Its rail has **Updates**,
where it starts, and **Firewall** (only where `/usr/bin/recfirewall` is;
without it there is no rail, only this one page). Updates shows the
installed release, checks whether a newer one exists, installs it into the one root and asks for a
restart. Qt 6 Widgets, C++20, CMake; the shared widgets are in `../kit`. On an A/B system the Recab app does
this, and the Updater is not installed there (`docs/release-engineering.md` section 6). No agent inside:
only "Copy for agent" on a failure.

## Firewall

The same page as in the Recab app ([`../kit/README.md`](../kit/README.md), "The Firewall page"): what may
reach this computer. It reads without a password and asks for one after **Look**, **Check**, **Open it** or
**Close it**, through `UPDATER_GUI_ROOT_HELPER`. While an update runs, its page stays in view.

## What a person sees (Updates)

- **The first screen**, after "Reading the installed release": "Installed release" (for example
  "LevitateOS 1.0"), "Updates" with "Check for updates", and until an install has finished through this
  app, "This system has one root: there is no second root to fall back to. The previous kernel stays as a
  second boot entry."
- **Check for updates** runs `recupdate check --json` (kit `release.*`): checking, up to date, "Release 1.1
  is available" with its date, download size and a link to what is new, or the failure with "Copy for
  agent". A release that is only partly installed (`available.unfinished` names the programs an update from 1.0
  leaves for a second one) says "Release 1.1 is partly installed", which programs still have to be updated,
  and **Finish the update**, which asks first and runs the same `recupdate apply`. What the daily check wrote is read at start. With `check = off` in `/etc/recupdate.conf` the card
  adds "Automatic checks are off" with the line that turns it back on, and the old file's release is
  said to have been found by the automatic check before it was turned off; the button still asks.
- **Install <version>** asks first (the Before page): the system part of the release is downloaded and
  checked before any file changes, the programs that changed are downloaded while installing and need the
  network, it is installed into the one root, running programs keep old files until restarted, the
  one-root sentence above, the password, the command `recupdate apply`. Then `recupdate apply --json` runs
  through the root helper and the page (kit `install.*`) shows the steps and the progress live and the result
  at once. On success it offers "Restart now" (or "Later"); the first screen then keeps a "Restart to use
  release X" notice. On failure it shows the error; once step 3 was reached, or when an earlier update had
  not finished, it also says some files may be new and some old and that the update can be finished. A
  closed password window is said as that: nothing was changed.
- **Finish the update**: when `recupdate check --json` answers `"interrupted": {...}` (an earlier apply did not
  finish), the first screen starts with "An earlier update did not finish" and "Finish the update", which runs
  `recupdate apply --json` again; it resumes by itself.
- **Restart now** asks first, then runs `reboot` through the root helper (the same restart as the Recab
  app); a refusal shows its reason with "Copy for agent".
- F5, Ctrl+R, "Read again" and coming back to the window after twenty seconds read the installed release and
  the daily check's file again (never the network; only the button checks).

## What it asks of the system

| Command | When |
|---|---|
| `recupdate check --json` | Check for updates, as the person |
| `recupdate apply --json` | install or finish, through the root helper; JSON lines on standard output |
| `reboot` | Restart now, through the root helper |

Privileged: `/usr/bin/pkexec /usr/bin/recupdate apply --json` and `/usr/bin/pkexec /sbin/reboot`. `data/org.levitateos.updater.policy` has one
action, **`org.levitateos.updater.run`**, for `/usr/bin/recupdate`.

| Setting | What | Default |
|---|---|---|
| `RECUPDATE_BIN` | the program that is `recupdate` | `/usr/bin/recupdate` |
| `RECUPDATE_STATE_DIR` | where `available.json` is | `/var/lib/recupdate` |
| `RECUPDATE_RELEASE_FILE` | the release the system runs | `/usr/lib/levitate/release.json` |
| `UPDATER_GUI_ROOT_HELPER` | what runs apply and the restart as root; empty: as the person | `/usr/bin/pkexec` |
| `UPDATER_GUI_REBOOT` | the restart | `/sbin/reboot` (`/usr/sbin/reboot` next) |

## Build

```sh
cmake -S updater -B build/updater -G Ninja
cmake --build build/updater
```

With `LEVITATE_STORIES` (default ON; the OS build passes OFF) `--shots FOLDER` walks the **Firewall page**
against `../kit/fixtures` and saves a picture at each point. It does not walk an update. From this
repository's root:

```sh
S=$(mktemp -d); K=$PWD/kit/fixtures; mkdir -p $S/home $S/cfg $S/state $S/data $S/rt $S/ru
HOME=$S/home XDG_CONFIG_HOME=$S/cfg XDG_STATE_HOME=$S/state XDG_DATA_HOME=$S/data XDG_RUNTIME_DIR=$S/rt \
  QT_QPA_PLATFORM=offscreen RECFIREWALL_BIN=$K/recfirewall RECFIREWALL_STANDIN_STATE=$S/firewall.json \
  UPDATER_GUI_ROOT_HELPER=$K/root-helper UPDATER_GUI_REBOOT=/bin/true \
  RECUPDATE_BIN=$PWD/updater/fixtures/recupdate RECUPDATE_STATE_DIR=$S/ru RECUPDATE_RELEASE_FILE=$S/release.json \
  build/updater/updater-gui --look levitate --shots $S/pictures
```

## Installed files (for mutable installs only)

| Path | Mode |
|---|---|
| `/usr/bin/updater-gui` | 0755 |
| `/usr/share/applications/org.levitateos.updater.desktop` | 0644 |
| `/usr/share/icons/hicolor/scalable/apps/org.levitateos.updater.svg` | 0644 |
| `/usr/share/polkit-1/actions/org.levitateos.updater.policy` | 0644 |

## The source

| File | What |
|---|---|
| `src/client.*` | the only place that runs `recupdate apply` and the restart |
| `src/pages.*` | the first screen and the restart problem |
| `src/window.*` | the window: reading, install, finish, restart, the Before page |
| `../kit/release.*`, `../kit/install.*` | the check and the live install page |
| `../kit/frame.*`, `../kit/firewall.*` | the rail, and the Firewall page |
| `src/shots.*` | the pictures of the Firewall page |
| `data/` | the menu entry and the polkit action |

## Not done

- No story of checking or installing an update: of **Updates** only the first screen was seen, offscreen,
  against the stand-in `fixtures/recupdate`. It follows `docs/release-engineering.md` section 10.
- The Firewall page was seen offscreen only: not with real polkit or on a real desktop.
- That an install finished through this app (the one-root sentence on the first screen) is kept in QSettings, per
  person; an update made elsewhere does not count.
