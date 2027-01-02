# recab-gui

The desktop window for recab, titled "Recab". It shows the two root
partitions of an A/B computer, A and B, what differs between them, and what can be
done about it. Qt 6 Widgets, C++20, CMake; the shared widgets are in `../kit`.
The one in use is locked, the other one is open and is where changes go. There
is no agent inside; a page that reports a failure has "Copy for agent", and
nothing here offers to repair a failed start.

## What a person sees

The rail has **A and B**, **Settings of both**, **Firewall** (only where
`/usr/bin/recfirewall` is; kit `firewall.*`, see [`../kit/README.md`](../kit/README.md)) and Help. The status line says
which one is used ("You are using A. It is locked, and B is open.") and has
**Check for updates**.

### A and B

At the top, two bands, A above B, each with what is true of it under its letter. They touch
when the two are the same and part when they differ, with a dot for each change (no dots when
they do not all fit). Below them the changes: programs by name, files changed by hand as their path or
as "340 files in /usr/local" with **Show files**, each with "Only in A" or "Only in B".

**What the page says** follows from the two states recab names, `booted_state` and `other_state`,
and from nothing else: the headline, the line, the main button (the one Enter presses), the other
buttons, the words under each letter, and how each heart or band is drawn. The table is recab's
[`docs/states.md`](https://github.com/LevitateOS/recab/blob/main/docs/states.md); here it is one
function, `pageFor` in `src/states.cpp`, and both looks draw its answer. A state without a row does not
compile. A status without the two states, or with a word this window does not know, is an error page.

While recab copies or updates from this window, that leads. Otherwise the other one leads, but when the
one in use is not settled (going back, still starting, not everything started, not the next start) that
comes first and the other one is the way back: "B is the last one that started well", or why "B
cannot take over". "Restart into B" goes at once where B lacks nothing, or is what starts next by itself;
"Start B..." opens the warning.

Facts that change no state have a notice each: a changed `/etc/fstab` that was set aside; a
start with the shipped settings; a start of the default that did not finish; "B did not start well
before this change"; other notes; a one-time pick with **Do not start B**; what the last update said (up to
date, with **Reinstall**; to be chosen in the boot menu; settings that hide files the release ships); a
waiting release that a copy removed.

**Changes made by hand.** While files are being compared a row says "Looking for changes made
by hand...". The window never asks for the password by itself for this: until the
person presses **Look**, a notice says "Changes made by hand were not looked for
yet", or, when recab still lists some from its last look, "There may be more changes made by hand". With
the same programs in both, **Look** is the main button. For the few minutes polkit keeps the password it looks by itself. If the
password was not given, or comparing failed, the notice says so, with **Try again** and **Copy for agent**.

**The warning.** Before an other one that lacks changes is started, a dialog lists
what would be missing. Files are compared again when it opens, and its other
buttons stay off while that runs or when the password was not given; **Cancel**
and Escape always work. When recab looked and could not read everything (the other
one cannot be mounted or read), the dialog says why and that the list is not
complete, **Cancel** is the suggested button, and the choice stays possible. Where its checks found
something, the dialog says that instead, with **Start B anyway**. It
offers **Copy A to B first** and **Start the older B**.

**Copy A to B** makes B exactly A. When nothing is lost it copies at once.
Otherwise the page asks "Overwrite B?" and lists what is only in B and will be
gone, a release that waits there included; **Overwrite B** copies. When recab
cannot tell what B has of its own, the page says that. `recab merge`, in a
terminal, keeps what B has.

**An update** keeps what B has of its own. When both changed the same thing,
recab writes nothing and the page lists what goes into B, with a choice for each
such thing, the one in use picked first, and **Compare** for the lines that
differ. Where what recab says of a side is long ("0.1, with /usr/bin/kitty
changed by hand"), the two choices are below the name and the text wraps.

**A copy or an update** shows a bar, what recab says ("Step 2 of 3: Copy the
booted root"), and **Stop** (after the current step). recab gives no figure for
how far a copy is, so its bar only moves; an update's fills, each download within its step's share. Closing the window
asks first. A failure has a page with the reason, the output, **Copy for agent**,
and where it helps **Finish copying**.

**No commands for the person.** Where recab's words name a command, the page says
it in the window's own words and recab's text is under Output, which **Copy for
agent** copies.

### Restart

**Restart into B** picks B for one start, then restarts. While recab asks for the
password the page stays, nothing on it can be pressed, and the status line says
what it waits for; closing the prompt leaves the page as it was. Once B is
picked, "Starting B" is shown and the restart is asked of the login service as
the person (`systemctl reboot` where systemd runs, else `loginctl reboot`),
which needs no password for an active local session. Only where that program is
missing or refuses does the window ask for the password again and run
`/sbin/reboot` as root; the page stays while it asks. A refused restart or pick
says why. Where the other one is
what starts next by itself ("not everything started"), nothing is picked.

### Settings of both

Saved settings (by the person, and before each release) with **Bring back**; the
changed settings files that hide the ones the system ships, with **Use the
original**; **Save the settings now**. Which files hide shipped ones is looked for when the
person presses **Look** (it asks for the password). Both ways back ask first and take effect at
the next start; after that the row says "Happens at the next start". Above them:
how the settings are kept when that is not the usual way (temporary, locked), what
the start-up set aside, and other requests that wait.

### Updates

"Check for updates" runs `recupdate check --json` and offers **Put release 1.2
into B**, or **Reinstall** when the system is up to date (kit `release.*`). If B
has changed the same things, that question comes first. The page opens and
answers also before A and B were read: it then says "the other root", and putting
a release in reads both first, with the password.

### Firewall

What may reach this computer, the same page as in the Updater ([`../kit/README.md`](../kit/README.md), "The
Firewall page"). It reads without a password and asks for one after **Look**, **Check**, **Open it** or
**Close it**, through `RECAB_GUI_ROOT_HELPER`.

### Reading, password, keyboard

F5, Ctrl+R and coming back to the window after twenty seconds read again. Reading
is `recab status`, which needs no password; an account that may not read the boot files gets the state
`unknown` for the one in use, and the same page. Where `status` is refused
the page shows no error: **Read both roots** asks for
the password and runs `recab changes`, which answers with the status too. Once it
is no longer kept, a new reading keeps what is shown and offers **Look**.
Everything is reached with Tab and
pressed with Space or Enter; Escape leaves the warning, the copy question,
updates and a failure page. The smallest window is 800 x 600;
it opens at 1100 x 700 the first time.

## What it asks of recab

| Command | When |
|---|---|
| `recab status --json` | to read (schema 13 with the two states: recab 0.5.0 or newer), as the person |
| `recab changes --json --machine-events --stop-on-stdin-close` | "Look", "Read both roots" and before every warning; by itself only while the password is kept. Its `status` field is the whole status |
| `recab copy [--yes] --json --machine-events --stop-on-stdin-close` | copy; when it would erase something, the error on stderr carries the list (`loss`), and it is run again with `--yes` once the person agrees (recab 0.6.0 or newer) |
| `recab boot-other [--older] [--unchecked] --json`, `boot-other --cancel --json` | Restart into B, Start the older B; take a pick back |
| `recab keep` | Keep |
| `recab update [--take A\|B ID...] [--reinstall] --json --stop-on-stdin-close` | a release; when clashes stop it, the error on stderr carries the plan (`plan`), and it is run again with `--take` |
| `recab settings hidden [--root booted\|other] --json` | the changed settings files (fast, no full two-root scan) |
| `recab settings save --json`, `reset /etc/PATH`, `restore NAME --yes` | Settings of both |
| `recupdate check --json` | Check for updates, as the person |
| `systemctl --no-ask-password reboot` or `loginctl --no-ask-password reboot` | the restart, as the person |
| `reboot` | the restart as root, when that one did not work |

The root helper is `/usr/bin/pkexec`. `data/org.levitateos.recab.policy` has two
actions for `/usr/bin/recab`: `changes`, which only reads, keeps the password for
a few minutes; everything else asks each time. polkit can match the program and
its first word only, so nothing between the window and pkexec narrows the other
arguments.

## Running it from a checkout

Developers get the picture mode (`--shots`) by default (`LEVITATE_STORIES=ON`);
the OS build configures with `-DLEVITATE_STORIES=OFF`. From this repository's root:

```sh
cmake -S recab -B build/recab -G Ninja
cmake --build build/recab
S=$(mktemp -d); F=$PWD/recab/fixtures
RECAB_STANDIN_SCENARIO=fork RECAB_STANDIN_STATE=$S/state.json \
  RECAB_GUI_RECAB=$F/recab RECAB_GUI_ROOT_HELPER=$F/root-helper \
  RECAB_GUI_REBOOT=$F/reboot RECAB_GUI_LOGIN_REBOOT=$F/login-reboot \
  RECAB_STANDIN_REBOOT_MARK=$S/rebooted \
  RECUPDATE_BIN=$PWD/updater/fixtures/recupdate \
  RECFIREWALL_BIN=$PWD/kit/fixtures/recfirewall RECFIREWALL_STANDIN_STATE=$S/firewall.json \
  build/recab/recab-gui --look levitate
```

| Setting | What | Default |
|---|---|---|
| `RECAB_GUI_RECAB` | the program that is `recab` | `/usr/bin/recab` (`/usr/local/bin/recab` next) |
| `RECAB_GUI_ROOT_HELPER` | what runs recab and the restart as root; empty: as the person | `/usr/bin/pkexec` |
| `RECAB_GUI_LOGIN_REBOOT` | the restart as the person; empty: none, and so also when unset while `RECAB_GUI_RECAB`, `_ROOT_HELPER` or `_REBOOT` is set | `/usr/bin/systemctl` where `/run/systemd/system` exists, else `/usr/bin/loginctl` (`/bin` next) |
| `RECAB_GUI_REBOOT` | the restart as root | `/sbin/reboot` (`/usr/sbin/reboot` next) |
| `RECUPDATE_BIN`, `RECUPDATE_STATE_DIR`, `RECUPDATE_RELEASE_FILE` | the check for updates and the files it reads | `/usr/bin/recupdate`, `/var/lib/recupdate`, `/usr/lib/levitate/release.json` |

### The stand-ins (`fixtures/`)

- `recab` speaks the commands above in recab's JSON and reads no disk. Its state
  is the file `RECAB_STANDIN_STATE`, made from `RECAB_STANDIN_SCENARIO` the first
  time. Every pair of states is a scenario ("held_back+should_not_start"). The others and the settings that slow it or hold it part way
  (`RECAB_STANDIN_SPEED`, `RECAB_STANDIN_HOLD`, and `RECAB_STANDIN_GO`, the file that lets it on:
  the picture run needs that one named) are listed at its top.
- `root-helper` stands in for `pkexec`: it runs only the exact command forms the
  window is allowed to run and refuses anything else.
  `RECAB_STANDIN_CANCEL=1` is a closed password dialog.
- `reboot` and `login-reboot` write "root" or "person" into the file
  `RECAB_STANDIN_REBOOT_MARK`; `RECAB_STANDIN_REBOOT_FAIL=1` and
  `RECAB_STANDIN_LOGIN_REBOOT_FAIL=1` make them fail.

### The pictures

`recab-gui --look levitate|acorn --shots FOLDER` walks the states against the
stand-ins, saves each at 1100 x 700 and at 800 x 600, checks what the window
says, that no text is cut off and that every button can be reached with Tab. Every pair of the two states is
compared with its headline, its main button and what is not offered; the states are also saved at 760 x 640. It
exits 1 with "not as expected: ..." lines if something failed. It refuses to
start unless the stand-ins (also `RECUPDATE_*` and `RECFIREWALL_*`) and scratch `HOME` and `XDG_*`
folders are named in the environment.

## The source

| File | What |
|---|---|
| `src/status.*` | recab's JSON as structs |
| `src/states.*` | the two states, and the one table of what the page says for them |
| `src/client.*` | the only place that runs `recab` and the restart |
| `src/widgets.*` | the two bands, the marks, the bar, the restart screen |
| `src/pages.*` | the pages |
| `src/dialog.*` | the warning |
| `src/window.*` | what is shown when, and what each button does |
| `src/shots.*` | the pictures (the Firewall page's are `../kit/firewallstory.*`) |
| `src/blood/*` | the same pages in the BLOODLOSS look (`../kit/README.md`), compiled with `-DLEVITATE_BLOODLOSS=ON` |
| `fixtures/` | the stand-ins |
| `data/` | the menu entry and the polkit actions |

## Known limits

- A request to reset or restore settings cannot be taken back: recab has no command for it.
- Saved settings from before a release show no date.
