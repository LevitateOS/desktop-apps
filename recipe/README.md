# recipe-gui

The graphical front end for Recipe on the desktop images: Plasma on LevitateOS,
LXQt on AcornOS. One window to find software, see what its recipe will do and
may use, read the recipe, install, update and remove, step by step if one wants, and see what Recipe
holds on disk and remove any of it.

It holds no package rules. It runs `recipe`, reads its JSON and shows it. It has
no agent inside: the only bridge to one is a "Copy for agent" button on failure
views, which puts the text on the clipboard.

Qt 6 Widgets, C++20, CMake. It uses no stylesheet and no colours of its own
beyond the red for "this went wrong", so it takes each desktop's own style.
The rules it follows are the settled design in the superproject's
`docs/product-handoff.md` (sections 2.3 to 2.8).

## The window

The window is the shared frame (`../kit/frame.*`, see `../kit/README.md`): the
rail on the left, the pages in the middle, a status line below. The rail is
Browse, Installed (the number of programs with an "Update" mark is its badge),
Sources, Storage, and Help, which the frame owns. There is no Updates page: the
updates are marks on Installed. The window opens at 1100 x 700 the
first time, then at the size it had.

- **Browse**: the search and the boxes for the source and the kind of software,
  then the recipes. A recipe's page has what it is, its version and source,
  where it is installed, what can be done to it, what it may use and what comes
  with it, the licence, and the recipe itself.
- **Installed**: what is installed, grouped by place (below), with Open, Update,
  Remove and the rest on each row, and the size of each program and of what it
  holds beside its files. Two marks sit in their own columns and are never
  mixed: "Update" (the recipe as last fetched names another version, or is another
  file, so `recipe update` would change something; known without the network, and
  what the rail's badge counts) and "Newer upstream" (upstream has a version newer
  than the recipe names). The second is known only after the person presses
  "Check for updates", which asks upstream (`recipe updates --upstream`); it is a
  read, not a run: no run page, nothing is installed, and there is nothing to
  press for a newer upstream, because the recipe has to be updated first. Update
  starts at once, from the row or from the program's page (see "Install and Update start at once"). The system's base is one row of its own,
  and the libraries of system groups are shared parts (see "Where software goes").
- **Sources**: where recipes come from, and how to use recipes of one's own.
- **Storage**: one total, what Recipe holds, and each of its seven kinds with its
  programs and a way to remove it (see "Storage").
- **Help**: the frame's page, the same shape in all three apps.

The status line says where the recipes are from and when they were read.
"Read again" sits beside it.

## Where software goes

There are two places, and the window says which in words on the program's page,
beside the Install button, on every row of Installed and on a recipe's page.

| Place | What it means | What the window runs |
|---|---|---|
| For me | The person's own store (`~/.local/share/recipe`). Active at once, for them only. It is the default choice. | `recipe install NAME`, as the person, no root helper |
| For everyone, one root | A computer without `recab.immutable` on its kernel command line has one root. The change is written into the running root and is active at once; programs that are already running may need a restart. | the root helper, then `recipe --system install NAME` |
| For everyone, A/B | On an A/B computer the booted root is locked. The change is written into the unlocked other root and is active when that root is booted. The booted root is never written. | the root helper, then `recipe --system install NAME` |

"For everyone" is `recipe --system install|update|remove NAME` on both kinds of
computer; the window runs no `--package-root` for it. Only the one explicit store
a check names (`RECIPE_GUI_PACKAGE_ROOT`) is changed without `--system`. Whether
the computer is A/B is read from the kernel command line (`recab.immutable`,
`RECIPE_GUI_CMDLINE`), to choose the words. The window never runs `recab`:
`recipe` finds the other root itself.

**System groups go only into the system.** A recipe of kind `system` (the
desktop, Firefox, audio, printing, ...), and a recipe of kind `library` that a
system group needs (`deps`, directly or through other libraries), is never
installed "for me": the program's page offers no choice of place beside Install, and says in one
sentence why ("It becomes part of the system, so it is written into the other
root (B) and is active when root B is started." on A/B; "... written into this
computer's root and is active at once; programs that are already running may
need a restart." on one root). A recipe page shows no "For me" row for it.
Libraries are not listed in Browse; they appear in Installed as shared parts.

What Installed lists for the system comes from `recipe --system installed --json`
on both kinds of computer. On an A/B computer it answers `booted`, `other` and
`not_done`, and Installed shows three groups: "For me", "For everyone · in the
running root (A), active now" and "In the other root (B) · active when root B is
started" (the letters are the real ones). On a computer with one root it answers
`{root, packages}`: Installed shows "For me" and "For everyone · part of the
system, active now", with no A/B word. A `not_done` entry is a system change
that `recab copy` wiped from the other root and that Recipe could not write
again. The window shows Recipe's error and "Copy for agent"; Recipe tries again
by itself on the next system action. After an install into the other root the
window says "NAME was written into the other root (B). It becomes active when
root B is started."; on one root, "NAME was written into the system. It is
active at once; programs that are already running may need a restart."

Each system package has `name`, `version`, `recipe`, `dependencies` and `sessions`.
For software in the system the window shows only that: no size, no date,
no programs and so no Open. It offers Update when Recipe says the root a system
change goes to has another version (`recipe --system updates --json`, brief 7 of
`tools/recweb/PLAN.md`; a Recipe without it says so on Installed), and Remove.

- **The base.** The entry `{"name": "base", "release": true, "serial": N, ...}` is one
  row for the system itself ("LevitateOS 1.1, the base system"; the name is the
  os-release `NAME`, `RECIPE_GUI_OS_RELEASE`). It has no Update or Remove;
  its one button, "Check for updates", opens the frame's release page
  (`recupdate`, see below). `system-effects` and `previous-kernel` are never shown.
- **Needed by.** The `dependencies` of the system's packages say which installed
  package needs which. A package's row and page say "Needed by: A, B". Remove is
  not offered while something installed in the root the change goes into (the other
  root on A/B) needs it, and the sentence names what; asking anyway (Remove from a
  check) starts nothing. A library of a system group is listed as a shared part
  ("Desktop libraries · comes with Plasma desktop, LXQt desktop"), not as software of
  its own; it has no Remove while a group needs it.
- **The last desktop.** `sessions` is how many desktop sessions a package provides.
  Removing a package with `sessions > 0` when no other package of that root has any
  says, in the question before the button: "This is the last desktop in the other root
  (B). After it is removed the computer starts to a text login. A desktop can be
  installed again with Recipe from there: recipe --system install NAME, with the name
  of the desktop." Removing stays allowed.

## Install and Update start at once

Pressing Install or Update starts the whole run and shows the run page: there is
no page and no second press in between (the buttons of Browse rows, of a program's page and of
Installed rows all go straight to `Window::startInstall`). Remove is the
one change that asks first (see "Remove" below). What the person needs to know is
on the program's page, before the button:

- **Where it goes**: next to Install, a "For me / For everyone" choice when both
  places are free ("For me" is the default, as everywhere), and under the buttons one
  paragraph for the place picked: where it is written, whether the administrator
  password is asked, when it is active, and on A/B "The running root is not
  touched". A recipe that can only go into the system has no choice, and the
  paragraph says why in one sentence ("It becomes part of the system, so it is
  written into the other root (B) and is active when root B is started." on A/B; "...
  written into this computer's root and is active at once; programs that are
  already running may need a restart." on one root). One explicit store has no
  choice either. A list row's Install goes to "for me" when it is offered, else to the system;
  the program's page is where the other place is chosen.
- **What happens**: version and source, the licence with the proprietary flag
  (warning-coloured in the header, and "proprietary, not free software" in the
  Licence row), what comes with it ("Needs", "To build it", a restart or logging in
  again after it), and the steps the recipe runs.
- **What the recipe may use**: network, the most it may download, memory, disk
  while it builds, and time, as the recipe declares them.
- **For an update**: under the buttons, what `recipe updates` reported as changed in
  what the recipe may use ("What it may use changes: ..."; warning-coloured). A list
  row's Update (Browse, Installed) starts at once, except when the newer recipe adds
  or raises something it may use: then it opens the program's page, with a line in
  the status, and the Update button there starts at once.

The page gives no download size or disk use: `recipe` reports neither before it
has run.

**Update all** (Installed) is the same one press for every program that can be
updated: one run for everyone, then one for the person, shown on one run page
(`recipe update NAME…`, brief 7 of `tools/recweb/PLAN.md`) that names each
program and what happened to it when the last run ends: updated, already up to date,
failed (with the reason the command's `outcomes` give), stopped, or not started (and why). It leaves out, by name,
the programs whose newer recipe adds or raises what it may use — the line beside
the button says which, and each is updated from its page — and it includes the
programs whose changes Recipe does not know, also named beside the button. The
run for everyone comes first, and the person's run starts once that one has begun
(sent its first event): if its password is turned down, or it is stopped, the person's programs
are named as not started and nothing else runs. "Written into the other root" is said when the
command's answer lists packages it wrote, whether or not it ended well. A program whose newer
recipe this system cannot run is left out by name too. No `--keep`/`--no-keep` is sent, so each program keeps the choice Recipe
remembers for it.

**The other root lacks changes of the running one** (A/B). When nothing copies it by itself,
Recipe changes nothing and ends a system install, update or removal with the class
`other_root_behind`. The page that ran it says so from the facts of that failure: what is not in the
other root and what only it has (versions, "removed in B", files changed by hand; ten entries, then
how many more), and whether files changed by hand were not checked. The buttons follow the facts:

- `copy` set (the other root is only behind): **Copy first** runs
  `recab copy --machine-events --stop-on-stdin-close` through the root helper (`RECIPE_GUI_RECAB`
  names another `recab`), showing its words and a Stop, then repeats the change. A copy that fails,
  is refused or is stopped starts no change.
- `combine` set (both have changes): **Open Recab** starts the Recab app (`LEVITATE_APP_SYSTEM` names
  another program), where the person brings both together and answers its questions.
- neither (recab cannot tell, or the other root has another release): Recipe's own ways on, from its
  `message`, with recab's note when it cannot tell.

**Go on without the copy** and **Back** are always there. "Go on" adds `--without-copy` to that one
run; a later "Try again" asks again. For "Update all" the pause comes before the run for everyone,
the first one, so the buttons start the whole update again.

A recipe that this system cannot run is not offered: one line says why. The cause is
`ABOUT.libc` (this system's C library cannot run it) or `ABOUT.systems` (it is made
for other systems, Steam on AcornOS for example); `recipe list --json` carries `host_libc`
once and `runs_here` and `not_runnable_reason` for each recipe, and the window reads them
and decides nothing. Browse, the recipe's page and the flash after "Install" say the
reason as Recipe words it, without its last sentence (the command that installs it
anyway, which this window does not offer). Such a recipe can still be read ("Read it");
it cannot be installed or updated (Install, Update and the start of a run all say why and start nothing).

## The run

A run is the command's `--machine-events` stream, shown as steps, a progress bar,
the output and a Stop. Stop asks the command to end after its current step and
shows "Stopping…": the run takes `--stop-on-stdin-close`, so the closed standard
input stops it at its next safe point, through the root helper as well (a signal
to a pkexec-started command would be refused). "Stopped" is said only once the
command has exited carrying the stopped class; when the run finished on its own
first, the page shows that real result instead. In a short part that cannot be
stopped at once the command says `stoppable:false`, and Stop is disabled with
what cannot be stopped and how long it takes. It ends on its last event: `done` or `failed` shows the
result at once (no Stop, no bar), whenever the command exits and before the lists
are read again. An update waits for the command's exit: whether it changed
anything is in the final answer, which may arrive after `done`. A system change ("for everyone", on both kinds of computer) is
different: the recipe's `done` comes before the software is written into the root
and before the root's caches are rebuilt (the effects recipe, which sends its own
plan, steps and `done` or `failed` under the name `effects`), so the page says
"Writing it into the other root (B)…" (on one root "... into the system…") and waits
for the command's exit.

**What a system change reports.** The command's final JSON on standard output
carries `packages` (written), `present` (already there, not written again),
`kept_config` (settings files an administrator changed, left as they are),
`new_config_beside` (the new versions, written beside them as `.recipe-new`),
`accounts_created`, `var_seeded` (state folders made) and `effects` (`status`: `done`,
`none`, `skipped`, `unchanged` or `failed`, with `error`). The result page says each
in a plain sentence and only the ones that are not empty. A failed `effects` is not a
failed install: the command exits with an error, but its answer says the change is
written. The page then says "NAME is installed, but one step after it did not
finish", that the system's caches (menus, icons and fonts) could not be rebuilt and
that the next system change tries again, with Recipe's error and "Copy for agent",
and stays on screen (it does not move on to the recipe's page); there is no "Try
again". A change whose command fails without that answer is a failed install as
before. A removal whose only failure is the caches says the same on its own page.

**Single steps** (below) use the same run page, with a title of their own
("Downloading X", "Building X") and the events of that one step. A stopped run says only
what is true of its step: a stopped download or build says "Nothing was installed. What was
already downloaded (or built) stays; Clean up on the program's page deletes it", never
"Nothing on this computer was changed". The question asked when the window is closed
meanwhile is worded the same way. "Copy for agent" only copies text.

A stopped install shows the issue in one sentence and the facts: what Recipe
recorded (the refused address and the recipe's allowed list, Recipe's own
message, the recipe's path, what is still installed) and the last 20 lines of the
output, with where the run's log is (`recipe: diagnostics: DIRECTORY`).
"Try again" repeats it, "Show the output" reveals the whole output and "Copy for
agent" puts the issue, the facts and the output on the clipboard. A refused
connection names the numeric address Recipe reports, never a host name.

Short changes (remove, cleaning up, add or remove a source, fetch
the lists) have a page of their own with a Stop, the
command's output, and on failure "Try again" and "Back". Only one change runs at
a time: a second one is told "One thing at a time". Closing the window while a
run is going asks first ("Stop it, then close", or "Close when it is done" inside
a part that cannot be stopped at once), says what stops and what is kept, and
defaults to keeping the window open. There is no forced close: the window closes
when the run has ended.

Reads time out: a catalog read that gives no answer in 60 seconds ends with the
problem page and "Try again" (`updates --upstream`, which goes to the network,
after 300 seconds; `RECIPE_GUI_QUERY_SECONDS` overrides both for the checks).
Asking again stops the read still going first.

## A program's page and Installed

- **The State panel** says where the program stands on this system: nothing of it
  here, or only part of its downloads or an unfinished run ("Nothing is installed.
  Part of its downloads or an unfinished run is here."); downloaded; built, not
  installed; installed, with its version. Under it, what it holds on disk beside
  the installed files (downloads, build, unfinished run), the "Update" mark ("the
  recipe installs X, the installed version is Y") and the "Newer upstream" mark
  ("upstream has X, this recipe installs Y"), each on its own line, and a "Check for updates"
  button when the recipe says where its newest version is (`UPSTREAM`); a recipe that
  does not say so is told in a sentence instead. State, sizes and marks come from
  `recipe list`, `installed` and `state`; the window decides none of them.
- **Install** (or **Update**) and **Remove** are the two main buttons. Remove asks
  first, and says that what is left of the program's downloads and build is removed
  with it (`recipe remove NAME`). On a program that is not installed but holds
  something, Remove deletes what is left (`recipe cleanup NAME`).
- **One step at a time** (the link under the recipe's file) opens the single steps,
  each with its own button, what it holds on disk, and the author's note (`ABOUT.steps`)
  when there is one: Download (`recipe download NAME`; only where the recipe has sources),
  Build (`recipe build NAME`; only where the recipe has a `build` function), Install
  (`recipe install NAME`), and Clean up (`recipe cleanup NAME`, which deletes the
  program's downloads and build material and leaves the installed program). "Remove the
  download" (`cleanup NAME --downloads`), "Remove the build" (`cleanup NAME --build`,
  an unfinished run included) and "Remove only the program" (`remove NAME --keep`) are beside
  them, and cannot be pressed when there is nothing to remove. The checkbox "Keep
  downloads and build after installing" is the keep option: it is sent as `--keep` or
  `--no-keep` with Build, Install and Update, Recipe remembers it per program, and Storage
  lists what is kept.
- **Open** starts the program from the profile of the place it is in: the `Exec`
  line of `PROFILE/share/applications/NAME.desktop` (field codes dropped), else
  the first `bin/` file the receipt lists, with `PROFILE/bin` first on its
  `PATH`. A menu entry with `Terminal=true` is not started: the status line says
  to run it in a terminal. `DBusActivatable`, `TryExec` and `Path` are ignored.
- **Read it** opens a read-only viewer
  of the recipe's file (`src/sourceview.*`), with Rhai highlighting and the
  source it is from. The file is the one `recipe info NAME` names; for a remote
  source `recipe info` fetches the copy to read. It cannot be changed here.
- **A program with no recipe** (the source is gone) is not a dead end: Installed
  says where it came from, and "Its receipt" opens a page of what the receipt
  holds and what can be done from it (remove).

## Storage

One section per store the computer has (`recipe storage --json`), with one total at the top
("Recipe holds X on this computer") and a line for each of the seven kinds, each with its
size, what it is, and a way to remove it:

| Kind | What | Removed by |
|---|---|---|
| Installed programs | the files of what is installed | "Show what is installed": a program is removed from Installed |
| Downloaded | downloads of programs that are not installed | per program, `recipe cleanup NAME --downloads` |
| Built | build material and results of programs that are not installed | per program, `recipe cleanup NAME --build` |
| Kept by choice | material of installed programs that have the keep option | per program, `recipe cleanup NAME` |
| Unfinished runs | what an interrupted run left behind | per program, `recipe cleanup NAME --build` |
| Build image | the cached compiler image, fetched again when a recipe needs it | `recipe runtime remove`; not for an image installed with the system |
| Logs | the diagnostic logs | `recipe cleanup --logs` |

"Clean up everything not installed" (`recipe cleanup`) deletes every program's downloads and
build material, kept material included; installed programs stay and so do their keep options.
It cannot be pressed when there is nothing to delete. Below the kinds, what was done to the stores
(`recipe history --json`, as sentences with the time). An A/B computer's running root has no store
behind it, so it has no row of numbers.

## Sources and your own recipes

The Sources page shows each source (`recipe list --json`: `name`, `title`, `kind`,
`address` or `path`, `commit`, `checked`, `problem`) and its recipes, and says on
every recipe where it is from.

| Action | Command |
|---|---|
| Fetch again, Fetch all again | `recipe refresh [NAME]`, as the person |
| Add a source (an address, or a folder) | `recipe source add ADDRESS` or `recipe source add --path FOLDER`, as root |
| Remove | `recipe source remove NAME`, as root |

A recipe of a source is named `SOURCE:NAME`. The page also teaches, in plain
words, how to use recipes of one's own with one's own agent: point the agent at
the recipes folder Recipe will actually read, make a folder or repository for
the new recipes, then add that folder here ("Add my recipe folder…", or
`recipe source add --path ~/my-recipes`). The flow ends with the page saying
"Recipe now reads recipes from NAME (N recipes)".

## Reading

The catalog is read without holding the window up. The first time the page says
"Reading the recipes". It is read again after every change, on "Read again", on
F5 or Ctrl+R, and when the person comes back to the window after 20 seconds or
more. That fetches nothing from the network.

A read is `list`, then for each place that has a store `installed`, `updates`,
`storage` and `history`, `--system installed --json`, and — brief 7 of
`tools/recweb/PLAN.md` — `--system updates --json` and `--system history --json`
for the root system changes go to. `state NAME --json` is read when a program's page needs it. Upstream is never asked
by a read: only the "Check for updates" buttons do (`recipe updates --upstream`). When `updates` fails the catalog is not shown and the page says why; when
`storage` or `history` fails only the sizes or the history are missing, and a Recipe without the
two `--system` reads leaves the rest of the page and says what it does not know.

## What it asks of `recipe`

The shapes are those of section 8 of `tools/recipe/docs/recipe-format.md`, and the commands those
of its section 6.3.

Reads (JSON on stdout, `"schema_version": 1`):

| Command | The window reads |
|---|---|
| `recipe list --json` | `host_libc`; per recipe `name`, `version`, `description`, `about`, `needs`, `deps`, `build_deps`, `steps`, `functions`, `upstream`, `state`, `installed_version`, `keep`, `source`, `runs_here`, `not_runnable_reason`; `sources`; `problems` for recipes that cannot be read |
| `recipe installed --json` | per package `name`, `version`, `recipe`, `installed_on`, `size_bytes`, `source`, `commit`, `keep`, `on_disk` (`downloads`, `build`, `unfinished`) and `update` (`to`, `reason`, `source`; the "Update" mark); and `profile` |
| `recipe updates --json` | `updates` (`name`, `source`, `from`, `to`, `reason`, `changes`, `changes_known`) and `problems`; `changes_known` says whether `changes` (null when not) was recorded |
| `recipe updates --upstream [NAME...] --json` | only when asked: `upstream` (`name`, `installed`, `recipe_version`, `latest`, `newer`, `how`, `error`; the "Newer upstream" mark) beside `updates` |
| `recipe state NAME --json` | `state`, `installed_version`, `keep`, `steps`, `on_disk` |
| `recipe storage --json` | `total_bytes` and the seven `kinds`, each with `bytes`, `removable`, `remove`, `programs`, `path` |
| `recipe history --json` | `history`, each with `at`, `what`, `package`, `from`, `to`, `source` |
| `recipe --system installed --json` | on both kinds of computer. A/B: `booted`, `other`, `not_done`; one root: `root`, `packages`. Per package `name`, `version`, `dependencies`, `sessions`; for the base `release` and `serial` |
| `recipe --system updates --json` | the shape of `updates --json`, for the root system changes go to (brief 7 of `tools/recweb/PLAN.md`): what can be updated for everyone, and `changes` null where nothing was recorded |
| `recipe --system history --json` | the shape of `history --json`, for that root, each entry with `root`: the A/B slot's name ("B"), or the root's path; Storage says "in root B" or "in /path" ("/" is not said) |
| `recipe info NAME` | the line `Recipe: PATH`, to find the recipe's file |

Changes, through the root helper unless they are for the person's own store, with
`--machine-events`: `download`, `build`, `install`, `update` (the last three with `--keep` or
`--no-keep` when the keep checkbox says so), `remove` (`remove --keep` for "Remove only the program"),
`cleanup [NAME] [--downloads|--build]`, `cleanup --logs`, `runtime remove`, with `--system` first for
the ones that change software for everyone (not on the one explicit store a check names); `refresh`;
`source add`, `source remove`. `--recipes-path` is added when `RECIPE_GUI_RECIPES_PATH` is set.
Update all sends one `update NAME…` for everyone and one for the person, with no keep option.
A finished run prints its result (section 8.6: `operation`, `state`, `steps`, `kept`, `freed_bytes`, ...)
on standard output. An update of several programs carries `outcomes`, one entry per name, the same for the
person and for everyone (`--system`): `{recipe, name, ok, changed, version}`, with `not_in_release` and
`reason` for one the release dropped, or `{recipe, name, ok: false, error, stopped?}`. Its `plan` lists every
asked name, with `steps: []` for one that cannot be run, and a name that fails is a `step` event with
`status: "failed"` and `msg`. One name for the person answers as its own run (`name`, `version`, `outcomes`,
and the engine's `failed` event and an `Error:` line when it fails).

The events the run page reads, one JSON object per line on stderr; any other line
is shown as output: `plan` (recipes and their steps), `step` (`recipe`, `step`, `status`:
`running`, `done`, `already`, `none`, `failed`), `fetch` (`bytes`, `total`), `progress`
(`done`, `total`), `say`, `output`, and the last one, `done` or `failed`
(`recipe`, `step`, `reason`, and `refused` with `endpoint` and `declared` for a
refused connection). Without a `plan` the window adds four steps for each recipe
as its first step arrives.

The password prompt (`data/org.levitateos.recipe.policy`) says what the action
covers: install, update, remove, cleaning up, and adding or
removing a source. Fetching the lists runs as the
person and asks for nothing.

## Build and run from a checkout

Developers get the story mode (`--shots`, `--try`, `--keep`, `--read-only`) by default (`LEVITATE_STORIES=ON`); the OS build configures with `-DLEVITATE_STORIES=OFF`, which compiles it out (`src/shots.cpp` and `../kit/helpstory.cpp`) and removes these options.

From this repository's root:

```sh
cmake -S recipe -B build/recipe -G Ninja
cmake --build build/recipe

RECIPE_GUI_RECIPE=$PWD/recipe/fixtures/recipe RECIPE_GUI_ROOT_HELPER= \
  build/recipe/recipe-gui --look levitate
```

Needs the Qt 6 base and SVG development files (`qt6-qtbase-devel`,
`qt6-qtsvg-devel` on Fedora). This app alone needs only Qt 6.4.

| Setting | What | Default |
|---|---|---|
| `RECIPE_GUI_RECIPE` | the `recipe` to run | `/usr/bin/recipe` (`/usr/local/bin/recipe` next) |
| `RECIPE_GUI_ROOT_HELPER` | what changes are run through; empty runs them directly | `/usr/bin/pkexec` |
| `RECIPE_GUI_RECIPES_PATH` | the collection to list and install from | Recipe's own choice |
| `RECIPE_GUI_PACKAGE_ROOT` | when set, even to nothing: one explicit store and nothing else, so no choice of place | unset: the two places |
| `RECIPE_GUI_SYSTEM_ROOT` | the store whose sources `list`, `refresh` and `source add` use (software for everyone is not read from it) | `/var/lib/recipe` |
| `RECIPE_GUI_OS_RELEASE` | the file whose `NAME` the base row shows | `/etc/os-release` |
| `RECIPE_GUI_CMDLINE` | the file read for `recab.immutable` | `/proc/cmdline` |
| `LEVITATE_APP_RECIPE`, `LEVITATE_APP_SYSTEM`, `LEVITATE_APP_DISK` | the programs Help and its buttons start | the installed ones |

`--look levitate|acorn` shows a stand-in look for a desktop that is neither.

### The stand-in and the story

`fixtures/recipe` is a stand-in for `recipe` that answers in the real shapes
from `fixtures/catalog.json` and a state folder (`RECIPE_STANDIN_STATE`). It
downloads and installs nothing. It speaks section 8 of the recipe format and the commands of section 6.3:
`snapshot` (the reads of one store in one call, `--include-storage`), `list`, `installed`, `updates` (with `--upstream`, answered from `upstream_latest` in the catalog),
`--system installed`, `--system updates`, `--system history`, `storage` (all seven kinds), `state`,
the single steps with `--keep` and `--no-keep`, `update NAME…` for several programs at once (each in
turn, one failure not stopping the others, `outcomes` in the result), `remove` (`--keep`),
`cleanup`, `cleanup --logs`, `runtime remove`, the finished-run JSON and the machine events; what each program
holds (downloads, build, an unfinished run, the keep option) is a file beside the store. Its settings are listed at the top of the file:
`RECIPE_STANDIN_AB=0|1` (an A/B computer, or one with one root whose `--system`
answers are `{root, packages}` and `root_route`'s result), `RECIPE_STANDIN_EFFECTS=failed`
(the effects recipe fails after a system change: the change is written, the answer says
`effects.status: "failed"`, the exit is an error), `RECIPE_STANDIN_HOST_OS`
(os-release ID, for `ABOUT.systems`), `RECIPE_STANDIN_NOT_DONE`,
`RECIPE_STANDIN_HOST_LIBC`, `RECIPE_STANDIN_SPEED`, `RECIPE_STANDIN_STOP_AT`,
`RECIPE_STANDIN_NO_STOP` (a `stoppable:false` zone, "part:seconds"),
`RECIPE_STANDIN_FAIL`, `RECIPE_STANDIN_UPDATE_FAIL` (a program of `update NAME…` fails; the others
still update), `RECIPE_STANDIN_REFUSE_SYSTEM_READS` (`--system updates` and `--system history` fail),
`RECIPE_STANDIN_LOG` and others. `fixtures/as-root` stands
in for `pkexec` with `sudo`; `fixtures/helper-log` notes what the helper is given;
`fixtures/refuse-helper` stands in for a password turned down (notes it, prints pkexec's line, exits 126);
`fixtures/unsignalable` stands in for pkexec once it has run the command as root
(signals never reach the command, closing standard input stops it).

`--shots FOLDER` walks the pages and flows against the stand-in, saves a picture
at each point, checks what the window says and ends with
`all flows ended where they should` or names what failed. With
`QT_QPA_PLATFORM=offscreen` it needs no display. It refuses to start (exit 2,
with a sentence naming what is missing) unless every program it could run and
every folder it could write is named in the environment, and it runs itself bare
to check that:

```sh
F=$PWD/recipe/fixtures; S=/tmp/recipe-shots   # all state of the check lives here
rm -rf $S; mkdir -p $S/home $S/store $S/run; chmod 700 $S/run
QT_QPA_PLATFORM=offscreen HOME=$S/home XDG_CONFIG_HOME=$S/home/config XDG_STATE_HOME=$S/home/state \
  XDG_DATA_HOME=$S/home/data XDG_RUNTIME_DIR=$S/run \
  RECIPE_GUI_RECIPE=$F/recipe RECIPE_GUI_ROOT_HELPER= \
  RECIPE_GUI_PACKAGE_ROOT=$S/store RECIPE_STANDIN_STATE=$S/state RECIPE_STANDIN_SPEED=0 \
  build/recipe/recipe-gui --look levitate --shots $S/shots
```

The state folders must be new. The story needs `pgrep`. Its pictures are named by what they show:
`f*` the frame and rail, `15*` the program page, `st*` a program's State panel and its single steps
(download, build, install, remove only the program, remove with what is left, a download and a build
that did not finish), `m*` the two marks and the check upstream, `sg*` Storage with every kind and
"Clean up everything not installed", `17e-upstream-check-failed` a check that could not ask. The steps,
marks and Storage parts run in a store and a stand-in of their own. Its last part opens
windows of its own on a scratch command line, one for an A/B computer and one
for a computer with one root (`RECIPE_STANDIN_AB=0`), and checks the exact arguments of every
change (`--system` on both) and that "for me" never reaches the root helper. It also walks the
system groups (no choice of place, the base row, "Needed by", the last desktop, the result
sentences, the failed-caches page), "Update all" (`p14` and `p15`: what it leaves out and what it
does not know, one run for everyone and then one for the person, one failing program not stopping
the others, the result naming each), Update all on an A/B computer (`p16`) with what was done for
everyone and the root it went into (`p17`), a stopped Update all (`p18`), a password turned down (`p19`),
refused system reads (`p20`) and a system the recipes are not made for. The pause about the other
root (`p21` to `p25`, `RECIPE_STANDIN_BEHIND` and the stand-in of `../recab/fixtures`): one install
and "Update all" with both buttons, a copy that recab refuses, and the pages for `both` and
`unknown`.

`--shots FOLDER --try NAME` runs against the real `recipe` instead: it shows the
recipe, installs it into a test store, pictures each point and removes it again
(`--keep` leaves it installed, `--read-only` installs nothing). It needs
`RECIPE_GUI_RECIPE` pointed at a built `recipe`, the Ginux launcher and image as
`tools/recipe`'s README describes, and `RECIPE_GUI_ROOT_HELPER=fixtures/as-root`.

## The source

| File | What |
|---|---|
| `src/model.*` | the data: recipes, what is installed, updates, as read from JSON |
| `src/client.*` | the only code that runs `recipe`; a `Run` reports one change as events |
| `src/pages.*` | Browse, a program's page (state, steps, marks), a run, Installed, the remove question |
| `src/sources.*` | the Sources page |
| `src/storage.*` | the Storage page: the total, the seven kinds, clean up |
| `src/sourceview.*` | the read-only recipe viewer |
| `src/window.*` | the frame, its rail and status, and the flows between pages |
| `src/shots.*` | the picture mode and the story |
| `../kit/` | the shared frame, widgets, command runner (see its README) |
| `fixtures/` | the stand-in `recipe`, its catalog, `as-root`, `helper-log` |
| `data/` | the menu entry and the polkit action |

## Check for updates

At the right end of the status line there is a "Check for updates" button (kit `frame.*`, `release.*`,
`releasepage.*`). It opens a page of the frame's own, like Help, that runs `recupdate check --json`
as the person and says: checking, up to date (with the installed release), a newer release (version,
date, download size, a link to what is new), or the failure with "Copy for agent". What the daily
check wrote (`/var/lib/recupdate/available.json`) is read at start, so a release it found shows
without the network. It installs nothing: when a release is available it says where it is installed
from and has a button that starts that app, "Open Recab" on an A/B system (recab's marker `/usr/lib/recab/immutable` or record `/var/lib/recab/installation.json` exists)
and "Open Updater" on a mutable one. F5 and coming back to the window read the file again.

| Setting | What | Default |
|---|---|---|
| `RECUPDATE_BIN` | the program that is `recupdate` | `recupdate` |
| `RECUPDATE_STATE_DIR` | where `available.json` is | `/var/lib/recupdate` |
| `RECUPDATE_RELEASE_FILE` | the release the system runs | `/usr/lib/levitate/release.json` |
| `LEVITATE_AB` | `1`: an A/B system, `0`: a mutable one; unset: whether recab's marker `/usr/lib/recab/immutable` or record `/var/lib/recab/installation.json` exists (every base carries `/usr/bin/recab`) | unset |
| `LEVITATE_APP_SYSTEM`, `LEVITATE_APP_UPDATER` | the programs "Open Recab" and "Open Updater" start | `recab-gui`, `updater-gui` |

## Not done

- **The single steps, the State panel, the two marks and the new Storage page were not run**: they
  compiled, and the stand-in answers their commands, but no app was started, no story was run
  and no picture was taken. The stand-in's idea of sizes (a download is a quarter of the most the recipe
  may fetch, a build two or three times that) is its own. A build image that can be removed (the person's own
  store, not the one installed with the system) is not in the story.
- **None of the system-software work was run**: the system groups (kind `system`, the
  no-choice place sentence on the program's page, one-root "for everyone" through `recipe --system`), the base
  row and its button to the release page, "Needed by" and the held-back Remove, the last
  desktop question, the result sentences of a system change, the page for a change
  whose only failure is the caches, the one-line reason for `ABOUT.systems`, the
  stand-in's new answers and the story's new parts. It was compiled, nothing more: no
  app was started, no story was run, no picture was taken. The story still carries the
  expectations it had, changed by hand for the new arguments and sentences.
- `recipe --system installed --json` and the final answer were read from the engine's
  source (`system_route.rs`), not from a run. In the A/B answer of a change, Recipe
  writes only `packages` and `effects`: the sentences about `present`, settings files,
  accounts and state folders appear on one root only until the A/B route reports them.
  The names in the answer are `kept_config`, `new_config_beside`, `accounts_created`
  and `var_seeded`; the plain names (`kept`, `beside`, `created`, `seeded`) are read too.
- Whether a system group is offered an "Update" from the catalog between system releases
  is not decided here: Update for such a package works as for any system software, from
  `recipe --system updates --json`, and Update all treats it like any other.
- **Brief 8 of `tools/recweb/PLAN.md` was run only against the stand-in.** The window no
  longer compares versions itself: it reads `recipe --system updates --json` and
  `recipe --system history --json`, says on Installed when a Recipe without them cannot
  answer, has "Update all" (one run for everyone, then one for the person, on one page
  naming each program) and lists what was done for everyone on Storage. The stand-in
  follows the answers of the finished `tools/recipe` as read from its working tree
  (`outcome.rs`, `docs/recipe-format.md`) and from the coordinator's recorded runs: the
  `outcomes` list with `changed`, `operation`, `stopped`, one `plan` with all names and then
  each recipe's own, a closing `done`/`failed` with `recipe: null` that the page ignores,
  `unknown_changes` entries `{name, reason}`, history entries with `root`. Nothing here met
  the real program's answer through a run of the window. The picture mode ends with
  `all flows ended where they should` and exit 0.
- Everything here ran offscreen against the stand-in. The real `recipe` was only
  read from (list, installed, updates, storage, history) on a hand-made store.
  Installing, system installs into a
  real other root and a real refused connection have not been run through the
  window. Neither has the window run on a real desktop, with `pkexec` or a real
  polkit prompt.
- Not shown, because `recipe` carries nothing for it: "Copy to your own recipes",
  sort and licence boxes, search of Installed, sizes of downloads and
  builds, a source's "added by you on".
- Remove asks in its own small window; Install and Update ask nothing.
- Recipes show a letter until the catalog carries `NAME.svg`. No translation
  exists, though every string goes through `tr()`. No notice appears when updates
  appear.
- Building it for each distribution against that distribution's Qt, and shipping
  it in the desktop images, are not finished: no image carrying it has been built
  and run.
- None of "Check for updates" was run: no app was started, no story was run and no screenshot was taken; it
  compiled and nothing more. `recupdate` (`check --json`, `fetch`, `apply --json`), `recab update` and
  `recupdate apply` did not exist when it was written: it follows `docs/release-engineering.md` section 10 only.
