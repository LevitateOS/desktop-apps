# recab-gui

The desktop window for recab, titled "Recab". It shows the two root
partitions of an A/B computer, A and B, what differs between them, and what can be
done about it. Qt 6 Widgets, C++20, CMake; the shared widgets are in `../kit`.
The one in use is locked, the other one is open and is where changes go. There
is no agent inside; a page that reports a failure has "Copy for agent", and
nothing here offers to repair a failed start.

## What a person sees

The rail has **A and B**, **Settings of both** and Help. The status line says
which one is used ("You are using A. It is locked, and B is open.") and has
**Check for updates**.

### A and B

At the top, two bands, A above B. They touch when the two are the same and part
when they differ, with a dot for each change (no dots when they do not all fit).
Below them the changes: programs by name, files changed by hand as their path or
as "340 files in /usr/local" with **Show files**, each with "Only in A" or "Only
in B". While files are still being compared a row says "Looking for changes made
by hand...". The window never asks for the password by itself for this: until the
person presses **Look**, a row says "Changes made by hand were not looked for
yet". For the few minutes polkit keeps the password it looks by itself. If the
password was not given, or comparing failed, the row says so, with **Look** or
**Try again** and **Copy for agent**.

| State | Title | Buttons |
|---|---|---|
| no changes | "A and B are the same" | Open the files of B, Put the newest release in B |
| the other has changes | "B has 3 changes to try" | Undo the changes..., Restart into B |
| the booted one has changes | "B is older than A" | Start B..., Choose another moment..., Copy A to B now |
| both have changes | "A and B each have changes the other does not" | Copy A over B..., Start B..., Combine them... |
| both, and the other holds another release | the same, and "To combine them, start B and combine there." | Copy A over B..., Start B... |
| started, but something new failed | "B is running, but not everything started" | Keep B, Restart into A |
| recab has no record | "recab cannot tell how A and B compare" | Start B..., Copy A over B... |
| a copy or update did not finish | "B is not finished" | Copy A to B now |
| a combine did not finish | "Combining into B did not finish": B's changes are saved, B cannot be started, A is untouched | Copy A over B..., Finish combining |

In the last two rows the bands show B as "Not finished" (recab's `unfinished`).

Notices above the list: a changed `/etc/fstab` that was set aside; an unfinished
change into the other one; problems that say it should not be started; other
notes; "still starting" or "the next start does not use A" with **Keep A** (until
then nothing writes the other one); a one-time pick with **Do not start B**; what
the last update said (up to date, with **Reinstall**; to be chosen in the boot
menu; settings that hide files the release ships).

**The warning.** Before the older one is started, and before changes are written
over, a dialog lists what would be missing. Files are compared again when it
opens, and its other buttons stay off while that runs or when the password was
not given; **Cancel** and Escape always work. When recab looked and could not
read everything (the other one cannot be mounted or read), the dialog says why
and that the list is not complete, **Cancel** is the suggested button, and the
choice stays possible. From "Start B..." it offers **Copy A to B first** (or
**Combine them first...**) and **Start the older B**.

**When to copy.** After the first good start of a changed system ("B started"),
and from "Choose another moment...", the window asks when the other one becomes
the same: now, after a week, or right before the next change. It asks by itself
once per start.

**Combine into B** shows what is copied from A, what is put back in B, and for
each thing changed in both a choice, the one in use picked first, with
**Compare** for the lines that differ.
Where what recab says of a side is long ("0.1, with /usr/bin/kitty changed by
hand"), the two choices are below the name and the text wraps.

**A copy, a combine or an update** shows a bar, what recab says ("Step 2 of 3:
Copy the booted root"), and **Stop** (after the current step). recab gives no
figure for how far a copy or combine is, so their bar only moves; an update's
fills. Closing the window asks first. A failure has a page with the reason, the
output, **Copy for agent**, and where it helps **Keep A**, **Discard the
changes...**, **Finish combining** or **Leave out Podman** (a program a combine
cannot put back).

**No commands for the person.** Where recab's words name a command, the page says
it in the window's own words and recab's text is under Output, which **Copy for
agent** copies.

**Restart into B** picks B for one start, shows "Starting B" and restarts. A
refused restart or pick says why.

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
has changes of its own, the warning comes first.

### Reading, password, keyboard

F5, Ctrl+R and coming back to the window after twenty seconds read again. Reading
is `recab status`, which needs no password where the boot entries can be read.
Where it is refused, the page shows no error: **Read both roots** asks for
the password and runs `recab changes`, which answers with the status too. Once it
is no longer kept, a new reading keeps what is shown and offers **Look**.
Everything is reached with Tab and
pressed with Space or Enter; Escape leaves the warning, the combine page, the
"when" question, updates and a failure page. The smallest window is 800 x 600;
it opens at 1100 x 700 the first time.

## What it asks of recab

| Command | When |
|---|---|
| `recab status --json` | to read (schema 13 only), as the person |
| `recab changes --json --machine-events --stop-on-stdin-close` | "Look", "Read both roots" and before every warning; by itself only while the password is kept. Its `status` field is the whole status |
| `recab combine --dry-run --json` | the combine page |
| `recab combine [--take A\|B ID]... --json --machine-events --stop-on-stdin-close` | combine; run again to finish one that was cut off; `--take` then leaves a program out |
| `recab copy [--discard-changes] --machine-events --stop-on-stdin-close` | copy; "Undo the changes" adds `--discard-changes` |
| `recab copy-when before-change \| days 7` | the answer to "when" |
| `recab boot-other [--older] [--unchecked] --json`, `boot-other --cancel --json` | Restart into B, Start the older B; take a pick back |
| `recab keep` | Keep |
| `recab update [--reinstall] [--discard-changes] --json --stop-on-stdin-close` | a release |
| `recab compare --json --machine-events --stop-on-stdin-close` | the changed settings files (`hidden_settings`) |
| `recab settings save --json`, `reset /etc/PATH`, `restore NAME --yes` | Settings of both |
| `recupdate check --json` | Check for updates, as the person |
| `reboot` | the restart |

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
  RECAB_GUI_REBOOT=$F/reboot RECAB_STANDIN_REBOOT_MARK=$S/rebooted \
  RECUPDATE_BIN=$PWD/updater/fixtures/recupdate \
  build/recab/recab-gui --look levitate
```

| Setting | What | Default |
|---|---|---|
| `RECAB_GUI_RECAB` | the program that is `recab` | `/usr/bin/recab` (`/usr/local/bin/recab` next) |
| `RECAB_GUI_ROOT_HELPER` | what runs recab and the restart as root; empty: as the person | `/usr/bin/pkexec` |
| `RECAB_GUI_REBOOT` | the restart | `/sbin/reboot` (`/usr/sbin/reboot` next) |
| `RECUPDATE_BIN`, `RECUPDATE_STATE_DIR`, `RECUPDATE_RELEASE_FILE` | the check for updates and the files it reads | `/usr/bin/recupdate`, `/var/lib/recupdate`, `/usr/lib/levitate/release.json` |

### The stand-ins (`fixtures/`)

- `recab` speaks the commands above in recab's JSON and reads no disk. Its state
  is the file `RECAB_STANDIN_STATE`, made from `RECAB_STANDIN_SCENARIO` the first
  time. The scenarios and the two settings that slow it or hold it part way
  (`RECAB_STANDIN_SPEED`, `RECAB_STANDIN_HOLD`) are listed at its top.
- `root-helper` stands in for `pkexec`: it runs only the exact command forms the
  window is allowed to run and refuses anything else.
  `RECAB_STANDIN_CANCEL=1` is a closed password dialog.
- `reboot` makes the file `RECAB_STANDIN_REBOOT_MARK`;
  `RECAB_STANDIN_REBOOT_FAIL=1` makes it fail.

### The pictures

`recab-gui --look levitate|acorn --shots FOLDER` walks the states against the
stand-ins, saves each at 1100 x 700 and at 800 x 600, checks what the window
says, that no text is cut off and that every button can be reached with Tab, and
exits 1 with "not as expected: ..." lines if something failed. It refuses to
start unless the stand-ins (also `RECUPDATE_*`) and scratch `HOME` and `XDG_*`
folders are named in the environment.

## The source

| File | What |
|---|---|
| `src/status.*` | recab's JSON as structs |
| `src/client.*` | the only place that runs `recab` and the restart |
| `src/widgets.*` | the two bands, the marks, the bar, the restart screen |
| `src/pages.*` | the pages |
| `src/dialog.*` | the warning |
| `src/window.*` | what is shown when, and what each button does |
| `src/shots.*` | the pictures |
| `fixtures/` | the stand-ins |
| `data/` | the menu entry and the polkit actions |

## Not done

- Checked only offscreen against the stand-ins: not run with a real recab, polkit,
  `recupdate` or restart, or on a real desktop theme.
- A request to reset or restore settings cannot be taken back: recab has no
  command for it.
- Saved settings from before a release have no date; recab does not say it.
