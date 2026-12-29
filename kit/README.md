# kit

What `recipe/`, `recab/`, `disk/` and `updater/` share (Recab has the frame and Help but no first page, and no Before page; the Updater has the frame without Help). Each app lists the kit
sources it uses in its own `CMakeLists.txt` (`../kit/frame.cpp` and so on) and
adds `../kit` to its include path. Colours come from the desktop's palette
only: no stylesheet.

| File | What |
|---|---|
| `look.*` | the look an app starts with (`takeLook`), a stand-in look from a checkout (`--look`), and `settle` for the picture modes |
| `parts.*` | small widgets: text, `Card`, `Panel`, `ElidedLabel`, `ClickLabel`, `Mood` colours |
| `page.*` | `Page`, the base of every page (it rebuilds itself; says "loading") |
| `run.*` | `Run`, one command and its JSON events; `stop()` asks it to end |
| `refresh.*` | `Refresher`: F5, Ctrl+R and coming back to the window |
| `frame.*` | the window frame (below), for Recipe and Recdirstat |
| `windowsize.*` | `rememberWindowSize`: a window opens at the size it had |
| `help.*` | the Help page, owned by the frame, and `helpText(app)`: the words of Help for each app (below) |
| `firstrun.*` | the page before the app's own the first time, owned by the frame (below) |
| `helpstory.*` | the checks of the stories about Help and the first page, the same in the apps that have them; only the picture modes use it; not compiled with `-DLEVITATE_STORIES=OFF` (as are `guardPictureMode` and `guardRefuses` in `look.*`) |
| `release.*` | `ReleaseCheck` (`recupdate check --json`, and the files the daily check and the release left) and `ReleaseCard`: checking, up to date, a newer release, or the failure; the apps' "Check for updates". With up to date or a newer release it also names the single programs whose own update waits (`app_updates`), and says to run `recupdate app-updates` first for those not fetched yet. A turned-off daily check (`"automatic": false`) adds "Automatic checks are off" with the line that turns it back on, and the old file's release is said to have been found by the automatic check before it was turned off |
| `releasepage.*` | the page of "Check for updates" that the frame owns, with the button that starts the app that installs |
| `install.*` | `InstallPage`: the steps and progress of `recab update --json` / `recupdate apply --json` as the JSON lines come (`note` lines under the steps), then the result; an up-to-date answer (`done` with `up_to_date`) gets its own words, and the app can add lines and result buttons (`addLine`, `addAction`) |
| `firewall.*` | the "Firewall" page of the Recab app and the Updater (below) |
| `firewallstory.*` | its checks and pictures, the same in both apps; only the picture modes use it |
| `fixtures/` | the stand-ins of the Firewall page: `recfirewall`, and `root-helper` in place of `pkexec` |
| `before.*` | `BeforePage`: what will happen, shown before anything starts (below) |
| `blood/` | the look of BLOODLOSS: style, building blocks, art, letters, and how the shared pages are drawn in it (below); only with `-DLEVITATE_BLOODLOSS=ON` |

## The frame

One widget that an app's window sets as its central widget. It is the rail on
the left (the app's name, then the app's own entries, then Help), the app's pages in the middle, and a status line. Do not add entries that lead nowhere: only Help is shared, and the frame adds it under the app's own
entries.

```cpp
Frame(Frame::App app)                    // Frame::Recipe, Frame::Recab, Frame::Recdirstat
void setContent(QWidget *content);       // your page stack; shown whenever Help and the first page are not
void addEntry(key, title);               // the app's own rail entries, in order
void setBadge(key, count, warn = false); // 0 shows none; warn = amber (something waits for the person)
void select(key);                        // mark an entry and show the content (no signal)
void follow(key);                        // your pages moved on by themselves: mark that entry,
                                         //   but stay on Help when it is showing
void choose(key);                        // as a click would (marks, shows, emits chosen)
void setStatus(QString);                 // left of the status line: what was read and when
void addStatusWidget(QWidget *);         // beside it, e.g. "Read again"
void flash(QString);                     // said for a few seconds in place of the status; empty ends it at once
void startApp(App);                      // starts another app, for a labelled button or link; says so when it cannot
QStringList entryTitles() const;         // the rail's entries in order
HelpPage *help() const;
FirstRunPage *firstRun() const;
static QString helpKey();                // "help"
bool helpShown() const;
void showFirstRun();                     // the page before the app's own (below)
bool firstRunShown() const;
signals: chosen(key)
```

- `chosen(key)` comes from the person's click or keyboard, for the app's entries. Switch your stack to the page of that key.
- Help (`Frame::helpKey()`) is the frame's own page: no `chosen`.
  Its links to the app's rail entries are chosen as
  a click on the rail would be, so an app's `chosen` handler already shows the
  page. Help draws a thing to do only when its page exists (a rail entry), so no
  link leads nowhere.
- The rail has no switcher: each window is one app. `startApp` starts another
  app's program detached for a labelled button or link only (Help's "Open …" and Recdirstat's "Open Recab…"; `recipe-gui`, `recab-gui`, `disk-gui`, `updater-gui`; override with `LEVITATE_APP_RECIPE`,
  `LEVITATE_APP_SYSTEM`, `LEVITATE_APP_DISK`, `LEVITATE_APP_UPDATER`). If that fails the status line
  says so.
- The rail is reachable by Tab; Up and Down move between entries; Space or
  Return chooses. Every entry has an accessible name, with its badge.

### An app adopting the frame

```cpp
// window.cpp
frame_ = new Frame(Frame::Recdirstat);
frame_->setContent(stack_);                       // the pages the window already had
frame_->addEntry("map", tr("Mess"));
frame_->addEntry("compare", tr("Compare"));
frame_->select("map");
frame_->setStatus(tr("Read at %1").arg(time));
setCentralWidget(frame_);                         // and drop the QStatusBar

connect(frame_, &Frame::chosen, this, [this](const QString &key) {
    stack_->setCurrentWidget(pageFor(key));
});
```

## The Firewall page

`FirewallPage(rootHelper)` (`firewall.*`) is section 5 of the [firewall design](https://github.com/LevitateOS/LevitateOS/blob/master/docs/recfirewall.md), written once. From top to bottom:
Status, Open, Wants to be reached, Refused in the last hour, Opened by other programs, A device cannot
connect; a part with nothing in it is left out, except Open. It shows the answers of
`recfirewall state|check|change ... --json` in their own words and has no rules, defaults or warnings of
its own. **Open...** asks for the port, from where (nothing picked) and why; **Close...** and **Open...**
show what `change --preview` answers before **Close it** or **Open it**. Errors have the answer's sentence
and `next`, with "Copy for agent". Every label is plain text.

The list's heading says how many openings there are ("Nothing is open", "4 openings") only while the
active rules are known to match the file; otherwise it is "Firewall".

`state` is read as the person, when the page is chosen, on F5 and on coming back to the window; it never
asks for a password. After a press the program runs through the app's root helper: **Look**
(`state`), **Check** and the change itself. What only the administrator sees stays as it was last looked
at, with the time; the word on whether the rules are active stays only while the openings are the same.
polkit's actions are recfirewall's (`tools/recfirewall/data`), installed by its recipe.

An app shows the entry only when `FirewallPage::available()`, and calls `refresh()` when it shows the page.

| Setting | What | Default |
|---|---|---|
| `RECFIREWALL_BIN` | the program that is `recfirewall`; empty or not there: no "Firewall" entry | `/usr/bin/recfirewall` |

The stand-in `fixtures/recfirewall` takes `RECFIREWALL_STANDIN_SCENARIO` (usual, empty, refused, much,
error, missing, broken) and keeps its openings in `RECFIREWALL_STANDIN_STATE`;
`RECFIREWALL_STANDIN_CANCEL=1` is a closed password dialog.

## Before

`BeforePage` is the page an app shows before it starts something that changes
the computer. It says nothing about recipes, disks or systems: the app puts the
words in. From the top: the title as a question, the line "Nothing has started.
This is what will happen if you go on.", then the sections that were filled
(left empty, a section is not shown), then the foot with "Cancel" and one named
button. It is a `Page`: add it to your stack and give it content when you need it.

```cpp
before_ = new BeforePage;                       // once, into the stack
BeforePage::Content c;
c.title = tr("Install Krita?");
c.whereTitle = tr("Where it goes");             // a choice between places: two or more are
c.choices = {{"pc", tr("For this computer"), tr("Into the other root."), tr("Asks for the password.")},
             {"me", tr("For me"), tr("Into your own folder."), tr("No password.")}};
c.chosen = "pc";                                // ...one is a statement, none is no section
c.happensTitle = tr("What happens");            // plain sentences, one line each
c.happens = {tr("Krita 5.3.1 is fetched and built.")};
c.tableTitle = tr("What it may use");           // two columns, then a line under them
c.table = {{tr("Network"), tr("download.kde.org")}, {tr("Memory"), tr("up to 4 GiB")}};
c.tableNote = tr("Anything else is refused.");
c.foot = tr("From the main source."); c.linkWords = tr("Read the recipe");   // link only with words
c.go = tr("Install");
before_->show(c);                               // draws it; call again to draw it anew
stack_->setCurrentWidget(before_);

connect(before_, &BeforePage::cancelled, ...);          // Cancel, and Escape
connect(before_, &BeforePage::confirmed, this, [](const QString &choice) { /* start it */ });
connect(before_, &BeforePage::choiceChanged, this, [](const QString &choice) { /* show(...) again if the words depend on it */ });
connect(before_, &BeforePage::linkClicked, ...);
```

- Picking a card draws the page again with the new choice at once and emits
  `choiceChanged(key)`; an app whose sentences depend on the choice answers with
  `show()` of new content (the scroll position stays).
- `confirmed(key)` carries the key picked (the only choice's key when there is
  one, empty when there are none).
- The sections scroll; Cancel and the button do not. The cards use the
  palette's highlight for the one picked; nothing else is coloured.
- For a check: `pageText()` (every label and button of the current page),
  `choiceNames()`, `chosen()`, `choose(key)`. A page drawn just now is shown
  once the event loop has run, so a check settles before clicking its button.
- Recdirstat (the comparison) and the Updater use it: each lists `before.cpp` in its
  `CMakeLists.txt`.

## Check for updates

`ReleaseCheck` runs `recupdate check --json` (`RECUPDATE_BIN`) as the person; `readFile()` reads, in a
thread of its own, `RECUPDATE_STATE_DIR/available.json` (the daily check's answer, shown without
network) and `RECUPDATE_RELEASE_FILE` (the installed release) and emits `fileRead()`. `ReleaseCard` shows
the answer and takes one action button for the app that installs (`setAction("Install %1 ...")`); when
`available.unfinished` names programs, the installed release is only partly installed: the card names them
and the button is "Finish the update". The
frame has the button and the page for Recipe and Recdirstat (`Frame::showRelease`); an app's F5 handler
calls `Frame::refreshRelease()`. In the Recab window the same button emits `updatesAsked` and the window
shows a page of its own, because it installs the release itself. `releaseInstaller()` says which app installs (`LEVITATE_AB`, else whether recab's root
marker `/usr/lib/recab/immutable` or its record `/var/lib/recab/installation.json` exists; never
`/usr/bin/recab`, which every base carries). `InstallPage::follow(run, words)` follows a run whose events are on standard
output (`Run::setEventsOnStdout`). The Recab app and the Updater use `release.*`; `install.*` is the Updater's.

## The size of a window

`rememberWindowSize(window, "recab", {1100, 700}, remember)` (`windowsize.*`)
gives a window the size it had when it was closed (QSettings, organisation
"LevitateOS", file `windows`, one key per app), 1100 by 700 the first time. Each
app's `main.cpp` calls it instead of `resize`. With `remember` false (the
picture modes) nothing is read or written.

## Help

`HelpPage` (`help.*`), the rail's last entry, one page for each app (the frame
knows which it is; the app adds nothing). `helpText(app)` holds every word of it,
so the first page can take Help's ideas. In order:

1. What the app is for in a few sentences, and what it never does by itself.
2. "The ideas you need": a short heading and two or three sentences each. Recipe:
   recipes, what a recipe may use, the two places software goes.
   Recab: locked and open, changes made by hand. Recdirstat: mess.
3. "How do I…": what the app can do, each row ending in "Go to PAGE", a link
   (underlined, in the palette's link colour) to the page where it is done.
4. "When something is wrong": Recipe: an install or update stopped; Recdirstat has
   none and the section is left out.
5. "The other two apps", one line each with "Open APP" (`Frame::startApp`); the
   one that installs a release (`releaseInstaller()`) is Recab on two roots and
   the Updater on one. Then "Show the first page again".

The page scrolls and its text column is at most 720 pixels wide. It has no
search. A sentence goes in only when a README or the code makes it true of the
app today, and it is read against the app's "Known limits" list before it stays.
Things the design drew and nothing is behind are not on it: a menu bar and the
keys of its menus (the apps have none; the only shortcuts in the code are F5 and
Ctrl+R to read again, and Escape on the Before page), Ctrl+K "Go to
anything", F1, search in a page, opening an app at a place from the command line
(`--show ...`), and "About".

For a check: `HelpPage::pageText()`, `links()` and `press(words)`.

## The first time

`FirstRunPage` (`firstrun.*`): the first time a person opens an app, the frame
shows it in the content area in place of the app's own page, and the rail marks
nothing. It has: "Welcome to APP", what the app is for and never does (Help's),
"Worth knowing first" (the first sentence of the Help ideas that are marked
`forFirstRun`), and "Go on to APP" with a link "Read Help first".

- Whether it is wanted is kept per person and per app with `QSettings`
  (organisation "LevitateOS", file `firstrun`, one key per app), written when
  the page is first shown, so it comes once. In a picture run (`pictureMode()`)
  nothing is read or written and the page is never shown by itself; a story
  asks for it with `Frame::showFirstRun()`.
- The frame decides in its first `showEvent`, after the app has made its pages
  and started reading: the page is a widget of the frame's own stack, so the
  app's first read does not wait for it. Any
  rail entry, a link of the page or the button leaves it; the button returns to
  the page the app is on.
- Help has "Show the first page again" (`Frame::showFirstRun`). It does not change
  what was remembered.

## The BLOODLOSS look

`blood/` holds the look of BLOODLOSS: black, bone and one red, square, with one tall headline on a page. It is
compiled in with `-DLEVITATE_BLOODLOSS=ON` (default OFF), and worn on BLOODLOSS (`ID=bloodloss` in
`/etc/os-release`) or with `--look blood`. A build without the option has none of its sources or art:
`bloodLook()` is then false at compile time, and what stands behind it is left out.

`takeLook` puts on the palette, the letters and `BloodStyle`, so every button, field, box, list, menu and
tooltip has the look by itself. So have the frame, the parts (`heading`, `strong`, `text`, `dim`, `rule`, `Panel`,
`Card`, `Verdict`, `ClickLabel`, `StepMark`, `progressBar`) and the kit's own pages. A page nobody drew for
this look is therefore whole and in style; draw it when the drawing has another layout.

### A page with a layout of its own

Leave the page's model, signals and slots alone, and give it a second way to build its widgets:

```cpp
// src/pages.h, in the class
void drawBlood(QVBoxLayout *column);   // the BLOODLOSS look (blood/storage.cpp)

// src/pages.cpp, where the page is built
QVBoxLayout *column = fresh();
if (bloodLook()) {
    drawBlood(column);
    return;
}

// src/blood/storage.cpp, named in CMakeLists.txt: levitate_blood(recipe-gui src/blood/browse.cpp src/blood/storage.cpp)
#include "../pages.h"
#include "blood/blocks.h"
using namespace blood;

void StoragePage::drawBlood(QVBoxLayout *column)
{
    column->addWidget(new Headline(tr("Recipe holds %1").arg(bytesText(all))));
    QVBoxLayout *page = scrolled(column, 0);
    auto *row = new Row(tr("Downloads"), tr("For programs that are not installed."), "down");
    row->right()->addWidget(new Name(bytesText(size), 16, soft));
    QPushButton *remove = button(tr("Remove"));
    connect(remove, &QPushButton::clicked, this, [this] { emit clean("downloads"); });
    row->right()->addWidget(remove);
    page->addWidget(row);
    page->addStretch();
}
```

- `recipe/src/blood/browse.cpp` is a whole page made this way. What both looks share (which button a program
  gets, the request for an agent) is a function of the page that both call.
- Give every text as the app writes it, "Copy for agent", and keep object names and accessible names: the
  checks and screen readers read `text()`. The look draws names and buttons without capitals and the headline in
  capitals. A file or folder name goes in a `value()`, which is drawn as it is (`strong()` is a `Name`, which is
  not); a widget that shows a path or a command's words takes `fixedFont()` of the parts.
- `button`, `read` and other short names can be hidden by a member of the page: write `blood::button` there.
- Say only what the app knows. All that the usual look can do stays reachable.
- One `Kind::Main` on a page. The drop (`Failure`) is for failures only.
- With the option off a function behind `if (bloodLook())` is never linked, so its file is only in `levitate_blood`.
  Members that hold widgets are plain Qt types (`QWidget *`), so a page's header needs nothing of `blood/`.

### `blood/blood.h`

| | |
|---|---|
| `bloodLook()` | whether the look is on |
| `black raised line grey soft bone red fill wrong` | the colours: ground, under the pointer, lines, second text, reading text, names, the pulse, the main button, words of an error |
| `mono(px, medium)`, `read(px)`, `tall(px)` | the letters: what one presses, names and values; sentences; the headline |
| `small(words)` | words as this look writes what one presses: no capitals, but for names written their own way, single letters and paths |
| `icon(name, px, colour, ratio)` | a line icon: `search check web sliders chat folder hearts lock trash jar doc down up open brush x bt home key copy re plus user pic term bell` |
| `dots(name, px, ratio)`, `programArt(name, category)` | pixel art of `blood/art` at a whole number of dots; which art a program has |
| `still()` | nothing moves: animations are off, or a picture run |

### `blood/blocks.h`

| | |
|---|---|
| `button(words, kind, height)`, `setKind(button, kind, height)` | `Kind::Main` red, `Bone` filled, `Line` outlined (every plain `QPushButton`), `Quiet` words only; 44 high in rows, 48 at the end of a page |
| `buttonRow({a, b}, after)` | buttons from the left, with grey words after them |
| `Name(words, px, colour)` | a name or value in mono, on one line with an ellipsis (or `setWordWrap`) |
| `value`, `sentence`, `note` | a value as it is, reading text, the same in grey; all wrap |
| `Headline(words, px)` | the one big line, 60 on most pages; takes the width it gets |
| `Pulse` | a `QProgressBar`: range 0,0 moves, any other is the share done; `setCalm(beats, changes)` is the line at rest, with a bone beat for each change. `progressBar()` of the parts makes one |
| `Row(name, under, icon, height)` | a row under a thin line; `right()` for values and buttons, `words()` for more under the name, `setMarked` |
| `Facts(width)` | `add(word, value)`: facts under thin lines |
| `section(into, name, lined)`, `scrolled(into, spacing)`, `thinLine()` | a named group (`lined` false for `Row`s and `Facts`); the scrolled part of a page; a line |
| `Box(strong)`, `outputBox(view, title)` | a one-pixel frame with a `column()`; a command's output |
| `Cells(narrowest, height)` | cells that share their lines, as many beside each other as fit: `add`, then `arrange()` after hiding or showing some |
| `ChoiceBox(name, words)`, `Segments(names, chosen)` | one of a few places (a `QRadioButton`); buttons side by side |
| `ProgramPicture(name, category, iconFile, px)` | a program's art, its icon of the theme Blood, its own icon, or its letter in dots |
| `Dots(art, px, dimmed)` | pixel art, 48 or 96, and 120 to 144 for `door-open`, `door-closed`, `keys-large`, `lens-large`. Small: `books camera candle compass cube die dish ear eye folder hammer heart inner-ear jar keys lens palette papers parcel pen sieve stethoscope table thermometer two-hearts world` |
| `Art(name, height, dim)` | `hearts`, `hearts-broken-a`, `hearts-broken-b`, `drop-shrug`, `drop-plaster`; `dim` darkens A (`Left`) or B (`Right`) |
| `Roots(a, b, height, dim, art)` | the hearts between A and B with the lines under each; `Roots::beats(width, height)` are the places for the pulse under it |
| `Failure(headline, words, drop)` | the drop beside the headline; `column()`, `facts()`, `buttons()`, `setNote()` |

`blood/fonts` is made by `blood/make_assets.py` from the fonts of the BLOODLOSS sources; the OFL texts are beside
them and installed with the apps.

### Building and looking

```sh
cmake -S . -B build-blood -G Ninja -DLEVITATE_BLOODLOSS=ON && cmake --build build-blood
```

Then the picture run of the app's README with `--look blood`. Every flow check holds in all looks.

## Checks

There are no unit tests. Each app's picture mode (`--shots`) is the check; the
frame is checked in the stories of Recipe and Recdirstat. Help and the first
page are checked by `helpstory.*` in the stories of Recipe and Recdirstat: the rail ends with Help;
the Help page of the app (picture `h-help`) with every idea, row and link of
`helpText`; every link goes where it says (the rail marks that entry and the
app's page is the one showing; `h-help-went` after two); "Open APP" asks the
frame to start the app; the first page (`h-firstrun`), "Read Help first", and
going on to the app (`h-firstrun-went-on`); a picture run wants no first page
and keeps no setting.

**The guard.** A picture run starts the app's backend programs and a root helper,
and writes settings: run bare it would do that to the person's real computer.
`guardPictureMode` (`look.*`, called by each app's `main.cpp` before the window is
made, since the window starts reading at once) makes `--shots` refuse to start,
with a sentence that names what is missing and exit code 2, unless these are named
in the environment: the app's own programs (see its README), `HOME` (not the
person's own home folder), `XDG_CONFIG_HOME`, `XDG_STATE_HOME`, `XDG_DATA_HOME`,
`XDG_RUNTIME_DIR`, and the app's root helper (set and empty counts as named, and
runs the command directly). `startApp` does not start an app that `LEVITATE_APP_*`
does not name. Each app's story runs itself bare and checks that it refuses
(`helpstory::guardRefuses`).

**Waiting.** `waitFor` (`look.*`) is what the stories
wait with: for the thing itself, never a number of seconds; its limit is three times
what the thing normally takes and never less than a minute, because a busy machine
answers slowly.
