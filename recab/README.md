# recab-gui

The desktop window for recab, titled "Recab". One window, one page. It shows
the two roots of an A/B computer and has three actions. Qt 6 Widgets, C++20,
CMake; the shared widgets are in `../kit`. The rules it follows are the settled
design in `docs/product-handoff.md` (sections 2.2 and 2.8): the booted root is
locked, the other root is unlocked and is where changes are made, and the
product GUI has no agent inside, only "Copy for agent" on failure and output
views.

## What a person sees

**The two roots**, side by side, booted root first. Each card has the root's
letter ("Root A"), then "Booted — locked" or "Other — unlocked". The other root
also says where it is mounted ("Mounted at /run/recab/other.") or "Not mounted.",
and "It cannot be started: a copy into it did not finish." when `recab status`
says `other_bootable` is false. The root that starts at the next boot (the
one-time pick if there is one, else the boot default) says "Starts at the next
boot." or "Starts at the next boot, once."; when the boot default names neither
root the page says "Neither root is the boot default."

The other root's card also says what it holds, as recab recorded it: "Holds a copy
of the booted root.", "Holds an update (release serial 3) that has not run yet." or
"Holds the previous system: the one that ran before this one.", with "Recorded
<time>."; and "Changed by hand since recab or Recipe last wrote it." when that flag
is set. With no record (an older recab) it says nothing about it.

**A set-aside /etc/fstab** is the first thing on the page, in its own outlined
box: "Your change to /etc/fstab was set aside at this boot: <path>. On an A/B
system, mounts are part of the root. Put the line into /run/recab/other/etc/fstab
and start that root ('recab boot-other')." and the two files on lines of their
own (the set-aside file, and /run/recab/other/etc/fstab where the line goes).

**Settings in /etc**, under the buttons: "Shared by both roots. They are stored in
/var/lib/recab/etc/upper.", "Temporary: this boot started with the settings the root
ships. Changes are lost at restart." (with recab's note), "Locked: <reason>", or
"This boot did not say how they are kept." (an older initramfs). Then:

- other things the start-up set aside ("Set aside at this boot, because they belong to
  the root: /etc/ld.so.cache. They are in <folder>.");
- requests waiting for the next boot ("At the next restart: your change to /etc/fstab is
  taken away.", "At the next restart: the settings saved before 1.2 are put back.");
- the settings that hide files the release just installed ships (what the last
  `recab update` in this window said), each with **Reset setting**;
- each set of saved settings ("Saved before 1.2 was installed: /var/lib/recab/etc/before-3")
  with **Restore settings saved before 1.2** (the version when the installed release
  has that serial, else "release serial 3").

A choice whose request is already waiting is not offered again.

- **Reset setting** asks first (the change to that file is taken away at the next
  restart and the shipped file is used; the person's version is set aside, not
  deleted; nothing changes before the next restart), then runs `recab settings reset
  <path>`. The result says "It takes effect at the next restart."
- **Restore settings saved before <version>** asks first, in the window's own words:
  the settings go back to how they were before that release was installed; every
  change to settings since that update is given up, and a password changed after it
  is the old one again; the current settings are set aside, not deleted; it takes
  effect at the next restart. Then it runs `recab settings restore before-<serial>
  --yes` (the window asked; recab does not ask again). The result says "It takes
  effect at the next restart."

**Updates**, under the buttons: "Check for updates" runs `recupdate check --json` (kit `release.*`;
what the daily check wrote is read at start) and says up to date, a newer release (version, date,
download size, link to what is new) or the failure with "Copy for agent". With `check = off` in
`/etc/recupdate.conf` the card adds "Automatic checks are off" with the line that turns it back on,
and the old file's release is said to have been found by the automatic check before it was turned
off; the button still asks.
When the release this computer runs is only partly installed (`available.unfinished` names the programs an
update from 1.0 leaves for a second one), it says "Release 1.1 is partly installed", which programs still
have to be updated, and **Finish the update**, which runs the same `recab update` as below.
When a release is available there is "Install <version> into the other root". It asks first (the Before page: the
other root is overwritten with a copy of the booted root and the release is installed into it,
nothing on the booted root changes, the other root starts at the next boot once, and if it does not
start the booted root starts again), then runs `recab update --json --stop-on-stdin-close` through
the root helper. The page
(kit `install.*`) shows the steps ("Step 2 of 5: ...") and the progress of the current step as the
JSON lines come, with a Stop that ends the update after its current step, and switches to the result
the moment the command ends. On success it says the next
start uses the updated root and offers "Restart now" (the same restart as above: `reboot` through the
root helper, after its own Before page); the release then stays marked as already in the other root.
On failure it shows the error, says the running system was not changed, and has "Copy for agent". There
is nothing about fixing a failed boot.

The update's Before page also says that the settings in /etc are saved first, and the facts of the
other root: "Root B holds the previous system. After this there is no previous system to start." and,
when it was changed by hand, that recab stops before it overwrites those changes and the window then
asks. While it runs, recab's `note` lines appear under the steps, and its `hidden_settings` line
becomes one line per setting with the way back ("Reset setting" on the first page, or `recab settings
reset <path>`); those settings are then listed on the first page with **Reset setting**.

When recab answers that the release is up to date (`done` with `up_to_date`), the page says "Release
1.1 is up to date" and "This computer already runs release 1.1. Nothing was changed, and root B was not
touched.", and offers **Reinstall 1.1**. The first page offers the same **Reinstall <version>** under
the update card while the check says the system is up to date. Reinstall asks first and runs `recab
update --reinstall --json`.

**Discard the changes.** When `recab copy` or `recab update` refuses with exit 21 because the other
root "was changed after recab or Recipe last wrote it", the result offers **Discard the changes**. It
asks first on its own Before page ("Discard the changes made to root B by hand?": those changes are
lost, `recab compare` lists them, the command with `--discard-changes`), then runs the same command
again with `--discard-changes`.

**Three buttons**, each a plain button:

- **Make the other root a copy of the booted root.** It asks first (the shared
  Before page): the other root is overwritten, changes made there by hand are
  lost, and programs waiting only in it are written into it again at the next
  system change; it cannot be started until the
  copy has finished; the booted root is not changed; whether the administrator
  password is asked; the command, `recab copy --machine-events
  --stop-on-stdin-close`. "Overwrite root B" runs it, and
  the page shows recab's own words as they come, with a Stop that ends the copy
  after its current step ("Stopping…"; "The copy was stopped" once it has exited
  carrying the `stopped` class), then "It is done" with recab's
  result, or "The copy stopped" with the reason. Closing the window while it runs
  asks first ("Stop it, then close"), and the window closes when the copy has
  ended. Both views have "Copy for agent"
  (the reason, then the whole output) and "Back".
- **Start the other root at the next boot** (`recab boot-other`), which becomes
  **Do not start the other root at the next boot** (`recab boot-other --cancel`)
  while a one-time pick is set. When the other root cannot be started the button
  is disabled, with a one-line reason under it. Taking the pick back stays enabled.
- **Restart now.** It asks first, says which root starts, then runs `reboot`
  through the root helper. A refused restart shows its reason with "Copy for agent".

**Reading.** The roots are read without holding the window up: the page says
"Reading the two roots" with a moving bar first. F5, Ctrl+R, "Read again" in the
status bar and coming back to the window after twenty seconds read them again. If
`recab status` is refused for lack of rights and there is a root helper, the page is no
error: it says what Recab shows and that it asks for the administrator password, with
"Read the two systems"; closing the password dialog comes back to it. Any other read that
fails says why and has "Copy for agent" and "Try again". The window opens at the size it had.

## What it asks of recab

| Command | When |
|---|---|
| `recab status --json` | to read (schema 12 only: `booted`, `other`, `other_mount`, `other_bootable`, `boot_default`, `next_boot_once`, `settings`, `settings_reason`, `settings_set_aside`, `settings_saved`, `settings_requests`, `other_holds`, `other_serial`, `other_recorded`, `other_changed`); as the person, and through the root helper after "Read the two systems". The app ships with its recab, so another schema is refused with a plain sentence |
| `recab copy [--discard-changes] --machine-events --stop-on-stdin-close` | the copy, through the root helper. Not `--json`: without it recab says what it is doing on standard error, which is the progress. Exit 21 with "changed after recab or Recipe last wrote it" opens "Discard the changes" |
| `recab boot-other [--cancel] --json` | the pick, through the root helper |
| `recab update [--reinstall] [--discard-changes] --json --stop-on-stdin-close` | the install of a release, through the root helper; JSON lines on standard output (`step`, `progress`, `note`, `hidden_settings`, `done` with `up_to_date`, `failed`, `stoppable`) |
| `recab settings reset <path>` | "Reset setting", through the root helper |
| `recab settings restore before-<serial> --yes` | "Restore settings saved before <version>", through the root helper, after the window's own question |
| `recupdate check --json` | Check for updates, as the person |
| `reboot` | Restart now, through the root helper |

The root helper is `/usr/bin/pkexec` (`RECAB_GUI_ROOT_HELPER`; empty runs the command as
the person). `data/org.levitateos.recab.policy` has one action, `org.levitateos.recab.run`, for `/usr/bin/recab`:
polkit names a program, not its arguments, so it covers every recab command and flag above (the policy's
comment lists them); nothing between the window and pkexec narrows the arguments.

## Running it from a checkout

Developers get the story mode (`--shots`) by default (`LEVITATE_STORIES=ON`); the OS build configures with `-DLEVITATE_STORIES=OFF`, which compiles it out (`src/shots.cpp`) and removes the option.

From this repository's root:

```sh
cmake -S recab -B build/recab -G Ninja
cmake --build build/recab
S=/tmp/recab-shots; mkdir -p $S/home $S/run; chmod 700 $S/run; F=$PWD/recab/fixtures
RECAB_STANDIN_STATE=$S/state.json RECAB_GUI_RECAB=$F/recab RECAB_GUI_REBOOT=$F/reboot \
  RECAB_GUI_ROOT_HELPER= RECAB_STANDIN_REBOOT_MARK=$S/rebooted \
  build/recab/recab-gui --look levitate
```

| Setting | What | Default |
|---|---|---|
| `RECAB_GUI_RECAB` | the program that is `recab` | `/usr/bin/recab` (`/usr/local/bin/recab` next) |
| `RECAB_GUI_ROOT_HELPER` | what runs recab and the restart as root; empty: as the person | `/usr/bin/pkexec` |
| `RECAB_GUI_REBOOT` | the restart | `/sbin/reboot` (`/usr/sbin/reboot` next) |
| `RECUPDATE_BIN`, `RECUPDATE_STATE_DIR`, `RECUPDATE_RELEASE_FILE` | the check for updates and the files it reads (kit `release.*`) | `/usr/bin/recupdate`, `/var/lib/recupdate`, `/usr/lib/levitate/release.json` |

### The stand-ins (`fixtures/`)

- `recab` speaks exactly `status --json`, `copy [--discard-changes]
  --machine-events --stop-on-stdin-close`, `boot-other
  [--cancel] --json`, `update [--reinstall] [--discard-changes] --json
  --stop-on-stdin-close` and `settings
  reset PATH` / `settings restore NAME --yes`, in recab's JSON (schema 12) and words, and
  reads no disk. With `--stop-on-stdin-close` a change watches standard input:
  closing it ends the change with the `stopped` class (exit 23). `RECAB_STANDIN_NO_STOP`
  ("part:seconds") makes copy and update emit a `stoppable:false` zone first. Its state is the one file `RECAB_STANDIN_STATE`, made from
  `RECAB_STANDIN_SCENARIO` the first time, so a copy, a pick, an update or a settings
  request changes what `status` says next. Scenarios: `normal`, `booted-b`, `once`
  (one-time pick set), `not-mounted`, `not-bootable` (a copy did not finish),
  `no-default`, `copy-failing`, `root-only` (`status` is refused without the helper),
  `previous` (the other root holds the previous system), `changed` (changed by hand:
  copy and update refuse with exit 21 unless `--discard-changes`), `fstab` (a set-aside
  fstab), `saved` (settings saved before serial 3; its update says hidden settings),
  `temporary`, `locked`, `up-to-date` (update answers up to date unless `--reinstall`),
  `older` (no settings state, no record of the other root).
  `RECAB_STANDIN_SPEED=0` removes the waiting.
- `root-helper` stands in for `pkexec` and says it has the administrator's rights.
  `unsignalable` stands in for pkexec once it has run the command as root
  (signals never reach the command, closing standard input stops it).
- `reboot` makes the file `RECAB_STANDIN_REBOOT_MARK`; `RECAB_STANDIN_REBOOT_FAIL=1`
  makes it fail.

### The story

`recab-gui --shots FOLDER` walks every state and every action against the stand-in,
saves a picture at each point, checks what the window says and ends with "all as
expected" or "not as expected: ..." for each thing that failed (exit 1). It needs no
display and no real recab. It refuses to start (exit 2) unless the stand-ins, the
state file, the mark and scratch `HOME` and `XDG_*` folders are named in the
environment; it runs itself bare to check that. Run it with and without the helper
(`RECAB_GUI_ROOT_HELPER=$F/root-helper`, or empty): the sentences about the password
and the "Read the two systems" page follow it.

It checks: the loading page; normal; the roots when B is booted; a one-time pick
set, made and taken back; the other root not mounted; no boot default; the other
root not startable (button disabled, reason one line); the copy (asks first and says it
overwrites, Cancel copies nothing, progress while it runs, the result, "Copy for agent",
Back); a copy that fails; restart (asks first, Cancel, the restart asked for, a refused
restart); a read refused for lack of rights; F5 reading what changed elsewhere; the settings
states (shared, temporary, locked, not said) and a set-aside fstab; the copy question when
the other root holds the previous system; a copy refused because the other root was changed
by hand, "Discard the changes", its question and the copy with `--discard-changes`; saved
settings, the restore question and its request; a reset and its request; and that no word of
the old lifecycle and nothing agent-like but "Copy for agent" was ever said. The update,
its up-to-date answer, "Reinstall" and hidden settings are not in the story (it has no
stand-in for `recupdate`); the stand-in recab can answer them for a run by hand.

## The source

| File | What |
|---|---|
| `src/status.*` | `recab status --json` as a struct |
| `src/client.*` | the only place that runs `recab` and the restart |
| `src/pages.*` | the roots page and the output page |
| `src/window.*` | the window: reading, the three actions, the Before page |
| `src/shots.*` | the story |
| `fixtures/` | the stand-ins |
| `data/` | the menu entry and the polkit action |

## Not done

- The sentence before a copy and before an update now says that changes made there by
  hand are lost and that programs waiting only in the other root are written into it again
  at the next system change (brief 8 of `tools/recweb/PLAN.md`). The story was run offscreen
  against the stand-in (with and without the root helper); the window opens at `760 x 720` and
  the story checks that size. The check of the words the window must never use removes only
  the sentence of brief 8.2 before it looks for `next system`.
- Not run on a real A/B computer, with real recab, polkit or a real restart; checked
  offscreen against stand-ins only.
- Coming back to the window after twenty seconds (the other way to read again) is not
  exercised by the story.
- The progress of a copy is recab's own lines, with no figure for how far it is.
- The schema 12 work (settings, what the other root holds, discard, reinstall, reset,
  restore) was compiled only: the story was extended but not run, and it was written
  against the recab interface for topic 01 while recab itself was being written.
- The settings that hide shipped files are known only from an update run in this window;
  the window does not run `recab compare` to find them otherwise.
- None of "Check for updates" was run: no app was started, no story was run and no screenshot was taken; it
  compiled and nothing more. `recupdate` (`check --json`, `fetch`, `apply --json`), `recab update` and
  `recupdate apply` did not exist when it was written: it follows `docs/release-engineering.md` section 10 only.
