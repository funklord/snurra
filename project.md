# snurra

## 1. What this is

A small graphical media player, and the library it is built from. Named
2026-11-11 by the copyright holder ("snurra", Swedish for spin, as a
record does), the one name of more than fifty checked that was free.

**The aims, from the holder (2026-11-11):**

- **A graphical but tiny player to replace mplayer** in the holder's own
  use, **with some mixing**: more than one stream, their levels, moving
  from one to the next. "A media player is rarely small" -- so small is
  a goal held deliberately, not a description. **Replacing the holder's
  use, not mplayer** (the holder, 2026-11-23): "the aim was not to be
  100% compatible, just to replace my usage of it. If we can use the
  same arguments, then that is great for familiarity, but we also
  shouldn't copy bad design, and snurra is a superset of its features in
  many regards, so some things necessarily have to change." So an
  mplayer option is taken where it serves how the holder plays and fits
  snurra's own design; it is not added because mplayer has it. What
  the holder's shell history shows of that use (2026-11-23): three
  lines, each a bare `mplayer FILE` -- an `.m4a` track, a downloaded
  `.webm` DJ set with its picture -- no option at all; so the plain
  open, sound and picture, is what has to be right.
- **The library the other projects link**, rather than each growing a
  player of its own:
  - **BeerSSH**'s media tile (its project.md sec 6.4): a file on an SSH
    host played from the host over the session's connection, as a tile
    with play, pause and a seek bar, on Android first.
  - **fuzzypickles**' player, which plays files arriving over fuzznet and
    already solved the hard half: a source that can run dry, playback
    that pauses while it does, and seeking offered only where it cannot
    stall (its project.md, "The player people actually use", 2026-09-06).
  - **fuzznet**, whose fetch follows the playhead, so a seek is the next
    range asked for.

What the three share is the player and its tile; what differs is where
the bytes come from. So the library's centre is a **byte source that may
still be arriving** -- read at an offset, saying which ranges it holds --
and everything above it knows nothing of SFTP or fuzznet.

## 1a. State (folded 2026-11-21)

- Level with origin at the run's last commit. **Decks and the train,
  sec 3f, built 2026-11-20/21:** the timeline as data with channels
  seated; a deck plays a player (nested, its tracks' EQ, trim, beat and
  waveform); the deck view on the wire with 2 or 4 decks, arranged and
  sided as the person's controller; a player unfolded across the decks
  and conducted, a hand taking over, rides and moves written back, a
  deck started by hand, folded back, unpacked into a window; MIDI in with
  learning by Alt-hold, both ends named, each player its own (an
  emergency mix), 14-bit, browse and load, learning without Alt (the
  deck view's "learn" button, Ctrl+L in a window -- TDE takes Alt-drag);
  listeners as plugs on decks and on a window's tiles, several, chosen;
  a player tile analyses its tracks never analysed. The first day's new
  tests passed under ASan and UBSan.
- **The window reshaped, 2026-11-21 (evening), from the holder's notes**
  (sec 3b, 3c, 3f): one bar to a window, tiles named on and dragged by
  their waveforms, a track's menu (Remove, its own window, Open in the
  decks), one control panel under every lane, a tile dragged above or
  below into a lane of its own with a preview, beats and bars along the
  top, one picture on top dissolving through a crossfade, and the way
  back from the decks ("Into a window"). The EQ's knobs move their third
  with the drawn shape kept, the three splits stay, flat neighbours join
  (sec 4, More bands).
- Earlier the same day: live streams shown as live, an icon, -shuffle,
  -audiofile, --chapters-file, Wayland idle via the portal.
- The suite is built at `-Os`, as the player ships (since 2026-11-23;
  qmake had built it at `-O2`, so it never ran the code people run).
  The suite takes some 4 to 5 minutes on a quiet machine
  (`TEST_TIMEOUT` 600 s). Read its exit code, not its FAIL lines. A
  test waiting for a snurra process to end by itself uses `ended()`:
  `waitForFinished()` is false for one already gone, which read as a
  window that stayed (2026-11-21). Its
  test binary runs one function when named, but QtTest fails every class
  that lacks the name -- read the named class's line. `make check-mk`
  is not part of `make test`; run it after a change to the build lists
  or the fuzznet pin.
- Waiting on the holder: a real screen and speaker trial, a Wayland
  compositor (weston), the AcoustID key, the phone (install, a node of
  its own, the fold cover, Android's FFmpeg), moving a joined window, the
  cross-process drop's entry point, a deck's
  hand gain (Mixxx's pregain, sec 3f). qtkit's remote came 2026-11-23: it is the submodule
  at `qtkit/` (sec 3).

## 2. Decided

- **Qt Widgets**, C++17, as every GUI in this workspace. No QML.
- **Prefix `snurra_`** for everything the library exports; module-private
  names unprefixed (code-style.md).
- **Vendored by its consumers** as a submodule, with a `.pri` for qmake
  and a `.mk` for hand-written Makefiles, as softkeys is. Built
  2026-11-12: `snurra.pri` compiles the library into the consumer, moc
  included, and `snurra.mk` derives its lists from the tree; `make
  check-mk` builds the player from the `.mk` alone and runs the tests
  against it ($SNURRA_BIN). `make test` does not run it, so it stopped
  linking unseen when the fuzznet pin brought wire code (f1a6bbd,
  2026-11-18) into `app/fuzznet.pri` and not the Makefile's list; put
  right 2026-11-20. Again from 2026-12-19 to 21 it did not compile, with
  Android's `capture_aaudio.cpp` in its list: a file of one system alone is
  left out of `snurra.mk` by name. Run it after moving the pin or adding
  such a file. Headers are in `include/snurra/` and included
  as `"snurra/deck.h"`, measured against the consumers first: BeerSSH has
  a `wire.h` and fuzzypickles a `clock.h`, which a bare `src/` on their
  include path would have made a matter of include order.
- **Parts, each a CONFIG_ choice** {#parts} (the holder, 2026-12-14:
  "We need to have a selective way of building snurra, all features
  should be gated by CONFIG_ options like HAL9001 etc."; beerssh the same
  day, inbox 20261214T1330Z: it uses `snurra_player` alone and its
  binary grew 9.4% of text, 413 kB, from 608c4d6 to 9a321d0 with the
  decks, effects and followers it never calls -- and holds back the ALSA
  stutter fix for it; fuzzypickles uses `snurra_player` alone too).
  `Kconfig` at the root names the parts, in Kconfig's own syntax, each
  defaulting to in. A configuration is a file in Kconfig's `.config`
  form naming only what differs (`# CONFIG_SNURRA_X is not set`), so
  following the defaults is the file's silence, as hal9001's defconfigs
  are; `SNURRA_CONFIG` names it before `include(snurra.pri)`, before
  `include snurra.mk`, or on this tree's `make` (any target, with its
  own `BUILD_DIR`). Each part in is `CONFIG_SNURRA_X=1` to the code and
  its files to the build; out, none of its files is compiled and the
  code that calls it is left out by `#ifdef`. A line naming no part is
  refused, so a misspelt one does not quietly build everything.
  **Read by qmake and make themselves, not generated:** hal9001 runs
  kconfiglib to write a header, which would ask every consumer's build --
  beerssh's Android build included -- for Python and a second vendored
  kconfiglib; the parts are booleans, which both build languages read in
  a few lines. The cost is that a part's files are named twice, in
  `snurra.pri` and `snurra.mk`, beside its `Kconfig` entry; `make
  check-parts` builds the player and the suite with each part off in
  turn and runs the suite, which is what keeps every gate compiling.
  `make parts-check`, in `make test`, compares the two lists with
  Kconfig's: BROADCAST was first named in `snurra.pri` alone, so that a
  consumer by makefile had no button and nothing said so.
  **Parts so far:** FOLLOWERS (sec 3g); DJ, the decks view --
  `snurra_dj` moved out of `embed.cpp` into `dj.cpp` with its heads,
  layouts (and `layout.qrc`) and touch pad -- not the rides, which a
  player's timeline plays too, found by linking without it --
  `snurra_player` left
  alone in `embed.cpp` and the one engine they share now
  `snurra_shared_engine` (engine.h). `embed.h` promises a host nothing
  is ever removed: built with the decks view -- the default -- it is
  unchanged; a configuration leaving it out leaves out `snurra_dj` and
  `snurra_sample_deck` too, the host's own choice. `snurra --dj` built
  without it says so and ends. A test of a part left out is skipped, its
  body compiled only with the part (80 of the embed tests use the decks
  view). The spectrum, which a tile draws as well as a strip, has a file
  of its own (`spectrum.cpp`), so a part out does not take a view still
  using it. FX, the effects: the decks' and the master's units, their
  panel and pads, the pads' own sounds, the filter knob's other colours,
  a stem sent through the effects, and a rendered set's effects; out, the
  filter knob is a filter, a set renders dry, and the deck and engine
  hold no unit (the owning pointers themselves are left out: a unit's
  destructor is fx.cpp's). The decks view `depends on` it -- built round
  its panels -- so `snurra.pri` and `snurra.mk` refuse DJ without FX, and
  `check-parts` leaves a part's dependents out with it.
  **Measured for beerssh** (a program using `snurra_player` alone, -Os,
  `--gc-sections`, `.text` of the whole binary): 238 kB at their pin
  608c4d6; 595 kB now with every part; 583 kB without the followers and
  the decks view -- the linker had been dropping nearly all of those --
  and 554 kB without effects as well. What grew is what `snurra_player`
  reaches: the tile (+65 kB since 608c4d6), free functions (+74 kB), the
  deck (+12 kB), the drawn EQ and its isolator (+11 kB), the waveform
  (+8 kB). Told to beerssh (their inbox, 20261214T1511Z). STEMS:
  separating a track with Demucs, "stems" by a deck's name and the
  separation in the menus, the stems' row on a deck, a stem file opened
  as a stack of lanes, a follower hearing a stem of its own; out, a stem
  file plays as its mix and no deck makes room for stems. The deck's own
  mixing of stems stays compiled but never runs (its room is never
  made), which kept the guards to the places a person reaches stems.
  EQ_LINE: the drawn EQ line and the spectrum behind the EQ; out, a
  tile's EQ is its knobs (`eq_knobs.h`), as a strip's are, the strip's EQ
  button is gone, there is no "EQ shown" to choose, and spectrum.cpp is
  not compiled (`snurra_spectrum_shown` answers "off" inline). beerssh's
  answer (its inbox note 20261214T2010Z): its player can do without all
  three -- FX, STEMS, EQ_LINE -- keeping what plays, seeks and shows
  where it is, video and subtitles; with them and FOLLOWERS and DJ left
  out it takes the pin past 9a321d0. Measured the same way after this
  part: 612 kB with every part, 537 kB with those five out. KNOWN: the
  person's tunes known by ear (#known-tunes); it needs DJ, whose INPUT
  names them, so a host without the decks view is without it unasked.
  **Next:** the player's window
  (`snurra_node`, the wire, the master strip it shares with the mixer),
  which no host links: compile time, not size.
- **No licence yet.** Absent on purpose until the holder decides; not a
  gap to fill.

## 3. Open -- the holder's, or to settle with the first code

- **The suite played into the holder's amplifier, 2026-12-17.** Found by
  looking, after a night of runs, at the ml350's log of who opened the sound
  card: snurra-tests, five times, half a second each, the amplifier off by
  luck. Two handover tests made an engine in the test's own process and
  named no output, and the first free one is the machine's. Which, was told
  by a run with the card's devices refused by strace
  (`-P /dev/snd/pcmC1D3p -e inject=openat:error=ENODEV`), silent and
  naming the moment. The suite now has no output and an ALSA whose default
  is none from its first line (`test/main.cpp`); a test for the loopback
  brings its own configuration.
- ~~*An automatic bound on the stems' cache.*~~ **Answered 2026-12-28 and
  30** (dirigent snurra/44): kept up to date, and never deleted by
  themselves; an invalidated one is replaced once the better is kept
  (sec 3e, *Kept up to date by itself*).

- *The 83 stem files mended by 0.63* (asked 2027-01-02): each leaves 25 to
  37 dB under its tune; what is left over goes into "other" since 7226cfd,
  which leaves nothing. Mended once more with the next release? Best guess:
  yes.

- *The crash of 0.62 while browsing* (asked 2027-01-01): which film played
  before it, and what was being done. Its cause is not found (#crash-trace).
- *Notes in the files* (asked 2027-01-02): turned on (`scan/notes_in_files`)
  once a sample is looked at? Needs libtag-dev installed. And `.lrc` and
  `.cue` into them? Best guess: on; `.lrc` yes, `.cue` no, which other
  programs read.
- *The newer Discogs match*, family of genres first and the unsure marked
  (asked 2027-01-01): imported over the first? Best guess: yes.

**Asked 2026-12-17, the holder's to say** {#asked-2026-12-17}: none of
them holds anything else up.

- ~~*Tags written into the files.*~~ **Answered 2026-12-18** (the holder:
  "Write everything into files next to the files or into the files tags"):
  beside them, `.snurra.json` and `song.lrc` (#scans, *Written beside the
  tunes*); into their own tags not yet, as that changes every stamp kept.
- ~~*Whisper on every tune loaded.*~~ **Answered 2026-12-18** ("Whisper
  probably should run last on every track"): every tune of the library,
  last, while nothing plays (#scans, *Ahead*).
- ~~*The drawn EQ as the master's*~~ **Answered 2026-12-18** (the holder:
  "We need an EQ per track and a main EQ. The main EQ is always a drawn EQ
  the per channel EQ is settable to drawn EQ (for all simultaneously) but
  as most control boards only have 3 knobs per channel we default to that,
  they also often have kill switches"): built, see *The EQs* (3f). The
  default is the line since 2026-12-30 (#eq-line-everywhere).
- *By ear:* the four fills (#fills), and continuous play over a mix cut into
  files; and how the followers play by the parts (#follow-parts): how thin
  in a breakdown, how held back in a verse, and whether PARTS should be on
  from the start. Best guess: as it is, on.
- ~~*A Traktor Kontrol S4 Mk1*~~ **Answered 2026-12-22**: "Yes we want
  Traktor S4 MK1 support". <a id="traktor-s4"></a>Built (traktor_s4.h),
  the input half, from snd-usb-caiaq's own tables (sound/usb/caiaq/input.c
  and control.c, read 2026-12-22): the device is 17cc:baff, an input node
  with 96 buttons as BTN_MISC + n and 46 axes as ABS_HAT0X + n -- 0..35
  knobs and faders of 12 bits, 36 and 37 the jogs of 10 bits turning
  round, 38..46 encoders of 4 bits. Each becomes a MIDI-like event of the
  port "Traktor Kontrol S4" for snurra_controller: a button a note, a
  knob a controller of its axis' number (7 bits), the tempo faders bends
  on channels 2 and 3 (14 bits), jogs and encoders relative steps across
  their wrap. What the kernel names moves the deck view at once, unless
  bound otherwise, and nothing of it is written to the settings: the
  four channels' volume faders, filters and EQs (A left, B right, C and
  D outer, as the kernel's comments put them), the crossfader, the tempo
  faders, the jogs. The buttons and encoders the kernel only numbers are
  bound by learning, as any controller's. Read beside MIDI; the package's
  udev rule gives the input node to whoever sits at the machine
  (`uaccess`), as it is root's and the input group's. Tested with the
  kernel's events through a pipe (`a_traktor_s4s_faders_and_jogs_move_the_decks`).
  Still wanting the device: the buttons' names (which number is Play),
  the tempo faders' direction, the lights -- 163 ALSA controls "LED: Deck
  A: Play" and so on, 0..31, which snurra does not drive yet -- and its
  four outputs. Not plugged into the ml350 nor acemagic-s1.
- *LRCLIB "fairly automatic"* (#lyrics-judged): what is fetched is now
  judged and mended by itself, and LRCLIB is still asked only at a press,
  since it is told what is played. Asked by itself for every tune loaded
  would be more automatic and tell it more. Best guess: at a press.
- ~~*The fills' "earliest opportune moment"*~~ **Answered 2026-12-18**:
  any quarter, or at once, up to the bar's end -- built (#fills). And
  *"the drums are getting half 1/4 beat off occasionally still"*: an eighth of a beat late or early, or half a
  beat? With which track, so it can be measured.

- ~~`make deb` -- missing.~~ **Built 2026-12-07** (the holder,
  2026-11-25: "snurra has no make deb? aren't you following
  guidelines?"), by the `debian-packaging` skill: `dpkg-buildpackage -b
  -us -uc -nc` driving a `dh` `debian/rules`, the package collected into
  `DEB_DIR` (`build/deb`) and lintian run on it, any error or warning
  failing the target. Built in its own tree, `build-deb/`, so `make` and
  `make deb` never rebuild each other's objects; `deb-clean` removes that
  tree and nothing else, and is what a bare `dpkg-buildpackage` cleans
  with. dpkg's `CPPFLAGS`, `CFLAGS`, `CXXFLAGS` and `LDFLAGS` reach qmake
  added to snurra.pro's (`QMAKE_CXXFLAGS+=` and the rest, `-O` filtered
  out so `-Os` stays), and are a stamp, `flags.list`: a change of them
  writes a new Makefile and cleans, as a change of snurra.pro does. The
  package holds `/usr/bin/snurra`, its manual page, the `.desktop` and the
  SVG and six PNGs; the icon cache and desktop database are dpkg's
  triggers' (no postinst), Depends is `dh_shlibdeps`'. The suite is not
  run by the package build (a display, a node, minutes). **The manual
  page** (`packaging/snurra.1`) is written by hand, as fmake's is, and
  held to the program by `make man-check`, part of `make test`: every long
  option `--help` names must be in it, and none it names may be gone.
  `debian/copyright` says `License: UNDECIDED`, in the words beerssh's
  and hull's use.

- ~~**A tune dropped on the desktop where the last one opened**~~
  (settled 2026-12-12 by the holder): measured under Xvfb with twin and
  kdesktop, 8 of 8 drops on bare desktop open a window; the next drop
  near the same place lands on the window that one opened, centred on
  the pointer, and a drop on a track's middle replaces it. The holder
  kept the window under the pointer ("Why beside? why not under?") and
  settled the drop instead: over a track it replaces, by the lower end a
  lane of its own, snapped to the beats -- built, sec 3b.

- ~~**Demucs on this machine**~~ (settled 2026-12-12, the holder: "yes
  install the gfx card demucs"): in a venv, `~/.local/share/demucs` (no
  root for pipx), linked as `~/.local/bin/demucs`; demucs 4.1.0 on CUDA
  torch 2.7.1+cu126 for the RTX 3060, 5.3 GB (1.0 GB on the CPU build,
  its first). The same 3 min 42 s track: 13 min 50 s on the CPU with the
  machine loaded, 31.5 s on the GPU -- the stems the same four, as
  snurra reads them. **The card full** (2026-12-15: another session's
  model takes 8 of its 12 GB at times; the holder's "Love" by The
  Globetroddas failed to separate, and separated here when it was
  free), Demucs is run again with `-d cpu` -- slower, as Whisper is
  (sec 3h) -- rather than the separation failing.

- **The README's pictures** (claude-guidelines, inbox 20261126T2151Z;
  harmonization.md, *Show it*): `make screenshots` writes
  `doc/screenshot/player.png` and `dj.png` from the current build --
  `tool/screenshot.py` makes two demo tunes (kick, bass, chord, 124 and
  128 BPM), runs snurra headless on them as a train and on the DJ
  player's decks, with a cache, settings and runtime directory of its
  own so nothing of the person's is read or shown, and snurra grabs its
  largest window itself when `$SNURRA_SCREENSHOT` names a file (four
  seconds in, for the waveforms). An offscreen platform has no screen for
  anything outside to grab, hence the hook in `main`; it costs a timer only
  where the variable is set. Dark, set by `SNURRA_THEME`, since an
  offscreen run has no desktop to follow.

- ~~Recording or exporting a mix.~~ **Settled by the holder 2026-12-07,
  "yes, render a player's set to FLAC", and built the same day.** A
  window's right-click menu has "Render the set to FLAC...": its tiles'
  states (`snurra_node::set_states`) read through the timeline source,
  as a deck plays a whole player -- every track at its tempo, key, EQ,
  level, envelope and level match, the trains crossing at their
  overlaps -- then through the window's master section as it is set
  (EQ, level, limiter), into 24-bit stereo FLAC at the engine's rate,
  through FFmpeg's encoder (`snurra_render_set`, render.h), as fast as
  it decodes, on a thread of its own with a progress that stops it; it
  is written beside the name chosen and takes it only when whole, so one
  stopped or failed leaves a file of that name as it was, and the window closing stops the
  render and waits for it to. The master's processing moved into a
  stage of its own (`snurra_master_stage`, engine.h) that the engine's
  callback and a render each run, so a file is the set as the room
  heard it. Recording the deck view's master live was the other half of
  the question and was not asked for; not built. Tested in
  `a_set_renders_to_flac_as_it_plays`: the ramp train rendered and read
  back is the timeline's own samples to half a 24-bit step; at half
  master level, half of them; with the limiter on, under full scale
  where the timeline goes to 1.118; a stopped render leaves no file; a
  window's tiles render as the player they make, and the window's own
  render, given its file, shows its progress and makes it (with the
  master left out of the render, it fails). Not dithered to 24 bits;
  the menu's file dialog itself is Qt's and untested. **From the decks
  too** (the same day; one set, shown as the player or as the decks): a
  "render" button beside "player" and "MASTER" renders the player
  unfolded there, as it stands -- what a hand has changed on a deck in
  the track it holds, as a following window is told -- through the
  decks' master; with no player unfolded it says so. The dialog, thread
  and progress are one piece both views call (`snurra_render_asked`).
  Tested in `the_decks_render_the_player_unfolded_on_them` (nothing to
  render before; a player of two tones handed over and unfolded makes a
  file as long as its own timeline).

  **The stems and the followers in it, 2026-12-16.** A stem taken off a
  track came back in the file, and so it did on a deck playing a whole
  player: the timeline read the mix and knew of no stems. It reads them
  beside the mix now and sums as a deck does, at the levels each track
  has as the render starts (a stem moved while the set plays is not
  written down as a fader's ride is, nor is one sent to the effects).
  The followers that are on are made again with the same knobs and
  seeds, play along with the track heard most, before the master's
  effect, and die away past the set's end. Their lines are drawn afresh:
  as much the room's as a second playing would be, not the same notes.
  Tested in `a_render_has_the_stems_off_and_the_followers_on`.

  **A render is the main output (the holder, 2026-12-10: "include the
  master effect in renders ... shouldn't a render sound exactly like what
  you play on the main output?").** That is the rule, and
  `a_render_is_what_the_main_output_plays` holds it: a window's output
  captured and its render compared, sample by sample, the worst 6e-6 of
  full scale over fifteen seconds. Compared so, it had differed in four
  ways. The master's effect was not in it; now it is, and rings out past
  the set's end. **It crossed elsewhere**: a window's trains cross on the
  bars, the timeline made from its states had no beats to snap to and
  crossed over the plain 5 s -- and so did a deck playing a whole player,
  and the decks it unfolds on. **What is kept of a track was not found**:
  a window's state named an ordinary file's one sound track 0, where its
  grid, loudness and hot cues are kept under the file's own choice, -1,
  so a render lost the level match; a state names a track now only where
  the file has several. And the first 10 ms eased in a level and an
  effect that had long been there.

  **Two more found 2027-01-02**, by asking what else a deck is told that
  a tile's state does not keep. A window's tiles each have the filter's
  knob (or the colour's), and its render had them all at the middle. And
  the decks' tone matching was in no render: a track brought to the other's
  balance is rendered with what it was given, and one still to come, on a
  deck that matches, is matched in the render as its deck will, each file
  heard once for it. Tested in `a_set_renders_to_flac_as_it_plays` and
  `a_dull_tune_is_brought_to_the_others_balance`. Still not in one, and
  meant: a stem sent to the effects, scratches, loops and pads -- a
  performance's, which recording the set keeps.
  **From the decks**, what each deck does to its track besides
  (`snurra_desk`, timeline.h): its effect, for every track of that
  channel; its side of the crossfader, as it moved while a track played
  and as it stands for one not yet played; its gain knob and filter for
  the track it holds, since the next one loads without them. Held by
  `the_decks_render_is_what_they_play`. With each part taken out in turn,
  its test fails. Two faults of the effects came out with it: an echo let
  go was cut short where its repeats were more than half a second apart,
  and a deck's echo stopped dead as the deck took its next track; it
  rings on now. **What no render can hold** is what a hand does while the
  set plays and nothing writes down: pads, scratches, a loop, the
  filter swept. That takes a recording of the main output.

  **The record button (the holder, 2026-12-10: "add the record button for
  the main output"), built the same day.** Beside "render" on the decks,
  on the bar of a player window, and a controller's button (`record`; a
  Mixxx mapping's `[Recording],toggle_recording`, and its light). Pressed,
  what the engine sends out from that moment -- after the master, the very
  samples the device is given -- goes into a 24-bit FLAC file until it is
  pressed again; it shows the time it has run, red. **No question first**,
  which would lose the moment: the file is named by its start, in
  `Music/snurra`, or a folder chosen from its right-click menu
  (`record/folder`, written only then), as Mixxx and Traktor do; where it
  went is said at the end. The callback only copies into a ring of ten
  seconds (recording.h); a thread writes, so a slow disk is not heard, and
  what a full ring loses is counted and said. Each piece goes to the disk
  as it is made, so a program or a machine that dies leaves what there was,
  playable. A disk with no room ends it and says so. It is one window's
  output: a player opened on the decks from a window that records goes on
  in another process, and the window's file ends with the window; a window
  following the decks has no button, being silent. Headphones are not in
  it. Not trimmed: silence before the first tune is in it. The FLAC
  writing is one piece with the render's (flac_file.h). Tested in
  `a_recording_is_what_was_sent_out` (a roll and a drum by hand, through a
  master turned down: the captured output's samples to a 24-bit step),
  `a_recording_survives_what_cuts_it_off` and
  `a_windows_record_button_records_it`. **On Android** (tried on an API
  34 emulator the same day: a tune recorded from the decks, its file
  pulled and read back) the folder is the phone's own `Music/snurra`:
  the one Qt names as Music there is the app's private one, which no
  other app sees and which goes with snurra when it is removed. The
  phone's media scanner is told of each file, or its music players list
  none of them until something has the storage gone through again. No
  folder is chosen there, and none needs a permission from Android 11.

- ~~The decoding and output backend.~~ **Settled 2026-11-12 by building
  it:** FFmpeg's libraries decode into snurra's own engine (sec 3a, 4),
  since `QMediaPlayer` cannot be a deck in a mixer and libmpv is not
  small. **What FFmpeg adds to an Android APK, measured 2026-11-12**: the
  x86_64 debug APK is 79.6 MB, of which the kit's FFmpeg is 18.8 MB
  (libavcodec alone 14.4, every decoder FFmpeg has), and a further 27 MB
  is Qt Quick, QML, PDF, SQLite, TIFF, SVG and Qt Multimedia -- none of
  it snurra's. They come with the kit's FFmpeg, not with snurra:
  androiddeployqt shows libavformat needing Qt's FFmpeg stub, which
  needs Qt Multimedia, which brings the rest; a build with snurra's own
  Qt Multimedia taken out deployed all of it still, so that change was
  not kept. **The option, its cost, and whose it is:** an FFmpeg of
  snurra's own for Android, configured with the audio demuxers and
  decoders sec 4 tests and nothing else, would drop most of 45 MB per
  ABI, for a cross build of FFmpeg per ABI kept in the tree's tooling
  (as bbq-predictor keeps OpenSSL's) and a second FFmpeg to keep current.
  **The kit's FFmpeg version moves (BeerSSH, inbox 20261113T0126Z,
  2026-11-13):** this machine's 6.12.0 kit is a July pre-release with
  FFmpeg 7.1 (libavformat 61), the released kit CI installs carries 9.0
  (63), while the headers come from the desktop (Debian 13: 7.1). The
  Android rule now compares the header's `LIBAVFORMAT_VERSION_MAJOR`
  with the `Lavf/NN.` the kit's library names itself by and refuses a
  mismatch, as BeerSSH's does; tried both ways (61 and 61 passes,
  headers claiming 63 are refused). BeerSSH measured all of snurra's
  sources compiling against 9.0's headers for arm64; nothing has played
  against 9.0 yet; on 2026-11-13 BeerSSH's CI linked snurra (4fea617)
  in its Android job against 9.0's headers and the release kit, green. A
  release-kit build needs 9.0's headers given as
  `FFMPEG_HEADERS`. BeerSSH also measured its APK growing 17 MB with
  snurra when FFmpeg's four libraries go as `ANDROID_EXTRA_LIBS` and no
  QML is pulled in, against 27 MB above.
  The holder's to decide, since it is every consumer's APK too -- BeerSSH
  links snurra.pri.
- ~~The source interface's shape.~~ **Settled 2026-11-12 by building it**
  (`snurra_bytes`, sec 4): ranges, not a prefix -- a read at an offset
  says how much is there, `has()` asks for a range, and `want()` tells the
  transport where the reader goes next, so a seek ahead into what has not
  arrived waits there and asks for it, which a playable prefix could not
  express. fuzzypickles' rule of offering seeks only where they cannot
  stall is not snurra's: a DJ cues anywhere, and the seek waits.
- ~~Video, or audio first.~~ **Settled by the holder 2026-11-12:**
  "make it work first" -- audio, then video, as a drawer that opens
  upward from the tile (sec 3b).

- **A distributed music library: snurra on fuzznet, fuzzypickles on
  snurra, or both? (the holder, 2026-11-13).** Measured from the three
  trees rather than reasoned:
  - **fuzzypickles already plays through snurra.** Its Library tab
    (its sec 24, step 3g) is the estate's catalogue on fuzznet, and
    since 2026-11-12 it plays through a snurra deck over its own
    `snurra_bytes`, `fzp_library_bytes` (its steps 1, 2a, 2b), seeking
    in a file still arriving. What it has not taken up: the waveform,
    the library's BPM and key, more decks -- its session's to take.
  - **The distributed library exists, and is fuzznet's.** The holder
    decided 2026-09-05 (fuzzypickles sec 24) that the file store, the
    catalogue -- global per estate, holders as metadata of a file --
    and the streaming belong in fuzznet. So "snurra uses fuzznet" does
    not mean building a library; it means showing the estate's one.
  - **What that would cost snurra, measured:** not fuzznet's core. A
    node's local socket admits any process of its user (fuzznet sec 2:
    owner-only, same user), and the verbs are there -- `list catalog`,
    `get catalog ROOT`, `get file ROOT OFFSET LENGTH`. So the catalogue
    could be one more source of the library beside a folder, and a
    file's bytes one more `snurra_bytes`, as BeerSSH's are: a client of
    the user's own node, some hundreds of lines, no crypto, no estate
    identity in a player meant to be tiny. Linking fuzznet's core
    instead would put a second estate stack in the player and is not
    recommended.
  - **What it gives the user:** the holder's music on the NAS
    (dl180g6-03) in snurra's library and DJ player, on the phone too,
    without NFS -- what the phone app lacks today (it sees only the
    phone's own music).
  - **Decided by the holder 2026-11-14: both** -- "none of these
    projects is fully stable yet ... they won't get stable unless they
    are tested rigorously and flaws get ironed out", and the calls live
    in fuzznet's own code, so a change of format beneath them is
    fuzznet's. **Being built** (sec 3b, the estate):
    - fuzznet vendored at a pin, a shallow submodule (its history is
      1.2 GB, the pinned tree 7 MB), fetched by the Makefile, the
      closure the calls need -- `local/*.c`, `hex`, `constant_time`, and
      since f1a6bbd the status and situ wire code and `files_local` --
      compiled into the player and the tests only (`app/fuzznet.pri`;
      some 16 KB of the player's code), never into `snurra.pri` or
      `snurra.mk`. It links only with sections collected: `rpc.c`'s
      other calls reach modules the closure leaves out.
    - `app/estate.h`: the catalogue listed (`fzn_rpc_library_list`),
      and a file as `snurra_bytes` over `fzn_rpc_library_play` slices
      with `fzn_rpc_blob_fetch_at` for `want`, named `fuzznet:ROOT` and
      opened through a resolver the library core now takes
      (`snurra_set_bytes_resolver`), which the player sets in `main` for
      itself and every tile process.
    - Tested against a real `fuzznetd`, built by `make test` from the
      vendored copy (with its Monocypher, fetched the same way): a file
      stored and catalogued through fuzznet's calls is listed with its
      name, kind and this host holding it, plays 144000 frames at 440
      Hz, and a second file sought back and forth to five places gives
      the very frames it gives opened by path
      (`a_catalogued_file_is_listed_and_played_from_the_node`); no node
      says "not running" and lists nothing. The adapter reading two
      bytes off its offset fails it. A first expectation was wrong,
      not the node: a mono file comes out 3 dB down a side, by path too.
    - The catalogue as rows of the library and the DJ player's browser
      (`snurra_estate_offer`, listed off the UI thread at start and each
      minute): a file's catalogued name, "on this host" or "on N other
      hosts" in the Folder column, beside the folder's files; played and
      dragged by its `fuzznet:ROOT`. The core takes them as a host's own
      rows (`snurra_library::set_entries`), kept across a change of
      folder and replaced whole when listed again
      (`the_library_lists_the_estate_beside_the_folder`; without the
      keeping, a change of folder loses them and it fails). A name with
      a scheme -- `fuzznet:`, `tone:` -- is now given to a tile as it is
      (`snurra_source_of`): made absolute, it had become a file under
      the current folder.
    - **A file still arriving from another host**
      (`test/estate_two_hosts.py`, run by `make test`, 2 s): two of one
      user's hosts over loopback, made by fuzznet's own scenario helpers
      at the pin; A puts a 10 s WAV and catalogues it, B lists the name
      and holds the reference and none of the bytes; snurra plays it
      from B. Found on the way: **a node answers a play of a file it has
      never fetched with "not in the library"** -- though its catalogue
      lists it -- since fuzznet tells "never heard of it" from "none of
      it yet" and a play reads this node's store. So opening a file to
      play it begins the fetch, from the start, when the first probe
      says so (`snurra_estate_bytes::begun`); the reader moves it where
      it seeks. Measured: sought to the middle first, it played from
      there after 271 ms, the fetch moved once; then all 480000 frames,
      each the file's own as A was given it. With `want` doing nothing
      the check that the fetch was moved fails -- but over loopback the
      fetch from the start reached the middle as soon anyway (355 ms),
      so this shows the fetch is asked to move, not that it then plays
      sooner. **Over a lossy link** (`make test-estate-loss`: fuzznet's
      faults build, a fifth of what is sent dropped) it still plays
      every frame right, and shows the fetch does not follow the reader:
      sought to the middle, the middle became playable only as the whole
      file did, whether or not `want` moved the fetch -- 13.0 and 46.6 s
      with it (the whole 13.2, 47.9), 50.0 and 35.7 s without (51.2,
      35.9). The spread swamps any gain. That is fuzznet's playhead
      fetch (its sec 998), reported to it (inbox 20261113T2344Z).
      **fuzznet answered (inbox 20261114T1044Z):** "not in the library"
      is its own code now, `FZN_RPC_ERR_NOT_FETCHED` (bbe14fc), and the
      play still leaves beginning a fetch to the player, a probe being
      what a listing makes of every row -- so snurra, pinned at bbe14fc,
      begins one on that code alone; the qsort of an empty catalogue is
      guarded (2400a7b). On the loss it read a sibling marked silent at
      its rounds, and asked for B's log: the scenario prints it under
      `--loss` now, and it said otherwise -- `asking 1 peer(s)` a second
      after the play began, then nothing on the file for 24 s, then 768
      of its 938 leaves in one batch. Sent back (inbox 20261114T1109Z):
      a lost request or answer waiting out a long retry, more like, and
      fuzznet's to say. **fuzznet found it (inbox 20261114T1539Z, its
      8767ce7, sec 1165):** every want was answered, but its loop resent
      only when a poll of up to a second returned, so a span's 3 s wait
      held one or two resends of three and most waited it out; it polls
      no longer than the next resend now. Pinned at f1a6bbd since
      (2026-11-18), four runs at 20 % loss played the middle after 9.6,
      10.2, 10.9 and 11.7 s, the whole file there with it -- the 24 s
      silence gone. What is left is fuzznet's: a whole span resent for
      one missing piece (its sec 1164). **And the rest, fuzznet 7901c44e
      (inbox 20261202T0107Z, its sec 1601):** a fetch placed leaves in
      turns of 4096 and said which it held only at a turn's end, so a
      read saw nothing placed during one. Pinned at 38454f28
      (2026-12-07), four runs at 20 % loss played the middle after 2.5,
      6.4, 3.3 and 3.3 s, where the last pin's took 9.6 to 11.7. The pin needed `wire/status.c`,
      the generated `situ.c`, `status.c` and `files_local.c` beside
      `local/`; and the glob over `local/` is in the qmake stamp now, which
      a new `rpc_binary.c` had slipped past. fuzznet then renamed its
      `wire/status.c` to `status_message.c` (inbox 20261118T2105Z, its
      814d033), apart from the generated `status.c`, and snurra lists it
      at that pin -- where a wrapper had compiled it under a name of its
      own, both being `status.o` in qmake's one directory. **The rename
      stopped the player's build from outside the tree**: qmake, writing
      paths relative to the build directory, looked headers up for the
      dependencies against the project's own, so `-I../fuzznet` found the
      sibling checkout -- `estate.o` depended on `../../fuzznet`, another
      tree's headers, and on none of the vendored copy's, and when the
      sibling renamed the file the build stopped (2026-11-18, for an hour
      before it was seen: `make` failed under a pipe that hid it). Paths
      are written absolute now (`QMAKE_PROJECT_DEPTH = 0`), and the
      Makefile names each `.pro` by its absolute path, as the Android
      rule already did, which a `BUILD_DIR` not one level down needs.
    - **Titled by its catalogued name**: a tile, the window, the picture's
      full screen and a DJ deck called an estate file by its 64 hex
      digits, each making a title of the name's file name. They ask
      `snurra_title_of` now, which takes a host's word where it has one
      (`snurra_set_title_resolver`; the estate asks the node once a
      name) and the file's name otherwise; without the estate's, the
      test sees the hex and fails.
    - **Kept by its lasting name**: the beat cache keyed a file by its
      size and time, which a `fuzznet:ROOT` has none of, so its beat and
      key were never kept and Find tempos fetched and analysed it again
      each time. A host now says which names last
      (`snurra_set_lasting_names`; a root names its bytes by their hash)
      and the cache keeps those by the name alone, and the library fills
      a host's rows from it as it does a folder's. Without the estate's
      word the grid is not kept and the test fails.
    - **Heard where the bytes are** (2026-12-07; fuzznet's inbox
      20261126T0014Z, T0505Z, T0713Z, its secs 1449, 1457-1462).
      fuzznet now runs snurra's own detector, ported to C at analysis
      5, on the host holding a tune, and puts tempo, first beat, key,
      loudness and peak on its music catalogue; the holder said in
      fuzznet's session (2026-11-26), "Snurra should use our
      browser/catalog". **Decided: the catalogue is a fuzznet tune's
      grid.** The library core asks a host for grids it heard
      elsewhere (`snurra_set_heard_grids`) where `beats.ini` keeps
      none, for a name's default sound only; the player answers for a
      `fuzznet:ROOT` from `fzn_rpc_music_list` (`snurra_estate_heard`):
      period 60 x rate / bpm, first beat x rate, the key by
      `snurra_key_parse` of the "8A Am" text, loudness and peak as
      heard. So a deck, a tile, the BPM and Key columns and Find tempos
      take an estate tune's grid with no decode and no analysis here.
      A tune's facts are asked of the node by its root alone
      (`fzn_rpc_music_one`, which fuzznet added at snurra's asking,
      d9773b5d, inbox 20261207T2038Z), kept a minute a process, asked
      again after five seconds for a tune not heard yet or none at
      all; the browser's listing, which asks for the whole catalogue
      each minute anyway, fills the same copy. A node from before the
      call is asked for the whole catalogue instead. (Until the call
      came, every tile process asked for the whole catalogue, 2.6 KB a
      row, to find one tune.) The library's estate rows take
      a tune's tag title, its YouTube ID kept, and artist from the
      same list. Rejected: asserting snurra's own grids into the
      catalogue (fuzznet's first message) -- fuzznet hears every tune
      itself now, once, where the bytes are, and the player is then a
      reader; and hosting fuzznet's `gui/music_view` as the browser,
      which would put fuzznet's GUI and its estate stack into a player
      meant to be tiny -- snurra's own browser shows the same rows.
      `beats.ini` stays for files on disk and is read first, so a grid
      found here before is not replaced. Tested against the real node
      (`a_tunes_grid_comes_from_what_its_host_heard`: a 120 BPM kick
      from a quarter second, heard by the node in some 250 ms, given at
      44100 as 120.00 BPM from 0.248 s; without the heard grids
      installed it fails; its row in the browser shows 120.0). The browser's
listing thread, which asks for the catalogue anyway, fills the same
cache, so the rows' BPM and key, read on the UI thread, ask the node
nothing more. Not tested: the rows' title and artist (a WAV has no tags).
      **A set's tracklist, 2026-12-07** (fuzznet's companions, its sec
      1472): a tile of a `fuzznet:ROOT` had no chapters at all -- the
      tile reads them only from a file here, "a URL's or a host's bytes
      not opened twice". Now a host's name (one that lasts) has them read
      on a thread of the tile's own (`snurra_chapters_of_name`): the
      tracklist the catalogue links to the tune, fetched by its root and
      read as a cue sheet or FFmpeg's metadata by its first line
      (`snurra_estate_tracklist`, installed as
      `snurra_set_chapters_resolver`), else the container's own chapters
      -- a hydra mix in Matroska -- from a second reader of the node's
      bytes, as the waveform has one (`snurra_source::chapters`). They
      appear when read. fuzznet links a sheet only to a tune whose kind
      is `audio/`, so a `.webm` set keeps only what its container says.
      A tune lacking its tracklist is asked again after five seconds,
      as one lacking its tempo is. Tested against the
      node (`a_sets_tracklist_comes_from_the_estate`: `Set.wav` and
      `Set.cue` stored, linked by the node, two tracks with their
      performers and a start at 4 s and 37 frames, and a tile showing
      both; a Matroska mix's two chapters through the node's bytes;
      without the resolver the first fails, without a source's chapters
      the second).
      **The beatmap's file ending** (fuzznet's question, inbox
      20261126T1722Z): snurra writes no beat grid as a file of its own
      -- `beats.ini` keeps all of a host's in one, and a fuzznet tune's
      is the catalogue's -- so there is no ending for fuzznet to link.
    - ~~Open~~ **Closed 2026-12-10, an intermittent crossfade, 2026-11-14**:
      `a_tile_pulled_out_crosses_over_in_step_without_a_gap` measured the
      gains summing to 0.56 once in a full suite and 0.94 once alone, at
      load 34 to 38 (other sessions' gates), on the build with the
      estate; 2 in 16 runs of it, none in 15 of the build before
      (3865735, from a worktree), then ten of each alternated, all clean
      (worst 0.0004 and 0.0003 off). Too few to blame the change or
      clear it; the change adds nothing to the crossfade's path that is
      seen. Kept open, not explained. **Since (2026-11-14):** 40 runs
      more at load 20 (8 busy loops added), none over. One explanation
      tried and disproved: the taker says READY after 500 ms whether its
      decks are in step or not, and a slow new process might fade in
      unready -- but with READY sent at once, six runs all summed to
      1.0000 within 0.0002, the COMMIT's moment being a latency and a
      period ahead, by which the decks have locked. Not the cause.
      **Found 2026-12-10**, when it came again (0.774): 1833 frames with
      both sounding where each good run has 2352, so the taker came in
      11 ms late and the giver stood alone meanwhile. The COMMIT had 20 ms
      to arrive and be read, by a window often still opening. Made late on
      purpose: by 31 ms, 0.72 to 0.78; by 45 ms, 0.41 to 0.57, the first
      time's 0.56. It has 100 ms now (`COMMIT_MARGIN_US`), and 90 ms late
      sums to 1.0004 at worst.
    - **On a phone snurra has a node of its own**: #estate-on-a-phone,
      below.

- ~~Open, the holder's (2026-11-20): an About window, and where.~~
  **Settled by the holder 2026-11-23: in the right-click menu**, as
  guessed (XMMS and gmplayer put theirs there; snurra has no menu bar).
  "About snurra" is the window's menu's last entry, after a separator:
  the version and the copyright line `--version` prints, the address
  escaped for the box's rich text. The player sets it
  (`snurra_set_about`); a host's window, which has its own About, shows
  none; a window following the decks has no menu at all
  (`about_is_in_the_right_click_menu`).
- ~~Open (2026-11-20): the theme onto qtkit.~~ **Settled by the holder
  2026-11-23** ("qtkit should be used"): the player follows the desktop
  with `qtkit_follow_desktop(app, "SNURRA_THEME")` -- the portal where Qt
  DBus is linked, `kdeglobals` and `lxqt.conf` session first, abstaining
  on identical colours, and following a change, none of which snurra's
  own copy did. **A submodule at `qtkit/`**, at the tree's root as
  every vendored sibling is (harmonization.md, the holder 2026-11-23;
  first at `vendor/qtkit`, as qtkit's instructions then said, and before
  qtkit went public a byte-for-byte copy there), pinned at c56e232 since
  2026-12-13 -- every file `qtkit_*` from its 03bf906, so a source of our
  own cannot build over one of its; `main.cpp` includes
  `qtkit/qtkit_theme.h` and `snurra.mk`'s build lists the new names, and
  `qtkit_icons.cpp`, missing there since b0c44cc (b0c44cc on 2026-12-12,
  e6325af before) -- fetched by the Makefile
  as fuzznet is -- when absent, the pinned commit only, a build that
  cannot fetch it stopping with the reason -- included by `snurra.pro`
  after `snurra.pri` (which links Qt DBus) and named in the Makefile's
  `check-mk` build; the style gate leaves the submodule to its own tree.
  Moving the pin is this tree's act, as for fuzznet. snurra's own detection and dark palette
  are gone from the library (no host called them); what stays is
  `snurra_mute`, in `palette.cpp` -- `theme.cpp` beside qtkit's was one
  `theme.o` to qmake. Tested on the screen in Xvfb
  (`a_dark_tde_desktop_gets_a_dark_player`: a TDE session whose
  kdeglobals is dark gives a window over 60% dark, `SNURRA_THEME=light`
  one under 40%; without the call, 1%).
- **Names shown** {#names-shown} (asked 2026-12-13; settled by the
  holder 2026-12-14: "yes, strip the download stamp from displayed
  names as a default on option, everything about displayed name should
  be configurable"). The holder's files are named
  "20261002T140010Z_Groovix_-_CLASSIC_DISCO_..._[ftQQAvj74KI].webm",
  and a narrow window's bar kept only the stamp. One function,
  `snurra_shown_name` (names.h), shows a file's name everywhere it is
  shown -- a window's bar and title, a tile, a deck's head, the library --
  through four choices: a leading download stamp left out (on), underscores
  as spaces (on), the ending shown (off: the library never showed it, the
  bar did -- now both alike), a YouTube ID kept (on: 2026-11-13). Shown
  only, no file renamed. "Names shown" in the player's right-click and the
  library's: each choice kept only once made, "Names as by default" forgets
  them all (a browser's reset), and every view takes a change at once.
  A tag's title is shown in place of the name, as before; "Keep a YouTube
  ID" off drops the ID after it too.
- **One widget per feature, one arrangement** {#one-widget-per-feature}
  (the holder, 2026-12-14: "We should not do different knob layouts
  etc. We should create a widget for each feature that we reuse"; and on
  the effects panel, "yes ... each FX should be in a separate box and not
  affecting the other widgets").
  Status: settled 2026-12-14 (the effects panel; then the EQ and the
  master: "yes, do the EQ and master as one layout too").
  Done: the follower panel (one class for the bass and the drums,
  `follower_panel.h`), the spectrum (`spectrum.h`), the EQ line
  (`eq_line.h`), a file's shown name (`names.h`). **The effects panel**
  (`snurra_fx_panel`): each effect a framed box laid out inside one way
  only -- the effect and its on, the effect's knobs and beats, the rolls,
  the pads (reverse and gate held; brake, backspin, echo out), the parts
  it works on, the drums (pads over how they go) -- and the boxes placed
  on lines in that order, as many to a line as fit whole: a phone has
  more lines, a desk fewer, and no box is arranged another way. It
  replaced three arrangements (a desk's row, half a phone's two rows and
  pads five across, a phone on its side's ten across) and the reckoning
  of pads across by their words. Only the size of what is in a box is a
  finger's or a mouse's; the knobs say "mix" and "tone" on both. Placed
  by the panel itself rather than qtkit's flow layout, which beerssh,
  taking snurra without qtkit, does not build. The phone's FX section,
  the 768-high laptop and the player's drawer all fit as before (their
  tests). **The EQ's knobs** (`eq_knobs.h`): HI and MID over LOW and
  the filter, each named over it, the one arrangement on a mixer strip
  (where they had been a column of four), on a tile, and as the
  master's three (the filter's place left empty, so they sit where a
  deck's do). A strip is shorter by two knobs' height and some 25 px
  wider; at 900 px a deck view's decks then fold their effects onto a
  second line, so the 768-high laptop is measured at its own 1366 px.
  The strip's spectrum lies behind the knobs, low to high across them as
  behind a tile's line. **The tile's EQ, as chosen** (the holder: "The
  eq should be fully configurable to plain knobs or less features on the
  line"), one choice for every tile and strip under "EQ shown" (the EQ's
  name, the knobs' names and the line's menu; a finger held): the line
  with the filter's knob beside it (the default, #eq-line-everywhere),
  the knobs only, or both; and on the line, more than three bands (off: three only, drawing
  never splits, the menu offers none) and the filter drawn (off: the line
  is the EQ's alone). Kept only once chosen (`eq/shown`, `eq/line_bands`,
  `eq/line_filter`), "as by default" forgetting them. The spectrum is a
  choice of its own. On the decks' mixer the strip has the EQ, and a tile
  shows its wider line only when the strip's EQ opens it. **The
  master** (`snurra_master_strip`): its name, its level beside the same
  knobs, then the limiter, a meter across and what the limiter takes --
  the same on the decks' mixer and in a player's drawer, where it had
  been a column and a row. Tested in `a_tiles_eq_is_shown_as_chosen`
  (the three ways, a knob reaching the deck and the EQ set elsewhere
  moving the knobs, the filter off the line, nothing kept after the
  defaults; with the choice ignored, it fails) and the strip's spectrum
  test (behind the knobs, under them).
- **One copy of each dependency, at the leaf** (the holder 2026-11-24,
  claude-guidelines' harmonization.md; snurra step 2 of 8, after
  fuzznet's 24071d77, inbox 20261124T0220Z). snurra keeps its
  submodules -- `fuzznet/`, `qtkit/`, and since this step `monocypher/`
  -- so it builds from its own clone, but **a consumer building snurra's
  player or tests names its own copies instead**:

      make FUZZNET_DIR=... QTKIT_DIR=... MONOCYPHER_DIR=...

  each defaulting to this tree's submodule. A directory given is never
  fetched into; absent, the build stops naming the variable. qmake
  takes `FUZZNET_DIR` and `QTKIT_DIR` on its command line (the Makefile
  passes them, written into the stamp that reruns qmake, so a changed
  directory is picked up); `check-mk` and the tests' `fuzznetd` read
  them too. **The tests' node no longer fetches fuzznet's nested
  Monocypher**: snurra vendors Monocypher at its root, at fuzznet's own
  pin (ab2b16d), and passes it in as `MONOCYPHER_DIR`, with `FLOG_DIR=`
  empty (fuzznet's way of building without its log). The library
  proper, `snurra.pri` and `snurra.mk`, names neither fuzznet nor qtkit,
  so a host linking only the library is untouched. fuzznet's pin moved
  to 6dc8c71 for its variables (184 commits; snurra's own sources from
  it built and passed unchanged).

- ~~Headphone pre-listen.~~ **Settled by the holder 2026-11-20**: a plug
  moved between taps, many listeners at once (sec 3f).

## 3a. Mixing: Mixxx's structure, kept where it holds, improved where not

The holder, 2026-11-11: copy Mixxx's structure for mixing, unless it is
outdated and worth improving on. Read from Mixxx 2.5.0 as installed here
(its binary's symbols and linked libraries), not from its source, which
is not on this machine -- so the names are its, the reading of how they
fit is from its design as published, to be checked against the source
before building on it.

**Kept, because it is still the right shape for real-time audio:**

- **The engine graph:** a channel per source (`EngineChannel`,
  `EngineDeck`), each with its buffer (`EngineBuffer`), into one mixer
  (`EngineMixer`, `EngineMaster` before 2.4) that sums into the output.
  For snurra: a deck per stream, one mixer, levels and crossfade there.
- **The reader apart from the audio callback:** `CachingReader` serves
  the engine from decoded chunks while `CachingReaderWorker` decodes on
  its own thread and hands chunks over without locks; the callback never
  waits on a disk or a decoder. This is exactly where snurra's
  byte-source-still-arriving belongs: a missing range is a chunk the
  worker cannot fill yet, and the deck plays silence or pauses instead of
  stalling the callback -- fuzzypickles' stall contract, in Mixxx's
  structure.
- **`ReadAheadManager`:** reading ahead of the play position, which for a
  network source is also what to ask for next (fuzznet's playhead).
- **Tempo and pitch behind one interface** (`EngineBufferScale` with
  linear, SoundTouch and RubberBand behind it): later, if at all, but
  the seam is worth having from the start.

**Improved on, because it has aged or does not fit:**

- **The control layer.** Mixxx's `ControlObject`/`ControlProxy` is a
  global bus keyed by strings (`[Channel1],play`), so that skins and
  controller scripts can reach anything. It is untyped and global, and a
  misspelt key fails silently. snurra's controls are typed members of
  the deck and mixer, with atomics where the engine reads them; a string
  map can be layered on later for scripting, from the typed ones.
- **Output, revised the same day.** This said `QAudioSink` instead of
  PortAudio; the holder then set two requirements that undo it: **snurra
  must be low latency**, and **supporting many or all of a platform's
  output types is never a bad idea for audio software**. `QAudioSink`
  pushes into a buffer of its own through the system's sound server, so
  its latency is not snurra's to set, and it reaches neither JACK nor raw
  ALSA nor ASIO. So **output is an interface with several backends, the
  engine run inside the device's callback** (pull, as Mixxx does): no
  lock, no allocation and no I/O in the callback, the reader thread
  keeping decoded audio ready ahead of it.
  - **PortAudio on the desktop** -- Mixxx's choice kept, for its reach:
    ALSA, JACK and OSS on Linux (PipeWire through its JACK and ALSA
    faces), CoreAudio, WASAPI and ASIO on Windows.
  - **AAudio on Android** (API 26 and up, below this workspace's floor),
    in its low-latency performance mode; Oboe is Google's C++ wrapper
    over it and OpenSL ES, worth weighing against a direct AAudio call.
  - **`QAudioSink` as the plain fallback**, for an embedding program that
    wants no further dependency and does not need low latency -- a media
    tile playing a file, not a mix.
  The latency to aim for, and how to measure it end to end, is the first
  thing to settle when the engine exists; the device's period and the
  reader's lead are the two numbers.
- **Shared by default, exclusive by choice** (the holder, the same day:
  "sometimes poor latency output is all we have on some systems so
  let's keep those options open too, and something that works with a
  normal alsa dmix setup (mixxx hogs the audio exclusively)"). So:
  - **The default output shares the device**: ALSA's `default` (dmix
    where that is the setup), PulseAudio or PipeWire, so other programs
    go on sounding beside snurra. Mixxx opens its devices for itself and
    silences everything else; snurra does not, unless asked.
  - **Low latency is opt-in**: a `hw:` device, JACK, ASIO, AAudio's
    exclusive mode -- chosen per output, said in the interface as the
    trade it is.
  - **Any latency must work, not only low.** A shared output's period
    can be tens of milliseconds, and some systems offer nothing better;
    the engine takes whatever period the device gives, the reader's lead
    grows with it, and the position shown and the seek bar are corrected
    by the latency the device reports, so a slow output plays late but
    never stutters or shows the wrong place.
- **QML:** Mixxx links Qt Quick and is moving its interface there; this
  workspace is Qt Widgets (harmonization.md), so the interface is
  snurra's own.
- **Size:** Mixxx is a DJ suite -- library, controllers, effects, sync,
  recording, broadcasting. snurra takes the engine's shape and none of
  the suite; each of those is a decision of its own, not a default.
  **Open, the holder's (2026-12-27, dirigent snurra/58):** of what the
  leading DJ programs have and snurra has not -- Ableton Link, timecode
  vinyl, export to CDJ USB sticks, streaming services, Mixxx's controller
  scripts -- which are built, and in what order. Broadcasting was on the
  list, guessed as its first, and is built (#broadcast). Next guess: Link.

So the backend question in sec 3 leans further: Mixxx decodes with
FFmpeg among others (`SoundSourceFFmpeg`) into its own engine, which is
the second option there. QMediaPlayer cannot be a deck in a mixer.

## 3b. The tile, the train and the stack -- the feature snurra is for

The holder, 2026-11-11, "the killer feature": snurra opens as a tiny,
squarish player **right above the file** it was opened from in a file
browser. Open a second and it appears above its own file; **tiles snap
together side by side into a train -- one mix, played in sequence -- and
one below another into multitrack**, with beat-snapping, envelopes "and
such features".

**A process per tile, merged when snapped** (the holder, the same day:
"just like beerssh these start as separate processes, but are merged
into one when snapped together"). BeerSSH hands a live session from one
process to another when panes are joined (its project.md sec 8.4); snurra
does the same with a tile's playback:

- **Opened, a tile is a process of its own**, playing on its own through
  the shared default output -- which is why shared must be the default
  (sec 3a): two tiles each holding an exclusive `hw:` device could not
  both sound.
- **Snapped, it merges**: the tile dropped onto another hands over what
  it is playing -- the file or source, the position, playing or paused,
  its level and envelope -- to the process it joined, which becomes the
  one engine mixing both. The giver keeps playing until the taker sounds
  the stream at the same position, then stops, so the merge is heard as
  nothing; then it exits. A source still arriving (BeerSSH's SFTP,
  fuzznet) moves as its address and offset, re-opened by the taker,
  since a byte stream cannot be handed across mid-read.
- **Pulled out**, a tile leaves the same way in reverse, into a new
  process.
- **Files dropped from a file manager** (2026-11-12): onto a window, a
  tile each, where the drop's side says -- at the right edge the first
  lane's train goes on, at the bottom a new lane starts -- paused, their
  controls in, as a launch's later files. **Dropped on a tile, a file
  replaces it** (the holder, 2026-11-13: "I thought it should replace
  the existing one"): only a strip along the right and bottom edges, a
  fifth of the window deep (at least two lines), adds; elsewhere on a
  tile the drop is that tile's, outlined as the drag moves. The new one
  keeps the place, level, controls and lane begin, plays if the old one
  did, from its start, at tempo 1 with no envelope or nudge; any further
  files go after the train. **Since 2026-12-12 a lane each, not a train** (the
  holder: "if it dropped directly over it replaces, if it is dropped
  near the lower end it should go on a separate channel and snap to the
  beats. We don't put the tunes after each other anymore, they go on
  separate tracks"): every file dropped off a tile -- the lower end, the
  right strip, the bar -- is a lane of its own below the rest, coming in
  where the drop is along the timeline (`time_at_x`, the tiles' spans
  stretched over their widths) and, once its beats are read, moved by
  less than half a beat onto a beat of the lane sounding there
  (`snapped_begin`, as a lane dragged with Ctrl) -- **and played at that
  lane's tempo** (2026-12-23; the holder: "the tracks aren't exactly
  playing aligned"), its double or half where nearer, as a deck's sync
  has it, unless its tempo was set already: on its first beat alone, a
  125 BPM lane over a 120 one slipped 20 ms a beat; at its tempo, its
  clicks stay within 2 ms of the other's in what goes out
  (`a_lane_put_in_plays_in_time_with_the_one_it_comes_in_on`); several dropped at once
  each a lane, all at that place (an assumption: a lane is easily moved).
  **Shown where it will land, before it is let go** (2026-12-23; the
  holder: "the initial view before dropping the other process should
  show where the waveform is going to end up and exactly what it would
  look like. So almost nothing changes after it is dropped"): a window
  dragged over a player -- X11, where it moves under the hand -- tells
  that player (`PREVIEW`, its tracks, the pointer, its waveform as a PNG
  the first time), stands aside -- its outline alone, a window shape,
  which X11 has with no compositor, and faint where one runs -- and the
  player lays itself out
  with a lane more, the waveform in it: where the release would put it,
  at the tempo and on the beat it would take, the window as wide as it
  will be and the timeline at that scale, the pointer read again at it.
  A phantom span of `lay_out_timeline`'s own, so what is shown is what
  the layout will do; let go, the track's tile comes within a few pixels
  of it -- the window's fit to its timeline settles so -- and gone, the
  window lays itself out without it
  (`a_window_dragged_over_a_player_is_shown_where_it_will_land`; with no
  preview, it fails). Tried on Xvfb with two snurra processes and
  xdotool: B's outline over A, A showing B's lane under its own at 35 s;
  let go, B came at +0:35.5 under it, the window 7 px narrower than the
  preview had it (its least width, a little other with the track in).
  **Every drop so** (the same day): files from a file manager, the
  first of them shown as its lane, its name in it and as long as it plays
  (`length_of`, the file opened once -- and a lane put in from a file is
  that long from the start, not three minutes until its reader says);
  and Wayland's drag and drop, which carries the same PREVIEW in its data
  (`PREVIEW_MIME`). The drop lands where the preview stood, not where the
  pointer reads on the layout since. A pointer held still keeps the
  preview -- the giver says it again twice a second -- and let go over the
  player shown it, the offer takes the preview's place rather than being
  told it ended first, which gave the room back before the track came.
  **One rule for where a lane comes in** (2026-12-24, the holder: "even
  the old code is still there that should have been deleted"): the time
  under the pointer -- past the timeline's right its end, before its left
  the start, above or below the window the time it is over
  (`time_at_pointer`); a handover with no pointer, which only a message
  sends, from the start. The old snap's right-or-below (`side_t` on the
  wire, `side_at`, the strip along an edge it hinted, `add_files(side)`)
  went with it: it still steered a drop let go outside the window, to the
  end or the start by which edge was nearer, and nothing showed it. A
  peer's tile with no preview in its drag outlines the whole window. The
  wire's messages are a byte shorter, so this build and an older one do
  not hand over to each other (as the strips' state, above).
  **A window narrows only where something went** -- a track taken out, a
  preview given up -- and widens where the timeline needs it: fitted down
  at every layout, it went 192, 220, 192 px as the panel moved between two
  tracks, whose panels say their jumps and tempos in other words, and
  after one drop 241 or 223 at random; its width is that of the widest
  panel its tracks would show, not the one out. Tried on Xvfb: preview
  and the track come at the same place, the window 248 px before and
  after; a touch on the other track moves nothing. Tested in
  `a_file_dragged_over_a_player_is_shown_where_it_will_land`.
  **And no narrower than a window to use** (2026-12-24, from an
  evaluation: a window of one or two tracks opened at its tiles' least
  widths -- 272 px for one, 375 for a train of two on a 1600 px screen, a
  40 s track six pixels a second, the panel's position slider a hundred
  pixels long): a window fitting itself, fresh or narrowed where
  something went, is a third of its screen wide, at least 32 lines of its
  text where a third is less (a phone's), never more than two thirds
  (`least_width`; 533 px on 1600, 640 on 1920). Wider where the timeline
  needs it, as before; a width a person set is kept, under it too. The
  "tiny" of the killer feature is kept by the height, which the drawers
  closed leave at a bar, a ruler and a lane; the third is an assumption,
  the holder's to change (`a_fresh_window_is_wide_enough_to_use`; with
  `least_width` 0, one track opens at 288 px of an 800 px screen). In the
  size hint too, as a launch fits the window with adjustSize before it is
  shown (under Xvfb it stood at 272 px with the rule in
  `widen_for_timeline` alone). Two things a narrow window had hidden: a
  file dragged to the bottom of one with room to spare showed its lane
  below, the window grew down under the pointer, which was then over the
  tile above -- to be replaced -- and the lane went: the bottom's strip is
  measured on the window as it was before the lane shown coming
  (`tile_at`). And the strips' column, coming under a drag and drop,
  grows the window to the right by its width rather than taking the
  lanes' room, which moved them under the pointer
  (`the_strips_column_gives_back_what_it_took` failed on both).
  A whole window joined -- let go over a player, or dropped on
  Wayland -- arrives the same way, its lanes below, at the release point
  or the timeline's end where only an edge was near; a tile playing as
  it comes keeps its lane where it was, so it is not heard to jump. A
  launch of several files stays a playlist, a train (the holder, the
  same day: "launch stays a playlist, library play makes a lane"); the
  library's "play" into a window of several is a lane of its own,
  coming in where the timeline ends, on a beat once its beats are read. **A tile let go on another of its window
  trades places with it** (the holder, same day): the title's release on
  X11, its drag and drop on Wayland, the other tile outlined as it
  passes; the lanes' begins stay with the places, so a late lane starts
  where it did with whatever now heads it. Moving a whole joined window
  is still the bare frame between tiles (the holder: "not sure how yet";
  to be refined). Since 2026-11-13 (`snurra_dropped`):
  a folder is the audio and video under it, by the name's type (a cover,
  a cue sheet or a playlist makes no tile), sorted as people count (2 before 10),
  at most 64, with no more than 4096 files looked at so a drop of a home
  is not a walk of the disk; a link from a browser is its URL. Dropped on
  the full-screen picture -- a window of its own, all of the player
  there is to see -- each a lane of its own, coming in where the
  timeline ends (2026-12-12; the train until then). An embedded tile takes no
  drops: where a host's files come from is the host's. **A file dropped by
  itself is held to the folder's rule** (2026-12-24, the holder: drags
  that should be refused): sound or video by its name, a playlist, or a
  set; any other -- a text file, a picture, a cue sheet -- is left out,
  and a drag bringing nothing else is refused as it comes over, by every
  target (window, tile, deck, playlist). Until then a text file dropped on
  a deck replaced its tune with "snurra cannot play this" (Xvfb,
  2026-12-24). The price: a tune whose name says nothing of what it is
  (no ending) is refused too, as the library never lists one.
- **One bar for a window, tiles dragged by their waveforms** (the holder,
  2026-11-21: "Each player only has one control panel and once a tile is
  connected to it, it becomes a part of that player, with a single top
  bar with all the close minimize buttons etc, we move/drag/drop tiles by
  dragging the waveform tile itself"). A window has one bar on top: what
  it plays -- the tile last touched, and how many tracks -- the controls'
  handle, "decks" (sec 3f), minimise and close (every tile, so the
  window). Its tiles show no title row of their own (the tile still has
  one, shown where it is embedded alone, a deck's or a host's): each is
  named small in its waveform's corner. Held, the bar moves the window --
  a lone tile's as that tile, so it is let go over a player (sec 3d), a
  group's by the window system where it can. A tile is dragged by its
  waveform: pulled out, onto another window, onto a deck view, traded
  with another; so a click on a waveform seeks when let go, not when
  pressed, a press being maybe a drag's start (a Ctrl drag still moves
  the lane along the timeline). This settles "moving a whole joined
  window" above: by its bar. Tested in `a_window_has_one_bar_for_its_tiles`
  (the tiles' rows hidden -- shown, it fails -- the bar naming the tile
  touched, a press not seeking and its release seeking, the handle and
  close) and in Xvfb, a tile of a group pulled out by its waveform
  (`a_tile_dragged_onto_another_window_joins_it`). A tile's own close went
  with its row, so a right-click on a tile offers "Remove" it -- that one
  track -- and, in a group, "Into a window of its own", beside the
  window (`a_tracks_menu_removes_it_from_its_window`; without the entry it
  fails).
- **Above or below, a lane of its own, shown before the drop** (the
  holder, 2026-11-21: "we allow them to be placed above or below in
  separate tracks, the preview should show what is going to happen
  before the drop"). A tile dragged by its waveform over the top or
  bottom third of a tile of its window lands in a new lane above or
  below that tile's, the lanes from there moving down; under the last
  lane, a new last one; over another's middle, a lane below it too
  (2026-12-23: the two traded places until then, the lanes' begins
  staying with the places -- a rule of trains of tunes in order, which in
  lanes moved the track not touched along the timeline). While held, a faint copy of it shows where it would sound --
  across where it is now, at the same moment -- on a line between the
  lanes it would come between; let go, it is there, its lane beginning
  when it came in, and the train it left closing up as when a tile goes.
  A tile alone in its lane gains nothing by a lane beside it. Tested in
  `a_tile_dragged_below_another_is_a_lane_of_its_own` (the copy shown
  and nothing moved while held; let go, a lane of its own, coming in
  where the train had it -- never moved, it fails), and looked at in
  Xvfb. The lane's late begin ("+2:55") is said at the waveform's right
  where its name has the left.
- **Beats and bars along the top** (the holder, 2026-11-21: "We should
  probably also put a timeline at the top, below the top bar with
  beats/bars"): under the bar and over the lanes, a ruler on the lanes'
  own scale -- each tile's span of the timeline where the tile is, so it
  reads true however lay_out_timeline spread them. From the first
  track's beat (its grid at its tempo, from where it comes in, less its
  offset): a tick a beat, a longer one and its number each bar of four,
  bars only where beats would crowd; with no beat known, seconds, said
  as m:ss where there is room. A mark where the window is while it
  plays. It asks what to draw at each paint, so it is never stale, and
  is part of the drawers look's shape (left out, it was cut away and
  looked empty -- seen in Xvfb). Tested in
  `a_ruler_marks_the_bars_on_the_lanes_scale`: a 4 s track at 120 BPM,
  its bars half its width apart, the first where it begins.
- **One picture to a window, mixed through a crossfade** (the holder,
  2026-11-21: "maybe video still goes on top of top bar or below it,
  only one video window, that for now mixes the two videos with an effect
  if they are in transition"). A window shows one tile's picture, on top
  over its bar, the window's width; every other tile's is closed. The
  picture follows what is heard: the first in the timeline that plays and
  has one -- through a train's crossfade the one going out, with the one
  coming in dissolved over it as far as the crossfade has gone (0 where
  it comes in, 1 where the first ends), then, the first ended, the one
  come in. Open or closed as the window last had it, by the bar's
  "video"; the tiles' own picture buttons are the bar's in a window. A
  dissolve is the first effect; others can follow it. Tested in
  `a_window_shows_one_picture_mixed_through_a_crossfade` (two films in a
  train: the first's picture over the bar, the second dissolved in as
  far as 1.00, never two drawers open, then the second's; with no mixing
  it fails) and looked at in Xvfb mid-crossfade. Open as the window last
  had it only where the picture it showed was one heard: the next film's
  picture, found before the first's and closed as a tile with no controls
  opens, once made the first open closed (one run in six). Lanes of a stack
  playing at once show the first lane's, unmixed: a mix is for a
  transition.
- **Started with no file: the music library** (the holder, 2026-11-13:
  started without a file, snurra said it could not play "untitled" and
  played three minutes of silence anyway). It opens a library instead,
  as a DJ program's: the audio and video under the desktop's music folder
  (XDG), or under one chosen with its button and then remembered
  (`library/folder` in `~/.config/snurra/snurra.conf`, only when
  chosen), listed by name and folder in path order as people count,
  narrowed by every word typed. Double-click or Enter plays: a window of
  one tile or none plays it in its place at once, a player's way; one of
  several -- a mix -- takes it at the end of its first lane, paused (an
  assumption: a double-click must not throw a mix away). Dragged, a tune
  carries snurra's own type (`application/x-snurra-files`), not a URI
  list, so a desktop's file manager cannot take it as a copy of the
  file; a snurra window takes it as any drop, and let go over nothing it
  opens as a tile of its own where it was let go. The process goes once
  the library and the window are both closed. Listed on a thread of its
  own, at most 50000 tunes of 200000 files looked at. A folder chosen
  while another is still listed shows only its own: what the stopped
  scan had already handed over, still queued, is let fall by the scan's
  number (found 2026-11-21 under a load of 25, a DJ browser of three
  tunes showing five; `a_folder_chosen_while_another_lists_shows_only_its_own`,
  5 for 3 without the number). **Names, if ever
  tidied for display** (the holder, 2026-11-13): a YouTube ID in a name
  stays -- "if we ever do this kind of cleanup we do not remove youtube
  IDs" -- and no file is renamed. **Fingerprints** (the holder,
  2026-11-14: "snurra should do fingerprinting as well";
  `fingerprint.h`): Chromaprint's, as AcoustID, Picard and beets use --
  made through FFmpeg's own chromaprint muxer, which FFmpeg already links,
  so snurra links nothing new (an FFmpeg without it, as a phone's kit may
  be, gives none). The first 120 s, raw for comparing here and in base64
  as AcoustID takes it, one reading for both. Measured on made tunes:
  snurra's equals the ffmpeg program's own (0.000 of bits apart), an MP3
  of the tune 0.000, another tune 0.412, as chance gives
  (`a_fingerprint_knows_a_tune_however_it_is_encoded`; byte-swapped
  values fail it). **Asking AcoustID** (`snurra_identify`): the
  fingerprint and the tune's whole length, nothing else, sent only when
  asked, to its v2 lookup; the best-scoring recording taken, artists
  joined, its MusicBrainz id kept; AcoustID's refusals in its words.
  Tested against a server of the test's own standing in for it
  (`acoustid_is_asked_and_its_answer_read`; taking the first result in
  place of the best fails it). The client key is registered to a person
  -- the holder's to make; `$SNURRA_ACOUSTID_KEY` or the setting
  `acoustid/key` gives it, and without one nothing is sent. Identify asks
for it where there is none and keeps it in that setting (2026-12-13:
it said "set acoustid/key", which nothing in the program could set, so
a phone could never identify). **Identify**, a button in the
  library and the DJ player's browser: the chosen tunes fingerprinted one
  after another on a thread, AcoustID asked for each, and its name shown
  as a tag's is -- Name and Artist, no file renamed -- and kept beside
  the beat grids (`beats.ini`'s identity group, by the file's size and
  time, a lasting name by itself), so the next listing shows it asking
  nothing. A YouTube ID the file's name carries stays beside the title
  shown, "Night Drive [FYLJdKxTxJ0]" (`snurra_shown_title`, yt-dlp's
  "-ID" and " [ID]"), for tags' titles too (the holder, 2026-11-13).
  Tested end to end against the stand-in
  (`the_library_identifies_a_tune_and_keeps_its_id`; not reading what was
  kept fails it). The button is shown only where fingerprints can be
  made: the Android kit's FFmpeg (6.12.0, both ABIs) has no chromaprint
  muxer, so a phone has no Identify. The suite's settings are its own since: it had read
  and written the person's `~/.config/snurra`. **Finding the
  library's tunes inside a DJ set** cannot go by these: a tune (the holder's
  "Impulse") sped up by 1 % came out 0.247 of bits from itself, 3 % 0.390,
  chance about 0.41 (2026-11-14), since Chromaprint compares pitch bands and
  a DJ's tempo moves them. It goes by landmarks since 2026-12-21
  (#tunes-in-a-set). **A file's own tags are shown**
  (2026-11-13): Name is its title where it has one, beside an Artist
  column -- ID3, Vorbis comments, MP4 and Matroska tags through FFmpeg,
  the container's or else the first stream's (Ogg keeps them there) --
  read on the listing's thread after the list is out, so a large folder
  lists at once and its names come in after; search covers name, artist
  and folder. An untagged file keeps its own name, ID and all; nothing
  is renamed (`the_library_shows_a_files_own_title_and_artist`). **Beat
  grids are kept** (`beats.ini` in the user's cache, ~/.cache/snurra, or
  $SNURRA_CACHE -- the suite sets its own, so a run never touches the
  person's): by path and sound track, good while the file's size and time
  are the same, "no beat" kept too, given at any rate; and only while
  the analysis that kept it is this one's. **Since 2026-12-15 each value
  worked out has its own version** (the holder: "a tiny 16bit version
  next to each type of calculated value, so that when we improve an
  algorithm we invalidate old scans"; "stem separation is another
  calculated value"): a line holds groups, each its letter and version
  -- `t1` tempo, `k1` key, `l1` loudness, `c1` catchiness -- and a
  group of another version is not given, the rest are, the grid marked
  `complete` false so the reading is made again (a deck waits for it, a
  list shows what is good meanwhile, "Find tempos" takes it). The
  voice is `voice/KEY` with `v1`; stems a `.version` file of a few bytes
  beside the stem file; lyrics their LRC's `[re:snurra lyrics 1]`. What
  was kept before carries version 1 of each (the one-number form "a6"
  is read so). Until then one analysis number stood for all, so the
  catchiness meter's arrival (a5 to a6) threw away every grid, those set
  by hand with them. **A grid set by hand** -- twice or half the BPM,
  the beat moved -- **is kept apart** (`hand/KEY`, the file's size and
  time and no version) and laid over every grid given, a new analysis's
  too: a choice, which no improvement of the analysis may undo ("Beats
  Of Burden", a continuous breaks mix read at 81.75 BPM where the holder
  hears 163.5 -- its kick and snare both on the slow beat, half-beats
  of kick between, so no rule from the sound tells one from the other;
  "Twice the BPM" on the BPM's right-click is the answer, now kept).
  The decks' lanes edit it by hand too, dragged, tapped, its one put at
  the playhead (#decks-against-market); its first beat is kept within
  the first bar, the bar's one, not the first beat. A
  file's size or time changed -- its sound or only its tags -- every
  value of it is worked out again. A deck loaded a
  second time has its grid at once (a test kick: 196 ms found, 1 ms
  kept; the 42 minute set took 27 s), and the library's BPM column shows
  what decks have found -- nothing is analysed for the list
  (`a_beat_found_once_is_kept_and_shown`) -- at once, as is a grid set by
  hand (`snurra_scanner::found_elsewhere`, 2026-12-31): until then only a
  list read anew had it, so a phone, which scans nothing unasked, showed no
  tempo of the tune playing. **Waveforms are kept too**
  (2026-11-24), each a file of its own under the cache's `peaks/`, one a
  resolution -- the file's stamp and column count, then the floats, 4 KB
  a track for the overview's 1024 -- good
  while the file's size and time are the same, kept only when read
  whole. Measured on the holder's own use, a three hour `.webm` DJ set
  opened bare: the first open costs 318 s of CPU over three minutes,
  two cores (the waveform's read, decoding the whole of the sound -- 91
  s for FFmpeg alone -- and the beat analysis, decoding it again); a
  second open had cost the waveform's 100 s again, and now costs 17.8 s
  in its first minute, the picture and sound alone
  (`a_files_waveform_is_kept_until_it_changes`; with the kept one never
  read, it fails). Not yet: one decode shared by the first open's two
  readers. **Find tempos**, a button,
  works out the rest -- every tune listed with no BPM kept, one after
  another on a thread of its own, kept as it goes; asked for, never by
  itself, since it holds a core a while and a phone's battery (Traktor
  analyses on import; snurra waits to be asked). A new folder or the
  library closed stops it (`the_library_finds_tempos_only_when_asked`).
  A header clicked sorts by its column, as a DJ's browser does: Name and
  Artist by their words, BPM by number with tunes that have none last
  whichever way, Folder -- the first order -- by path; ties by path.
  **Marks, 2026-12-07** (the holder: "mark played tracks in the
  browser -- small mark, we may need other types of marks too"): a
  track's marks are kinds by word, each with a value, kept by its kept
  key in the person's data, `marks.ini` under `$XDG_DATA_HOME/snurra`
  beside the hot cues, so every snurra process sees what another marked
  (`marks.h`); a reader passes over a kind it does not know, so more
  can join. The first, **played**: a tile marks its track once heard --
  playing, and some of it reaching the mix, so a deck cued in
  headphones with its fader down does not count -- for twenty seconds,
  or half of a shorter one, its value the moment (UTC). The browser
  shows a small dimmed check before the name of a track played within
  the last twelve hours (a night's set; last week's does not hide what
  is still to play), "Played at 21:43" in its tooltip; unmarked rows
  get a blank of the same size, so the names stay in one column. It
  looks at the marks file every two seconds and reads it again when it
  changed. Tested in `a_track_heard_is_marked_played_in_the_browser`
  (the store's set, read and clear; two decks, the one heard marked and
  shown, the one with its fader down not; counting the silent one, or
  never reading the file again, fails it). Assumed, not asked: twenty
  seconds, and twelve hours. **By hand too** (the same day): a
  right-click on the chosen tunes has "Played", checked where all of
  them are, which marks them or clears it -- for a track previewed and
  not played, or played somewhere else (driven through the real menu in
  the same test; with the action not wired, it fails). Not yet: sorting
  by marks, and other kinds.
  **A sign for a film and one for music, 2026-12-16** (the holder: "it is
  impossible to see which file is music and which is video"): before the
  check, a filled frame with a play mark, or a note; by the file's type
  as it is listed, by what it holds once its tags are read -- an .mp4 of
  sound alone is music, as is an .mp3 with a cover.
  **What comes into the folder is listed by itself, the same day** ("have
  to load a dir to detect new music added"): every 15 s while the list is
  in sight, and as its window is come back to, each folder's time of last
  change is looked at on a thread of its own, and those changed are read.
  Looked at, not told: the holder's library is on NFS, where inotify says
  nothing of another machine's files. A file under 20 s old is read again
  next time, being perhaps still written; the whole folder out of reach
  empties nothing. **And the search no longer freezes**: under folders
  (the view in use) the tree was remade for each run of rows a letter
  took out -- 30 s for one letter over 10700 tunes, now under 0.1.
  **A mix opens into its tracks, 2026-12-17** (the holder: "expandable
  into a sublist where we can load that track alone"): a tune with a
  tracklist of two or more -- its chapters, or a cue sheet beside it --
  has a row each under it, in all three views; a search finds the mix by a
  track's name; one double-clicked loads from its start to its end
  (`snurra_media`'s `from_us` and `to_us`, `snurra_node::play_part`); a
  deck's "load", a controller's, the menu's and a drag onto a deck take
  that track too (`SNURRA_PART_MIME`; a drag into a window is the whole mix
  still, whose lanes have no start of their own in a track). Tested in
  `a_mix_opens_into_its_tracks_in_the_browser`.
  **The columns are the person's, 2026-12-16** {#browser-fields} (the
  holder: "we also want the date released and (sounds like) year ... We
  need the browser to have configurable fields ... these and more in the
  catalog view"). A right-click on the header ticks which there are, and
  dragging one moves it, the name always first; kept in their order as
  `library/fields` once touched, and shown then however narrow the list
  is; "The usual columns" goes back to those that fit. New: **released**
  -- the first release's date where the tags tell it from a remaster's --
  **album**, **genre** and **length**, from the tags, searched by and
  sorted by; released is among the usual ones, the others once asked for.
  A length is the one its header gives; a file without one shows none.
  **The year a tune sounds like**, "from a future sound estimation scan"
  (the holder, the same day), a column since 2026-12-17: #sounds-like.
  Tested in `the_browsers_fields_are_the_persons`.
  Tested in `the_browser_says_which_is_a_film`,
  `the_browser_sees_what_comes_and_goes` and
  `a_letter_typed_over_ten_thousand_tunes_is_quick`.
  **The key** (2026-11-13, sec 3e's "not yet"; Traktor shows it, for
  mixing in key): found in the same reading as the beat, so Find tempos
  finds both and `beats.ini` keeps both (an entry kept before keys is
  found again). A chromagram -- 8192-frame blocks end to end, each bin
  from G2 to C7 to its nearest note, a block weighed by its own loudest
  note so a loud chorus does not outvote a quiet verse -- correlated
  with Krumhansl and Kessler's major and minor profiles at all 24
  rotations, snurra's own code like the beat's; none under a fit of 0.45
  (0.5 at first; see below).
  Read at a quarter the rate (a low pass at 3 kHz, every fourth frame
  kept): whole, it doubled an analysis's time, five one-minute signals
  3.0-4.0 s without it and 6.3-7.0 s with it; quartered, 5.0 s.
  Shown as the Camelot wheel's number and letter, then the key's name
  ("8A Am"), in a Key column sorted round the wheel so keys that mix sit
  together, and on a tile beside its tempo with its BPM, both as heard:
  the BPM at the tile's tempo, the key moved by 12 log2 of it, rounded,
  unless key lock holds it (`a_tile_says_its_beat_and_key_as_heard`).
  **What mixes, marked** (2026-12-12, rekordbox's and Mixxx's
  browsers; the holder's "anything that is now standard"): in the deck
  view the browser tints the Key of every tune that mixes with the
  deck heard most (playing, loudest after its fader) -- the same key,
  its relative across (8A, 8B), a step round on the same letter (7A,
  9A), `snurra_keys_mix` -- and the BPM of every tune within 6 % of
  it, or of its half or double; the deck's key as heard, pitched by its
  tempo without key lock or shifted, not the file's. Asked twice a
  second; the tooltip says what it mixes with. Nothing playing, nothing
  marked (`the_browser_marks_what_mixes_with_the_deck_heard`; with the
  file's key in place of the one heard, it fails). The 6 % is a pitch
  fader's usual reach, a guess not yet a setting.
  Measured on chords made in a key, a minute of I IV V I or i iv v i:
  C major, A minor (the same notes as C major), Gb major over a kick and
  Eb minor all found, fit 0.905 to 0.974; white noise and a bare kick
  none, 0.27 and 0.33 (`a_key_is_found`, `the_library_shows_each_tunes_key`).
  The chromagram began at C2 at first, and a bare kick read as Db minor:
  its 55 Hz leaks into C2's bins, and a block of kick alone, weighed by
  its loudest note, voted for it in full. Minor keys given the major
  profile fail the test. A lone held pitch is given its major key -- a
  440 Hz tone fits A major at 0.68.
  **On real music, against Mixxx** (2026-11-13): the 48 of the holder's
  tracks Mixxx has analysed for key (its library read, read-only; the
  files on the holder's NAS), through `snurra_find_beats`. Mixxx is a
  second detector, not the truth, so these are agreements. Tempo: of
  the 40 Mixxx gave one, 33 within 0.5 BPM, and 5 at two thirds of it
  -- 132 as 88 twice, 138 as 92 twice, 136 as 90.8: a pulse every beat
  and a half taken for the beat. Hence the dotted check in `grid_of`:
  folded in the body at two thirds of the period, a true beat has a
  kick on its line every cycle, where at the period the kicks fall on
  three lines in turn, so the stronger a cycle is the beat; all five
  then agree and no other track moved, 38 of 40
  (`a_dotted_rhythm_is_not_taken_for_the_beat`, an open hat every beat
  and a half over a kick at 132, read 88.00 before it). The two left,
  Mixxx 71.3 and 90 against snurra 95 and 120, are four to three and
  undecided. Key: 6 the same, 5 its relative, 7 a step round the wheel
  -- 18 of the 36 given, half, mix with Mixxx's -- 8 the same tonic in
  the other mode, 10 other, and 12 given none, the fit on real music
  lower (median 0.647, least 0.266) than on made chords. So the key is
  weaker than the tempo, the other mode the likeliest miss. The fit did
  not foretell agreement: the 12 under 0.5, given their best key all
  the same, agreed with Mixxx as often as the 36 over it (6 of 12, 18
  of 36). So the bar is 0.45: what has no key must stay under it, and
  the measured ones do with 0.05 to spare -- noise 0.27, a kick with a
  click 0.33, a bare 55 Hz kick 0.40 (a pitched note, an A, which is why
  a bar can only be a margin here) -- and 43 of the 48 have a key. 0.38
  was tried first and gave the bare kick one. Better profiles
  for electronic music (Faraldo's) are the next thing to try, measured
  the same way.
  **A key or its relative, 2026-12-24** {#key-relative}: the bench
  (#bench) read every minor key's i VI III VII (Am F C G) as its
  relative major. Those are the major's vi IV I V begun on vi: the same
  chords, as long each, round and round, so the notes summed over the
  track are the same exactly, and Krumhansl's profiles give the major
  (fit 0.15 to 0.18 over the minor). No profile can tell them apart;
  only where the harmony starts and ends can. So the triad the harmony
  opens with and the one it closes on -- the best of the 24 triads over
  the first and last 1.5 s of blocks a triad fits at 0.6 or more, so a
  drum intro, a silence or a fade is passed over -- each vote, and where
  the relative has more votes than the key found and fits within 0.25
  of it, it is the key (`key_heard`, by likelihood since #key-net); 0.12
  left four of the 24 wrong. Within a track a part never moves to its relative
  (`key_parts_of`): a few bars cannot tell the two apart either, and
  without that every bar of Am F C G would have moved back to C. The
  bench's pieces all open on their tonic, which is the cue, so 100 % on
  them shows the rule works, not how often real tunes open on theirs;
  on the holder's tracks against Mixxx, below (#bench), is the
  measurement that does. The bass's notes are taken since (#key-bass);
  not tried yet: the leading tone, which tells the two apart in a
  harmonic minor; and the glance, which hears neither end and keeps the
  profiles' choice.
  `KEY_VERSION` 3 and the scans' full key version 3: every key is found
  again.
  **The key on real music, 2026-12-24** {#key-bass}: the bench's made
  chords all read right, the holder's music did not -- 8 of 48 the same
  as Mixxx's. Measured on 87 tracks: the 61 whose files state a key in
  their tags (TKEY or initialkey, there when the files came: a
  production library's 23, an album of Mitch Murder's 12, Sebastien
  Leger's releases and a few more; Open Key and Camelot read as keys),
  55 of them different tunes, and the 48 Mixxx
  keyed -- 22 of which are those tags, Mixxx having read them in, so
  only 26 are Mixxx's own detector, and on those it and every
  configuration tried here mostly disagree (it says C# major for 9 of
  the 26). No file names a key. The tags are the better witness; both
  are given, with the files read through, nothing written to them
  (`the_tempos_and_keys_of_files_named`, a list of path, BPM and key).
  The cause, from a dump of each track's spectrum at a third of a
  semitone, judged offline: the summed notes lean to the fifth and to
  the other mode, which neither profile nor weighting above the bass can
  undo; the bass line's root can. Offline, of the 55 (the snurra of
  before at 19): Krumhansl's profile 23, Temperley's 20, Sha'ath's 20,
  Faraldo's EDMA 26, EDMM 27, bgate 26, braw 29 (Faraldo 2016 and 2017,
  Essentia's); the bass's notes (E1 to E3) added to braw's 28 to 32 and
  to every other profile's +4 to +8; the harmonic part (median-filter
  HPSS) +2 to +4 over that; a tuning estimate (the third of a semitone
  the energy is at) nothing; log compression, spectral whitening, a
  median over blocks, the notes from 55 Hz or to C6, overtones folded
  into the profiles (0.3 to 0.7 a harmonic) or out of the spectrum, and
  percussive frames weighed down, each nothing or worse; the key a
  stretch at a time and voted, nothing. The figures move by 3 either way
  with the bass's range alone, so only what moved more than that across
  profiles was taken. **Kept**, in `chroma_t`: Faraldo's braw profile;
  the bass held, a resonator a semitone E1 to D#3 on what is brought to
  1.5 kHz, a note counted as its least over 0.7 s times its least over
  its most -- an FFT of the bass read the made kick, a 55 Hz sine, as A
  and turned C major's I IV V I to A minor, where a kick is at its least
  a tenth of its most -- and only as far as it is not under the block's
  RMS over those 0.7 s; the harmonic part of each block, nine frames of
  2048 a quarter-block apart and nine bins, two frames to an FFT, the
  block's own notes its last frame's. A bare 55 Hz kick with no click
  (embed's `the_library_shows_each_tunes_key`) then read G minor at fit
  0.50 from its skirt above G2: the upper notes count in full only from
  1 % of the block's RMS, and where the loudest note's evidence is under
  0.25 a sounding block -- that kick 0.10, the bench's chords 0.64 to
  1.0, a drum loop's clicks 0.49, the holder's tracks 0.59 and over --
  there is no key (`KEY_STRENGTH`). The ends and the parts take the same
  evidence (`key_blocks`); catchiness keeps the plain notes. The cost:
  the tempo and key of a track take some 30 % more processor (6.5 s
  against 5.0 for a five-minute track on the loaded ml350), the median
  filter most of it.
  The relative's margin (#key-relative) had to widen to 0.36 for the
  bench's i VI III VII; one tagged track sits on that line (Mitch
  Murder's "Race Day", F), read Dm with the wider margin and F again
  once the block's notes came from the paired FFT, a rounding apart.
  The two gates left every real track's key as it was. Measured with
  the code as kept, of the 55 tagged: 28 the same (19 before), 2 its
  relative, 13 a fifth off, 3 the other mode, 7 other, 2 none (MIREX
  65 %, 47 % before; the same, relative or a fifth -- what mixes -- 43,
  32 before); of Mixxx's 48, 18 the same (8 before); of Mixxx's own 26,
  5 (2). Bass weight 0.7 or 1.5,
  Q 24, 1.0 s held all came within one of each other: 1.0, 16, 0.7 s
  kept. Without the harmonic part 2 fewer; without the bass, braw alone
  6 fewer. Still under the published 70 % of rekordbox and
  Serato and Mixed In Key's 86 % on their own test set (#bench), and the
  fifth is now the miss most often. Not tried: a profile learned from
  these tags (too few, and the same ones would judge it), key-strength
  templates by chord, a model (since tried and kept, #key-net).
  `KEY_VERSION` 4, the scans' key full 4
  and quick 2: every key is found again.
  **Tried and not kept, 2026-12-25**, on the same 55 tagged tunes, each
  track's evidence (harmonic notes and bass a block, its grid) dumped
  from the code as kept and judged offline -- the kept code at 28 the
  same, 13 a fifth off (9 of them a fifth above the tag), MIREX 64.9 %.
  **Chords** a beat (24 triads and their sevenths against the harmonic
  notes and 0.3 to 1.0 of the bass), the key by each chord's degree in
  it and its V-I and IV-I moves: 18 to 20, worse -- on real music the
  best-fitting triad is as often the other mode of the same root; the
  share of beats on the tonic's triad alone, 23. **The tonic where a bar
  begins** (the bar's first beat where the bass's notes change most;
  or every beat; or every eighth bar's), its bass added to the fit at
  0.05 to 0.3: 27 to 29. **Profiles learned** from the tags, leave one
  out (14 major, 41 minor; the harmonic notes and the bass each their
  own, with or without braw beside): 25 to 29, MIREX 63.5 to 67.5 %; and
  29 learned on all 55 and judged on them, so the notes summed over a
  track cannot say more whatever the profile. A **learned chord
  histogram** (the beats' triads, soft, seen from each tonic, leave one
  out): alone 25 to 27, with a fifth off 5 to 6 times but other keys 13
  to 14; beside the profile 26 to 28. All of these together, weighed by
  what the other 54 tunes chose each time (nested, so honest): 31,
  MIREX 68.5 % -- three tunes, within what chance moves on 55, from a
  table learned of the tunes that judge it and a bar guessed; not kept.
  What the fifth misses show: the one note telling the two keys apart
  (C against C# for E minor against B minor) mostly sounds for
  snurra's key, the tagged minor keys being played with a raised sixth
  (dorian), which a profile reads as the minor a fifth above. What
  would tell them is how far the tonic is home, by the ear's measure,
  which neither the notes summed nor the chords a beat have shown here;
  a larger tagged set first, since these 55 cannot tell 3 tunes from
  chance.
  **The key by a network, 2026-12-31** {#key-net}: every hand-made rule
  and table stopped near half of real tunes right (#key-bass), and tables
  taught on 510 tagged tunes gave +2 +-1. A model that hears the spectrum
  over time gains where they did not: `snurra_key_ear` (key_net.h),
  29,000 weights in 105 KB of source, taught by `tool/key_train.py`.
  **What it hears**: a third of a semitone from E1 up six octaves, an
  8192-point window on the 12 kHz the key step works at, three frames a
  second, in dB, nothing further than 60 under its frame's loudest.
  **Its shape makes the pitch no matter**: two sums over a note and its
  neighbours, slid along all 72 notes, then the octaves laid together and
  two sums round the twelve; so a tune taught in one key is known in all,
  and 511 tunes go a long way. Each 5.5 s is answered by itself and
  weighed by how much it tells.
  **Taught** on the holder's 511 tunes that state a key, no other labels:
  eight networks by the tags, whose answers for 8,839 untagged tunes of
  the same collection teach four more, with the tags and 960 made pieces
  (chords the tool renders) among them, and those four the last four. The
  one kept is the first of them, not the best.
  **Judged**, exactly right and MIREX's score, against the detector it
  replaces on the same tunes:

  | | before | after | gained |
  |---|---|---|---|
  | 511 tagged, a fifth of the artists and albums held back at a time, two splits: the network alone | 49.1 %, 58.7 | 56.9 %, 66.2 | +7.8 +-2.1, +7.5 +-1.7 |
  | ... with the rules round it, as built | 49.1 %, 58.7 | 54.2 %, 63.0 | +5.1 +-1.9, +4.3 +-1.4 |
  | GiantSteps' 604 previews, keyed by ear, none taught on: the network alone | 53.0 %, 63.2 | 65.4 %, 72.6 | +12.4 +-1.7, +9.4 +-1.3 |
  | ... as built, the program's own code from the files | 53.0 %, 63.2 | 63.4 %, 70.1 | +10.4 +-1.6, +6.9 +-1.2 |

  The errors on the tags are over 293 artists and albums, not tunes; as
  built is there reckoned from the folds' answers and the program's own
  readings, the ends' for 464 of the 511. **The tags are a ceiling there**: they are mostly other programs'
  answers (207 in Open Key, 195 in Camelot), and networks taught on 1,129
  other previews keyed by musicians agree with them no better, 56 %. The
  network's shape and the two bars below were chosen on the same tags, so
  those rows flatter a little; GiantSteps was looked at for every recipe
  and chose none.
  **What stays of the old**: the profile says whether there is a key at
  all (`KEY_FIT`), or the network does where it is 0.6 sure (`KEY_SURE`:
  a bare kick is A minor to it by 0.4 to 0.5, a drum loop by up to 0.52,
  noise nothing over 0.07). It costs two points of exactly right and
  keeps a drum loop from being given a key. The profile also says how tonal a
  tune is (`key_fit`) and where the key moves within it (`key_parts_of`),
  its reading of the whole there taken as the network's key under another
  name. The ends still choose between a key and its relative
  (#key-relative), where the relative is 0.15 as likely: the bench's
  i VI III VII is heard as its relative major, its own at 0.19 of that
  and up. On real tunes that mends fewer than it breaks: 5 and 10, then 5
  and 7, on the tagged in two splits, 5 and 10 on the previews, so some
  0.7 points. It is there for such loops, which nothing else tells apart;
  what would tell when to believe the ends is open.
  **The cost**: 0.44 s of processor more on the 1.6 the key step takes of
  five minutes of sound on the ml350, 0.33 the transforms and 0.12 the
  network. `KEY_VERSION` 5, the scans' key full 5 and quick 3: every key
  is found again.
  **Tried and not kept**: the profile's fit added to the network's answer
  (0.5 to 2.7 points fewer on GiantSteps); a shorter window beside the
  long one, sums over three frames, half as many and twice as many
  channels, all within the error; the second round of teaching gave
  nothing beyond it either. Four or six networks asked together gave a
  point or less, for their weight in source.
  **Not shipped, the holder's to decide**: weights taught on others'
  labels. GiantSteps-MTG's (its repository states no licence, and the
  audio is Beatport's previews) alone gave 66.6 % on GiantSteps, with the
  tags 65.2, against 65.4 without: no gain to speak of. GiantSteps+'s
  labels are CC BY-SA 4.0; Isophonics' page states no terms.
  **And the followers keep to it** (the same day): a follower holds the
  bars about it to the profiles (`key_at`), and where the profile calls the
  whole track another key than the network it would have played over the
  better key throughout. So the profile's name for the whole is kept beside
  the key (`key_profile`, in the scan's `profile` too), and bars in it are in
  the track's own.
  **Not measured**: a phone's time.
- **Dark where the desktop is** (the holder, 2026-11-13: the players
  are light on a dark TDE desktop that has no light/dark status;
  now qtkit's `qtkit_follow_desktop`, `qtkit/`). Asked in this order, the
  first that answers: `$SNURRA_THEME`; Qt's own colour scheme; the file
  a desktop with no status writes -- TDE's and KDE 3's `kdeglobals`
  ([General] windowBackground against windowForeground, `0,42,78` and
  `220,220,220` here), LXQt's `lxqt.conf` ([Palette] window_color
  against window_text_color), the running session's first; then the
  palette Qt was given. Not the sources' rank: the palette always
  answers, light where Qt is not integrated, so asked earlier it would
  hide the file. The scheme's name is never read (it says nothing in
  most), and the desktop's hue is not taken: dark means snurra's own dark
  scheme, in Fusion, its accents chosen against its own ground (since
  2026-11-23 qtkit's, sec 3: the same order, the portal added). Unknown
  leaves Qt's default -- a wrong dark is unreadable, a wrong light only
  plain. The player only; a host embedding the library keeps its own --
  so the tile draws from roles every palette gives the same sense: what
  of the waveform is still to come is two fifths of the way from the
  window to its text, not `Mid`, which snurra's dark made lighter than
  the ground and a host's (hydra's, qtkit's) makes darker, where it all
  but vanished (2026-11-23,
  `the_waveform_to_come_shows_on_a_hosts_dark_palette`; in `Mid` it
  fails).
  Not done: the freedesktop portal (Qt DBus is not linked; TDE has none),
  and Plasma 5/6's own kdeglobals keys, not readable on this machine.
- **The snap gesture between processes:** on X11 a tile can find the
  others' windows and snap edge to edge as it is moved; on Wayland a
  program cannot learn other windows' positions, so the gesture there
  is dragging one tile onto another -- a drag and drop, which Wayland
  carries between programs -- and the merged window is arranged inside.
  **And let go over the other window** (the holder, 2026-12-12: a
  window dragged "onto the end of the player" mostly did not join): on
  X11 only the edges counted -- the dragged window's left within 24 px
  of the player's right -- so a window let go with the pointer over the
  player's last track, its left edge well inside, joined nothing. Now
  the pointer over a player joins it wherever the edges are, its train
  or its stack by the nearer edge, as Wayland's drop already did; the
  marker shows it before the release (`snurra_find_snap`'s pointer).
  Measured under Xvfb with twin: 0 of 3 before, 6 of 6 after; tested in
  `a_window_let_go_over_the_end_of_a_player_joins_it`. It joins as a lane of its
  own, not on the player's row (the same day, sec 3b, files dropped).
  **And only so, since 2026-12-23** (the holder: "There are still so many
  bugs with dragging and dropping, I mean even the old code is still
  there that should have been deleted"): an edge near another's, the
  pointer not over it, joined it still -- by the right edge at the
  timeline's end, by the bottom at its start, with the marker drawing the
  two windows side by side, as trains and stacks were before every track
  was a lane -- so one drag had two answers, one shown and one not. The
  edges join nothing now: a window moved near another is a window moved;
  let go over a player, it joins where that player showed it would
  (`player_under`, preview_join). `snurra_find_snap` and its test are
  gone, and the marker shows only where a track pulled out opens.
- **Why not one process from the start:** a tile that crashes on a bad
  file takes only itself down, a lone tile stays a small program, and
  the merge is needed only where mixing begins.

**Above the file: what each platform allows.**

- **Embedded** (BeerSSH's file panel, fuzzypickles): exact -- the host
  knows the item's rectangle and gives it.
- **Launched from a file manager on X11** (TDE's Konqueror, and others):
  a file manager tells the program it starts nothing about where the
  file's icon is, but the pointer is on it at the double-click, so the
  tile opens at the pointer, clamped to the screen. A good heuristic, not
  a guarantee (Enter on a selected file opens it wherever the pointer is).
- **Wayland:** a program can neither place its own window nor read the
  pointer outside it; the compositor places the tile. Above-the-file is
  out of reach there short of a protocol the compositors do not offer.



**What the shapes mean:**

- **A train** (side by side) is a sequence on one timeline: each tile's
  end overlaps the next's start, and the overlap is the crossfade. This
  is a DJ mix, and Mixxx's engine shape (sec 3a) plays it: two decks and
  a crossfader, scheduled.
- **A stack** (one below another) is multitrack: tiles play at once, each
  a lane, each with its own level -- an arranger, not a DJ. Settled with
  step 4 (2026-11-12), from the aims: the rows of a window are its lanes
  on **one timeline**, each lane a train along it, so a window's grid is
  both shapes at once. **The transport is the group's**: play, pause or
  seek on any tile moves every lane, to the time that tile's place
  names on the timeline, and the lanes are started on one moment of the
  shared clock -- in step to the frame however their readers fare. A
  lane's level is its tiles' levels. So two tiles of one row no longer
  play at the same time: a row is a sequence, and what plays at once is
  stacked. A merge does not realign what is playing -- it is heard as
  nothing (above) -- so lanes merged while playing run apart until the
  group is next played or sought. **A lane may start later than the
  timeline** (the holder, 2026-11-13: "lanes may start later, snap drags
  to beats"): its begin is kept by its first tile (`lane_start_us`,
  carried by a handover) and said on that tile's waveform as `+m:ss.s`.
  It is set by dragging any of the lane's waveforms with Ctrl -- Ctrl,
  since it is already the key that moves a track in time (the nudge),
  and the waveform, since that is the track to move -- never before the
  timeline's start. **It moves with the pointer as it is dragged**
  (2026-12-23; the holder: "when dragging tracks against each other it
  doesn't show anything while dragging"): until then the window was laid
  out again only at the release, since the drag was measured on the
  waveform the layout would move under it; now it is measured on the
  screen and turned into time by the timeline's own scale (the tile's
  width over the time it spans), so the lane, snapping to beats, is where
  the pointer has it at each step, the window's size left till the
  release (`a_lane_moves_with_the_pointer_as_it_is_dragged`; laid out
  only at the release, it fails). **At the scale it began at**
  (2026-12-24, from an evaluation: a train's head Ctrl-dragged "makes the
  next tile jump"): fitted to the window at every step, a head dragged
  later made the timeline longer and every tile narrower as it went, so
  the head kept with the pointer at a fraction of its pace and its
  train's next tile -- its time following the head's exactly -- crept
  along behind it, narrowing (Xvfb: the next tile stood still while the
  head closed up on it). The timeline is now laid out as much wider or
  narrower as it grew or shrank, its scale held from the drag's start
  (`hold_scale`), the end past the window's edge until the release
  widens the window to what it was laid out at, so the release moves
  nothing either; a window whose width a person set keeps it, and the
  timeline is fitted to it again at the release. And **the timeline
  starts at the set's start**, 0, where no lane begins there: it began
  with the earliest lane, so a head dragged past the lane under it stood
  still while every other lane moved the other way. That lead is a span
  of the ruler's and of `time_at_x` too
  (`a_trains_head_dragged_takes_the_train_with_it`: without the held
  scale B moves 11 px for A's 22 at a 40 px drag; without the start at
  0, A moves 3 px for 20). Played from before it, the lane waits, its first
  tile started for the moment on the shared clock that its begin
  names (a start to come, as a train's next tile's); paused, it holds at
  its start. Released while the group plays, the group is started
  again where it was, so the move is heard at once -- a gap of the
  output's latency, as a seek. A lane's first tile closed or pulled
  out leaves its begin to the next, so the lane keeps it and its train
  closes up behind, as one beginning at zero does. Not yet: a tile put
  in front of a lane's first (no gesture does that today) would take
  over with no begin of its own.
- **Beat-snapping:** a train's overlap snaps to the two grids (step 6),
  and a lane dragged later snaps so its first beat, at its tempo and
  offset, lands on the nearest beat of the tile another lane plays at
  that moment -- the first lane, in row order, with a beat there; by
  less than half a beat, and not at all where either has no grid. Shift
  held while dragging, it goes where it is put -- the one modifier left,
  Ctrl being the drag's own (an assumption, 2026-11-13: not checked
  against an editor's convention). **A train's later tile, Ctrl-dragged,
  moves where it comes in** (the holder, 2026-11-18: "they need to snap
  to beats when connecting"): later is a shorter crossing of the tile
  before, earlier a longer, its first beat moved onto the nearest beat of
  the one before (`snurra_overlap_on_beat`, by a beat, not bars: the hand
  chose the bar), Shift where it is put. Kept on the tile as
  `overlap_us`, carried by a handover; the train and every seek count
  with it. A lane's first tile, dragged so, still moves the lane.
- **Envelopes:** a level curve per tile, drawn on it; the crossfade of a
  train is two of them. Settled with step 5 (2026-11-12): points of
  (time into the track, gain 0 to 1), straight lines in amplitude
  between them, holding before the first and after the last --
  Audacity's envelope, the older and plainer of the editors weighed
  (Ardour's gain line is the same shape in dB). In the track's own time,
  so a curve goes with its track through seeks, handovers and trains.
  Edited only from the controls (sec 3c): an envelope button turns the
  waveform from seeking to editing, where a press adds a point or takes
  the one under it, a drag moves it between its neighbours, and a drag
  out of the waveform removes it -- Audacity's envelope tool again.
  A train's crossfade stays the deck's equal-power fade (the holder,
  2026-11-13: "keep equal-power, show the crossfade as curves"), drawn
  on its two tiles: the quarter circle the deck plays, falling over the
  one's last overlap and rising over the next one's first, what it takes
  away shaded -- the same overlap the train plays, refreshed with the
  trains' tick. Shown, not edited: the user's envelope is the curve to
  edit, and multiplies with it.
  **Fades and crossfades by hand, between lanes** (2026-12-23; the holder:
  "No way to do envelopes and crossfades" -- the "~" toggle by the time
  was all there was, and not found, and since 12-12 files go to lanes
  rather than a train, whose crossfade was the only one): every track of
  a window has a handle at each top corner, as an audio editor's clip
  has, pulled in to fade in from silence or out to it -- the envelope's
  own points, a quarter sine over five, so heard, kept and handed over
  as any envelope is; the cursor says a handle is there. A fade in pulled
  where another lane sounds -- the first in row order -- fades that one
  out over the same stretch of the timeline, at its own tempo, and holds
  it down after; pushed back to nothing, it has its level again from
  there. Tested in
  `a_fade_handle_fades_a_lane_and_crosses_the_one_under_it` (the window's
  crossing taken away, it fails at the lane under it). The lane it
  crosses is the nearest above that sounds there, else the nearest below
  -- not the top lane, which a fade on the fifth of six took twenty seconds
  of -- and a lane moved, or its fade, crosses again where it now is, the
  lane crossed before given its level back from there (the evaluation of
  2026-12-23: a Ctrl-drag left a gap in the mix;
  `a_crossfade_takes_the_nearest_lane_and_moves_with_its_own`, failing
  without). **The other half a handle of its own** (2026-12-28, the
  register's (3)): a diamond at the top of the lane crossed, where its fall
  reaches silence, pulled along to fall over longer or shorter than the
  fade in -- a long blend out under a short cut in, as a mixer's two
  faders are each a hand's -- by a mouse or a finger. It still begins
  where the fade in does; no shorter than 10 ms, nor past the track's
  end. Kept with the crossing (`crossing_t::out_us`, -1 following the fade
  in), so the fade in moved keeps it while it crosses the same track, and
  crossing another it follows the fade in again; undone as every edit is.
  Rejected: a second square like the fades' (read as the track's own fade
  out, which it is not), and moving the fall's start (where the other
  comes in is the crossing's one place)
  (`a_crossfades_other_half_has_a_handle_of_its_own`, by a mouse and a
  finger; with the length not kept, the handle's pull is lost and the
  track falls over the fade in's five seconds again).
  **The ruler's bars** come from the first track
  with beats, not the top one: a beatless track put on top took them from
  every lane. **Pulled out**, a track's panel stays out on another track of
  the window it left, which had none at all; and alone in its own window it
  begins at that timeline's start, not at the "+0:43.0" it came in at
  (`a_track_pulled_out_leaves_the_panel_and_starts_at_its_start`). **A
  track playing as it joins keeps its tempo**, as it keeps its lane: matched
  then, it would be heard to change speed; one paused takes the tempo of
  the lane it comes in on, and sync matches a playing one by hand.
  **A strip at each lane's left** (2026-12-24, from an evaluation of the
  arrangement: a mix of lanes had no way to hear one alone, or take one
  out, short of each track's own level): the lane's first track's name,
  mute (M), solo (S) and a small level over each track's own -- the
  channel head of an arranger's track, Audacity's track panel and
  Ardour's. Solo silences every lane not soloed; mute silences its lane
  whatever; the level scales it. Applied through each deck's mix, the
  gain past its own level that is a crossfader's side on the decks and
  nothing else in a player's window (a window following the decks keeps
  every mix at 0, as before). Kept, as the lane's begin is, by its first
  track (`lane_level`, `lane_muted`, `lane_solo` in `tile_state.h`), so
  a handover carries it, a set file keeps what was set and nothing else,
  the next track takes it when the first goes, and a render hears it as
  the window does (`snurra_lane_gain`, in the timeline's source too). A
  track taken out of a train into a lane of its own starts as it comes; a
  lone track pulled out into its own window too -- its strip there would
  not be shown -- and so does every track that joins a window as a lane of
  its own (the review of 2026-12-24: one muted on a deck view, or left
  out by a solo there, came in silent and was rendered so). The state on
  the wire is the longer for it, so a handover between this build and an
  older one fails, as it did when the stems' levels were added: both
  sides of a handover are one build. **Outside the timeline**: a column of its own at the
  window's left, beside the ruler as beside the lanes, each strip placed
  where its lane's tracks landed once the grid has laid them
  (`snurra_lanes_layout`), so the columns, the ruler and every drag still
  measure time by the tracks alone. Shown from two lanes, or while one
  lane is not as it came, so a lane muted never goes silent out of
  sight; a lone track has its own level and nothing to be heard alone
  against. A lane shown coming (a preview, above) counts, so the column
  is in the preview as it will be after the drop; and the column grows
  the window to the left by its width, the lanes and the window's right
  edge kept where they are on the screen (moved only, a window let go
  over a player's end found the end gone from under it); under a drag
  and drop the window is not moved, and grows to the right -- the window
  system finds a drop's target by where it is, and one moved and reshaped
  under the pointer lost the drag, and on Wayland a window cannot place
  itself --
  else, as a track was dragged over a lone one, the lanes jumped right
  under the hand by the column's width and the time pointed at with them
  (the evaluation's own run: a drop read 60 s, the end, over the column;
  over the column a drop now reads where the timeline shows from). A
  width the person chose stays, the lanes giving the room. The column
  going puts the window back where it stood before it came, as wide:
  with only the move given back, a preview given up left the window
  further right at each one (not the column's width taken off either --
  its coming may have been met from room the window had, or at the
  screen's edge, where it cannot grow left). **At the screen's left
  edge**, a window dragged over it shown coming, the column stands past
  the edge for as long as the preview does, the lanes kept under the
  pointer (`keep_on_screen` let it, by the column's width, and nothing
  else); taken or given up, the window is on the screen again, the column
  in sight -- the lanes then move right by it, nothing pointed at any
  more (2026-12-24: brought back onto the screen at once, its lanes moved
  right under the pointer and the time pointed at with them;
  `at_the_screens_left_edge_the_strips_leave_the_lanes_where_they_are`,
  failing without). Rejected: growing right there, as under a drag and
  drop -- it keeps the column in sight but moves the lanes under the
  hand all the same, which was the fault; and not showing the column in
  the preview there, which the drop would then change. A window
  manager that will not place a window past the edge leaves it as it
  was. Tested in `a_lanes_strip_mutes_solos_and_levels_it` (with the
  mixes not applied, it fails). **On the decks** (sec 3f), a player
  opened onto them takes its lanes' strips too: each conducted deck's mix
  is its crossfader side times its track's lane gain
  (`snurra_lane_gains` over the score's tracks), set as the deck takes
  the track and again when the window following the decks moves a strip
  -- a CHANGE now carries a strip moved (`follow_changed`), and the decks
  keep it in the player's tracks, so a render and a fold have it. The mix
  and not the fader: the rides read the deck's fader against the track's
  level to tell a hand on it, and a lane muted is no hand. Tested in
  `the_decks_take_the_lanes_strips_of_the_player_they_play` (without the
  lane gain in the mix, the muted lane's deck sounds).
  **Zoomed and scrolled inside the window** (2026-12-24, the same
  evaluation: a long set's beats a pixel apart, and no way to look
  closer): Ctrl and the wheel over the lanes or the ruler zoom the
  timeline about the pointer, a notch a quarter, the time under it kept
  under it -- read from the tracks where they are before and after, since
  a short track's least width bends the scale; the wheel, or Shift and
  the wheel, then scrolls it, a tenth of the room a notch, down or right
  later, and a scroll bar under the lanes shows where. The window keeps
  its width; Ctrl+1, Ctrl+3 and Ctrl+F zoom in, out and fit, Audacity's
  keys, and a double-click on the ruler fits it too. Fitted, the plain
  wheel is left to what is under it. No narrower than fitted, no closer
  than some 400 pixels a second -- held to as the tracks change, so a
  long track taken out does not leave the short one far closer than
  that; fitted again when the window empties and when a set is opened.
  The timeline's end, where a library play or a drop at the right edge
  comes in, is read from the tracks, not the window's right edge, which
  zoomed is somewhere inside it. Plain f and z are still mplayer's (full
  screen, the subtitles' delay); only with Ctrl are they the timeline's. Done by the lanes' own layout
  (`snurra_lanes_layout`) laying the grid out `zoom` times as wide as its
  room, `scroll` pixels of it left of the room: the tracks stay the
  window's own children where they are, so every place on them -- a
  Ctrl-drag's scale (the tile's width over its time), a fade handle, a
  drop's `time_at_x`, the phantom lane of a preview -- is measured as it
  was, at the zoom, and lands where it is shown; the ruler draws on the
  tracks' places and follows. What is outside the room is cut away by
  the window's edge, by the strips' column (raised over the tracks, an
  opaque column of its own) and the window's margins beside the lanes
  (covered while zoomed: a sliver of every track showed there), and in
  the drawers look by the shape. A grid given a place left of its
  widget's edge puts nothing further left than that edge, narrowing it,
  so the grid is laid out from the room's left and its widgets then
  moved along by the scroll. The
  panel and the master's drawer went out of the grid, under the lanes in
  a column of their own, so they stay the window's width at any zoom (a
  QScrollArea was weighed and left: the tracks in a widget of its own
  would have moved every place the window and its tests read off them).
  Tested in `the_timeline_zooms_about_the_pointer_and_scrolls` (with the
  grid laid out at the room's width whatever the zoom, it fails). A lane
  let go after a drag while zoomed keeps the drag's scale by the zoom --
  the width held over the room -- and not by widening the window, as a
  drag fitted does: the held width at a zoom is past the room by design,
  and taken for overflow it grew the window by all of it (555 px of room
  at 1.95 times, 1082 held: 527 px wider), every lane moving under the
  hand at the release; it failed here every time, and passed on the NAS
  (2026-12-24).
  **Undo and redo** (2026-12-24, the same evaluation: a lane dragged
  wrong could only be dragged back by eye): Ctrl+Z takes back a lane
  moved along the timeline, a train's crossing moved, a fade by its
  handle -- with the crossing it made on the lane under it -- and a track
  taken into a lane of its own; Ctrl+Shift+Z, or Ctrl+Y, puts it back,
  and an edit after an undo leaves nothing to redo (Audacity's and every
  editor's). Each step is the arrangement as it stood when the hand
  pressed, before anything moved -- every track's lane and place, begin,
  crossing, envelope and strip, and the crossfades between lanes -- a
  hundred kept; restored, the group is started again where it is if it
  plays, as a lane let go is. A press that changed nothing keeps nothing.
  Not undone: the strips' mute, solo and level (a performance, not an
  edit) -- each lane keeps its own, except where a step makes another
  track a lane's first, which takes the strip it had as first then -- the
  keys' nudges and tempo, and a track come or gone. **No step goes back
  across tracks come or gone**: the stacks are emptied when a track comes
  or goes, a set is opened or the decks are followed, and a step is
  restored only over the very tracks it was taken of (the review of
  2026-12-24: old places restored beside a track added since put two in
  one cell of the grid; renumbering them instead would guess an
  arrangement nobody had made, so the steps are dropped). Tested in
  `a_lanes_move_a_fade_and_a_lane_change_undo_and_redo` (with nothing
  kept, it fails at the first undo).
  **The set's own clock** (2026-12-24, the same evaluation: no clock
  said where the set was, and play seemed to run past the last lane's
  end): at the ruler's right, "1:23 / 4:56", the group's time and the
  set's length -- from 0 to the last lane's end (`set_end`) -- where the
  window has more than one track; one track's panel says as much. The
  ruler's marker and this clock are one time (`ruler_now`). The group
  already stopped at the last lane's end, every track stopping at its
  own, and played again from the start with -loop plays left (`run_trains`,
  `loop_plays_again_from_the_start`); what ran on was the clock: ended,
  the marker went back to where the track last touched had stopped, a
  train's last one at 8.6 s of a set ending at 11 (Xvfb). Ended, the
  set's time now stands at its end, and play from there starts it again
  from 0 (`play_group`, as before). An overrun of the group past the end
  was not seen, on Xvfb or offscreen, and nothing is added for it
  (`the_set_has_a_clock_and_stands_at_its_end`).
  **The window looked at on Xvfb, against the arrangers** (2026-12-24,
  the holder: "compare with the foremost DJ software ... snurra should
  exceed them in every metric"; a look at 1600x900 and at a phone's
  380 px, dark and light, beside rekordbox's and VirtualDJ's editors,
  Ableton's arrangement, Audacity's tracks and Serato's). What was
  wrong, and is not now:
  - *The panel beside the strips.* The control panel and the master's
    drawer sat in the timeline's column, so the strips' column ran down
    beside them as empty room: at 380 px the panel had 240. They are
    under the lanes and the strips now, the window's width, as an
    arranger's editor is under its tracks' heads; the window asks the
    wider of the lanes with their column and the panel, not their sum
    (`the_panel_is_the_windows_width_under_the_strips`).
  - *The ruler's numbers.* With bars a few pixels apart every bar had a
    long mark and every second a number, so each mark ran through the
    number before it ("1|4"), and the last number went under the clock.
    Now a bar is numbered every 1, 2, 4 ... bars, the fewest that leave
    the widest number room; only a numbered bar has a long mark, the
    others a middle one under the numbers' line, a beat a short one; a
    number that cannot be said where it falls -- the one before still
    there, the clock -- leaves its bar a middle mark. Seconds the same
    (`the_rulers_numbers_run_through_no_mark`; without the middle mark
    for a number not said, it fails).
  - *The fades' handles under the labels.* The track's name was painted
    after the handles, its box over half the fade in's, and a lane's
    start ("+0:12.0") ran white on the bright waveform under the fade
    out's. Both are boxed now, between the handles, and painted under
    the envelope and its handles
    (`a_waveforms_name_and_note_leave_its_fade_handles_in_sight`).
  - *The EQ's knobs a window away from "EQ".* With the line not chosen
    (a player's default, knobs) its empty column kept the row's room, so
    the knobs stood at the far right; they stand by their name now, as
    every row above does by its own, and wrapped under the line on a
    narrow deck they are centred as before
    (`the_eq_knobs_stand_by_their_name`).
  And what the arrangers had that this did not, now here:
  - *Undo, redo and the fit in the window's menu*, with their keys
    beside them: keys alone, a phone could not take a move back
    (`the_windows_menu_undoes_and_redoes`).
  - *The zoomed view follows the playhead*: playing, as it leaves the
    room at the right the view turns the page, the playhead a tenth in
    -- only while it was in sight the tick before and no hand scrolled
    or zoomed since, so a look at another part is left alone, as
    Ableton's follow is given up by a scroll; none while a lane is held
    (`a_zoomed_view_follows_the_playhead`).
  - *A press on the ruler seeks there*, the group as a waveform's click
    seeks it, paused or playing -- and so the set's lead before its
    first lane can be gone to; not on the clock. A press there used to
    fall through to the window and move it; the bar is what moves it
    (`a_press_on_the_ruler_seeks_there`).
  - *A lane silenced looks it*: muted, or left out by another's solo,
    its waveforms are under a veil of the window's colour, the name,
    marks and handles clear over it -- before, only the strip's M said
    so (`a_lane_its_strip_silences_is_drawn_dimmed`).
  The bar's minimise and close have tooltips, as the rest of it had. A
  tile's own title row (a lone tile's, a deck's) ends a long title in an
  ellipsis, the whole and its source in the tooltip -- qtkit's elided
  label, as the deck's head has it; a plain label cut it at a letter's
  edge (`a_long_title_ends_in_an_ellipsis_the_whole_in_its_tooltip`).
  **Taken from the register below** (2026-12-24, in its order):
  - *The strips for a finger.* Where there is one -- qtkit's
    `qtkit_finger`, Android or a screen that takes touch, not a narrow
    window under a mouse (harmonization's *A finger's 48 px under a
    mouse*) -- M and S are framed and `snurra_tile::TOUCH` square, the
    deck view's size for what is pressed, and the level as high as a
    finger pulls; the desktop's stay as compact as they were. A lane too
    low for the name over them keeps the buttons (the tile says its own
    name): the test for that counted the buttons' size hint, not their
    least size, and a finger's were cut by two pixels at the lane's foot
    (`a_lanes_strip_is_a_fingers_size_where_there_is_one`, the phone
    test's measures; without the finger's size, 25x24 and "small").
  - *The clock in bars and beats.* Before the set's m:ss, where it is
    as bar.beat.sixteenth -- "17.3.2   0:34 / 4:56", Ableton's and
    every arranger's transport -- from the grid the ruler's bars are
    drawn from (the first track with beats), so the two never disagree:
    bar 1 is that grid's first downbeat and the bars before it -1, -2,
    as the ruler numbers them. Nothing of it where no lane has beats
    (`the_set_clock_says_bars_and_beats_too`; without it, "" for
    "-1.4.3").
  - *Snapping said and chosen.* "snap" at the ruler's right, left of
    nothing but the clock, and "Snap to beats" in the window's menu --
    an arranger's grid button: on, a lane moved, a train's crossing and a
    track dropped come in on a beat of the lanes under them, as before;
    off, where they are put, the tempo still matched. Shift held through
    a drag does the other for that drag, as Ableton's Cmd and Audacity's
    snap toggle do. Kept only as chosen (working-practice, *A config
    file records choices*): off is `player/snap=false`; turned on again
    the key goes and the default is followed -- on being the default
    nobody has asked to change, a pinned "on" would only freeze it. Its
    grid is chosen (below); none but the lanes' ends is a further choice
    not made
    (`snapping_is_a_choice_kept_and_shift_does_the_other`; with the
    setting not applied to a drag, a lane snapped with snapping off).
  - *The snap's grid chosen* (2026-12-27, the register's (4)): a bar, a
    beat, half a beat or a sixteenth -- rekordbox's edit grid, Ableton's
    and Audacity's snap -- from "Snap to" in the window's menu, or the
    snap button held down (a tool button's delayed menu: a click still
    turns snapping on and off, a hold, a mouse's or a finger's, chooses
    the grid). Its lines are counted from the beat a lane snaps to,
    as the ruler counts bar 1 from its grid's first downbeat: a bar's
    grid puts a lane's first beat on a bar of the lane under it, and a
    train's crossing on a bar of the track before (`snap_beats`, in
    `snapped_to_beats` and `snurra_overlap_on_beat`'s `beats`). The
    button says a grid that is not the beat ("snap: bar", "snap: 1/16").
    **Kept as a choice**: "Default (a beat)" writes no key, and each grid
    chosen -- a beat too -- is `player/snap_grid`, its word; so a default
    moved later reaches only those who never chose, and a beat chosen on
    purpose stays a beat. A word the file has that is no grid is taken as
    following, and logged. Choosing a grid turns snapping on, a grid
    being a wish to snap. Rejected: a separate "triplet" grid (no lane
    here has a swing grid yet), and the grid as a number field (a menu of
    four says what each is)
    (`the_snaps_grid_is_chosen_and_kept_as_a_choice`, and a bar's grid in
    `beats_test`'s overlap; with the grid not applied, a drag on a bar's
    grid lands on a beat).
  - *The ruler for a finger* (2026-12-27, the register's (6)): where
    there is one (`qtkit_finger`), the ruler is a finger's press high,
    `snurra_tile::TOUCH`, and "snap" -- and "loop" beside it -- framed and
    as large, pressed by a finger of its own; under a mouse as compact
    as before. A taller ruler costs a phone some 24 px of lanes, and
    gives a range a finger can draw along it and markers it can take
    (below). Rejected: the button alone larger, standing out of an
    18 px ruler over the lanes' first row
    (`the_rulers_snap_button_is_a_fingers_size_where_there_is_one`, the
    strips' measures: 32 px at least, in sight, uncovered, uncut; a tap
    turns snapping off and on, and held it shows the grids; without the
    finger's size, "snap 58x18: small").
  - *A meter and a pan at each strip.* The meter stands at the strip's
    right edge, its height: the loudest sample the lane's tracks added
    to the mix since the last tick -- as heard, the strip's level, mute
    and pan in it, held by the engine's callback for each deck
    (`snurra_deck::hold_peak`, beside the loudness it already measured
    there) -- from -48 dBFS, green, yellow from -9, red from -3, as the
    master's drawer reads; the bar falls 24 dB a second and the peak is
    held a second and a half as a line. The pan is a knob beside the
    name, a balance as Audacity's is for a stereo track: towards one
    side, the other side is taken down, the middle changes nothing, so
    no set or render made before it sounds any different; a
    double-click puts it back in the middle. Kept as the level is, on
    the lane's first track (`lane_pan` in `tile_state.h`, -100 to 100),
    so a handover carries it, a set file keeps it where it was moved and
    nowhere else, the next track takes it when the first goes, undo
    restores it with the strip, and a render hears it
    (`snurra_deck::pan_gains`, in the timeline's source too). The wire's
    state is the longer for it, so a handover between this build and an
    older one fails, as with the strip itself. On a finger the knob is a
    finger's size and goes with the name, shown where the lane is two
    fingers tall. **On the decks too** (2026-12-24): a window following
    the decks sends a pan moved (`follow_changed`), and the decks keep
    it with the level, mute and solo and pan each deck the player
    conducts as its lane stands (`apply_crossfader`;
    `the_decks_take_the_lanes_strips_of_the_player_they_play`, a lane
    handed over panned and one panned in the following window)
    (`a_lanes_strip_has_a_meter_and_a_pan`; with the peak not held,
    the meter stays at its floor, and with the pan not in the render,
    the right side sounds).
  - *An overview of the whole set while zoomed*, rekordbox's above its
    zoomed waveform, Ableton's above its arrangement: a thin strip
    across the window over the ruler, every lane's tracks a bar in its
    own band from the set's start to its end -- dimmed where its strip
    silences it -- the part in view shaded and outlined, and the
    playhead. A press or a drag there brings the view to that time,
    centred as far as the set's ends let it, read from the timeline's
    width and then from where the time is on the tracks, as the zoom's
    own keeping of the time under the pointer is. Shown with the scroll
    bar, while zoomed; fitted, the lanes are the overview
    (`snurra_overview`, `look_at`;
    `a_zoomed_set_has_an_overview_that_brings_the_view`; with the press
    not moving the view, it stays where the zoom put it).
  - *A range, a loop, a split, a trim* (2026-12-27, the register's (1);
    the holder's word for the register, "/go yes"). **A range**: dragged
    along the ruler -- a mouse's or a finger's -- or with Shift on a lane,
    as Audacity's shift-click extends a selection; onto the snap's grid
    where snapping is on; shaded on the ruler and over the lanes. A press
    on the ruler still seeks first, so a range begins where the playhead
    goes, as Audacity's does; a click without a drag takes the range
    away. **Looped** while "loop" by the ruler (or "Loop the range" in
    the menu) is on and the playhead is in it: its end heard, every lane
    goes on from its start on that very moment, set ahead on the shared
    clock as a jump of bars is (`run_loop`, `jump_group_at`) -- not a
    seek at the tick that sees the end, which came up to a tick and the
    output's latency late, the end played past and a gap at every round.
    A playhead past the range plays on; one before it plays into it and
    round, as Ableton's arrangement loop does. A tick late enough to
    miss the moment jumps at once and says so in the log
    (`a_range_is_drawn_on_the_ruler_and_looped`; without the loop's tick,
    it goes round no time in 3.5 s of a range a second long). "loop" beside
    "snap" takes some 35 px more of the ruler's right for the clock and
    its buttons, which are no place on it: the two tests that pressed
    three quarters along a 700 px window now press three fifths along
    (`a_press_on_the_ruler_seeks_there`,
    `the_set_clock_says_bars_and_beats_too`). Weighed and left: "loop"
    on the window's bar, away from the range it loops.
    **A split** at the playhead -- Ctrl+E, Ableton's, or "Split at the
    playhead" in the menu -- of the track under the menu, else the one
    the keys are on where the playhead is in it, else every lane's:
    two tiles of one train, the first ending at the cut (`end_us`) and
    the second beginning there in its file (`from_us`, a part's, as a
    mix's tunes are), crossing over nothing so heard as one -- a crossing
    chosen as 0 is now kept as none (`snurra_train_overlap`), where it was
    a frame. Each takes its part of the envelope, the value at the cut
    put on both sides of it, so the fade in stays with the first and the
    fade out goes with the second. Playing, the group is started again
    from the playhead, as a lane let go is. Not split: a player in a
    tile, whose inner tracks have no one place to cut. **A train's next
    starts at its part's start** (`run_trains`, from the tile's
    `offset_us`, which holds the part's start and the nudge): before, a
    part that followed another in a train came in from its file's start,
    where the timeline and a render read it from its part's.
    **Trimmed** by a handle at each lower corner -- the fades' are at the
    top, as an audio editor's clip has them -- pulled in or out; what is
    heard stays where it is on the timeline and the edge alone moves, as
    Ableton's and Audacity's clips trim: a lane's first track's start
    moves the lane's begin with it, and inside a train an edge is the
    crossing with the track beside it, pulled in only as far as that
    crossing goes (to none) and out as far as the train lets them cross.
    Rejected: a ripple trim, the rest of the lane moving after the edge
    (it moves what the hand did not touch); and a gap in a train (a
    train has no gap, and its crossings would have to learn one). Onto
    the snap's grid, Shift the other way; the fades keep their lengths
    from the edges as they now are. The waveform is shown from the part's
    start (`snurra_waveform::set_start`), every mark on it with it. For a
    finger the handles are twice the side and take a press half a
    finger round them. **The size grip** stood over the bottom lane's last
    track's lower right corner with the panel closed, and took every press
    meant for its end handle there (found by the test, which trimmed the
    top lane's instead); it now stands left of that handle's reach, a
    mouse's or a finger's, along the bottom edge, still in the window's
    lower right so it sizes that corner (`place_grip`, 2026-12-28).
    Rejected: the grip under the track (no way left to size the window)
    and a row of its own under the lanes (a strip of nothing, where a drop
    by the bottom edge landed)
    (`the_size_grip_leaves_the_bottom_lanes_end_trim_handle`, by a mouse
    and a finger; with the grip at the corner, the handle is under it). **Undo** covers each: a split's second has a
    number of its own (`track_id`), so its undo takes it away and its
    redo makes it again from the state kept in the step -- the one place
    a step goes back across a track come, since the step itself made it
    (`a_track_is_split_at_the_playhead_and_trimmed_by_its_handles`, by a
    mouse and a finger; with the second not begun at the cut, it is the
    whole track from 0 again).
  - *Markers* (2026-12-27, the register's (2)): named places across the
    set, Ableton's locators and rekordbox's memory cues -- a flag on the
    ruler, a line its height and its name in orange. Put at the playhead
    by Ctrl+M or the menu's "Markers", or where the ruler was pressed
    ("Put a marker here"); named "Marker n" and renamed from the menu;
    dragged along the ruler by its flag, a mouse's or a finger's, onto
    the snap's grid; clicked, the group goes there, as a press on the
    ruler does; gone to from the menu's list; taken away. The ruler's own
    menu -- a right click, or a finger held on it -- is the window's with
    the marker under it. In timeline microseconds, kept by the window,
    each change a step to undo (the arrangement's `markers`), and in the
    set's file as `markers`, none no key; a set opened into a window
    with tracks brings its markers as far on as it comes in
    (`markers_are_put_named_moved_and_kept_with_the_set`; with the
    markers not written, the set's file has none). **Through a handover**
    (2026-12-28; until then a handover moved tracks and no markers): the
    whole window merged into another brings every marker, from where its
    tracks land; a track pulled out -- into a window of its own or another
    -- takes copies of the markers over its stretch of the timeline, from
    where it begins there, the set it left keeping them, since they name
    places in the music both still hold. **Two sets merged keep both
    sets' markers**: each a place somebody named in music that goes on
    playing; one of the same name at the same place (within a
    millisecond) is the same marker come back -- a track pulled out and
    merged in again -- and is kept once; a handover given up (ABORT) takes
    back what it brought. Rejected: the taker's markers alone (the
    giver's named places lost with its window), and renaming newcomers
    whose name is taken (a name is the person's, and a clash shows on the
    ruler). On the wire as the OFFER's `markers`, from the start of what
    is offered, last in the message, so an older snurra reads the rest
    (`markers_go_with_their_tracks_between_windows`; with none sent, the
    window pulled out to has none).
  - *Lanes' heights* (2026-12-27, the register's (3)): a lane's lower
    edge dragged -- at its strip's foot, or its waveforms', a finger's
    band wider -- makes it higher or lower, from a strip to four times
    the usual; the strip's ▾ folds it to a strip a line high (a finger's
    press on a touch screen), its name and the way back left, and ▸
    unfolds it as it was. Kept on the lane's first track for every track
    of it, by the window (`snurra_tile::set_lane_look`), not the track's
    state on the wire; each a step to undo. A lane as the hand made it
    shows its strip, as a lane muted does, so the way back is in sight.
    **Past a screen**, the lanes' room is what the screen leaves the bar,
    the ruler and the panel, and the rest is scrolled
    (`snurra_lanes_layout::most_height`, `vscroll`): a scroll bar at
    their right, a finger's width on a touch screen, and the wheel over
    them -- Shift and the wheel along the timeline, as an arranger's
    -- where before the window grew past the screen and the lanes below it
    could not be reached. What is scrolled past the room is covered
    above by the ruler and below by a cover, as the strips' column cuts
    them at the left
    (`lanes_are_sized_folded_and_scrolled_past_a_screen`; without the
    lanes' room bounded, a window of 24 lanes is 1416 px high on an
    800 px screen, no scroll bar). **Kept in the set's file** (2026-12-28,
    the register's (2)): `lanes`, each lane a hand changed by its row,
    `height` where it is not as usual and `folded` where it is; a lane as
    usual no entry and none no key, as the markers. A set opened into a
    window with tracks brings them below what is there
    (`lanes_heights_and_folds_are_kept_with_the_set`; with them not
    written, the set's file has no `lanes`).
  - *Automation of the EQ and the filter along a lane* (2026-12-28, the
    register's (1), the holder's: it changes what the window is; Ableton's
    automation lanes, rekordbox's and Traktor's none). **The model**: on
    each track, beside its envelope, a curve for the EQ's low, mid and
    high and one for the filter (`automation` in `tile_state.h`), points
    of (microseconds into the track, value) in the track's own time, a
    straight line between two and held at either end -- the envelope's
    shape, Audacity's, so it goes with its track through seeks, splits,
    handovers and trains as the envelope does. **Added to the knob**, as
    the envelope multiplies with the level: a part's curve is dB on its
    knob (-24 to +6, its foot a kill), the filter's a position on its
    knob's (-1 to 1, the middle none) -- so the knobs stay live under a
    drawn set, a hand on them still heard, and a curve at its neutral
    changes nothing. Rejected: the curve in place of the knob (Ableton's
    way, the knob then dead until the automation is let go, which a DJ's
    hand on a knob mid-set would not expect). **Heard by the deck**
    (`snurra_deck::set_automation`, a seqlock as the envelope's): read for
    the track frame each period ends at and glided to across it -- the
    EQ's gains a frame at a time at the 10 ms rate its knob glides at, the
    filter's corner stepped every 32 frames (`FILTER_STEP`) from where the
    period began -- so a curve is a ramp, not a step a period (a 60 Hz
    tone taken down 24 dB over a second never steps more than the tone
    itself; `automation_moves_the_eq_and_filter_along_the_track_as_a_ramp`,
    which fails with the curves not read). A render hears it as the deck
    does (`timeline_source`'s `automate`), and the decks of a player
    (sec 3f) take it with the track's state and from a following window's
    CHANGE. On the wire with the state, so a handover between this build
    and an older one fails, as with the strips.
    **Shown and edited per lane**: the strip's chooser ("~", or
    the curve's name), and "Show and edit" in the window's menu over a
    track for a lone one, chooses none, the level, Low, Mid, High or
    Filter; a curve chosen is drawn amber over the lane's waveforms, its
    neutral a flat line, and the waveforms edit it -- a press puts a
    point or takes the nearest, a drag moves it between its neighbours,
    a drag out of the waveform takes it away, Audacity's envelope tool as
    the level's -- seeking left to the ruler meanwhile. "Level" is the
    envelope by the same hand, the panel's envelope button no longer
    needed for it. A view, not an edit: the chooser is no step to undo;
    each curve drawn is (`automation_edited`, in the arrangement's steps)
    (`a_lanes_eq_and_filter_are_drawn_along_it_and_undone`; with the edit
    not kept as a step, the first undo leaves the drag).
    **Kept with the set** as the track's `automation`, a curve by its
    name ("low", "mid", "high", "filter"), a kill the word "kill"; none
    drawn, no key (`a_lanes_automation_is_kept_with_the_set`; with it not
    written, the file has no `automation`).
    **By a finger**: the chooser a finger's size, a point taken half a
    finger's press round it (a mouse's 6 px is under a fingertip's miss),
    its box drawn larger (`a_lanes_automation_is_drawn_by_a_finger`; with
    the mouse's reach, a point 12 px off is a second point).
    **Onto the snap's grid** (2026-12-28, the register's (1)): with
    snapping on, a point put or moved -- a curve's or the level's
    envelope's -- lands on the grid chosen of the ruler's bars, through
    its lane's time (from the lane's begin, past the track's start and
    nudge, at its tempo: `snurra_node::snapped_track_us`), as a lane's
    move does; Shift held places it freely, as it does a lane.
    **The pencil** (2026-12-28, the register's (1); Ableton's draw mode,
    and its key, B; also on the chooser and the "Show and edit" menu,
    the key shown beside it): a press and a drag over a lane's curve
    draw a point at each place the pointer passes, the points under the
    way replaced and going back over it replacing what was drawn; let go,
    the way is thinned to what the line needs -- Ramer, Douglas and
    Peucker's within a pixel and a half on the screen, as Ardour thins a
    drawn line -- coarser until the whole curve fits the deck's 64
    points; a switch's (the mute's) to where it changes. With snapping
    on, every point drawn is on the grid, so a drag draws a step a grid's
    length. A tool, not an edit: taking it is no step to undo; each drag
    is one. Rejected: a line from press to release (Audacity's draw
    tool draws samples, Ardour's line tool a line) -- a ride drawn by
    hand is the common case, a straight line is two points already.
    (`a_lanes_points_snap_and_a_pencil_draws_through_many`, by a mouse
    and a finger; with the points not snapped, a point put at 2.6 s stays
    there; with the way not thinned, a straight line of 41 points keeps
    all 41.)
    **The pencil's shapes** (2027-01-02): beside the hand's own way, a
    ramp, a saw, a sine and a square, chosen under "The pencil draws" in
    the same menus; one chosen takes the pencil. Drawn from the press to
    the release, whose heights are the shape's two: the ramp once, the
    others a cycle to each step of the snap's grid -- so the grid chosen
    is the shape's rate, as Ableton's is by its grid -- and one cycle over
    the whole drag with snapping off. The ends land on the grid as a
    point does. A shape is kept as the points it needs and is not
    thinned: two for a ramp, four a cycle for a square, eight for a sine
    (within a twentieth of one). An upright edge takes 5 ms, as the
    mute's does: within one sample it would click. A drag with more cycles than the 64
    points hold has them twice as long, and so on, rather than stopping
    short or losing the track's other points. Not kept over a restart,
    as the pencil is not.
    **On the deck view too** (2026-12-28, the register's (1); the decks
    played the automation and showed none of it): the decks a player is
    unfolded onto show the curve chosen on each deck's waveform -- the
    deck's right-click menu's "Show and edit", or `snurra_dj::show_curve`
    -- for every deck holding one of its tracks (the level not offered,
    below), and a press there puts,
    moves or takes a point as on the window's lanes, by a mouse or a
    finger. The edit is the player's track's at once, so a window
    following the decks shows it at its next look and a set kept from
    the decks has it (`the_decks_show_and_edit_the_players_automation`;
    with the edit not taken into the player, the set kept has the
    curve's one point). The level's envelope is not offered there: on
    the decks it is the fader's automation, which a hand's rides write
    (sec 3f, step 5), and a drawn point would fight them. **The snap, the
    pencil and undo there** (2027-01-02): a point lands on the deck's own
    track's beats by the snap a window keeps (`player/snap`,
    `player/snap_grid`; Shift freely, a track without beats too), the
    decks having no ruler; the pencil and its shapes are in the "Show and
    edit" menu and have no key, a letter there finding a tune in the
    browser; Ctrl+Z and Ctrl+Shift+Z, and the menu, take back and redraw
    the curves drawn on the decks, a hundred of them, and show the curve
    concerned. That undo is the curves' alone, not the decks' -- a play
    or a fader is not taken back in a set that sounds -- and it forgets
    when the player leaves the decks or a window following it draws a
    curve, whose own undo then has it.
    **The strip and the knob's colour too** (2026-12-28, the register's
    (1), Ableton's any-parameter automation): four curves more beside the
    EQ's, the chooser's "Lane level", "Pan", "Mute" and "Colour FX",
    kept as "lane_level", "pan", "mute" and "colour". Each on its track,
    in the track's time, as the EQ's -- not one curve a lane in the
    timeline's time (Ableton's track automation): so it goes with its
    track through moves, splits and handovers, and the deck needs no
    timeline. **Added to the strip, as the EQ's to the knob**: the lane
    level's curve is a share of the strip's level, 0 to 1, the top the
    whole (so a curve and the strip's slider ride together); the pan's is
    added to the strip's pan; the mute's is a switch -- muted from a point
    in its lower half to the next, heard from one in its upper, and heard
    before its first, since a switch is thrown at a point and not before
    it (the lines' rule, held at the first point, would have one point at
    4 s mute the whole track) -- drawn as steps, and silences a lane its
    strip leaves heard, never the other way. Rejected: the lane level as a second envelope on the level --
    the envelope is where fades and a hand's crossfades are written, and
    a ride drawn there would be overwritten by the next fade pulled.
    **Heard without a zipper**: the deck reads the lane level's and the
    pan's lines a frame at a time, and the mute's step is slewed over
    5 ms as a fader's is (a 60 Hz tone taken down 12 dB over a second
    steps no more than the tone itself; the mute's second is silent and
    its edges no click; `automation_moves_the_lanes_strip_and_colour_along_the_track`,
    which fails with the curves not read). A render hears the level, the
    pan and the mute as the deck does. **The colour's curve** is added to
    the channel knob where a colour effect other than the filter is
    chosen (tile.h's `colour_t`; with the filter chosen, the "Filter"
    curve is the knob's), and while it has points the deck plays the
    colour each period for where the period ends, as a hand's turn of the
    knob would, the tile's own playing of the knob held off so the two do
    not fight. **Rendered as heard since 2027-01-02** (`snurra_desk::colour`),
    each track's knob and curve through a unit of its own before its
    channel's effect, ringing on past the track's end as a deck's does, and
    in a player held on a deck. Until then a deck's knob under a colour was
    rendered as the filter, which it was not. Drawn, undone and kept as the EQ's, by a mouse and a finger
    (`a_lanes_strip_and_colour_are_drawn_kept_and_undone`; with the new
    curves' names not written, the set's file has no `mute`).

**"Tiny" kept honest by building in steps**, each usable before the
next: (1) the tile -- one file, play/pause/seek, opened at the pointer,
the shared default output; (2) single instance and several tiles,
snapping into one window; (3) the train: sequence and crossfade; (4) the
stack: simultaneous lanes and levels; (5) envelopes; (6) analysis and
beat-snapping. Each step is a decision to go on, not a default.
Called steps, not layers (the holder, 2026-11-12): "layer" already
means a level of a program's structure -- the control layer above --
and reads as one here, where these are stages of what the player can
do, built in order.

## 3e. Analysis, pitch and stems: where Mixxx gets them (2026-11-11)

Read from the installed Mixxx 2.5.0 (linked libraries, analyzer names in
its binary) and Debian's copyright files; licences are facts for the
holder to weigh before anything is linked, not choices made here.

| What | Mixxx's source | How | Licence |
|---|---|---|---|
| Beats, tempo | Queen Mary DSP (qm-dsp), its tempo tracker | built in, `lib/qm-dsp` | GPL-2+ (Mixxx's `Files: *`; its kissfft BSD-3) -- read qm-dsp's own terms before use |
| Musical key | qm-dsp's key detector; libKeyFinder optional, not linked in this build | built in | GPL-2+ (KeyFinder GPL-3+) |
| Time-stretch, pitch, quality | Rubber Band 3.3.0 | shared | GPL-2+, or a commercial licence |
| Time-stretch, pitch, cheap | SoundTouch 2.4.0 | shared | LGPL-2.1+ |
| Loudness | libebur128 | shared | MIT |
| Fingerprints | Chromaprint | shared | LGPL-2.1+ / MIT |

**Beats are snurra's own** (2026-11-12, the holder asking for beat
detection, best in class, with tests): a detector written here, no
third-party code, so none of the licences above is taken on.
`snurra_find_beats` (`src/beats.cpp`): onsets as spectral flux over
512-frame hops, the tempo from their autocorrelation weighted toward
120 BPM, 70 to 180; the exact period and phase by folding the whole
track's onsets at each candidate, three passes finer; between a tempo
and its half, the half when the faster grid's lines alternate strong and
weak in the plain magnitude below 4 kHz (kick and snare, then hats
alone); no grid when the fold's peak is under 6 times its mean. **A
DJ set** (2026-11-13: the holder's 42 minute set got no grid -- the
whole folded to 3.7, each of its minutes to 7.6 to 10.9, all 129 BPM,
its phase moving at each join): a track of 8 minutes or more whose whole
is not clear is judged a minute at a time at up to twelve places, and
where half of them, three at least, agree within 1 % the grid is their
middle tempo in the phase of the first -- Mixxx's constant grid for a
set, right in tempo throughout and in phase from that minute until the
next join moves it. The set now reads 129.01 BPM (confidence 10.1); a
made ten minute set at 128 whose beat moves 0.37 at each minute reads
128 on its first minute's beats, and gets none without the windows
(whole fold 5.7) (`a_set_whose_phase_moves_has_its_tempo`). **And a
tune's, 2026-12-16**, from 80 seconds up: pieces of an eighth of it,
twenty seconds at least, then its period and phase refined over the
whole, since a piece's period a thousandth off is a beat late after a
thousand. A band's drifting drummer and a breakbeat's moving accents
smear over a whole tune and stand out in any piece: of the 32
collection tracks of sec 3i, seven that had no grid have one now, the
ones with a tempo known elsewhere right -- "I Shot The Sheriff" 96.3, "Wild Thing"
101.2, Wu-Tang's "Clan In Da Front" 96 -- or an even multiple ("Get
Up, Stand Up" 156, twice the 78 it is usually given); Coil's drones
still none. **Tried and not kept, 2026-12-15 and 16**: doubling a tempo
whose half-beat line is a snare, for breaks read at half their tempo
("Vocoder Wave" 70.9, "Beats Of Burden" 81.75): measured, those lines
have neither a kick's body (3 to 74 % of the beat's) nor a snare's
crack (9 to 35 %) to speak of, so the beat the sound has is the slow
one; twice it is a DJ's convention, set by "Twice the BPM" and kept.
**A tempo against its half and double, 2026-12-24** {#tempo-octave}: the
bench (#bench) read kick and snare in turn at 150 to 175 BPM as
their halves, 70 as 140 and 180 as 120. Two causes. **The range's edges
were exact**: the half and two-thirds checks ran only where the other
tempo lay within 70 to 180, and a tempo of exactly 70 or 180 measures a
hair outside -- so 140 was never halved to 69.99, 120 never raised to
180.01; they are a thousandth wide now (`EDGE`). 2 % was tried first and
halved a track Mixxx reads at 138 to 68.99. **And the half was taken by the
body alone**: folded at twice the period, a snare's plain magnitude below
4 kHz came under half a kick's, so the two lines "alternated" and the
tempo was halved -- the same test a hat between kicks fails, which is
what it was for. Now the weak line is asked, band by band below 3.5 kHz
(the on-the-beat bands, #beat-map), whether it rises more than the
strong one in a band holding a tenth of their rise at least: a snare
between kicks does, from 600 Hz to 3.5 kHz (1.31 to 1.46 of the kick's
line on the bench's drums), a hat between beats does not (0.54 to 0.59),
so a kick and snare in turn are two beats and are not halved
(`between_is_a_beat`). The same question doubles a tempo the
autocorrelation took kick to kick, where the snare stood between: drum
and bass at 175 read as 87.5 straight away. A line is all its rise
within two hops: the most of one hop put a snare half a hop off the hop
grid at 0.81 of the kick at 150 BPM, and its tempo halved. Breaks the
holder's ear hears slow ("Vocoder Wave", "Beats Of Burden", above) keep
their slow tempo: their half-beat lines have 9 to 35 % of a snare's
crack, nowhere more than the beat's. Not tried: a prior by kind of music
(drum and bass 170-178, house 118-130), which needs the genre before the
tempo, where the genre is found from it; and the kick's period alone,
which a four-to-the-floor track and a half-time one share. All 33
steady tempos, all five played loosely and all five drifting are right
now (#bench); `TEMPO_VERSION` 3 (4 for Matroska and WebM) and the scans'
beats version 3, so every tune's beats are found again.
**Drum and bass's two-step, 2026-12-25**: six of Liquicity's "Memoirs"
(Indivision, Memro, Maduk's "Ghost Assassin", Woody, Fred V's "In My
Head", Camo & Krooked's "Nothing Is Older Than Yesterday") still read at
their halves, 87 to 88. Their band rises, folded at the half: the line
between the beats rises 0.36 to 0.94 of the beat line's in every band
under 3.5 kHz -- and where it passes 1 (Fred V's, 2.1 under 110 Hz) the
band holds under a tenth of the rise. The strongest line is the snare's,
with a body and the bass under it as low as a kick: the two-step's snare
on beats 2 and 4, its kick on 1 and the and of 3, so the line between
holds the kick only every other time, and no band rises more there. So
where twice the tempo is from 168 BPM, the line between is a beat where
a band under 250 Hz rises half of the beat line's at least, that band
holding a twentieth of the rise (`DNB_SLOWEST`, `DNB_KICK`): all six
read 174 to 176 since. The same dump of the breaks the holder hears slow
gave the same picture -- "Beats Of Burden" 0.53 to 0.93, "Vocoder Wave"
0.66 to 0.82 -- which the bands cannot tell from drum and bass: only
their tempos can, twice theirs 163.5 and 141.9, under 168, and they keep
81.75 and 70.94. A made two-step at 174 and 170 with such a snare read
at its half without the rule, and the same at 163.5 stays at 81.75
(`drum_and_bass_is_not_read_at_its_half`). Hip-hop at 90 meets it too
(Wu-Tang's "C.R.E.A.M.", 0.52 to 0.82 under 110 Hz) and keeps 90 only as
the double's fold is not clear, 3.2 to 5.5 against `CLEAR`'s 6; nothing
else of that album, the BREAKBEAT 09 album or the 61 tempo cases moved.
Left as they were: Mitch Murder's "Traces To Nowhere" at 75 where Mixxx
has 150, whose lines (0.68 to 0.93) are those of the breaks, at a tempo
between theirs; Hybrid Minds' "I'm Through" at 117.33, two thirds of
176, a dotted reading the dotted check does not raise. It costs nothing
to measure: on the NAS (two reserved cores), twice each, the tempo and
key in full 101.1 and 101.7x real time against 101.0 and 101.6 before,
the full scan 52.8 against 51.5 and 52.4. `TEMPO_VERSION` 4 (5 for
Matroska and WebM) and the scans' beats version 4.
A set's beat that moves is followed since 2026-12-17, beat by beat
(`beat_map.h`, below). **A grid whose phase steps at each join, tried and not
kept, 2026-11-23**, on a real set (a three hour festival livestream,
25 minutes of it from 30:00, which folds clear as a whole at 132.97 BPM,
confidence 6.9). Measured independently -- spectral flux at 11 kHz,
each 30 s window's phase as the circular mean of its fold at that tempo
-- the grid sits on the beat for some ten minutes and then wanders up to
200 ms, near half a beat; but mostly by **drifting through a track**
(240 to 370 ms over four minutes), not by stepping at the joins, so
"one tempo, the phase moving at each join" describes this set badly.
What was tried: the set read again at its tempo 15 s at a time, the
phase changing where two windows running agreed on one a tenth of a beat
from the one in force, the join placed to 5 s, the changes kept with the
grid (`phases`, `at(frame)`). It found ten changes in the 25 minutes,
where the measurement saw movement, but each 15 s fold's peak flipped
between the beat and the off-beat (about 225 ms apart: hats and claps
fold as well as kicks), and the grid came out no nearer the measured
beats (spread 93 ms rms against 85). What it would take instead: a beat
tracker following the tempo as it moves -- a local tempo, not only a
phase -- on the low band (`body`), which a kick dominates; and the same
independent measurement to judge it by. Measuring runs the player headless
with `SNURRA_CACHE` and reads what it keeps; its runtime folder must be
short, since a socket's path takes 107 bytes at most.
Measured on made signals, a minute each: a bare kick at 120 and a kick,
snare, hat and chord pattern at 87.5, 128, 140 and 127.3 BPM -- tempo
within 0.003 BPM, every beat within 2.7 ms of the grid (which sits 1.6
to 2.4 ms early); white noise, a steady tone and hits at random times
get no grid (fold 1.4, 2.4, 3.3). Without the exact search, every one
fails. A steady tone through a lossy codec read as a beat (seen in the
player on a test video: 4 bars, and the waveform full of ticks): the
codec's frames ripple the onsets at their own period, which a fold
finds as clearly as a drum (AAC 25, MP3 19) -- but faintly. So a beat
must also be loud enough: onset strength 50 a line on average, where
made drums give 1640 to 1770, the encoded tones 0.7 to 6.3, white noise
7. A made 128 BPM pattern through AAC is still found, 128.003 BPM, every
beat within 3.1 ms. **Set aside by the holder the same day** ("for now we should
just use the same method used by mixxx, this is sidequest"): this is
Mixxx's shape -- a detection function, a tempo, one constant grid fitted
to the whole track, Mixxx's default -- so it stays, and measuring it on
real music with published annotations waits. A tempo that
changes and the bar's first beat came later (`beat_map.h`).

**Loudness is snurra's own too** (2026-11-14, a gap: Mixxx brings every
tune to one level with ReplayGain, on from the start, and snurra played
each at whatever level it was mastered to, so a mix's next tune could
come in several dB off the one playing). ITU-R BS.1770-4 integrated
loudness, gated as EBU R128 says, measured in the beat reading's own pass
and kept beside the grid (analysis 5) with the highest sample:
`snurra_beat_grid::loudness`, `peak`. The K-weighting's two biquads are
designed at the track's rate from their analogue prototypes. Held to EBU
Tech 3341's cases 1 to 4 within 0.1 LU, at 48 and 44.1 kHz; failing with
the relative gate taken out (-24.2 for -23) or the shelf (-23.7). On 40
of the holder's tracks Mixxx holds a ReplayGain for (a ratio against its
-18 LUFS), 9 agree within 0.05 LU and the median difference is 0.00;
the rest differ by 0.6 to 3.2 either way, and those figures are not
Mixxx's measurement but the files' own REPLAYGAIN_TRACK_GAIN tags, which
it took as found -- written by older ReplayGain 1 tools, whose loudness
model is not R128's (`12 One Take.flac`: tag -7.65 dB, so -10.35 by
Mixxx's reckoning; -7.63 here). So a tag is not read: the measurement is
the one a tag would have to agree with. A tile

that learns its tune's loudness sets a trim on its deck,
`snurra_loudness_gain`: to **-10 LUFS** since 2026-12-31 (sec 3n,
{#stretch-sound}; -14 before), near the middle of what music is mastered
to -- most of what is played here moves by little -- cut as far as it takes, boosted only as far as the highest sample has room and 12 dB
at most. The trim is under the level slider and moves at one unit of gain
a second, so one that arrives mid-play (a tune not yet analysed) is a
half-second fade, never a step; before the first sound it is there at
once. **On unless the setting `loudness/match` is false** (the holder,
2026-11-18: "keep loudness matching on"); to another level where
`loudness/to` says one, in LUFS.

**The licence question this raises:** snurra has none yet, which is
right; but linking qm-dsp or Rubber Band makes the whole program
distributable only on GPL-compatible terms, so that choice is the
holder's before either is linked. SoundTouch and libebur128 do not force
it. Tempo and pitch go behind one interface either way (sec 3a).

**Stems.** Mixxx 2.5.0 has none (no stem code, no ML runtime). From
memory, not verified: Mixxx 2.6 plays Native Instruments' pre-separated
`.stem.mp4` files with per-stem controls, and separates nothing itself.
Separating a mix is a different, heavy job: Demucs v4 (Meta, MIT; check
the weights), Spleeter (Deezer, MIT, older), Open-Unmix (MIT, small);
the commercial DJ programs separate in real time with closed models. In
snurra stems are simply a stack's lanes, so in steps: (1) play existing
stem files -- FFmpeg decodes multi-track MP4, each stem a lane; (2)
separate offline with Demucs as an outside tool, once, cached; (3) in
process through an ONNX runtime, later if ever -- large, and not real
time on Android.

**Step 1 built 2026-11-13.** A `.stem.mp4` or `.stem.m4a`, launched or
dropped, is four lanes -- drums, bass, other, vocals, Native
Instruments' order, the mix (track 0) left out -- each from the start of
the timeline and below what is there, since a lane cannot yet start
later than the timeline (sec 3b, the holder's). Known by the name, as
the format's own programs know it. The tile state carries
`audio_track`, so a deck opens on its stem before a frame is read, a
handover keeps it, and the waveform and the beats are read from the
stem, not the mix. The title says which stem. **The file's own names,
2026-11-23:** NI's tools write JSON in `moov/udta/stem` (`{"version": 1,
"stems": [{"name", "color"}, ...]}`, one per track after the mix), which
FFmpeg does not expose, so snurra walks the boxes itself, as Mixxx's
`StemInfoImporter` does (read 2026-11-23, main branch): plain boxes, no
version and flags, trailing NULs dropped. Unlike Mixxx's walk it takes a
64-bit size and a box running to the end, and a size leaving its parent
ends the walk; the manifest is read only up to 64 KiB, and at most eight
stems are opened. A missing name keeps that place's usual one, and a file
without a manifest keeps drums, bass, other, vocals. The colours are not
used yet (snurra's lanes have none). Still by the name `.stem.mp4`, so a
plain `.mp4` is never opened to look.

**Step 2 built 2026-12-12** (`separate.h`). "Separate into stems" on a
track's own right-click menu in the player runs Demucs (`$SNURRA_DEMUCS`,
else `demucs` on the path or in `~/.local/bin`) as `-n htdemucs --float32
--filename {stem}.{ext}` into a working folder in the cache, a progress
with Stop meanwhile, and keeps what it makes as **one file**,
`<cache>/stems/<key>/<track>.stem.mka`: the track's own sound copied as it
is first (played when the file is played plainly), then drums, bass,
other and vocals, each a FLAC sound track titled with its name. The key
is the track's absolute path, size and time, so a file changed is
separated again and one asked twice is not. The tile is then replaced by
its stems, a lane each, at the same place in the track and playing if it
was -- the step 1 machinery, which `snurra_stem_names` now opens for a
`.stem.mka` from its tracks' titles. **Matroska, not NI's `.stem.mp4`**:
MP4 holds no Vorbis, so the mix would have been re-encoded for some
tracks; Matroska takes any codec copied packet for packet. Rejected:
four loose FLAC files as four tiles (nothing ties them into one track
for a deck, the beats cache or a handover); NI's format with an AAC mix
(a re-encode, and its manifest written by hand). Without Demucs the menu
entry says "(needs Demucs)" and is greyed.

### Stems that add up to their tune {#stem-sum}

Status:  settled 2027-01-01
Decides: stem-levels

The holder, 2027-01-01: "levels for stems so the waveforms become almost
inseparable after mixing, this should be made into the verification test
after a successful stem separation". `stem_sum.h`.

**What was wrong.** Demucs keeps a stem from clipping by turning that one
down by 1.01 times its own peak (`--clip-mode rescale`, its default), and
says nothing of it. In 21 of 25 stem files the drums were too quiet, by a
median 1.17 and up to 1.36, so the four did not make the tune: what was
left over was 17.7 dB under it (median; 12.3 at worst). A deck plays the
mix less what a stem is turned down by, so a part of the drums stayed when
they were switched off. An MP3's stems also began 1105 samples late, its
encoder's delay, which Demucs' reader keeps and snurra's drops.

**Now** Demucs is asked for floats (`--float32`), and still turns down what
would clip: told not to (`--clip-mode none`), 4.1 cuts the peaks off at full
scale instead, floats too, which a drum hit of 1.15 shows; of one tune that
left 34.9 dB under it, and turned down and up again 35.4. Then, on the
writer's thread, before anything is kept:
- the tune and the stems are read as a deck reads them, and how late the
  stems are is found by trying 2400 frames each way over the loudest of
  four places;
- a stem whose peak is 32442 of 32768, what 1/1.01 becomes as Demucs writes
  16 bits (by 32767, cut off), was turned down, and is turned up by what
  fits the tune best. **No other stem is given a level of
  its own**: a fit of all four gave near-silent vocals levels of -1.5 and
  3.2, since they say nothing. All of them together may be given one, where
  it leaves 6 dB less: a tune of one channel, which FFmpeg plays 3 dB lower
  in two than Demucs writes it;
- they are written as FLAC of 16 bits, all turned down by one level where
  the loudest would not fit, and read again. `SNURRA_STEMS_LEVEL` in the
  file is what the source turns them up by, and says they were weighed;
- **what is left over goes into the stem *other***, so that the four are the
  tune but for 16 bits' rounding (2027-01-02; the holder had asked: "4 flac
  files that mix into 100% the same result as the original?"). Of 86 tunes
  Demucs left 25 to 37 dB under 83, and 19, 22 and 24 under three, which
  0.63 refused: the last of these nearly all a rumble under 60 Hz, which it
  puts in no stem. *Other* is where such a remainder is looked for anyway,
  and a deck with one stem down plays the tune less that stem either way;
- **each time the tune is gone through it is opened anew.** AAC may hold a
  noise as its level alone, which the decoder makes up by a chance that a
  seek does not set back: an hour's set read twice by one source was 23 dB
  under itself apart, so its stems could not be seen to add up;
- **stems that leave more than 12 dB under the tune before that are
  another's, and not kept**, the separation failing saying so, as it does
  where the written ones, read again, leave more than 60. Both figures are
  logged for each (`snurra.stems.sum`).

`snurra --check-stems FILE...` says how kept stems add up, writing nothing.
`snurra --mend-stems FILE...` puts right those kept before this, without
Demucs: written over the old ones only once they add up. The stems' version
is not raised for it, which would have had Demucs make every one again.

Rejected: float stems kept as they come (four times the size); each stem
its own level in the file (four levels to read for what one does).

**Stems kept beside the music, 2026-12-24** (the holder: "keep stems
beside the music, cache as fallback"). dj-box often plays off a
customer's USB drive, and what is made of a track should travel with it.
A separation is now written to
`<track's folder>/.snurra-stems/<track's file name>/<its name>.stem.mka`,
through `<...>.stem.mka.<12 hex>.part` in the same folder renamed over it,
and only where that fails -- a read-only mount, a full drive, no
permission -- to the cache path above, as before. A folder that refuses is
said once (`snurra.stems`, a warning) and not tried again while snurra
runs, as `beside.h` does; nothing is left in it, the folders made for the
try included. Found beside first, then in the cache, so every separation
made before keeps working.
- **Written off the GUI's thread** (review, 2026-12-24): 100 to 150 MB to
  a USB 2 stick or a share is 10 to 30 s, which in `QProcess`'s finished
  slot froze the decks mid-set. Demucs's folder is handed to a writer, a
  pool of two of its own (scan steps wait on a separation from the global
  pool), and `finished()` comes back by a queued call to a relay on the
  separation's thread, which is then deleted; a separation stopped or
  deleted meanwhile says nothing, and what is written stays. Tested in
  `stems_are_written_off_the_thread_that_separates`, a write made slow by
  `snurra_stems_keeping_hook` while the thread's own timer is counted.
- **A temporary name of each write's own**: `.part` alone was shared by two
  snurras, or two machines on NFS, separating one track -- one's mux wrote
  into the other's inode, and a failed rename then removed the good stems.
  A rename refused (a share that will not rename over) keeps a file there
  that is already of this track, another's write having come first, and
  removes only one that is not. `.part` files of snurra's names over an
  hour old are of nobody -- snurra killed, a stick pulled -- and are
  removed from the track's stems folder on each write and once a session
  when it is looked in.
- **The folder refused only for the folder's reasons**: `EACCES`, `EROFS`,
  `ENOSPC`, `EDQUOT`, `EPERM` from the system or FFmpeg. A stem FFmpeg
  cannot read, or a name too long, fails that track only; the next is
  tried beside. A name too long cannot happen of the stem file's own: past
  255 bytes with its temporary suffix, its track's name is cut by bytes on
  a character's edge and 8 hex of its SHA-1 added (`stem_file_name`, for
  the cache too, which also finds one under the whole name made before).
- **Cut short is stale**: a stem file whose packets end more than a second
  before the length its header says -- a copy to a stick not let finish,
  which keeps the header whole -- is not used. The header's length, not
  the track's: FFmpeg only estimates that of some MP3s, which would have
  made good stems stale for ever; the track's where the header has none.
- **`kept()` keeps its answer 2 s** (`KEPT_CHECKED_MS`), forgotten at once
  by a write, so a menu over many tracks does not stat each again; the
  decks' waveforms look once a track and stem count, not on each 16 ms
  frame, where a mount stalled stalled the lanes.
- **Known limit, accepted**: the mark is the size and the first and last
  64 KiB, so a track repaired in its middle -- a click taken out, the size
  kept -- with a new time keeps the stems of the track as it was.
- **A folder a track, by its whole file name**: `song.mp3` and
  `song.flac` side by side keep one each, and each is still
  `song.stem.mka`, so a lane's title stays "song" (`snurra_shown_name`
  drops `.stem`, and would have left "song.mp3" of `song.mp3.stem.mka`).
- **Hidden, so no folder of music**: the library's walk, its look
  again, the folder tree (`QFileSystemModel` without `QDir::Hidden`), a
  dropped folder and the command line's all leave hidden folders out
  already, and the scanner takes the library's list; tested in
  `stems_kept_beside_the_tunes_are_no_folder_or_tune_of_the_library`.
- **Stale without the path in the key**: the stem file says in its own
  Matroska tags what it was made of -- `SNURRA_STEMS_VERSION`, and
  `SNURRA_STEMS_OF` = the track's size, time in ms, and a mark (SHA-1 of
  the size and the first and last 64 KiB, 16 hex). Used where the size
  and the version agree and the time does, or failing the time the mark:
  `cp` without `-p` gives a copy a new time, and a FAT stick keeps times
  to two seconds, so size and time alone would have lost the stems on
  exactly the copy this is for. A track since changed is not used and is
  separated again over it. A verdict is kept by both files' sizes and
  times, so a menu over a hundred tracks opens each stem file once.
  Rejected: a sidecar file (the cache's `.version` way) -- a second file
  a track to keep in step, which a partial copy separates from its stems;
  an entry in the folder's `.snurra.json` -- written up to 20 s late by
  another writer, so a stem file could be found before its entry; size
  and time alone -- see the copy above.
- **The switch is `scan/beside`, shared**, on unless turned off, the key
  absent meaning the default: it answers one question, whether snurra may
  write into a music folder, and a person who said no for the scans would
  not expect stems there. Rejected: a `stems/beside` of its own (two
  switches for one question). Off, stems go to the cache; found beside
  either way, as the scans are read beside whatever the switch says.
- **Network mounts are folders**: NFS and SMB need nothing of their own;
  where rename-over is refused the old file is removed first, where it is
  not of this track already.
Tested in `stems_are_kept_beside_the_track_and_go_with_its_folder`:
beside and nothing in the cache; a copy of the folder, its track's time an
hour on, finds them with no second Demucs; the track rewritten, not used
and made again; `scan/beside` off and a read-only folder, the cache, twice
for the folder that refused. Stems made into the cache before are not
moved beside their tracks; they are used where they are. And in
`stems_beside_are_written_under_a_name_of_their_own`: another's `.part`
kept and one two hours old removed, a stem FFmpeg cannot read not
refusing the folder, a copy cut in half not used, a 250-byte name beside.

**Found again by its sound, and cleared at a press, 2026-12-28**
(claude-guidelines' finding: `~/.cache/snurra/stems` on the ml350 held
30 GB in 131 files since 12-15, the largest cache there, with `/home` at
93 %). The cache's key is the path, size and time, and only the leavings of
unfinished writes were ever removed, so the stems of a tune moved,
renamed, retagged or deleted stayed for ever with nothing naming them,
and a tune moved was separated again beside them.
- **The sound's key** (`snurra_separation::sound_key`): the codec, its
  rate and channels, and a SHA-1 of the first 256 KiB of the audio
  stream's own packets, as bytes (a muxer may cut them otherwise), 16 hex.
  The stem file's mix is those packets copied bit for bit, so the key of a
  track and of its stem file's mix is one, and stems made before anything
  was written down have one too, read from their mix. Tags are not in the
  packets -- ID3, Vorbis comments and FLAC's metadata are the container's
  or the codec's headers -- so a retag keeps it (tested on Ogg Vorbis), and
  a move or a rename does not touch the file at all. A copy is the same
  sound and takes the same stems. Chosen over the mark of the file's first
  and last 64 KiB (the beside stems' copy check), which a retag changes at
  either end, and over Chromaprint (`fingerprint.cpp`), which decodes the
  whole track and is not computed for every tune.
  256 KiB is some 8 s of a 256 kbit/s MP3 and a few milliseconds to read;
  two encodes made apart do not share it. Kept by path, size and time, so a
  file is read for it once while snurra runs. **Not alone**: the lengths
  must agree within 2 s or 2 % where both are known, so a track cut from
  another with `-c copy`, the same at its start, does not take its stems.
  The length is the sound's packets' own times at the file's end (read
  from 256 KiB before it by bytes, or 3 s before the end said where the
  format cannot seek by bytes), not the header's: FFmpeg's FLAC muxer,
  cutting with `-c copy`, leaves STREAMINFO saying the whole, and the
  first try took the cut's stems so.
- **The cache says what each stem file is of**: `<name>.stem.mka.of`
  beside it (its own version line, the track's path, the sound's key, its
  length), written as it is kept. A sidecar is right here where it was
  rejected beside the music: the cache is snurra's own and nothing copies
  it in part. A stem file without one, made before, gets one the first time
  the cache is looked through.
- **Looked up only on a miss**: `kept()` asks the path's key first, then
  beside, and only where both find nothing the cache's index -- every
  `.of`, read once and again when the cache's folder changes -- for a stem
  file of the track's sound. Found, the new path is written down, so the
  next look is the path again. Beside the music a stem file of a track
  whose size or mark changed is used where its mix is of the track's sound.
  The cost, accepted: a tune with no stems, asked after while the cache
  holds any, has its first 256 KiB read once a session; the first look
  through a cache of stems made before reads each one's mix once, for its
  `.of`, on whatever thread asked (about 131 opens on the ml350's).
- **Cleared only at a press**, on the decks' library's right-click,
  *Stems in the cache: N tunes, X* (`stems_cache.h`), whether Demucs is
  here or not: *Remove stems no tune here answers to...* -- those whose
  track is not where it was and no tune of the library's list or the
  music folder (walked, hidden folders left out) is of their sound,
  looked for off the GUI's thread behind a progress that stops it, then
  named in a question with their count and size, *Cancel* the default --
  and *Remove all cached stems...*, asked too. Neither touches stems
  beside the music: only a `*.stem.mka` in a 16-hex folder right under the
  cache is removed, with its `.version` and `.of`, and the folder where it
  is left empty; a separation's `work-*` is left. Each removal is logged
  at info with its count and bytes. What snurra removes by itself, once
  a day, is the next section's; the menu says under these when that last
  ran and what it removed.
Tested in `stems_in_the_cache_are_found_again_by_their_sound` (moved and
renamed, retagged, another tune, a cut of the same start, beside retagged
and then changed) and `stems_in_the_cache_are_removed_only_at_a_press`
(six cached and one beside: looking, the count, the decks' menu opened and
a question answered no remove nothing; yes removes the deleted tune's and
the unrecorded deleted one's, keeping the one moved and listed, the one
moved into the music folder unlisted and the unrecorded one still there;
all removes the cache's four and not the one beside).

**Kept up to date by itself, 2026-12-28** (dirigent snurra/44, the
holder: "yes the stems should be kept up to date, and delete unnecessary
ones"; 2026-12-30: "The stems are stored next to the files they belong
to, so if a file is inaccessible then so are its stems, and you shouldn't
be deleting them, only if they are invalidated should you overwrite them
with the better version"). `snurra_separation::sweep`, run by
`snurra_stems_upkeep` (`stems_upkeep.h`):
- **Only invalidated stems go, and only once better ones are kept**: of
  an older version (`.version` in the cache, `SNURRA_STEMS_VERSION` in the
  file's tags beside) or of their track's sound since changed. Where the
  tune has current stems elsewhere they go at once; else the tune is
  separated again first. Each is logged at info with its path, bytes and
  why.
- **Stems whose track is not found are never removed.** The first version
  removed them, and was stopped in review before it was merged: a share
  not mounted or a stick pulled out takes every track under it away. The
  cache is where it would have hurt: stems made before 2026-12-24 are all
  there and not beside their tunes, on the ml350 68 of them, 30 GB, 64
  with no track written down, the music itself on the NAS over NFS. One
  sweep with it unmounted would have emptied it. The press *Remove stems
  no tune answers to* still offers them, asks first, and says that a drive
  not connected is among the reasons.
- **Stems beside a track moved to another folder move beside it there**,
  or into the cache where nothing may be written there. A separation's
  `work-*` is never looked in, nor a folder beside with a `.part` not an
  hour old.
- **Kept up to date**: stems out of date of a tune still there -- an
  older version, or its sound changed so they no longer match -- are made
  again by the scanner, `remake_stems`, a lane behind every other (asked,
  in use, ahead, lyrics), one tune at a time and only while nothing
  plays, given up and put back first when snurra is paused or something
  starts. The stale ones are removed (`remove_superseded`) only once the
  new are kept; where Demucs fails they stay as they were. Until then
  kept() does not use them, as before.
- **Only on the desktop by default** (`stems/remake`, off on Android):
  Demucs is a Python program and minutes of every core a tune, and a
  phone has neither; its separation is the desktop's (sec 3e, step 2),
  so a charging-and-in-front rule for a phone would govern nothing that
  runs there. The sweep runs on the phone too: stats and small reads.
- **When**: looked at two minutes after the DJ window opens and every ten
  minutes after (a single-shot timer of its own, a stat when not due);
  due where none ended in the last day (`stems/swept_at`); started only
  where nothing has been heard going out for ten seconds and snurra is
  neither behind nor at rest (`app_state.h`); on a thread of its own at
  nice 19, 5 ms between files, asking before each whether it may go on.
  Stopped halfway -- something plays, it rests, it ends -- it is not the
  day's and is tried again at a later look. The last that ended, its
  removals and bytes, are kept (`stems/swept_*`) and said under the
  cache's menu, *Last kept up to date*.
- **Rejected**: a size bound (not asked for; it would remove stems a
  tune uses); removing those no tune is found for (above); removing old
  stems first and separating after (a tune without stems for the hours
  between, and none at all where Demucs fails); sweeping at every start
  (the music folder walked and every tune's sound read, while a set is
  being started).
Tested in `stems_are_removed_by_the_upkeep_only_once_replaced` (what
goes, each that is kept, the moved beside stems, and nothing removed with
no tune to be found at all), `stems_upkeep_runs_once_a_day_and_only_while_quiet`
(playing, behind, at rest, stopped halfway and not counted, the day's
limit, the menu's line) and `stems_out_of_date_are_made_again_and_then_replaced`
(a failing Demucs replaces nothing, a slow one leaves the stale while it
runs, and they go once the new are kept).

**Stems on a deck, 2026-12-12** -- Serato's Stems, rekordbox's and
djay's Neural Mix, now standard. A deck in the deck view whose track has
stems -- a stem file played as its mix, or a plain track separated
before -- opens them beside its source (`start_t::stems`), a reader each
on its own sound track, read in step with the source into the same
block. What is heard is **m x mix + sum of (level - m) x stem**, m the
levels' mean: each stem at its level, and what Demucs gave to none of
them -- the mix less their sum -- at the mean. At every level 1 the
source exactly, not four decoded stems summed, which Demucs only
approximates; every one off, silence. (Until 2026-12-15 it was mix +
(level - 1) x stem, which left that remainder playing whole with all
four off -- the holder: "there is still some left when switching off
all 4"; measured, it is 14 dB under the music in an MP3's stems, 24 in
a FLAC's. The mean, not the loudest stem's level: one stem alone keeps
a quarter of it, an a cappella mostly clean.) A stem turned down is taken from the frame
played now, over 10 ms, not from what was read two seconds ahead
(BLOCKS x BLOCK_FRAMES). A row of buttons under the hot cues, named as
the file names its stems, lit while heard; learned by a controller as
`stem_N` (a button turns it off and on, a knob is its level); a
pre-listen follows the deck's. The library's right-click has "Separate
into stems" for the chosen tracks, one after another with one progress;
a deck playing the track has its stems when that one is done
(`attach_stems`), from the next block its reader reads -- no load again,
so its place, loop, cues and effects stay -- and so has a pre-listen's
mirror of it. Each block says how many stems were read for it, so the
half second read before they came plays as the mix. Memory: 786 KB a
deck for the stems' blocks, on a deck that has some or plays a file of
this computer's that could be separated. A window's lanes
open none: there each stem is a lane already. **The stems' levels go
with the track, 2026-12-14:** a tile's state carries them
(`stem_levels`, empty while all are up), across the wire to a window
and back, and a deck given that state sets them as its stems come;
another window following the set takes a change of them as it takes
the EQ's. Tested in
`a_deck_shows_its_tracks_stems_and_a_controller_turns_one_off`: the
drums off, the state through the wire's encoding makes a deck whose
drums come off; with the levels not applied, it fails.

**"Make stems" on the deck, 2026-12-14** (the holder: "Still no idea
how to control stems"): the row was shown only once a deck had stems,
and making them was in two right-click menus, so nothing on screen said
stems existed. Now every file of this computer that has none yet,
while Demucs is here, has "stems" by its name in the tile's title row:
it separates it (or opens ones kept), and the stems' own row comes when
done; learned by a controller as `make_stems`. In a player's window,
whose bar stands for the tile's title row, "stems" is on the bar beside
"master" for the track shown, folding into "more" before "decks" does;
there the stems come as lanes, each with its own level (tested in
`a_plain_track_is_separated_into_its_stems_once`, pressed from the bar;
never offered, it fails). First built as a row of its own
where the stems go, which made every deck a row taller -- the decks
view past 655 px, so off a 768-high screen -- and then in the key's row,
which had no room on half a phone: three tests caught each. Tested in
`a_deck_playing_a_track_has_its_stems_once_it_is_separated`, pressed in
place of the call it made before.

**Separate on load, 2026-12-12** (the holder: "auto-separate on load as
an option", once Demucs ran on the GPU, 31 s a track): with "Separate
each track loaded on a deck" ticked in the browser's right-click, every
file of this computer loaded on a deck with no stems yet is separated
in the background -- no progress window, a failure only in the log,
the queue going on -- and the deck has its stems when done (above). Off
unless chosen; kept as `stems/separate_on_load` only while on. Tested in
`a_track_is_separated_on_its_load_when_asked`.

**A stem through the effects, 2026-12-12** (Serato's stem FX; the
holder: "start the stem work"). Beside each stem's button an "fx": lit,
the deck's beat effects -- the chosen, the pads', the touch pad's --
take that stem alone and the rest of the track goes by them dry; with
none lit they take the whole deck, as before; the channel's colour
stays on the whole, after them. Learned by a controller as
`stem_N_fx`. How: the stems sent are summed beside the frame as it is
read (`next_frame`'s `sent`), each over 10 ms as a level moves, and
carried through the tempo's stretch as two more channels -- WSOLA's
segments chosen on the whole alone, so both halves stay in step to the
frame -- then through the EQ and filter again on a second state of
each, so what goes dry is the whole less the sent, exactly. The cost
falls only on a deck sending: the stretch's two more channels are
copied always, its search, the dear part, not. Not taken: a second
stretch on its own, which would choose its segments apart and smear
the stem against the rest; effects before the stretch, whose echo and
reverb would then be stretched. The loop's turn crosses the whole into
the history's frames, which hold no sent part: there what comes in is
dry, for the few milliseconds of the turn; under a hand, all of it.
Tested in `a_stem_sent_to_the_effects_goes_through_them_alone`, at the
track's tempo and at +6 % with key lock.

**Two layouts** (the holder, 2026-11-12). The holder dislikes windows
that are not rectangles, but the stack needs them, and some systems
cannot show them. So the player keeps **its normal look** -- tiles with
small drawers sticking out of them, pulled to open the player out -- and
also has **a mode where every window is square**, as the tiles are now.
**The drawers, for now** (the holder, 2026-11-12): two per tile. **Upward,
the video**: as wide as the player, with a maximize button. **Downward,
the controls.** **A waveform stays the same size on every connected
track**, whatever drawers are open: a drawer adds room to the window, it
never squeezes or stretches a waveform. So a window's grid gives each
lane three rows -- its upward drawers, its waveforms, its downward
drawers -- and every waveform in a lane sits on one line. In the normal
look the window is transparent outside the tiles and their open drawers,
which is what makes it not a rectangle; in the square mode the same
layout is drawn on an opaque window.

## 3c. One set of controls, not one per tile

The holder, 2026-11-11: **only the first window opens with its controls
-- above or below its waveform -- and starts playing; the others open as
a waveform alone**, paused, and their controls can be pulled out to play
them at the same time if wanted. "This also solves the too many
control panel / fx / config problem": a screen of tiles is a screen of
waveforms, not of panels, and the controls a person sees are the ones
they asked for.

- **First** means no other snurra answers on its socket when this one
  starts (a socket a crashed process left does not count); within one
  launch of several files, the first file.
- **Pulled out**, a tile's controls show below its waveform, and it can
  be played alongside the others -- in a window, as a lane of its stack
  (sec 3b). **Pushed back in, it stops**: what plays is what can be
  stopped from a tile. In a window that is the group: it stops when the
  last of its tiles' controls goes in.
- A handover carries whether a tile's controls are out.
- Effects and configuration are to follow the same rule when they come:
  pulled out from the tile they apply to, never shown by default.
- **One panel to a window** (the holder, 2026-11-21: "Each player only
  has one control panel and once a tile is connected to it, it becomes a
  part of that player"): in a window the controls are out on one tile at
  most, shown under every lane and as wide as the lanes -- not a drawer
  under that tile's own span. A press on another tile moves them there;
  tiles joined with their controls out keep them out on one, the tile
  last touched, else the first. The bar's handle pulls them out and in
  (sec 3b), and pushed in, the group stops, as before. A tile pulled out
  into a window of its own carries its controls as it had them. Tested in
  `a_drawer_adds_room_and_leaves_every_waveform_as_it_was` (under the
  last lane, the width of the lanes, the lanes left where they were;
  touched, another tile takes them, never two -- with two allowed, it
  fails).
- **The bar keeps its title, 2026-12-12** (the holder: "the player title
  is covered by buttons so it is hard to figure out where to move a
  window around"): a window 290 wide left the title "tone.w" beside
  decks, master and record. The title is what the window is held by, so
  it keeps room for its first sixteen characters or so, and what does
  not fit goes into a "⋯" (`fit_bar`), in order: decks first, then
  master, then record, the picture last -- once one folds, those after it
  fold too -- a recording going staying on the bar, since it shows how
  long it has run. Its menu does what the buttons did. The handle,
  minimise and close are never folded. Tested in
  `a_narrow_players_bar_keeps_its_title_readable` (280 wide: the title
  its sixteen, decks folded, master from the menu opens the master; 900
  wide: all on the bar; with no folding, it fails).

## 3d. A marker for where a drag lands

The holder, 2026-11-12: a marker for the shape and where the window would
land on each drag and drop, connecting and disconnecting. **Connecting**,
since 2026-12-23: a window let go over a player is shown in it as the lane
it would be, at its place, before the release (sec 3b, *Shown where it
will land*); near another's edge it joins nothing, so there is nothing to
mark -- the shape of two windows side by side, which the marker drew
until then, was of trains and stacks that no longer join so.
**Disconnecting**: while a track is dragged out of a window, a marker
shows **where its new window opens**, filled. It is a frameless window of
its own that takes no input, so the drag goes on through it; on Wayland,
where a program cannot place a window, it is not shown.

## 3f. Decks and the train: one timeline, two views, nested {#decks-and-train}

Status:  settled 2026-11-20
Decides: decks-and-train

**The holder, 2026-11-20:** "just like other software we want the 2/4
deck style setup too. It will be used on mobile as an optimized cut down
version, but on desktop it should be controllable with hardware too, and
we should have a realtime connection of some sort between the
(attachable) player and deck mode so they can be switched between and/or
combined effortlessly." Then: "Maybe the player view behaves like
automation for the deck view. So the envelope is a crossfader automation
etc. and the next track is loaded on the other side. Or each channel is
its own player and can have an already prepared mix in it? Both
possible?" -- and, both being possible: "let us make it so that the deck
view is in a symbiosis with a single player train and that a single deck
can also be the output endpoint for a player train/deck. Very trippy and
recursive."

**One thing underneath: a timeline.** A set is tracks -- each with its
start, tempo, key, EQ, envelope, cue, offset -- which a window's group
already is (sec 3b). It was computed by the window from its widgets
(`snurra_node::lane_start`, `lay_out_timeline`); it is data of its own,
`snurra_timeline`, which the window shows and the decks play.
Everything below is that one model seen two ways, or one inside another.

**Channels, not ABAB** (the holder, 2026-11-20: "I feel like the ABABAB
thing is going to be in the way ... we accept layout inversions half of
the time" -- or the next track goes "onto a separate channel, on a lower
vertical level (with reusable but non-overlapping tracks on each
channel) each player has its own timeline and automation until they are
connected in a train"; then, of connecting two trains: "that will force
a modification on the track ordering of the second one, as they might
start overlapping").

- **A channel is a deck is a lane**, for good: channel 2 is deck 2 in
  the deck view and the second lane in the timeline, so nothing swaps
  sides. A channel never sounds two tracks at once; tracks on it may
  have gaps between them and come back.
- **A track is free or follows another.** Free, it comes in at its own
  position; connected after another -- on any channel -- it comes in
  where that one ends less their overlap. Tracks so connected are a
  train; a train is a connection, not a layout. A window's lane today is
  a train whose first track is free.
- **Channels are seated, not stored** (`snurra_timeline::seat`): in the
  order tracks come in, each takes its pin, else the channel it was on
  where free, else the lowest free -- so the channels used are as few as
  the most tracks ever sounding at once. A train alternates over two,
  since an overlap is never more than half of either track (track 1 and
  3 at most touch). Connecting two trains makes one; the only change is
  that the second's alternation may flip -- the reordering the holder
  foresaw, done whole and computed, so nothing overlaps. Trains at once
  take as many channels as sound together: the 4-deck view's use.
- **What is fixed while it moves:** the decks, which hardware binds
  (below); a track sounding, which keeps its channel -- seating counts
  from what plays, and a move it cannot avoid is a gapless handover; and
  a pin, kept where put, a collision shown to the person
  (`conflicts`), never moved behind their back.
- **The crossfader is never automated.** A crossfade between channels is
  their two faders' envelopes, which is what a train's crossfade already
  is (two envelopes); the crossfader is left to the hand, whichever side
  the music is on. That is what removes the inversion.

**Symbiosis: the deck view is a view of one train, live, both ways.**

- Each track plays on the deck its channel is: the next is loaded and
  cued on its deck while the one before plays.
- **The timeline's automation drives the decks**: a track's envelope is
  its channel fader; tempo, key lock, key and EQ go with the track to its
  deck. The crossfader stays the hand's (above).
- **A hand takes over**, as a DAW's touch mode: a control touched on
  screen or on a controller leaves the automation while held, and
  follows it again when let go.
- **Moves made on the decks are written back** into the train: a fader
  ridden becomes the tile's envelope, a crossfade done by hand becomes
  the overlap and its curve, a deck started becomes where its tile comes
  in. So a mix performed live is a prepared mix in the player view,
  editable and played again -- the one model, not a recording beside it.
- Switching views moves nothing: both show the one timeline, and both may
  be open at once. **A first step, 2026-11-21:** a player unfolded on the
  decks shows above them as its timeline -- a row a channel, so a row a
  deck; each track a bar from where it comes in to where it ends, named,
  filled where a deck sounds it; a line where the player is -- so what
  comes next, on which deck and when, is there while the decks play it.
  Gone when the player is folded or a tune loaded by hand ends it.
  Pressed, the player goes there, as a seek on a deck does -- to hear a
  crossing again or go on to the next. Otherwise read-only: an edit is
  still made on the decks (written back) or in a window. Tested in
  `the_decks_show_the_player_they_play` (three tracks on two channels,
  the playhead moving, pressed near the end the playhead there, gone when
  folded; never shown, or the press not seeking, it fails) and looked at
  in Xvfb. **Both open at once, 2026-11-22:** beside the strip, "In a
  window too" starts a window (`--follow <the decks' socket>`) showing
  the player the decks play: its tracks as tiles, laid out as in a
  window, silent -- the decks are what is heard -- and in step with them
  (started again only when more than a fifth of a second apart, so the
  waveforms, the ruler and the picture move with the decks). It asks the
  decks ten times a second (FOLLOW, FOLLOWING: the player's tracks as
  they stand, a deck's EQ, tempo and key as the hand has them, where it
  is, whether it plays) and shows what changed there field by field; the
  tracks themselves changed, it makes its tiles again. **And back**:
  what the hand changes in the window -- a track's EQ, ride, level,
  tempo or key, a crossing or a lane moved along, a lane's strip (sec
  3b: in the conducted decks' mixes) -- goes to the decks
  with the next answer (CHANGE: each track as the window has it, then as
  it was told it, so the decks take only the fields that differ, and a
  deck turned there meanwhile keeps its own; the deck holding the track
  takes it at once, and a moved crossing has the decks go on from where
  they are on the new times). Adding or removing a track in the window
  is not handed back: the decks' next answer puts the tracks back --
  the decks hold the player, a track goes on or off there. So nothing is
  rearranged in a following window: no track menu, no "decks" on its
  bar, no tile dragged out, swapped or into a lane of its own, no file
  or tile dropped in (an OFFER goes unanswered and the giver plays on).
  A track taken from it into a window of its own would have been heard
  twice -- there and on the decks. Its play,
  pause and seek are the decks' (PLAY and SEEK with no tile index). Folded,
  ended, or the decks gone half a second, the window goes. Polled rather
  than pushed: the decks keep no list of who watches, and a window that
  died leaves nothing behind there. Tested in
  `a_window_follows_the_player_on_the_decks` (three tracks as three
  silent tiles playing the first; a deck's EQ on its tile, the window's
  on the deck with the deck's own kept; a crossing moved in the window
  in the decks' player; the window's seek into the last track playing it
  on the decks and in the window; folded, the window gone -- the decks
  ignoring the seek, the tiles heard, or CHANGE dropped, it fails).
- **The way there from a window** (the holder, 2026-11-21: "I don't know
  how to switch to deck mode"): until then only `--dj`, or a tile
  dragged over a deck view already open. A window's menu (right-click)
  has "Open in the decks": a new process opens the deck view, connects
  back and asks for the player by a token (ADOPT, as a tile pulled out
  is asked for), every tile onto its deck A, gapless; it unfolds what it
  took across the decks once the crossfade is over. The window stays,
  following the player it gave (the holder, 2026-11-22: "leave the
  window open as a follower"), so the switch loses no view: READY names
  the decks' socket, and after COMMIT the window follows it as "In a
  window too" does. Empty until the decks have unfolded, it waits up to
  five seconds of answers with no tracks before taking one as folded,
  and the last fade heard out no longer closes it while it follows --
  so a following window emptied (closed by the hand, or the decks
  folded) stops following first, or it would hide and ask on unseen.
  Tested from a real right-click in Xvfb
  (`a_window_opens_its_player_in_the_decks`: the decks hold the two
  tracks, each on its own, and the window shows them as its two tiles;
  without the unfold, or the window not following, it fails). **And back**:
  each deck holding something has "Into a window", which opens a window
  of its own with it, as its title dragged out does -- where the deck is
  one of a player unfolded, the player gathered first (fold), so the
  window gets it whole, its tracks tiles again, not one torn out. A
  RELEASE over the wire does the same. Not on a phone, where the decks
  are the app and no window can be started. Tested in the same test, the round
  trip: the decks' player back in a window as two tiles, the decks empty,
  the window that followed them gone (released without gathering, one
  track comes out and it fails).

**Nested: a deck plays a player.** The holder, the same day: "a deck's
input can be a whole train or another deck view's mix -- because they
are the same thing, it is the player's output = all decks' output." A
train and a deck view are not two things a deck can take but one, a
player, whose output is the sum of all its decks.

- A deck's source is a file or a player's output -- a channel with a
  prepared set in it, under the live decks. A single track is the
  shortest timeline, so a deck needs no third kind.
- A deck's controls act on what it holds as a whole: the waveform is the
  whole mix, tempo and key lock stretch it, cue and jumps move in it,
  sync follows the beat of whichever track sounds at that moment.
- **Rendered in the source's own time**, as a source (`snurra_source`):
  the timeline mixes its tiles -- each its own source, tempo and
  envelope -- on the deck's reader thread, and the deck above applies its
  own tempo, EQ and fader to the result. So a timeline inside a timeline
  costs nothing new, and recursion is a tree: a timeline is moved into a
  deck, never referenced from two places, so it cannot contain itself.
- **Across processes, states travel, not sound** (sec 3b's rule): a
  player handed to a deck goes over as its tile states, a tree now, and
  the taker builds it -- the handover's OFFER, READY and
  COMMIT as for a tile, so a set playing moves into a deck without a gap.
- **What a nested level costs, said plainly:** a deck reads ahead of what
  is heard, so a change made inside a nested timeline -- a hand on the
  inner deck view -- is heard a read-ahead late. Live hands belong on the
  outermost level; nested levels play prepared. Measured when built.

**Pre-listen is a plug, not a channel button** (the holder, 2026-11-20:
"headphone prelistening is supposed to be more about running around
with a plug and plugging yourself into different points. So you click
on some 'pre-listen here' button (tiny which are everywhere relevant)
and then your prelistening jumps to there ... in this way multiple
pre-listeners can work on the same mix too.")

- **Every point in the tree is a tap**: a tile's track, a deck, a
  player's sum, a nested player inside a deck -- wherever a "listen
  here" makes sense, a tiny one, the plug's socket.
- **A listener is an output with a plug in one tap at a time**: clicking
  a socket moves that listener's plug there, and its headphones hear
  that point and nothing else, while the room hears the master.
- **Listeners are many**: each its own output -- a second ALSA device, a
  controller's second pair, and later another process or device -- each
  plugged in its own place, so two people prepare on one mix at once.
  Which listener a click moves is the one the clicking hand belongs to:
  on one screen, the chosen listener; on a controller, the listener it
  is bound to.
- A tap hears its point as the master would hear it, before the room's
  fader and crossfader where it is a deck's -- what a DJ checks on cue.

**The holder's trial, 2026-11-24 -- open** (the first on a real screen):
"there's a lot of work to do on the layout but we are getting there, the
decks need to look more like modern DJ software and the idea of decks
being a player and vice versa isn't being followed. The switch back and
forth or simultaneous view of both isn't being fully followed. It is
likely we'll need several layouts in the end for different needs.
waveforms horizontally side by side or on top of each other or vertical,
especially with 4ch". So three things are open: **(1)** the deck view's
look, toward modern DJ software (Traktor, rekordbox, Serato, Mixxx);
**(2)** the symbiosis above as the person meets it -- moving between the
window and the decks, and both shown at once on one timeline, kept in
step; **(3)** several deck layouts for different needs, the waveforms
side by side, stacked one above another, or vertical, above all with
four channels. Layouts are slots arranged (below), so (3) is more
arrangements of the same slots, not other code. **Asked the same day:**
the look closest to **Traktor** -- zoomed waveforms stacked full width
across the top, decks with large BPM, key and time, a mixer of channel
strips between them; **the look first**, the layouts coming out of it
(the waveforms a row of slots of their own); and "both at once" means
**two linked windows** -- the window and the deck view as today, but
fully in step: an edit in either shows in the other, either can play
the set. **Step 1 built, 2026-11-24: the waveforms stacked above the
decks** (`snurra_deck_waves`): a row a deck, full width, each its track
read at a hundred columns a second and scrolling past a playhead fixed at
the middle -- eight seconds across, the wheel zooming from two to sixty --
with its beats and, taller, its bars, in the deck's own colour (A blue,
B orange, C green, D violet); what is heard dims behind the playhead. A
row has 48 px at least, so the decks below never squeeze it out. A
player on a deck has no one file and keeps its overview for now. The
fine peaks are kept as the overview's are, a file a resolution
(`-<columns>` on the name), so the two never overwrite each other.
Tested in `the_decks_waveforms_scroll_stacked_above_them` (a 4 s WAV
read as 400 columns and kept so, its row following the deck as it
plays; asked at the overview's 1024 instead, it fails). **Step 2 built,
the same day: a head on each deck** (`snurra_deck_head`), as Traktor's --
the deck's letter in its waveform's colour, the title and artist from
the file's tags (else its name), the tempo large as heard (the grid's BPM
at the deck's tempo), the key as heard, the tempo moved in per cent, the
time left at that tempo, and cue, play and sync, which are the tile's own
(`cue`, `set_playing`, `request_sync`). Read from the tile ten times a
second. The deck view opens at nine tenths of the screen's free room,
never under the 1000 x 700 it was, so the waveforms above no longer
squeeze the decks. The tile's own panel stays under the head until its
gain, EQ and fader move to the mixer (step 3). Tested in
`a_decks_head_shows_its_tempo_key_and_time_left` (120.0, A major, -0:04;
played, -0:03; at +10%, 132.0 -- the BPM left unscaled by the tempo, it
fails). **Step 3a built, the same day: the mixer between the decks**
(`snurra_mixer`), in its own column at the centre of whatever arrangement
the person chose, the decks right of centre one column over; its strips
face their decks, the left column's from the bottom up and then the
right's from the top down -- Traktor's C A B D for four. A strip: the
deck's letter in its colour, GAIN (-12 to +12 dB, by hand, on top of the
level match's trim -- `snurra_tile::set_gain_db`, which settles the open
"hand gain" in the holder's words: "for each channel on the mixer we also
have gain"), HI, MID and LOW knobs as a DJ mixer's -- 0 dB at twelve
o'clock, the left half down to -24 dB and the kill at its end, the right
up to +6 -- which are the tile's three EQ parts, a fader that is the
tile's level, and CUE, the chosen headphones' plug, pressable only while
there are headphones. Each control is the tile's own, read back ten times
a second, so a change made on the tile's panel, a controller or the
automation shows here. Where the view is too narrow for the strips and
two decks of 300 px -- a phone upright -- it hides, margins and all, and
the tiles keep the same controls (the phone's view, sec 3f step 3). Tested in `the_mixer_strips_are_each_decks_own`
(the order, each control reaching its tile, the gain doubling the trim at
+6 dB, the read-back; with the gain kept off the trim, or the order left
as made, it fails). Effects came on 2026-12-08 (below). Not yet: the
player's EQ as its master EQ (step 3b), and the tile's panel taken off a
deck now that the mixer and the head hold its controls. Then the windows
(4) and the layouts (5). **Step 5a built, the same day: the waveforms'
layout** -- stacked rows full width (the default), side by side (a
column a deck, its playhead at the column's middle), or vertical (a lane
a deck, time running down it, what is to come below the playhead -- an
assumption; Serato's vertical view is the neighbour, and which way it
should run is the holder's to say). Chosen on the waveforms' right-click
menu and kept as `decks/waveforms`, "Default (stacked)" written as no
key at all. Each layout is one lane drawn the same way, a vertical lane
the horizontal one turned a quarter. Tested in
`the_waveforms_layout_is_kept_as_chosen` (chosen, kept, read back by a
new view, Default writing nothing; with the kept choice not read back,
it fails).

**The holder's second trial, 2026-11-25 -- open:** "Most of the things
look great, the fact you put the waveforms on top of the video was a
great idea. The waveforms don't look very good or readable maximized and
they still have bad performance, can't zoom out enough (we have
following tracks), and can't scratch like on other software. Do not use
standard knobs, they are broken, we decide on a set of widgets and their
config we use throughout the software, use the ones we fixed before. We
also need DJ-faders and more work on which ones should be large and
which ones small, which ones horizontal and which ones vertical. Oh and
we want pitch shifting speed by default, when speed is changed we leave
the pitch/tone unaltered by default, not needing to press the key button
first. No idea how to get back to player view, maybe we should not close
it down when decks are opened? only leave it in the background? There
are master EQs on each channel now, we need to decide where the master
section goes. Which is likely to duplicate a lot of what each channel
already has but better, maybe compressor/limiter, FX etc also... In the
player we mess around mostly with the master section, in the decks
mostly with the channels, but master section still needs to exist."

So, each its own piece: **(a)** one set of controls for the whole
program -- `snurra_knob` (held and moved up or down, 2026-11-18) for
every knob, never Qt's stock dial, and a DJ fader -- with a rule for
which is large or small, horizontal or vertical; **(b)** key lock on by
default, a tempo change leaving the pitch; **(c)** the waveforms:
readable at any size, cheaper to draw, zoomed out far enough to see the
tracks that follow, and scratched by hand; **(d)** the way back to the
player: the window kept in the background, not closed, when the decks
open; **(e)** where the master section goes -- in the player most of
what is touched, in the decks the channels, the master there too.

**(b) built 2026-11-25: key lock on by default.** A new track's state
has it on (`snurra_tile_state::key_lock`), so a tempo moved keeps the
pitch with no press of the key button. Key lock alone, at the track's own
tempo, changes nothing and must cost nothing: the deck, the stretcher
and a player's timeline read such a track straight, as before, so an
untouched deck stays exact to the frame -- the handover, train and stack
tests, which count frames, said so when it did not (a taker jumping
frame 39540 to 39542). A bend at tempo 1 -- sync's nudge -- is varispeed,
a hand on a platter. Off tempo 1 a key-locked deck is read through WSOLA,
whose grains made sync land within about 1.2 ms where varispeed landed
under 1 (`sync_matches_a_beat_to_another` now asks 2 ms; a flam is heard
from about 5). Tests about varispeed itself turn key lock off by name.
Tested in `a_tempo_change_keeps_the_pitch_by_default` (on in a new state
and its deck, the key as heard unmoved at +20 %, three semitones up with
it off; with the old default, it fails).

**(a) built 2026-11-25: one set of controls** (`controls.h`), used
wherever snurra has a knob or a fader. `snurra_knob` -- the knob settled
2026-11-18, held and moved up or down, out of `tile.cpp` where only the
key shift had it, so the mixer's knobs are no longer Qt's stock dial --
turns its whole range in twelve lines of text however many steps it has
(the key shift's 24 a step every half line, as before; an EQ knob's 200
no farther). `snurra_fader` is a DJ fader: a groove, a flat cap with a
line across it, ticks, its home tick long; held, it moves by as much as
the hand from where it was, never to where the press landed. Both go
home on a double-click. **Which is which, by how a DJ's hand uses it:**
a knob for what is turned a little and often -- gain, the EQ's parts, a
key shift, a master level -- small; a fader for what is thrown far and
watched -- long, vertical for a channel's fader (home: full), horizontal
for the crossfader (home: the middle). In a window's compact panel the
level and the tempo are faders too, compact (a line and a half thick),
horizontal as the panel runs. A deck has its own tempo fader too,
vertical and long at its edge, as Traktor's (1a0f3a6; a slot of the
deck's layout, `tempo`). The seek bar is not a fader
and stays as it is. Tested in
`the_knob_and_the_fader_move_by_the_hand_not_the_press` (a press alone
moves neither, a drag moves them by the hand, a double-click puts them
home; with Qt's own press back on either, it fails).

**(c1, c2) built 2026-11-25: the decks' waveforms cheaper, capped, and
zoomed out to ten minutes.** Measured first: four decks of a three hour
set's peaks, 1900 x 400, took 20.7 ms a frame at 8 s across -- over a
60 Hz screen's 16.7 -- drawn a filled rectangle a pixel, the part heard
at 45 % so every pixel of it blended, and repainted sixty times a
second whether anything moved or not. Now each part of a lane is one
filled outline, opaque (the dimmed colour mixed with the ground
beforehand), read from a pyramid of the peaks -- each level the loudest
of two below -- so a pixel reads one or two values at any zoom; and the
view repaints only when a deck has moved, peaks have come or the zoom
changed. 7.7 ms a frame at 8 s and 3.2 ms at 600 s, at load 23
(`the_waveforms_draw_cheaply_and_zoom_out_to_the_set`, which asks under
16 ms; the code before it took 20.7 and could not zoom past 60 s). The
wheel now zooms from 2 s to 600 s. Stacked rows stop at about seven
lines of text however tall the window, so a maximized deck view keeps
its waveforms waveform-shaped and gives the rest of the height to the
decks and the browser. **Open, asked:** which view's waveforms read badly
maximized -- the decks' (now capped) or the player's, whose tile shows
the whole track's overview, 1024 columns stretched to the window's
width.

**(d) built 2026-11-25: the way back to the player view.** The switch
of 2026-11-24 closed the window once the decks took its player, and with
it the only way back short of a deck's "Into a window", which folds the
decks. Now the window stays, following the decks' player as it did on
2026-11-22, and goes to the background (minimized); the decks have a
"player" button, at the left of the crossfader's row, that brings it
forward -- a count the decks send in their answer to FOLLOW, raised by
each press, a following window that sees it rise restoring and raising
itself -- or, where no window follows (decks opened on their own),
starts one (`snurra_dj::show_player`, `SNURRA_EMBED_VERSION` 8). Folding
the decks still ends the window, as before. Tested in
`a_window_opens_its_player_in_the_decks` (the window stays and holds the
two tracks; closed instead, it fails) and
`a_window_follows_the_player_on_the_decks` (minimized, the button brings
it back; with the count ignored, it fails).

**A window kept as a player when the decks' ends (the holder,
2026-12-12: "the player(s) shouldn't close when decks are loaded").**
A tune loaded by hand on a deck ends the unfolded player there, and the
window following it closed with it -- every tune the person had put in
it gone. Now it stops following and keeps its tracks: paused where they
were, heard again, its "decks" and record buttons back, a player of its
own to play, drop on, or open in the decks again. So does Fold (the
player gathered onto one deck) and decks gone unanswered. Only "Into a
window" still ends it: the player goes to a new window then, and this
one would be a second copy -- the decks say so in their answer to
FOLLOW (`index` bit 4). Tested in
`a_window_follows_the_player_on_the_decks` (a tune loaded by hand: the
window keeps its three tracks) and `a_window_opens_its_player_in_the_decks`
(Into a window: the windows end).

**(c3) Scratching -- designed 2026-11-25, built by 2026-12-07.** A scratch is the
sound following the hand, both ways, at the hand's speed; the deck reads
forward only, from a decoder, so a seek a mouse move -- the cheap way --
only stutters, and is not what the holder asked for. The steps, each
usable before the next: **(1)** a ring of the last few seconds the deck
has decoded, kept beside its reader, so the audio thread can read
backwards within it without the decoder; **(2)** a held state on the
deck -- while a hand is on the platter, the position is driven by a
target the UI thread moves, the audio thread reading at whatever rate,
negative included, reaches it smoothly (a slew, as the level's 5 ms),
by the cubic the stretcher already has, never through WSOLA, since a
scratch is vinyl and its pitch moves; **(3)** the gesture: on the decks'
waveform row, press and drag along the lane, the playhead fixed and the
track dragged under it, the drag's pixels turned to seconds by the zoom;
let go, the deck goes on as it was playing (or stays paused), as
Traktor's and Serato's do; **(4)** the same on a controller's jog wheel,
touch and turn. Each step has its test: the ring read backwards gives
the frames forwards reversed; a target moved at -1x is heard as the
track reversed; a drag of a beat's width moves the deck a beat. **Step (1)
built 2026-11-25:** `start_t::history_seconds` gives a deck a ring of
the frames it has played, indexed by track frame, written as each is
played (`keep`) and read back by `history_frame`; a jump -- a seek --
begins it again, so what it holds is always one unbroken run of the
track. Fixed when the deck is made, so the callback never allocates; 0
by default, so a deck never scratched -- every window's -- pays nothing
(6 s would be some 2.3 MB a deck at 48 kHz). Tested in
`a_deck_keeps_what_it_played_to_read_back` (two seconds of the ramp,
the last second read back frame for frame, the one before gone, a seek
beginning it again, a deck without one keeping nothing; with the write
taken out, it fails). **Step (2) built the same day:** `hold(on)` and
`set_hand(frame)` on the deck, from the UI. Held, the callback takes its
own branch: the position goes toward the hand, its speed eased over some
20 ms and at most eight times the track's either way, read between
frames from the history (linear, as vinyl's pitch moves with it), more
asked of the reader where the hand runs ahead of what was played, and
silent where the record stands still. Let go, the deck goes on from
where the hand left it, the frames between there and the newest played
replayed from the history first, so the reader's next frame is the one
wanted -- no gap. A deck with no history cannot be held and plays on.
Tested in `a_hand_on_the_platter_scratches_and_lets_go` (back a quarter
second, the frames run backwards to the hand; still, silent; forward
past where it began; let go, every frame after sounding and each one
after the last; with the hand ignored, or the replay taken out, it
fails -- the replay's absence was a one-frame silence the first version
of the test did not see, since it skipped silent frames). **Step (3) built
the same day: scratching by hand.** On the decks' waveforms, pressed on a
deck's lane, the hand is on that deck's platter; dragged, the record
moves under the fixed playhead with the hand -- along a row left pulls
it forward, as playing does; down a vertical lane, up does -- the drag's
pixels turned to seconds by the zoom; let go, it plays on. The cursor is
an open hand over the waveforms, closed while holding. The deck view
gives its decks six seconds of history to scratch through
(`snurra_tile::set_scratch_seconds`, some 2.3 MB a deck); a window's
tiles get none. Tested in `a_deck_is_scratched_on_its_waveform` (a WAV
playing two seconds in, pressed and dragged a quarter of the lane right,
held near its start; let go, playing on; with the decks given no history
to hold by, it fails). **Step (4) built 2026-12-07: a controller's jog
wheel**, as Mixxx's and Traktor's behave. Learned on a deck's own
waveform (`ch_N_jog`): an encoder moved there binds as the turn, and a
note -- a touch-sensitive platter's touch -- binds beside it as
`ch_N_jog_touch` rather than replacing it, the one place a learn names
by what was moved. Touched, the deck is held and a turn moves the record
with the wheel; untouched, a turn bends a playing deck (`bend`, a tenth
of the record's move, played out over the next moments) and moves a
paused one, held while it turns and let go 120 ms after the last tick.
A tick is 1/128 of a turn and a turn 1.8 s of the record -- a 33 1/3
record's, Mixxx's default for 128-tick wheels; a wheel of another count
scratches faster or slower than its platter unless it is said: "Jog
wheel..." on a right-click of "learn" counts the ticks as the wheel is
turned once round, or takes the number typed (`controllers/jog_ticks`,
2026-12-10; one for all wheels). **A wheel's own count, 2026-12-25**
(dj-box's platters send 4096 steps a turn, which at 128 moved the
record 32 turns for one): a binding may carry it, `*/ch1/cc96 -> ch_1_jog
(relative, 4096)`, and that wheel goes by it; the count for all wheels
stays for the rest (`a_bindings_file_says_what_a_mapping_cannot`: one
turn of 4096 steps moves a paused deck 1.8 s; with the binding's count
ignored, it runs to the track's end). Found with it: a burst of 256 messages
overran the sequencer's queue of 200, which throws away all that wait, a
button's letting go too, so the queue is the kernel's most, 2000.
Tested over a real ALSA port (`a_jog_wheel_scratches_and_nudges`: both
learned on deck A's waveform; touched, 128 ticks back take a playing WAV
back 1.8 s and let go it plays on; untouched, 64 ticks ahead put it
0.09 s ahead of its clock without a hold; without the touch's own name,
or with the bend left out, it fails). A Mixxx mapping's plain `jog`
(five of the mappings Mixxx 2.5 installs) imports as `ch_N_jog`, its
nudge; a mapping's scratch is script, so a touch is learned.

**(e) Where the master section goes -- the holder's, a proposal
(2026-11-25).** The holder: "we need to decide where the master section
goes ... likely to duplicate a lot of what each channel already has but
better, maybe compressor/limiter, FX ... In the player we mess around
mostly with the master section, in the decks mostly with the channels,
but master section still needs to exist." With the player's drawn EQ as
its master EQ (decided 2026-11-24, 3b, not built), a proposal to answer:
**in the player window, the one control panel is the master section** --
its drawn EQ the master EQ, its level the master level, a limiter and
later FX beside them -- what is touched there most; **in the decks, a
master strip at the right end of the mixer**, after the channel strips,
as a DJ mixer's master section sits: the master level (a knob), the
same master EQ as three knobs over its parts (the drawn line's shape
kept, as the channel knobs keep a tile's), a limiter switch with its
gain reduction shown, and the booth/headphone levels where a listener
exists. One master, two views of it, as the window and the decks are
two views of one set. Building it needs 3b first: the master EQ applied
once to the player's sum.

**A channel's filter, built 2026-12-07** -- the one effect every DJ
mixer has (Traktor's and Mixxx's quick filter, a Pioneer mixer's colour
knob), and toward the holder's "decks need to look more like modern DJ
software" and "maybe ... FX". A FILTER knob under each strip's EQ:
left of the middle a low pass swept from 20 kHz down to 80 Hz, right a
high pass from 20 Hz up to 8 kHz, each a second-order Butterworth, the
sweep exponential so even turns are even steps of pitch; within 0.02
of the middle, none, so an untouched deck stays exact; faded over 10 ms
in and out, and across the middle the one fades out before the other
comes in (`snurra_deck::set_filter`). The channel's, live, not kept in
the tile's state -- a performance's sweep, as the crossfader's -- so a
tile handed to another process starts unfiltered. On a controller it is
`ch_N_filter`, learned on the strip's knob (the strip's EQ knobs and
fader are learnable there now too), its middle step caught as none; a
Mixxx mapping's `[QuickEffectRack1_[ChannelN]] super1` imports as it
(27 of the 132 mappings Mixxx 2.5 installs bind one). Tested: a tone at
the corner 3.01 dB down and an octave on 12.4, the passed side
untouched, the dead zone bit for bit the unfiltered deck, a turn across
the middle never stepping more than the tone does (with the fade taken
out it steps 0.197 against 0.027, and fails)
(`the_filter_sweeps_low_or_high_and_leaves_the_middle_exact`); the
strip's knob and a controller's turning deck A's, the strip following
(`a_filter_is_turned_on_the_strip_or_a_controller`; without the
control, it fails). A player's own panel has one too (0bb721b, beside its EQ). **The mixer owes its height now** (2026-12-07): it
reported a minimum of nothing, to owe no width beside the decks and
hide on a phone upright, so the deck view could be made 500 px tall
with the strip's knobs drawn over their labels; it owes its height
while shown, and the view asks some 700 (measured in Xvfb). Tiles
loaded after the view is shown can still ask more than the window then
has -- at the offscreen platform's own 720 px screen the strip still
overlapped, so `make screenshots` gives it a 1600 x 1200 screen.

**A mix's tracks on every waveform, 2026-12-16** {#mix-marks} (the
holder: "mark mixes with tracklists in all the waveforms views where a
tune starts and ends and a tiny text if it fits, or mouseover"). From the
chapters a tile has had since 2026-11-13: the overview tints every other
track, with a line between two and each name at its foot where four
letters of it fit; the decks' scrolling waveforms have a line where one
ends and the next begins, the name of each on its own side. Under the
pointer either says it whole: "2. Name, 20:10 to 24:55". A chapter ends
where the next begins; a tracklist that says otherwise (a cue sheet's
gaps) is read so. Tested in `a_mixs_tracks_are_marked_on_the_waveforms`.

**Beat lights, 2026-12-16** {#beat-lights} (the holder: "a tiny beat
view that flashes main and sub beats for each track and for the output
totals. So we can tell if something is acting up or not following the
right tempo"). In a corner of each deck's scrolling waveform, and at the
other end for all that goes out: four lamps for a bar's beats, the first
red and larger, a small one for the quarters, lit by the grid; **and a
lamp for the kicks heard in the sound** (`hits.h`), since lights off the
grid alone look right over a wrong one. Green within 8 % of a beat or a
half beat, orange elsewhere. A hit is the bass under 150 Hz rising over
two and a half times what it was the last tenth of a second; heard by the
callback at the deck's own fader, so one faded out has none; timed by
when it reaches the loudspeaker. The output's are held against the deck
heard most. On the waveforms, which repaint at 60 a second already and
cost the decks no height. Not told: a track with no bass to hear, or one
whose kicks are meant to miss the beat. Tested in
`the_beat_lights_show_a_grid_that_is_wrong`.

**The decks against the market's, 2026-12-24** {#decks-against-market}
(the holder: "compare with the foremost DJ software on the market ...
snurra should exceed them in every metric"). The decks' heads, lanes and
layouts set beside rekordbox's, Serato DJ Pro's, Traktor Pro's, Engine
DJ's, VirtualDJ's and Mixxx's, from what is known of them, and seen in
Xvfb at 1600 x 900 to 360 x 640, dark and light. **Built the same day:**
the time left red and blinking in a playing deck's last 30 seconds, as
every one of them warns (`snurra_deck_head::ENDING_S`); a deck's key green
where it mixes with the deck heard and red where it clashes, on the
Camelot wheel (`snurra_keys_mix`), as Traktor's and Engine's say it,
nothing on the leader itself; a long title cut with an ellipsis, the
whole in its tooltip (qtkit's elided label), where it was cut at a
letter's edge; the time played or left, a click on it switching every
deck's, kept as `decks/time` (the time left, the default, writing
nothing), as all six do; and the lanes' grid over the track only, where
it ran on into the silence before its start. **And a fault the
screenshots found:** in Traktor's layout no deck showed its BPM or key.
The tunes main() is given are loaded before the window is shown, so a
number's part was asked to lay itself out while hidden, which Qt drops,
and from then on was never told again: its row kept the widths of the
empty labels, the BPM 10 px of the 45 it needed, and a number cut is not
drawn. The head now lays out the row of a number whose width changes
(`relay_out_if_wider`). Tested in
`every_layouts_deck_shows_its_numbers_whole`, every built-in at its
size, opened with it chosen and switched to; the rest in
`a_decks_head_warns_of_the_end_and_says_if_its_key_mixes`,
`a_decks_long_title_is_cut_with_an_ellipsis`,
`a_decks_time_shows_played_or_left_as_chosen`,
`the_lanes_grid_stands_over_the_track_only`.
**Where snurra is ahead:** the lanes zoom from 2 seconds to 10 minutes
(the others stop near half a minute), stacked, side by side or
vertical either way (Serato alone has vertical); six colourings and four
shapes (Traktor has four, rekordbox three); a lane opened into its stems
with each one's switch and FX; a mix's tracks named on the lanes; beat
lights that hear the kicks, not only the grid; the key as heard after
tempo and shift; layouts drawn in Qt Designer (VirtualDJ's skins come
nearest); and the phone's view, which none of the desktop programs has.
**Built from that list, the same day:** a beat counter on every head,
under the key -- bar.beat in a phrase of eight bars, or four where a click
on it chooses so (kept as `decks/phrase`, eight the default as no key),
from the track's own grid, its first beat a bar's first -- and the beats
to the next hot cue, "cue 9", or to the loop's end while it loops, "loop
3" (`count_beats`). Which deck leads the sync, on every head: "LEAD" on
it in its colour, "to A" on the others, the lead the deck heard most with
a beat; a click on any head's locks the lead there, framed, and a click
on the locked one lets it go (`snurra_dj::lock_sync_lead`). Every sync
and key sync goes to the lead, where it is another deck; the lead itself
or no lead, to the first other playing, as before. Not kept: a lock is
for the set being played, as Traktor's MASTER is. The tempo fader's
reach, "+-16%" with its sign, and a padlock drawn while key lock holds,
under the key too. For a finger those small words ask no width of the
deck's row and are drawn only where they fit what the key and the tempo
leave (`snurra_deck_head::set_touch`): on a phone's deck, 155 wide, they
had cut the tempo moved to 9 px. **And four decks fit a 1600 x 900
screen in snurra's own layout:** the window asked 1072 px, now 866.
With four, each deck is laid out as `layout/snurra-four.ui` has one --
its tools under its title, beside the tempo's numbers, where a row of
their own was; its tile's bar (the name it is dragged by, stems, close)
beside its title, where the head's first row had room; its jumps beside
its position, under the tile -- and four lanes of waveform ask 26 px
each, not 40. The bar was beside the effects until the effects grew: the
release choice (73 px) put the effect's box and its knobs' (432 px) past
the 425 the bar left them, and the chain made it 477, so each deck's
effects took a second line and four decks asked 932 px (2026-12-25).
Beside the title the effects have the deck's width to its tempo. The
pads and the key row stay in the tile. With two, a deck is snurra.ui's
as before: folded so at 1200 px, its tools and effects each flowed onto
two lines, taller than the rows they replaced. Tested in
`a_decks_head_counts_the_beat_in_its_phrase_and_to_what_comes`,
`every_head_says_which_deck_leads_the_sync_and_it_locks`,
`a_decks_head_shows_its_tempo_range_and_key_lock`,
`four_decks_fit_a_900_high_screen_in_snurras_layout` (a 1600 x 870
window, every deck's buttons whole, the crossfader and the music in
sight).

**The grid edited on the lane by hand, 2026-12-25** (rekordbox's grid
edit, Traktor's grid tools, Serato's grid edit): "GRID" after a lane's
beat lights, "Edit its grid" on its right-click, or G with the lanes in
focus puts that deck's lane in the mode, framed in the deck's colour,
its bars drawn in it and its beats stronger. The lanes are a Tab stop
now, the lane the keys act on framed, and the mode gives them the
focus; a click does not, so a scratch leaves the keys where they were.
With the focus, the grid edit's keys come before the view's own
(`snurra_deck_waves::takes_key`), as a text field's typing does: G is
Mixxx's crossfader, D deck A's play, T its listen, Z a pad. There a drag slides the grid under
the hand, the zoom's seconds a pixel, drawn with the hand and kept as
one change when let go -- outside the mode a drag scratches, as before;
"1 HERE" or D puts the bar's one at the playhead; "TAP" or T sets the
tempo from the fourth tap on, the mean of the last eight, heard at the
deck's tempo (taps 0.4 s apart on a deck at 1.25 are a beat of 0.5 s of
the track), a gap of 2 s beginning the count again; "-" and "+" move it
0.01 BPM, with Ctrl 0.1, the beat at the playhead held where it is
heard and in its place in the bar; the arrows slide it 1 ms, with Ctrl
10; "UNDO" or Z takes back the mode's changes one by one, a run of taps
being one; Escape or G leaves it. Each change is the deck's grid set by
hand (`snurra_tile::set_grid_by_hand`), kept as the menu's are (`hand/`
in `beats.ini`, sec 3a's *A grid set by hand*), and so laid over the
scans and written beside the music with them (#scans). **The first beat
is now kept within the track's first bar, not its first beat**: brought
into [0, a beat) as it was, the bar's one set anywhere fell back to the
track's first beat, and the lanes' bars and the head's count with it.
"Twice the BPM" keeps the one where it was, which is a beat still.
**For a finger** (a phone's layouts; `snurra_deck_waves::set_touch`),
drawn at the beat lights' height the buttons were some 11 px, a
mouse's: there GRID is as high as its lane and a finger wide, and in the
mode the six are a strip 42 px high under the lanes, a sixth of the
width each, the lanes sharing what is left -- the one in the mode half
of it where there are four, so it is not a line among them -- and the
other lanes' GRID gone meanwhile, their lanes a few pixels high. The
lanes ask the strip's height while it shows and give it back after.
Rejected: a grid change written at each pixel of a drag (a write and a
log line a pixel, and an undo a pixel); a tempo from two taps (a tap is
some 20 ms off, which two make 8 % at 128 BPM). Tested in
`the_grid_is_edited_by_hand_on_its_lane` (the lane alone: a drag of 25
px is 0.5 s at 50 px a second, the downbeat, the taps, a nudge about the
beat at the playhead, five undos in turn, the buttons),
`a_grid_edited_on_a_lane_is_kept_for_the_file` (on the decks: the
deck's grid, `beats.ini` and the scans hold each change, and its undo)
and `the_grid_edits_buttons_are_a_fingers_on_a_phone` (two decks and
four at 412 px: each button 42 high and wider than 32, inside the strip
and apart, pressed at its middle doing its act, the lane in the mode 26
px or more; a mouse's lanes keep theirs; the phone's layout tells the
lanes and snurra's untells them).

**The parts coloured on the lanes, 2026-12-25** (rekordbox's phrases): a
band along each lane's foot, a sixth of a 26 px lane's height to 6 px,
each part the colour its found cue has (`snurra_tile::colour_of_part`:
a drop or a chorus red, a breakdown or a bridge purple, the hook pink,
the outro orange, a verse green, a pattern's part yellow, the first
beat and an intro the cue blue), made to stand 3 to 1 from the lane's
ground by `snurra_mark_on`, a pixel of ground between two parts so a
drop after a drop reads as two. From the parts snurra already finds
(`#parts`), looked for as soon as a deck is on a lane, cue pads shown or
not (`snurra_tile::want_parts`), or taken from what was kept. A screen
reader hears the part a deck is in: "deck A playing, the drop, 1:23 of
4:00"; the tooltip names the part under the pointer, "the drop, 1:23 to
2:10". Tested in `the_lanes_colour_a_tracks_parts_and_say_them`, on a
light ground and a dark one.

**The beat counter in the parts, 2026-12-25** (rekordbox's phrase
counter): where the track's parts are known, the head's count is
bar.beat in the part playing, from the beat it begins on -- a drop four
bars after the first beat had been counted as the fifth bar of the
grid's phrase -- and what comes, after a loop's end, is the bars to the
next part, "breakdown in 8", the bar begun counted whole (so "in 1" on
the last bar's beats); the beats to the next hot cue only in the last
part. Before the first part, and where none is known, the grid's
phrases of eight or four as before. The tooltip and what a screen
reader hears say it in words: "Bar 1 of the drop, beat 4", "8 bars to
the breakdown". Rejected: counting the part's bars in eights within it
(a part is the phrase rekordbox counts, and its length is what a DJ
counts down); a part's own count for the click's four or eight (the
click chooses the grid's phrase, which a part has no need of). Tested in
`a_decks_head_counts_the_bars_of_the_part_playing_and_to_the_next`
(parts kept for the file: before the first, in the drop's first and
last bars, in the last part with a hot cue on a free pad).

**Four decks on a phone, two at a time, 2026-12-25**: four in 683 px
had left the cues' pads a few pixels high, the phone's layouts being
drawn for two. Now a phone shows two, A or C on the left and B or D on
the right, as a four-deck controller's deck buttons switch each side (1
and 3, 2 and 4: Pioneer's DDJ-FLX10, Native Instruments' S4, Denon's
Prime 4), so any deck on one side mixes with any on the other; a button
beside each deck's load, the letter of the deck behind it ("C" on A),
brings that one forward in its place (`layer` in `phone.ui` and
`phone-wide.ui`, `snurra_dj`'s `bring_forward`). The lanes still show
all four, so a deck playing behind is seen, each 20 px on a phone where
a desktop's are 26, the 80 two decks ask: four of 26 cut a 640-high
phone's pads. A deck brought forward is laid out again, as a section is,
since Qt drops what a hidden widget asks: in its FX the roll buttons
were 12 px short. Back to two, the next four start from A and B; not
kept, as the lead's lock is not. Rejected: a layout drawn for four on a
phone (each deck in a quarter of 360 x 640 holds no pad a finger can
hit, and the section's room halves again); one switch for both sides,
"A B | C D" (A could not be mixed with D). Tested in
`every_control_on_a_phone_is_whole_and_within_reach`, four decks at
412 x 683, 360 x 640 and 860 x 364, each section with A and B, then C
and D brought forward by the decks' own buttons, two decks shown each
time; and `a_phones_four_decks_show_a_section_at_a_time_each_for_a_finger`,
reading the decks behind as they would show.

**Open, ranked by what a DJ misses most, each with its cost:**

1. A platter, the record's turn drawn on the head (Serato, Traktor) --
   small; whether it earns its room is the holder's.

**Faults the screenshots found, put right the same day.** With four
decks on a phone's layout, decks C and D showed every section at once
and were not laid out for a finger: a deck added after the layout was
applied was arranged but never told the section shown nor the touch
(`snurra_dj::set_deck_count`). Tested in
`a_phones_four_decks_show_a_section_at_a_time_each_for_a_finger`. In
compact at 1024 x 600 a deck's tools flowed onto a second line that
their part, held to one line's height (a vertical policy of Maximum,
whose cap is the one-line hint), was not given, so "tone" and the
crossfader side were cut off; the part now takes what its flow asks at
its width, and the deck's least height counts the flowed rows at the
width it was last laid out at -- at a widget's first hundred pixels they
had held four decks' window 80 px taller. Tested in
`a_compact_decks_tools_stand_whole_in_their_row`, two decks and four.
The sections' names on a phone were the layout file's words as they
are: now translated where known, a layout's own word as written, the
section still found by the file's word (`section_title`); tested with a
translator installed, `a_sections_name_is_in_the_readers_language`.
**And the phone's test that failed two runs in three**
(`a_phones_decks_fit_and_show_a_section_at_a_time`, "cues asks 416 x
375 and is 860 x 364", or 358 x 587 of 317 x 790): the hot cue pads.
Upright they are two rows of four, on its side one row of eight
(`snurra_tile::set_touch`), and the layout is switched with the music's
section shown, the cues' hidden: Qt drops a request to lay out what is
hidden, so the rows above the pads kept the size they had -- two rows'
height, 87 px, on its side, one row's width turned back -- until
another section was chosen and asked them again. The tile now says so
where it moves them (`snurra_tile::set_touch`), and the deck view asks
every row of a deck its size again once its tile is laid out for a
finger or a mouse (`touch_deck`), the rows the pads are lent to among
them. The test says, when it fails, what in deck A asks the room.

### The way a track is made, then its parts {#parts}

Status:  settled 2026-12-17

The holder, 2026-12-17: "for the auto-cue, not all tracks have the same
structure, you should find the pattern they have first then name the parts
accordingly". `snurra_find_structure` (`sections.h`, `structure.cpp`) says
first which of three a track is, and names its parts by that:

- **club**: a machine's tempo, its bass gone for four bars or more and back.
  Drop, breakdown, hook, outro, as #auto-cues finds them.
- **song**: words timed and sung, or a tempo people play and parts told
  apart surely enough. Intro, verse, chorus, bridge, outro.
- **parts**: neither. Its own pattern in letters, A B A B, like parts one
  letter: what can be said without guessing.

**How.** Two beats at a time by the beat map: the twelve notes against the
track's own usual, thirteen bands' loudness. A cut is where what is on one
side is least like the other, over 8 and 16 units of harmony and 4 and 8 of
sound, parts of ten bars liked best (`cuts_of`). Likeness is of harmony
lined up, and of sound; the letters group by it. Names by weights
(`structure_weights.inc`) over each part's loudness, how much more alike
the others it is, where in the track it stands, its neighbours', and, with
words, how much is sung and how much of that comes again elsewhere. An
intro comes before everything, an outro after.

**Measured** on 44 of the holder's songs whose parts McGill's Billboard set
and the Harmonix set mark by hand, learned on 43 and tried on the one left
out: of the time, 68 in a hundred named right with words from LRCLIB, 56 by
the sound alone, 34 for calling it all the commonest. Verses and choruses
are the sure ones, 74 and 86 in a hundred; a bridge is right half the time.
Cuts within three seconds of a marked one: F 0.53. The grouping into
letters is weak: 0.65 a pair against 0.60 for putting all together.

**Club or song** by two things measured: of 18 club tracks looked at one by
one none whose bass goes wandered over 0.20 % in tempo, and the songs played
by people whose bass rests through a verse began at 0.54; the line is at
0.3. Of 53 club tracks 45 are read as club, the rest as parts, most having
no bass to lose; of the 44 songs without words two are, both a machine's.
**A machine's beat with no words known is never called a song**: "verse" on
a techno track is worse than "part B", and the price is that a pop song on a
drum machine is in letters until its words are there.

Kept with the beats, by the words' file too, so a track whose words come
later is read again. **What it costs**: a track is heard once for its beats
and its parts together (`snurra_heard_of`), its spectra two looks to one
transform with the transform's turns worked out once: 1.9 to 5 s of one
core for a five-minute track on the ml350, where the first version took 14
to 20. What uses it: the cues, the scans' `sections.pattern`,
and the followers (#follow-parts).

### The followers by the track's parts {#follow-parts}

Status:  settled 2026-12-17

The holder, 2026-12-17: "We want the followers to eventually know
structurally what part of a track they are in so they can adjust their
patterns accordingly." `arrange.h`: a chorus, a drop or a hook is played as
the knobs ask, and that is the fullest there is; a verse and an outro held
back -- no ghost notes, nothing between the eighths, a little softer; a
breakdown, an intro and a quiet bridge thin -- no kick or snare, one held
bass note and one held chord a half bar. A track in letters goes by each
part's loudness: in full within 5 dB of its loudest, thin 9 dB under it.

**Parts begin on a bar and a phrase** (the holder, 2026-12-18, seeing it in
the followers' view: "The 4/8/16 fills aren't aligning correctly (one too
early), which means music structure detection isn't 100%"). A bar led
into the next part when the next bar's middle was in it, so a part found
more than half a bar early took the fill a bar early; and *fill every*
counted from the track's first bar, so a track whose phrases do not begin
there -- a pickup, an odd intro -- had every fill out. Now each part
begins on its nearest bar, and one within a bar of a whole number of 4
bars after the one before is put there (`snurra_part_bars`); the fill
every 4, 8 or 16 counts from its part's first bar. Assumed: the holder's
"the fills don't come in at the earliest opportune moment (only 4/4)" is
the same fault seen from the other side, the fills held to the track's
4-bar count rather than the music's; asked (#asked-2026-12-17).

**The last bar of a part leads into the next** with a fill chosen by where
it goes: up, a roll through half the bar; down, a break on the last beat; on
as it was, a turn of a beat. Not out of a part under four bars. A fill asked
for by hand is played over it.

On by default, with PARTS on the rack to let it up (`followers/by_parts`,
kept only where let up). Until a track's parts are known, some seconds the
first time it is followed, all is played in full, as before. **Not heard
yet by the holder**: how thin thin should be is theirs to say.

**Cues found by themselves, 2026-12-16** {#auto-cues} (since 2026-12-17 for
a club track; any other by #parts; the holder: "an
auto-cue point feature and editable names for the cue points that are
auto-filled in. First could be the first starting beat, the second is
the loud part, then breakdown etc."). `sections.h`: each beat's bass
(under 150 Hz) and whole, in dB, against how loud the track gets (what a
fifth of it is over); a bar is full with its bass within 7 dB of that and
its whole within 6; a run under four bars is a fill and the part goes on;
a place is the beat the change is greatest at. From it the first beat,
the drops, the breakdowns, the hook (the catchiness meter's) and the
outro, in time order, six at most so two pads stay free, named and
coloured by what they are. Read on a thread of its own once the beats are
known, 1 to 2.5 s a track, and kept in the cache with a version, the
file's stamp and the grid. **On a deck, for a track with no cues of its
own; until a hand sets, names, moves or clears one, and then all are the
person's**, kept in `hot-cues.ini` and never found again -- all cleared
is kept too. A pad's right-click has "Find cues in this track", which
fills the empty pads beside cues set by hand, and "Find them by itself"
(`cues/auto`, on by default). Tried on ten of the holder's tracks and
read, not heard: "Show Me Love" drop 0:15, breakdown 1:31, drop 1:45.
Tested in `a_tracks_parts_are_found_where_they_begin` and
`a_decks_cues_are_found_and_named_until_a_hand_takes_them`;
`SNURRA_SECTIONS_FILES=list ... the_parts_of_files_named` prints a
list's.

**Hot cues, built 2026-12-07** -- the other thing every DJ program has
and snurra lacked (Traktor's, rekordbox's, Mixxx's; 31 of the 132
mappings Mixxx 2.5 installs bind `hotcue_1_activate`). Eight a track
(`snurra_tile::hot_cue`): pressed where none is set, one is set where
the track is heard, on the nearest beat where it has a grid (a DJ
program's quantize); pressed where one is, the track goes there and
plays on as it was; a right-click clears. Kept with the track -- by
its kept key (beats.h), path and sound track -- in the person's data,
`hot-cues.ini` under `$XDG_DATA_HOME/snurra`, not the cache: set by
hand, they are not a cache's to lose; and with no stamp, so a file
retagged keeps its places. A deck shows them as a row of eight pads
(a window's tiles do not), each learned as `ch_N_hotcue_K`, and as
numbered flags on the waveform; a Mixxx mapping's `hotcue_K_activate`
and `hotcue_K_clear` import as them. Tested in
`hot_cues_are_set_gone_to_and_kept` (a WAV with a kept 120 BPM grid,
pressed at 1.204 s and set at 1.000; played on, the controller's pad
takes it back and it plays on; cleared; a second kept into a new deck
view; without keeping, or without the snap, it fails). The suite keeps
its own `XDG_DATA_HOME` since. **A saved loop** (2026-12-11,
rekordbox's memory loop, Serato's saved loop -- the holder's "anything
that is now standard"): a hot cue set while a loop plays keeps the loop,
placed at its start with its length; pressed, it goes there looping, the
loop's slip as any loop's, slip's hold not applied (held, it would leave
the loop at once). Its pad shows the loop's two ends over its colour
bar. Kept as a fourth row of lengths after the colours in
`hot-cues.ini`, written only where a loop is saved, so a file kept
before reads as plain cues (`a_hot_cue_set_in_a_loop_saves_the_loop`,
failing with the loop not entered). **Its first pass, 2026-12-12:** the
pad's jump, as every jump of a playing tile, starts the new place a
lead on (latency + 50 ms, so it lands in time), so the deck's history
began past the loop's start and the deck could not turn it; the tile
caught it only a tick past the end, 100 to 150 ms of what follows the
loop heard, and its catch was the same jump, so every pass went so.
The test's 60 ms margin saw it 2 times in 5. Now a seek into a loop
reads from the loop's start (`start_at`'s `read_from`, a second at
most) and keeps the frames up to the place in the history as if
played: the deck turns the loop from its first pass. The test asserts
the deck never missed a turn, which fails every time without it. **Instant doubles** (2026-12-12,
rekordbox's and Serato's): a track another deck has, loaded on a deck,
starts where that deck is -- its position read off the clock as the
load is made -- at its tempo, key lock and shift, playing if it plays;
any other track starts at its start (`a_track_loaded_twice_is_an_instant_double`).
Always, not a setting: rekordbox has it on by default and loading the
same tune twice wants nothing else. **A phase meter** (the same day, Traktor's;
Serato and rekordbox show the same offset as beat markers): under each
deck's tempo a bar from the middle, as far as its beat is from the
deck heard most's -- a whole beat the width, ahead to the right --
green within 2 % of a beat. Read ten times a second with the head; the
leader chosen with the browser's marks (playing, loudest after its
fader, a grid). None on the leader, a deck stopped, or one with no grid
(`a_phase_meter_shows_a_deck_against_the_one_heard`: an instant double
near 0, moved an eighth of a second on +0.25; with the sign the other
way, it fails). **On a controller's lights** too (the
same day): a pad bound to a hot cue is lit while it is set, and a Mixxx
mapping's `hotcue_K_enabled` output lights it (24 of the 132 installed
mappings have one); tested in `a_mappings_lights_show_the_deck_playing`
(dark, set and lit, cleared and dark; with the light's state left at
none, it fails). **Named and coloured, 2026-12-10** (Traktor's,
rekordbox's and Mixxx's have both): a cue's menu, a right-click on its
pad, names it, gives it one of seven colours, moves it to where the
track is, or clears it, which a right-click alone did before. A finger
has no right button, so on a phone a cue could not be cleared at all:
held, a pad opens the same menu and does not go to the cue. The name is
on the pad and by the number in the scrolling waveform, the colour there
and on the stripe; kept after the eight places in the same line, so what
was kept before reads as it did, and none chosen keeps nothing.

**The holder's third trial, 2026-11-25 -- open:** "good work, couldn't
figure out how to do scratching at all there are quite a few duplicated
controls, and if we want that expanded EQ on each channel we should open
it manually using an EQ? button, just like traktor has a lot of hidden,
rarely used but useful features. If you don't open too many of them then
they don't fill up your screen." So: **no control twice on the decks** --
what the head and the mixer hold, the deck's own panel does not show --
and **the expanded EQ, the drawn line, opened by hand** from an EQ button
on the channel's strip; rarely used things hidden until asked for, as
Traktor's are. And scratching, which needs steps (2) and (3) below. **Built the same
day:** beside the mixer a deck's tile is in mixer mode
(`snurra_tile::set_on_mixer`): its play, cue and sync (on the head), its
level and the drawn EQ (on the strip) and its BPM-and-key readout (on
the head) are not shown, leaving what only the deck has -- the seek, the
jumps, the loop, the tempo and the key. Each strip has an EQ button, its
deck's drawn EQ opened on the deck and closed again
(`snurra_tile::set_eq_open`). Without room for the mixer -- a phone's
width -- the mixer tells the decks and the tiles show their own again.
Left, for the holder to see: the tile's own title row, with its close
button, still names the track the head names. Tested in
`no_control_shows_twice_on_the_decks` (with mixer mode not set when a
tile is installed, it fails). **Step 2b built 2026-11-25: a tempo fader at
each deck's edge**, long and vertical, as Traktor's and a turntable's:
+-16 % in tenths, the middle caught within half a per cent while held,
a double-click back to it -- **slower at the top, faster toward the
hand, as Technics' and CDJs' run (an assumption: the holder's hands may
expect the other way)**. Beside the mixer it is the deck's tempo and the
panel's compact one is not shown; at a phone's width it hides with the
mixer, asking nothing of the narrowest view, and the panel's returns.
Read back from the tile ten times a second. Tested in
`a_deck_has_its_tempo_fader_at_its_edge` (up 8 %, 0.92; down 3 %,
1.03; the tile's 1.05 shown; with the direction flipped, it fails). **Open, asked
2026-11-25: the drawn EQ as the master's (3b).** Decided 2026-11-24 that
the player's drawn EQ is its master EQ; the master section since has its
own three EQ knobs on all that goes out. **Settled 2026-12-18, The EQs:**
a track keeps an EQ of its own, and **the master's EQ is drawn**: the line
of every band under its three knobs, which move its parts as a channel's
do, applied once to all that goes out (`snurra_engine::set_master_eq`,
kept in a set as its knobs and its shape, a set of before read as its
knobs). A channel's EQ was three knobs by default, as most controllers
have, until 2026-12-30, and is the line since (`eq/shown`,
#eq-line-everywhere); and
**each has kill switches**, L, M and H under its knobs: the part gone and
its knob where it was, as a mixer's kill (`snurra_eq::kill`); a
controller's kill buttons are the same switches, and a knob all the way
down still kills. On a phone the switches are left out, three under two
knobs being less than a finger each. The spectrum stands behind the knobs
where the line is not shown, as on a mixer's strip. Tested in
`the_master_shapes_all_that_goes_out`, `a_tiles_eq_is_shown_as_chosen`
and `a_mappings_mixer_and_transport_reach_the_decks`. Moving the drawn line there too
changes what a window's EQ does today -- the track's, under its panel --
into the whole output's, and a window would then have no EQ of a track
of its own. Built either way the rest of the master stands; the
holder's word after trying the master section decides whether the line
moves.

**A usability walk, 2026-12-08** (the holder: "go through the UI to
find gaps and issues with usability"): the deck view grabbed headless
at 1600 x 1000, two and four decks, empty, and at a 1366 x 768 laptop's
size, each looked at. Found and put right:
- **At 768 px the mixer's knobs were drawn over their labels and a
  deck's own controls cut off at its bottom** while the browser below
  kept empty rows. The cause was not the space: the browser's status
  line was a word-wrapped label, which puts a whole layout on Qt's
  height-for-width path, and there the decks were given less than
  their least height. It is clipped now, its text whole in its tooltip
  (it owes no width, as the wrap was for: a phone's). With it the deck
  row honours its least height; a strip knob is 1.75 lines rather than
  2 (the strip asked 373 px, 338 now); the browser's list may shrink to
  three rows before the decks do; the deck row shares spare height
  rather than holding its full preference. **Its share, 2026-12-13:**
  a layout shares the whole height by stretch, not what is over its
  parts' least, and at 1 to the waveforms' 2 and the list's 3 the
  decks' share was under their least height at every size a screen
  has: at 1440 x 900 with two tracks loaded the channel faders were
  some 45 px, the list 200 (seen in Xvfb). At 6 a 1366 x 700 deck view
  is exactly as before (faders 65, list 83, waveforms 103) and at
  1280 x 900 the faders have 158, the list 147. Stretch 0, as the other
  layouts give the decks, took the faders' full 136 at the laptop and
  left the list under two rows (`the_faders_have_their_throw_before_the_list_grows`).
- **A deck's head spread into gaps** and spent a line each on "Into a
  window" and its crossfader side: those share one row under the head
  now, the head keeps its own height, and spare height goes below the
  deck's tile.
- **The head showed the file's ending** ("Night Drive.wav") where the
  browser shows "Night Drive": the ending is dropped where there is no
  tag title.
- **"player", "MASTER", "render" and "learn" read as labels**, flat:
  framed as buttons now; and the hot cues' eight pads, flat until set,
  read as a row of numbers: framed always, a set one bold. A deck's own
  row of words -- "Into a window", its crossfader side, listen, fold and
  unfold -- framed too on 2026-12-13: flat, they read as the deck's
  state. And a toggle that is on -- Auto DJ, MASTER, PAD, learn -- is
  drawn in the highlight colour (`snurra_show_on`): Fusion's checked
  button is a shade darker than its unchecked one, so a running Auto DJ
  looked the same as one stopped. Its size is the same either way.
- **The Key column cut "12A Dbm" to "12A D..."**: seven letters wide.
Noted, not changed: at 1600 x 1000 the channel faders are short, since
the waveforms and the browser take the spare height first (Qt shares
height below what each prefers by its own rule, and two attempts to
weigh it toward the decks changed nothing measurable, so neither was
kept -- settled 2026-12-13 by the decks' share, above: at 1 it was under
their least at any height, so small changes moved nothing); a deck's
tile repeats the title the head shows; "key" and "in key" say little
without their tooltips.

**The holder's answers, 2026-11-25:** "1. where the master section goes
is irrelevant at this point, just make it contain the controls we need,
and make it open/close. 2. not readable maximized is the waveform not
being granular and still having poor performance 3. Yes we should have
a mode where it runs up, like other players especially if its used on a
long screen." **(f) built the same day:** a fourth layout, "Vertical,
time running up" (`vertical up`), the lane turned the other quarter, what
is to come above the playhead; a scratch on it pulls forward by dragging
down, against time as on the others (`the_waveforms_layout_is_kept_as_chosen`;
with the name not read back, it fails). **(c1) granular, built the same
day:** the player's waveform -- the tile's, under the picture -- is read
at 4096 columns, as fine as a 4K screen is wide, where 1024 were
stretched two pixels and more a column across a maximized window (16 KB
a track, kept); it is drawn as two filled outlines, played and to come,
where it drew a line a pixel with the pen changed at each (0.58 ms a
frame at 1900 wide to 0.14); and on both it and the decks' waveforms,
where a column spans several pixels the edge runs from one column's peak
to the next instead of in steps. Measured on the way and ruled out: the
picture scaled to a maximized window on the UI thread costs 2.9 ms a
frame (640 x 360 to 1920 x 1080, smooth), so it is not the slowness.
Tested in `the_players_waveform_is_fine_and_cheap_maximized` (kept at
4096; under 4 ms a frame; at 1024 it fails). **And the decks' lanes
kept, the same day:** each lane is two images, the track drawn in the
colour to come and the colour heard, column g of them the track's time
from g to g + 1 pixels at the zoom; a frame shifts them by the whole
pixels the track moved (in place, a row at a time), draws only the
columns uncovered, and copies the left half from the one and the right
from the other a fraction of a pixel offset; drawn whole again when the
zoom, the lane or the ground change, a seek jumps past it, or new peaks
come -- at most four times a second while they arrive. (Peaks that came
within the quarter second were left for the next frame, and a deck
standing still asks for none: a track loaded and not yet played showed
no scrolling waveform until it played, seen in Xvfb 2026-12-13. The view
now asks again until they are drawn, and is still after,
`a_deck_standing_still_shows_the_peaks_that_come`.) Measured moving
a sixtieth of a second a frame, as a 60 Hz screen shows it: 2.9 to 3.3 ms
a frame at 8 s across (5.4 drawn whole) and 1.1 to 1.3 at 600 s, at load
20; what was kept and shifted for ninety frames is what a fresh drawing
at the same place shows, 0 pixels of 760000 different (with the new
columns drawn at the wrong edge, 53009, and it fails). **(e) built the same day:
the master section.** In the engine, after every deck's sum
(`snurra_engine::master`): an EQ of three parts, the decks' own
isolator, run only when not flat; a level eased over some 10 ms; and a
limiter, on by default, whose ceiling is full scale -- it takes off at
once what would go over and gives it back over some 100 ms, and never
touches a sum that stays under, so an untouched mix goes out exactly as
it was and no exactness test moved; a peak and the limiter's most taken
off, for a meter. On the decks, MASTER in the crossfader's row opens and
closes a master strip at the right of the channel strips: LEVEL, HI, MID
and LOW knobs (snurra's own), LIMIT, a meter of the peak sent out from
-48 dB to 0, and the dB the limiter takes off while it does; each read
back from the engine. The engine is the process's, so it is the
player's master as much as the decks'. **And in the player** (the
same day; the holder: "In the player we mess around mostly with the
master section"): "master" in the window's bar opens and closes a small
window of its own beside the player with the same strip -- one builder,
`snurra_master_strip`, and one refresh, `snurra_master_refresh`, for
both views; a window rather than a row of the panel, so opening it moves
none of the lanes (`the_players_master_opens_from_its_bar`; with its
strip given no engine, it fails). **Reshaped the same evening** (the
holder: "The master section is mainly for the decks, it should come in
somewhere on the decks window. When we play decks we are primarily
concerned with fitting everything in one window. But the player should
extend its tiles with different stuff downwards. And/or have them
separate into windows."): on the decks it stays a strip of the mixer, in
the one window; in the player "master" opens a **drawer under the panel,
its width**, the same controls laid as a row, and the drawer's own
"window" button puts it in a window of its own, which closed brings it
back as the drawer -- the shape a player grows by, downward or apart.
The window's see-through shape takes the drawer in. Tested in the same
test (the drawer in the window, apart in its own, back on closing; with
the closing not heard, it fails). **A player not seen draws
nothing** (the holder, the same evening: "The player window and the DJ
decks can coexist simultaneously, but unlikely to be used simultaneously
so stop redrawing the player if it's behind the decks window or
minimized"): a window is quiet while minimized, not exposed, or behind
the decks it follows -- the decks say in their answer to FOLLOW where
their window is and whether it is in front, and one wholly over the
follower hides it, since X11 does not tell Qt reliably that a window is
covered. Quiet, its tiles pull no pictures and draw no playhead, time or
slider (`snurra_tile::set_quiet`); their clocks and logic go on, so they
are right the moment they are seen again. Tested in
`a_window_follows_the_player_on_the_decks` (quiet minimized, not when
brought back, quiet behind the active decks; with being behind ignored,
it fails). Found on the way: a tile with no picture has no frame timer,
which the first version stopped regardless -- a crash in the follower
test before it was guarded. Tested in `the_master_shapes_all_that_goes_out`
(untouched exact; half the level, half; eight times over held at full by
the limiter and not without it; the mid killed, silent; the meter's
peak; with the stage not run, it fails) and
`the_master_section_opens_and_closes` (with the level knob not reaching
the engine, it fails). So: **(e)** the master section is built where it falls,
with the controls a master needs, and opened and closed like the strip's
EQ; **(c1)** the waveform maximized wants finer detail and less cost --
the player's tile waveform, whose overview of 1024 columns is stretched
to the window, as much as the decks'; **(f)** vertical lanes can run up
as well as down.

**One player or its decks, for now** (the holder, 2026-11-24: "For now
let's avoid the more complex features and stick to a single
player/decks, at least in the UI, if two of them are running
simultaneously they output separately and don't depend on each other";
asked, one instance is **one set, shown as the player or as the decks,
switched between**; and "the second one opens as a plain tile but can
either be dragged into a player or be made into a player of its own.
They can be dragged between other tiles or players too."). This narrows,
in the UI only, what is above -- the machinery stays, and the switch runs
on it:

- **The switch:** the window's "decks" hands its player to the decks and
  the window goes; the decks' "Into a window" hands it back. Not both at
  once: the window that followed the decks (2026-11-23, "leave the window
  open as a follower") and the decks' "In a window too" are off the
  screen, which also sets aside "two linked windows" asked earlier today.
- **No nesting on screen:** a player arriving on the decks unfolds across
  them by itself, so the decks' Unfold and Fold buttons go, and the
  listen button's menu of a nested player's tracks with them.
- **Tiles still travel:** a second snurra opens as a plain tile; it is
  dragged into a player or made a player of its own, and tiles go between
  players by drag, as before.

**Built the same day.** The window's "decks" hands its player over and the
window ends (`a_window_opens_its_player_in_the_decks`; left open, it
fails). A player arriving on a deck unfolds once faded in
(`snurra_dj::set_unfold_on_arrival`, on by default, `SNURRA_EMBED_VERSION`
7): a host -- or a test of the machinery, unfold, fold, a ride written
back, a deck started by hand -- turns it off and calls `unfold()` itself.
A player needing more than four decks at once cannot unfold and stays
whole on its deck, the one case where a nested track's socket
(`plug_track`) is still reached, which its test now uses. Unfold, Fold,
"In a window too" and the listen button's menu are off the screen; the
decks remember a deck is part of an unfolded player by a flag of their
own, where "Into a window" had asked whether Fold was visible. Found on
the way: closing the decks mid-handover crashed -- QWidget's destructor
deleted the server after the private part had gone, and an aborted
socket's "disconnected" ran the handover's fade-in on it; the sockets'
connections are now cut first in `~snurra_dj`.

**The player's EQ is the main EQ; a channel has its own** (the holder,
2026-11-24: "When we bring out the eq in the player it is the main eq,
for each channel on the mixer we also have gain, 3ch eq and possible FX
inserts etc."; asked, the player's EQ is **the player's master EQ**, one
EQ for its whole output, not a track's). So two stages, kept apart:

- **The main EQ**, the drawn line of up to twelve bands (`snurra_eq_line`)
  in the player's one control panel, is the player's: it shapes the
  player's whole mix after its tracks are summed, as a mixer's master
  section does.
- **A channel strip** -- a deck's on the mixer, and so a lane's, a
  channel being a deck being a lane -- has its own gain, a three-band EQ
  (knobs, as a DJ mixer's), FX inserts when there are effects, then its
  fader, then the crossfader.

**Where the code differs today:** the EQ is a track's own (`state.eq` on
each tile, carried by a handover), applied on that track's deck, and the
drawn line edits the tile whose panel is out. The move: the line edits
the player's master EQ, applied once to the sum; the per-track EQ
becomes the channel strip's three bands. Open in it, to settle when
building: what a handover carries -- the strip's EQ goes with the
channel, the master with the player -- and what a track's EQ kept from
before (a saved state, a handover from an older snurra) becomes;
the likeliest reading is its channel's strip, since it shaped that one
track.

**A layout that matches the hardware in front of you** (the holder,
2026-11-20: "we must not forget the user who will want to configure
snurra exactly according to the layout they see in front of them on a HW
controller. Auto generated controls can't be mapped to hardware for
example.")

- **Two layers, kept apart.** The tree above -- decks a train unfolded
  onto, players inside decks, a socket on every tap -- is made and
  unmade as the music moves, so none of it has a name that lasts. A
  controller binds to what lasts: **slots**, laid out by the person to
  match their controller -- deck 1 to 4, a channel strip each (fader,
  EQ, gain, a cue button), the crossfader, the effect units, the browse
  knob, the listeners' plugs.
- **The tree is put into the slots, never bound to directly.** Deck
  slot 1 shows and controls whatever deck the train has unfolded onto
  it, or the player a person loaded there; when that changes, the knob
  under the hand still means "deck 1's tempo". A slot with nothing in it
  is a slot, not an absence.
- **The person's layout is what is saved** -- which slots exist, in
  which order and place on screen, which deck slot sits on which side of
  the crossfader -- and a controller's mapping names slots and their
  controls ("deck 2 / tempo"), the same names in MIDI learn, in a mapping
  file and on the wire. Automatic things only ever fill slots.
- **A hardware cue button is a plug with a fixed place**: it moves its
  listener's plug to its slot's tap, so the dynamic "listen here"
  sockets and a controller's fixed buttons are one mechanism.
- The phone's cut-down view is a layout of fewer slots, not other code.
- **Remapping is live and in place** (the holder, 2026-11-20: "a context
  sensitive easy remapping method, for example to alt+click_hold on a
  control then twiddle a knob to set it to that one. so remapping can be
  done easily live, this requires that we filter out controller noise so
  we know the one thing that is being tweaked and ignore if unsure until
  a clear signal"). Alt held and the pointer held on a control listens;
  the one control moved binds to that control's slot. Against noise:
  listening starts before the press, so a control that chatters
  untouched (a worn pot, a jog's drift) is known and set aside; clock,
  active sensing and other system messages are never candidates; a
  binding is made only when exactly one control shows a clear change --
  a note on, or a run of values over a real part of its range -- and two
  moving, or none clearly, binds nothing and says to move just one. The
  same movement tells what the control is: absolute, a relative encoder
  (about 64, or 1 and 127), a 14-bit pair (CC n and n + 32), pitch bend.
  A control in no slot offers to make one. The gesture is the same for
  MIDI, HID and a key.
- **Named on both ends, so a mapping reads as text** (the holder,
  2026-11-20: "we wanna be able to name the controls on both ends, so
  they can be reasoned about in text as well ch_1_gain -> ch_a_gain etc.
  So they are readable instead of just numbers (which we do allow) but
  we allow (re-)naming, the name is just an alias for controller
  index"). A hardware control has its index -- port, MIDI channel,
  message, number -- and the person may give it a name, an alias of that
  index: `ch_a_gain`. snurra's receiving controls are named from their
  slots, `ch_1_gain`, renamable the same way. A binding is one line,
  `ch_a_gain -> ch_1_gain`, either side written by name or by number.
- **A name belongs to its player's process.** A second player -- an
  emergency one, a prepared mix for when something technical or human
  goes wrong, its play and stop on a button of their own -- is a process
  of its own, not a prefix in the first's names (the holder, correcting
  `main_*` and `emergency_*` the same day: "that player is a separate
  process ... they can't live in the same namespace"). Each player is
  known by its name on the wire (sec 3b's sockets), its controls named
  within it, and a binding says which player it reaches. How a
  controller reaches a second process -- each subscribing to the device,
  which ALSA's sequencer allows, or one passing it on over the wire -- is
  settled with step 6.

**The view's layout from a Qt Designer file, 2026-12-08.** The holder, the same day: "We need at least one of the layouts to look
like traktor, and some other software. Maybe the qt designer could be
used to create custom layouts? or a modification of it?", and "Layouts
are only for the deck view." **Built:** the deck view is six slots --
`set` (an unfolded player's timeline), `waves` (the waveforms stacked),
`decks` (the decks with the mixer between them, arranged as the person
arranged them), `buttons` (player, MASTER, render, layout, learn),
`crossfader` (with its sides' letters and the headphones' chooser) and
`browser` -- and a layout puts them in place (`snurra_layout`,
layout.h). **A layout is a .ui file as Qt Designer writes it**: box,
grid and form layouts with their stretches, vertical or horizontal
splitters (heights dragged by hand, as Traktor's browser), spacers,
plain containers, and each slot an empty QWidget named after it; a slot
a layout leaves out is hidden, never gone, and a file that is no layout
or names a slot twice is refused with the view as it was. Built in, as
files in `layout/` carried as a resource: `snurra` (as before), `traktor`
(buttons across the top as its header, then a splitter of the waveforms,
the decks with the crossfader under the mixer, and the browser),
`serato` (the decks above the waveforms, as Serato DJ's), and
`compact` (no waveforms, for a small screen). The decks' "layout" menu
chooses one, opens a file of the person's own ("From a file..."), and
saves the one in use to edit in Designer ("Save this layout to edit in
Qt Designer..."); the choice is kept as `decks/layout`, Default writing
nothing. Qt's own uic accepts all four built-ins.
**Rejected:** Qt's UiTools loader (QUiLoader) -- 546 KB more, linked
into the player and every program that compiles snurra.pri, to read
far more than a layout needs, and it would make Designer's own widget
classes appear in the view; a modified Designer -- a second program to
keep, where the stock one already writes what is needed. snurra reads
the subset itself over QtCore's XML reader (some 250 lines).
Tested in `the_decks_take_a_layout_from_a_designer_file`: each built-in
places its slots once; a broken file and a slot placed twice are
refused; switched to Traktor's, the waveforms, decks and browser share
one vertical splitter under the buttons, the loaded deck stays loaded,
and the choice is kept for the next deck view; the person's own file
without the waveforms hides them; Default removes the key (with unplaced
slots left showing, or the choice not kept, it fails).
**The mixer, a slot of its own (2026-12-08, the holder: "split the
mixer out of the decks slot"):** a layout that places `mixer` takes it
out of the decks' grid, the decks closing up side by side, left and
right as before, its strips still in their sides' order; one that does
not keeps it between the decks, so every layout made before it was a
slot reads as it did. Before a layout is put in, the mixer is lifted
out of whatever the last one made, since that goes with it (left
there, it was deleted with it: a crash, in the test). A new built-in,
`side`, puts it beside the decks with the crossfader under it, as a
club mixer stands. **A deck's least height from its controls (the same
day):** a deck frame had a fixed least height of eight lines where a
loaded deck needs some eighteen, so four decks were cut off at their
pads in every layout -- in `compact` too, its browser below holding
empty rows. It asks what its controls need now, eight lines at least.
The cost, measured: four decks with the waveforms ask some 1020 px of
height, more than a 1000 px screen has (what a window manager does
with a window wanting more than the screen was not seen here);
`compact` (no waveforms) shows four decks whole in 975 and is the
layout for four decks on such a screen; two decks at 768 px are as they
were. It brought one fault to light at a phone's 412 px: the browser
sized Artist only on becoming narrow, from the width it had then, and
with the decks' new heights the list settled narrower afterwards, the
name falling under half; it sizes Artist at every narrow width now,
counting Key as the 7 letters it was widened to, the name keeping half
(`the_dj_player_loads_two_decks_and_crosses_them`: Name 182 of 370
before, 187 after). Tested in the same test: between the decks in
column 1 with deck B in 2; in `side` out of the grid, to the right of
deck B, B in column 1; back in Traktor's, between again (with the decks
not closing up, or the mixer not lifted out, it fails).
**A deck's own controls, slots of a deck's layout (2026-12-08, the
holder: "make a deck's own controls slots for layouts"):** a deck is
eight parts -- `title` (its letter, title and artist), `bpm`, `key` (the
key heard and how far the tempo is moved), `time` (left), `transport`
(cue, play, sync), `tools` (into a window, fold, unfold, listen, the
crossfader side), `tile` (the track's waveform and controls, or what an
empty deck says) and `tempo` (the fader) -- and **the layout inside the
file's `decks` slot is one deck**, laid out the same way and given to
every deck, so Designer shows a deck where the decks go. A file whose
`decks` holds nothing has snurra's deck; parts left out are hidden, and
the tempo fader stays hidden when the mixer shows. Each built-in now
carries its deck: snurra's as before (the head's two rows, the transport
under the time), Traktor's with the title and numbers along the top and
cue, play and sync along its foot under the waveform, compact's head on
one line and its tools at its foot (on the head's line too, they left
the title five letters at 1400 px). Rejected: a deck layout in a file of its own -- a second file
to choose and keep in step, where one file already says where the decks
go. It brought a fault to light in the view's layouts too: a slot
hidden because the last layout left it out was read as hidden by its
own choice, so compact (no waveforms) then snurra's kept the waveforms
hidden; a layout now remembers what it hid. And a deck switched from
Traktor's to compact kept Traktor's places in two runs of six, its
size unchanged and so nothing laying it out again; a layout put in is
laid out at once. Tested in `the_decks_take_a_layout_from_a_designer_file`:
every built-in's deck places all eight parts; the transport above the
tile in snurra's, under it in Traktor's, beside the title in compact's;
a deck without tools or the fader hides them, the fader staying hidden
with the mixer shown, and a deck added afterwards is laid out the same;
a file whose decks hold nothing has snurra's deck; compact then
snurra's shows the waveforms again (without the memory of what was
hidden it fails, and without laying out at once it fails, in 9 runs of 10).
**The hot cue pads, a ninth part (the same day):** `pads`, where a
deck's layout places it, takes the tile's row of eight pads out of the
tile, lent as a window takes a tile's drawers out -- still the tile's,
shown and hidden by it, given back when a layout no longer places them
or the deck lets the tile go, and deleted with it; a layout without it
keeps them in the tile, so every layout made before reads as it did.
Traktor's places them under the tile, over the transport. A controller
finds them in the deck, not only in its tile. Tested in the same test:
in snurra's in the tile, in Traktor's in the part between the tile and
the transport, back in the tile in snurra's again, and a track loaded
again in Traktor's leaves one row of pads (without the lending it
fails; without giving them back at unload and deleting them with the
tile, two rows stay).
**The tile's other rows, parts too (the same day, the holder: "make the
tile's other rows slots too"):** each row of a tile's controls is a
widget now, and lent as the pads are: `jump` (play, cue and the jumps),
`position` (where it is, the envelope, the loop), `level`, `speed` (the
tempo and the beat heard), `keys` (key lock, shift, key sync, sync) and
`eq`, besides `pads`. Given back, a row goes in before the first of the
rows after it still in the tile, so the tile reads as it did whatever
was lent. Traktor's places the position and loop and the pads under the
tile, and the jumps beside cue, play and sync at its foot; the EQ stays
in the tile, Traktor's being on its mixer. The player's windows lay
their tiles out as before. Tested in the same test: in Traktor's the
jumps, the loop and the pads in their parts and the EQ in the tile,
and back in snurra's the rows in their order again (giving a row back
at the end instead, or lending only the pads, fails it).
**Crates**, "Playlists" on the screen since 2026-12-20 (#onward) (2026-12-12; Serato's crates, rekordbox's playlists -- the
holder's "anything that is now standard"): lists of tunes made by hand,
each an `.m3u8` of whole paths in `$XDG_DATA_HOME/snurra/crates/`, so
Mixxx, Traktor or any player reads them too. Right-click tunes, "Add to
crate" with each crate and "New crate..."; the "Crates" button beside
"Folder..." shows one in place of the folder, its Folder column each
tune's own, and "Back to" the folder. In a crate, "Take out of" it. The
crate shown is remembered as a folder is, and the folder it was opened
from with it (`library/before_crate`), so a start in the crate has its
way back -- without it the menu had no "Back to" and Up was greyed
(2026-12-13). Written whole through a file
renamed over it; a tune already in it is not added twice; a name with
a slash, or starting with a dot, is refused, so nothing is written
outside the folder (`a_crate_lists_the_tunes_put_in_it`). Rejected: a
crate as a list in snurra's settings, which no other program reads.
**The night's history** (the same day, Serato's and rekordbox's
History): a deck in the deck view adds each tune it marks played to the
crate "History 2026-12-12", dated by the evening -- six hours before
the moment, so a set past midnight stays the night it began -- local
files only (`a_track_heard_is_marked_played_in_the_browser`). A window's
tiles keep none: listening is not a set.
**The browser's three views (the holder, 2026-12-12: "the music browser
to support dir view also ... a first class citizen, easily switchable",
"both enter exit dir type view, and ... a tree view"):** List, every
tune a row as before; Folders, one folder at a time, entered by a
double-click or Enter and left by Backspace or the arrow above the list
(the folder come out of chosen) -- and since 2026-12-13 ("the folder
view has no back entry/button?") by an "Up" button that reads as one,
the parent-folder icon beside its word, framed and a finger's size on
touch, and by Back: a phone's (`snurra_step_back`, after popups and dialogs,
before the app goes behind) and a mouse's back button; and out of a
crate to the folder it was opened from, as the Crates menu's "Back to",
where a greyed Up had read as a dead end; Android's storage,
/storage/emulated/0, named "Phone" above the list rather than "0"; Tree, the folders opened in place.
Three buttons before the search and Ctrl+1, 2, 3; where the buttons
fold (a finger, a narrow window) one button named for the view, its
menu the three. The choice is kept (`library/view`, written only when
chosen). One model, `library_folders_model`, over the search's and
sort's own rows, so a tune is found, sorted, tagged, marked and tinted
alike in all three; its folders are the Folder column's -- for a crate
from where their paths part -- and a folder appears only where a tune
is, so a search narrows the folders too. Folders before tunes, by name
as people count. Remade whole when the rows change under folders, once
a batch of tunes found or tagged (`hold()`, `release()`); the list as a
list is never remade, its rows the search's one for one, following each
change -- **2026-12-15**, the holder on the Fold3: "the loading and
selection is slow triggering bugs making the view almost impossible to
use". Remade for every row, flat too, 3000 tunes listed and tagged
remade it 6014 times, each one clearing the list and scrolling it back
to the tune chosen under a finger, and the choice was lost at the end;
a sort by name re-sorted it for every title read. A batch of tags is
sorted and searched once. And a tune chosen was never found again after
a remaking at all: a folder is kept as its names after a "/", and a
tune's path starts with one too, so it was looked for as a folder; a
tune is looked for first now. Across a remaking, the folder entered, those
opened and the rows chosen are kept by name, and the list stays where it
was scrolled (`a_large_library_lists_and_is_tagged_without_remaking_the_list`,
all three views: flat 0 remakings, under folders a batch's worth at
most). **Tags are no remaking at all since 2026-12-18** (the holder: "the
huge dir loading slowdown when snurra is started"): a tag moves no tune
into another folder, so a sort under folders keeps the folders and puts
each one's tunes in their new order, a layout change and no reset, with
what is open and chosen as it was. The holder's 10,714 tunes over NFS
were remade 79 times in the first two minutes after the start, up to a
second of the window each, and are remade only while the folder is first
read now; and sorted again at most every second and a half while tags
come, not for each batch, as ten thousand names compared as people count
were most of what was left. The window's own thread spent 3.7 s of the
first 40 where it spent 7.0
(`tags_coming_in_move_tunes_within_their_folders`). `shown()`, the
browse knob and Enter follow the view: a folder's own tunes, the tree
in its order. A folder of the browser's slot (`folders`, below) is
still the top folder; Folders and Tree are inside it. Tested in
`the_library_shows_its_folders_entered_or_as_a_tree`.
Where the search would still be left less than ten letters or so, the
crates fold into "more" too, a submenu there: on the Fold3's cover
screen, 317 wide, the search was "Sear..." between Auto DJ, Crates and
more (2026-12-12; 132 px there now,
`the_dj_player_loads_two_decks_and_crosses_them`; 46 without).
**A finger scrolls the list, 2026-12-13** (the holder, on the Fold3:
"snurra can't play most songs"): a swipe on the list began a drag,
which Qt cannot do on Android ("startDragAndDrop() failed" in its
log), so the list never moved, and of some 15,000 tunes only the first
screen's could be reached -- every format the phone holds played on the
emulator, and the app could read the phone's files. For a finger the
list scrolls and no row is dragged; a tune goes on a deck by its "load" or
a double tap, and the status says that, in the deck view "double-tap
to load onto a deck" rather than "double-click to play, drag out to
place". Tested in `a_fingers_library_scrolls_rather_than_drags` (with
no scroller the list stays at the top). **Held to the list,
2026-12-15** (the holder on the Fold3: "the whole frame moves in all
directions outside bounds and it gets confused with the scrollbar"):
Qt's overshoot moved the list's whole frame past either end and
sideways, and the view stepped a row at a time under a finger moving by
pixels. For a finger, overshoot is off both ways, a swipe keeps to the
way it mostly goes (AxisLockThreshold 1), and the list moves by pixels.
`a_phones_browser_scrolls_under_a_finger_and_stays`, in the deck view at
the cover screen's 317 x 790 with a deck playing: pulled down and across
past the top, the frame stays; with overshoot left on it fails ("the
list's frame moved under the finger"), and by rows the mode check does.
**qtkit's scrolling, 2026-12-25** (the holder on the Fold3: "often keep
selecting instead of scrolling", and the scroll bar "has some finicky
behaviour"): Qt's LeftMouseButtonGesture waited 5 mm before it scrolled,
gave a finger up that began sideways, and chose the row under one that
went less far. The library gave its list that gesture itself, and left
qtkit's mend for lists out of `qtkit_start`; both are gone, and every
list, tree and read-only text of snurra -- the library's, the related
tunes, the playlists tree, the words read beside a tune -- is qtkit's
(qtkit 52cc439, `qtkit_finger.h`): it scrolls from 8 px, also begun
sideways, a finger on a list that runs on stops it and chooses nothing,
and the bar's handle is dragged where there are four pages or more. No
overshoot and pixels, as above, are qtkit's too. A row's press comes as
the finger lifts, or after half a second still; a mouse is as it was.
Kept as snurra's own: a folder opened by one tap (`on_tap`, told by the
row's name at press and release), and no drag of rows for a finger. The
hold's menu (`snurra_menu_on_hold`) waits 100 ms after a finger's press
on a list rather than 600, the press having come half a second still, so
the menu comes 600 ms after the touch as it did. Tested by touches now,
not a mouse, which qtkit leaves alone:
`a_finger_drawn_a_little_on_the_library_scrolls_and_chooses_nothing`
draws 24 px slowly, and a bow begun 30 px sideways, and the list scrolls
with nothing chosen; with the old gesture back the bow leaves the list
where it was (24 px drawn slowly it scrolls as well: past its 5 mm). The test binary asks for the mend as `qtkit_start` does
(`test/main.cpp`). The chosen tunes' menu --
played, crates, Auto DJ, a deck to load on -- was a right-click's only,
so on a phone none of it could be reached (seen on the emulator the
same day: a held finger chose the row and nothing more): a finger held
still on the list asks it now (`snurra_menu_on_hold` on the viewport,
for the list), its rows padded as the "more" menu's, only for a finger, since for a mouse a held press is a
drag beginning. A finger on the list while it glides only stops it, so
the test waits for the glide to end.
**Onto the deck named, the same day:** the browser's right-click on one
tune offers "Load on deck A", "Load on deck B" (as Mixxx's and
Traktor's libraries do), where before a double click took the free deck
and only a drag chose -- and drags were what the holder had found
unreliable. Not over a deck playing, as Mixxx by default ("(playing)",
greyed): a menu is easily mis-hit mid-set; the deck's own "load" button
still loads over it, being on the deck
(`a_tune_is_loaded_on_the_deck_its_menu_names`).

**The browser's columns, every one dragged (the same day: "the columns
to be resizable, there are bugs now"):** Name was Qt's Stretch, which
no one can drag, so its border with Artist did not move, and the fit at
each resize put a dragged Artist back. Now all are Interactive and the
last shown takes up what is over; fitted to the list only until one is
dragged -- told by the header being held -- then kept (`library/columns`,
the header's own state) for the next start too, until "Fit columns" on
the header's right-click. Folder still hides when narrow. Tested in
`the_librarys_columns_keep_the_widths_dragged`.
**Held by the left button only (2026-12-24, the UI audit in Xvfb):** a
right press opens the header's menu, which takes the release, so the
header stayed "held" and the next resize of the window was kept as widths
dragged -- the columns fitted no more, the name cut to "02 Night Drive
(Extended Club M..." beside 790 px of empty Released. Tested in
`a_right_click_on_the_librarys_header_drags_no_width`.

**The browser's search reads columns, ranges and quotes (2026-12-24)**
{#browser-search}, as Mixxx's and Engine DJ's do: every word somewhere in
the row as before; `"two words"` as they stand; `-word` not there; and a
column's own name (the `library/fields` names) before a colon looks in it
alone -- `artist:daft`, `key:8A` (a whole key: 1A is not 11A), `key:~8A`
what mixes with 8A round the wheel (`snurra_keys_mix`), and by number
`bpm:124` (half a beat either way), `bpm:120-128`, `bpm:>120`,
`released:1990-1999`, `catchy:>=60`, `like:<1980`. A name before a colon
that is no column's, or no number where one is wanted, is a word as
typed ("Remix: Part 2" is still found by `remix:`). Said in the search's
tooltip. Tested in `the_librarys_search_reads_columns_ranges_and_quotes`.

**A letter over 10,000 tunes in a tenth of the time (2026-12-28).**
`a_letter_typed_over_ten_thousand_tunes_is_quick` failed its own second on
the NAS with two processors kept for it (`test-run --guaranteed 2`): "l"
took 640 to 1250 ms, the other words 200 to 860, at master and before it;
a phone is slower still. Measured (timers on the ml350, callgrind for
instructions), the time went to:

- **every letter searched twice**: the words put in the box came back to
  `set_search` through `textChanged`, and the first call went on as well;
- **every row's text made afresh at each letter** -- nine columns read
  through index and variant, joined, compared without case -- and the
  sort compared every pair of names with the collator, some 30,000
  comparisons of 5 us each for 10,000 rows;
- **the proxy taking rows out run by run** (`invalidateRowsFilter`), each
  run going through all the rows behind it: 100 million of the 190
  million instructions "l" took were in `QSortFilterProxyModel` alone;
- **tags coming in while a search was shown** (the list is still being
  read when the test types): each batch of 200 refiltered all 10,000
  rows, 100 to 200 ms on the ml350, as stack samples had shown; each
  item changed was looked for by the list among all its rows; the
  "Came into the folder" tooltip, 74,000 instructions of the locale's
  each, was made for every tune; and the loading bar was painted there
  and then, with the list beneath it, at each move.

Now `library_filter` keeps, for each row, its words case folded, its
path's and the sorted column's collator keys (`snurra_name_key`, which in
the C locale, where Qt's key tells the case apart and `compare` does not,
compares the names instead), its place in a playlist, and whether the
words found it; a row changing in the model forgets only its own. New
words make the list afresh at once (`invalidate`: found and sorted in one
go, not taken out run by run); tags coming in look again at the rows
changed only, and touch the list only where one comes in or goes out --
then the rest are found as they were, not looked at again (a time-relative
word such as `played:<1d` is looked at again with the next words or
marks, not with each batch of tags). A row tagged is told changed once,
whole; the tooltip is said when asked for; the bar is drawn with the
window. After, on the NAS with two processors: "l" 107 to 114 ms in the
list, 37 to 41 under folders and in the tree; "love" 18 to 25, "" 47 to
64, "bob sun" 14 to 23. Tested in
`a_tune_tagged_under_a_search_is_looked_at_alone` (three tunes tagged
under a search look at three rows of 2000, not 6000 -- 6000 with the old
refilter put back) and `a_names_key_orders_it_as_compare_does` (every
pair, in the locale, C and Swedish; fails in C with the collator's own
key there).

**Smart playlists: a search kept by name (2026-12-24)** {#smart-playlists}
Status:  settled 2026-12-24
Decides: smart-playlist-file

rekordbox's Intelligent Playlists, Serato's Smart Crates: the search's
words (#browser-search) kept by a name -- "Keep this search as a
playlist..." under Playlists and on the search's own right-click --
listed under Playlists after the hand-made ones as "NAME (search)", its
words in the tooltip. Shown, its words are held under what is typed, so
the search still narrows it, and its tunes are found again in the
library's folder each time: what comes into the folder later is in it
(`look_again`), as a search of BPM, key and `key:~`, genre, released,
sounds-like year, catchy, folder and words finds them. Going between a
folder and a smart playlist over it filters again without reading the
folder again. Its menu then has "Change the search of NAME...", and
Rename and Remove, which playlists gained with it (Remove asks first;
the tunes stay). Back, Up and "Back to" leave it as they leave a
playlist; the last shown is started in.
**Kept as a file of its own, `NAME.snurra-search`, beside the playlists'
`.m3u8`** -- JSON, `{"snurra_search": 1, "search": "..."}`, room for a
sort or a count later under their own words: with the playlists it is
copied, backed up and named as they are, one name for one list (a
playlist and a smart one cannot share a name, so a rename cannot make
two), and other programs reading the folder for `.m3u8` pass over it.
Rejected: the settings, which hold how snurra behaves rather than a
person's lists, and would part a smart playlist from the playlists it is
listed with; an `.m3u8` of comments, which other programs would show as
an empty playlist. **No folder is kept in it**: it is the library's
folder's, the one shown before it -- a config file records choices, not
values, and the folder written in would pin the folder of the day it
was made; `folder:WORD` in the words is how one keeps to a part of it.
Tested in `a_search_kept_as_a_smart_playlist_finds_its_tunes_again`
(with its words not held when shown, it fails: 3 shown, not 2).
**Found again as tags and marks come (the same day, in Xvfb):** the list
sorts and filters only when asked, so a row listed before its tags --
every row of a list started in, read from the store first -- was judged
on empty columns and left out: started in "rating:>=3", it said 0 of 6.
Its words are applied again whenever tags come, as a typed search's
were, and whenever the marks change, so a tune played now comes into
`played:<1d`. Its words stand above the list beside its name, and that
line with its Up is there from the start (it came only with a remaking
of the rows, which a list started in a smart playlist never had). Tested in
`a_smart_playlist_started_in_waits_for_its_tunes_tags` (without the
tags' turn, it fails: nothing shown).

**Plays, last played and added (2026-12-24)** {#library-plays}
Status:  settled 2026-12-24
Decides: play-count

Three columns, hidden until the header's menu shows them, as Album and
Length are -- the list is full at a laptop's width already: **Plays**,
**Last played** and **Added**, sorted by their numbers (never played
after the played, whichever way) and searched by (#browser-search):
`plays:>3`, `plays:0`, `played:<30d` within thirty days, `-played:<1y`
not for a year, `added:<2w`, and a date, a month or a year, before or
after it: `added:2026-12`, `played:>=2026-12-01` (d, w, m of 30 days,
y of 365). **A play is counted where snurra already counts a tune as
played** (`snurra_tile::notice_played`): heard in the mix -- playing,
some of it reaching the output, so a deck cued in headphones with its
fader down does not count -- for 20 s, or half of a tune shorter than
40 s; the same moment the night's history takes it, so the count, the
check before the name and the history crate cannot disagree. Rejected:
30 s or half its length, rekordbox's and Serato's "loaded and played"
-- a long mix would wait minutes, and a tune tried for a few bars on a
deck is not a play. Counted in `marks.ini` with the played mark
(`plays`, marks.h), the person's data; **a mark by hand ("Played" on the
right-click) sets when but counts nothing**, saying it was played
somewhere, not that it was heard here. No hook in `tile.cpp` or `dj.cpp`
was needed: both reach it through `snurra_mark_played`. **Added is the
file's birth** where the file system keeps one (ext4, btrfs, XFS, APFS,
NTFS), else its last change (a network share): with no import step the
folder is the library, and the moment a file came into it is when it
was added -- kept nowhere, so a cache cleared or a second machine says
the same. A file copied with its times kept (`cp -a`, rsync `-t`) keeps
its old change time where there is no birth; that is what such a copy
asks for. Kept in the store's row with the rest, so a list opened again
shows it at once. Tested in
`the_library_counts_plays_and_says_when_played_and_added` (with the
count not kept, it fails: 0 plays, not 3).

**Stars and colour tags (2026-12-24)** {#library-rating}
Status:  settled 2026-12-24
Decides: rating-colour

A person's 0 to 5 stars and one of eight colours for a tune, as all six
DJ programs have them (the colours rekordbox's eight, in its order:
pink, red, orange, yellow, green, aqua, blue, purple). `rating.h` is
another thing -- the catchiness meter live over the output, rating the
DJ's set -- and is left as it is. Set on the tunes' right-click (Rating, Colour, the one they all
have ticked) and by keys on the list: **Alt+0 to Alt+5** the stars,
**Ctrl+Alt+1 to Ctrl+Alt+8** a colour and Ctrl+Alt+0 none -- rekordbox's
Ctrl+0 to 5 would take Ctrl+1 to 3, the views' here. Shown as stars in
**Rating**, a column shown where there is room for it after Released,
and the colour as a bar before the note or film sign, in its own room
so every name starts at one place; **Colour** is a column too, a swatch
and its name, hidden until asked for. Sorted by them, unrated and
uncoloured last; searched by `rating:>=4`, `rating:0`, `colour:red` (or
`color:`, and by the name shown in the person's language), `-colour:red`.
**Kept beside the tunes** in `.snurra.json` (beside.h) under `rating`
and `colour`, with no stamp, as the genre by hand: the folder carries
them to another machine, the file itself is not written, and nothing
given -- 0 stars, no colour -- takes the key away. The colour is kept by
its English word, not its number or its name shown, so a palette
reordered or a language changed reads it the same. Rejected: the files'
own tags (POPM, `RATING` comments), which would rewrite every tune
rated and differ by container; `marks.ini`, which stays on one machine.
With `scan/beside` off nothing is kept, and the status says so. Tested
in `a_tunes_stars_and_colour_are_kept_beside_it_and_searched_by` (with
the stars not written beside, it fails).

**Words and sizes, the same audit:** "Playlists" on the button since
2026-12-20, so the status says "the playlist NAME", not "the crate";
"More" capitalised as every other button is and as the bar's own is
named; its menu's finger padding (10 px by 24) only for a finger, as the
tunes' right-click already had it -- under a mouse, folded by a narrow
window, its rows were twice every other menu's; "None yet" where the
playlists would be, above "New playlist..." rather than under it. A
window of its own may be narrowed to the buttons folded: Qt holds a
window to its layout's least size, which counted the buttons shown, so a
640 px library came back at 682 with Scan, Identify and the views hidden
and no "More" to reach them (`setMinimumWidth` of the folded width, for a
window of its own only). Tested in `the_librarys_buttons_fold_into_more_as_its_window_narrows`
and `the_librarys_words_are_one_for_each_thing`.

**Related tunes, under the list (2026-12-24)** {#related-pane}
Status:  settled 2026-12-24
Decides: related-pane

rekordbox's Related Tracks, Engine DJ's Similar, VirtualDJ's sideview:
under the list, the tunes listed that mix with the one chosen -- or,
with none chosen, with the deck heard (`set_match`, the tint's own
source). **Mixing is the tint's test made a filter**: a key that mixes
round the Camelot wheel (`snurra_keys_mix`: the same, its relative, a
step either way) and a tempo within 6 % of it, of its half or of its
double; where the tune has no key, or no tempo, that part is not asked,
and with neither the pane says to scan it. **Ranked nearest first** by
a sum: the tempo's distance (0 to 1 across the 6 %), half for a key
other than its own, half for a genre other than its own, up to half for
the years apart (released, else the year it sounds like; 20 years is
the whole half) and up to half for the energy apart (#energy; four
steps the whole) -- the last three only where both are known, an
unknown counting a quarter, so a near tune with tags ranks above one
without. Ties by name; thirty at most. **Where either's energy is not
known yet, the catchiness apart stands in for it** (50 points the
whole), as it did for all of them before there was an energy level
(2026-12-25). Each row's tooltip says why: the key, the tempo off and
whether at its half or double, the genre, the years, the energy. Double-clicked or Enter, asked to play as the list's rows are,
so the deck view loads a deck; dragged, the snurra files type as the
list's, not for a finger. Its right-click has "Search for these": the
words `key:~8A bpm:116.5-131.5` (#browser-search) put in the search,
which narrows the whole list and is kept as a smart playlist from there
(#smart-playlists); the half and double are left out of them, one range
being unable to say three. Recomputed 150 ms after the choice, the deck
heard or the rows' tags change, and only while shown. **A QTableWidget,
not a tree**: every caller that asks the library for its first
QTreeView is asking for the list. In a QSplitter under the list, its
height dragged; its least height none, so the library asks no more room
of a deck view than before, and at first some nine lines (Ignored as a
size policy, the splitter gave it nothing: in Xvfb its title was cut in
half and no tune shown).
**The list's rows first** (2026-12-25): where the split under the search
has less than 16 lines of the list's font, the pane gives way, and it
comes back at 18, so a height between does not flicker; it comes back
with a third of the height. In a deck view at 1366 x 700 it had left
the list 51 px, three rows, and a tune double-clicked there was another
than the one pointed at (the_faders_have_their_throw_before_the_list_grows,
the_list_stays_where_it_is_as_a_tune_is_loaded). Wanted and given way
is not a choice changed: nothing is written, and the menu still says
shown.
**Shown or hidden, a choice kept only once made** (working-practice, *a
config file records choices*): "Related tunes" with Default (shown) or
(hidden), Shown and Hidden, in "More" and -- since a wide window has no
"More" -- on the header's right-click and the pane's own. Following,
it is shown for a mouse and hidden for a finger, a phone's screen being
the list's; `library/related` holds `shown` or `hidden` only where
chosen, and Default takes it away. Rejected: following the deck heard
first, as rekordbox can -- a DJ browsing for the next tune has it
chosen, and with none chosen the deck heard is what is left. Tested in
`the_library_lists_the_tunes_that_mix_with_the_one_chosen` (with the
key not asked, it fails: the 3A tune listed beside 8A's).

**The preparation list (2026-12-25)** {#prepare-list}
Status:  settled 2026-12-25
Decides: prepare-list

Serato's Prepare, rekordbox's Tag List, Traktor's Preparation list,
Engine DJ's: the tunes meant for the set, picked while browsing. A
playlist of its own, `Prepare.m3u8` among the playlists -- the word
untranslated in the file, as the history's is, so a list prepared on one
machine is the one found on another, and shown as "Prepare" in the
person's language. **Ctrl+P** on the list (Serato's key) and
**Prepare** on the right-click, ticked where all the tunes chosen are in
it and unticked to take them out, put them at its end in the order put
in, one already there left where it is. First in the Playlists menu,
always, with its count -- made empty when first shown -- and above the
person's own, which no longer list it.
**Those played stay in it, marked, rather than going as they are
played** -- Serato's empties as tunes are loaded. Chosen: a tune counts
as played after 20 s heard (#library-plays), so one tried in the mix and
pulled would leave the list and the plan with it; the check before the
name already says which are done, in this list as in every other; and
the night's history crate keeps what was played, so nothing is gained by
losing it here. **"Take out those played (N)"** on the Playlists menu
while it is shown empties it Serato's way in one press, the rest left in
their order. **Kept across starts**, not one per session: a DJ prepares
at home and plays later, and Traktor's and rekordbox's keep theirs too.
Tested in `the_preparation_list_is_filled_by_a_key_and_keeps_its_order`
(with Ctrl+P not bound, it fails: the list empty, not c and a).

**Comment, label, remixer, bitrate and type (2026-12-25)** {#library-tag-columns}
Status:  settled 2026-12-25
Decides: tag-columns

Five columns all six programs have, hidden until the header's menu shows
them (the list is full at a laptop's width already), read where album
and genre are (`snurra_read_tags`) and kept with them in the store --
`TAGS_VERSION` and `ROWS_VERSION` 2, so every tune's tags are read once
again. **Comment**: FFmpeg's `comment` (ID3's COMM, Vorbis' COMMENT,
RIFF's ICMT), else `description`; on one line in the list, whole in its
tooltip. **Label**: `label`, else `publisher` (ID3's TPUB), else
`organization` (Vorbis' ORGANIZATION). **Remixer**: `remixer`,
`mixartist`, else ID3's `TPE4`, which FFmpeg passes on under its own
name. **Bitrate**: the sound stream's, in kbit/s, else the file's --
a film's would count its picture -- and none where neither says (a
FLAC's header often does not: rekordbox shows it blank too).
**Type**: the file's suffix, FLAC, MP3, WAV -- what a DJ asks, lossless
or not, without opening it -- as rekordbox's Kind and Serato's Type.
Searched by `comment:`, `label:`, `remixer:`, `bitrate:>256` (a rate not
known is no number, so not under 128), `type:flac`, and the first three
by any word typed, as album and genre are. Sorted as words, the rate as
a number. Tested in
`the_library_reads_comment_label_remixer_bitrate_and_type` (with TPUB's
`publisher` not read, it fails: no label).
**The name keeps its room beside many columns (the same day, in
Xvfb):** with eight asked for at 640 px the others took their widths
and the name what was over, "Ap..." beside a list scrolled sideways.
Now the name keeps room for 20 letters, or two fifths of a narrower
list, and the others share what is left by what each wants, none under
its own title where the titles fit ("Bitrat"), and where they do not --
a phone's 412 px -- down to three letters, the name first. Widths
dragged are the person's and kept as before. Tested in
`the_name_keeps_its_room_beside_many_columns` (without the share, it
fails: 809 px of columns in 630).

**A tune moved or renamed is known again (2027-01-01)** {#moved-tunes}

rekordbox, Serato and Traktor each have a "relocate lost files", asked for
and answered by hand. Here what is kept of a tune is kept by its path, so a
library sorted into folders lost every hot cue, mark, bar set by hand, grid
and lyric, and its playlists named files that were gone, with nothing said.
Now it is by itself (`moved.h`): a tune the store has never seen, as large
and as last changed at the same millisecond as one gone from where it was,
is that one. Both go with a file moved, renamed, or copied with its times.

- **Looked for as a folder is listed**, before the tunes' tags are read, in
  one pass over all that came: 10,000 under a renamed folder in 7.4 s, 16 ms
  where nothing has moved, neither on the window's thread.
- **Copied to the new path, nothing taken from the old**, so that a disk
  that comes back has its own: cues, marks, bars, beats, parts, lyrics, the
  scans, and the genre, stars and colour beside it. What the new path has of
  its own stands; on a path the tune has been at before it is older, and
  gives way.
- **No playlist or set is rewritten**: a name not there is looked up as the
  list is read, along every move since. Written again, by a change to it, it
  has the new one.
- **Several as large and as old as each other** -- one tune in two places --
  are told apart by their names, or not at all, which the log says.
- Landmarks learnt (#known-tunes) and what Discogs says (#genre-said) are
  found by the old path; stems by their sound, as before.

Not found: a tune whose tags were written as well as it was moved, or one put
on a disk that keeps times more coarsely (a FAT stick), which is
another size or time. Tested in
`a_tune_moved_and_renamed_keeps_what_is_known_of_it`.

**Folders of playlists (2026-12-25)** {#playlist-folders}
Status:  settled 2026-12-25
Decides: playlist-folders

Serato's subcrates, rekordbox's and Traktor's playlist folders: a
playlist kept in a folder of them. **A folder is a directory under the
playlists' folder**, as a playlist is a file there, so a file manager,
a backup and another program see the same tree; a playlist in one is
named with it, `Gigs/Friday` (`crates()`, `crate()`, the status), its
file `Gigs/Friday.m3u8`. A smart playlist (#smart-playlists) may be in
one too. Rejected: a folder written in a playlist's file or in the
settings, which another program reading the folder would not see.
In the **Playlists menu** each folder is a menu of its own, with a
folder's sign, nested as deep as they go: its folders, its playlists by
their own names, its smart ones; and at its foot "New playlist here",
"New folder here", "Rename the folder" and "Remove the folder" (asked
first). "New folder..." at the top makes one there. The playlist shown
has "Move NAME to", the top or any folder. **Removed, a folder's
playlists go up into the folder above**, none lost; refused whole where
a name there is taken, so nothing is half moved. A playlist renamed
stays in its folder (the name asked is the name alone). Renamed or
moved, the playlist shown and the one kept to start in follow it.
"Add to playlist" on the tunes' right-click has the folders as menus
too. Over the list, a playlist in a folder is said as a path,
`Gigs / Friday`. **In the tree beside the browser** (Traktor's layout,
the "folders" slot, `snurra_library_places`), as Traktor's tree has its
Playlists above its Explorer: a tree of the playlists
(`snurra_library_playlists`) above the file system's folders, in a
splitter of their own -- Prepare first and bold, the folders of
playlists nested, the playlists, the smart ones in italics as
"NAME (search)" with their words in the tooltip, each with an
accessible name saying what it is. One pressed is shown in the browser
as the menu shows it; tunes dropped on a playlist or on Prepare are put
at its end, copied as the list's own drop copies, and a smart one takes
no drop. Read again whenever a playlist or folder of them is made,
renamed, moved or removed (`playlists_changed`) and whenever the
browser's folder changes. A second tree, not a second model under the
folders': the QFileSystemModel keeps snurra's icons by name, and the
playlists' tree draws only the style's icons, so neither opens a file
to draw. Rejected: one model merging the two, a proxy over
QFileSystemModel's lazily read tree, much code for one tree's look.
Tested in `the_playlists_tree_shows_a_playlist_and_takes_a_drop`.
**A playlist renamed while shown stayed shown under its old name**
(found here): whether it was shown was asked of `crate()`, which reads
the file and so no longer answered once it was renamed; renamed, moved
or its folder renamed, the shown one is now told by its old path.
Tested in `playlists_are_kept_in_folders_made_from_the_menu` (with a
playlist's name taken from its file's name alone, not its folders, it
fails: `Gigs/Friday` not among the playlists).

**The night's history as a tracklist (2026-12-25)** {#history-export}
Status:  settled 2026-12-25
Decides: history-times

Serato's and rekordbox's history export: the night's tunes with the
time each started, to post. **The time is kept in the history crate
itself**, on a line before the tune, `#EXT-X-PROGRAM-DATE-TIME:` and
the moment with its offset from UTC -- the one standard line in an
.m3u8 for "this began at" (HLS's, a segment's wall-clock time), which
other players pass over as any `#` line. Rejected: the played mark in
`marks.ini`, which holds only the last play and stays on one machine;
a file beside the crate, which a copy of the crates would part from it.
**When it started is when it came into the mix**: the deck counts it
played after 20 s heard (#library-plays), so it is put in the history
with the moment it was first heard, now less the time heard
(`snurra_tile::notice_played`). A tune played twice in a night is in
the history once, at its first time, as before. The times are kept
through every writing of a playlist (moved in it, tunes taken out); a
tune put in any other playlist by hand has none.
**Written** from the Playlists menu while a playlist is shown, "Write
NAME as a tracklist": **text** -- its name, then a line a tune, the
clock time, the time from the first and "Artist - Title" (a tune with
no time numbered instead); **CSV** (RFC 4180, its header in English
for the machines that read it) -- number, the moment with its offset,
from the start, artist, title, file; and an **.m3u8** with `#EXTINF`
names and the times, which other programs play. The artist and title
as the list has them -- the tags, AcoustID's name -- else the file's
shown name. Tested in
`the_nights_history_is_written_as_a_tracklist_with_its_times` (with the
times not carried through a rewriting of the crate, it fails: the next
tune put in, the first has lost its time).

**Which songs of a list one has (2026-12-30)** {#song-list}
Status:  settled 2026-12-30
Decides: song-list

"From a list of songs..." in the Playlists menu: a file of songs read
(`snurra_read_songs`: CSV by its columns' names, a playlist, or "Artist -
Title" on a line), each looked for by name in the library's folder, and
the answers shown with the file behind each, since a name can be wrong;
those here are ticked, a playlist is made of the ticked, the others are
copied as text. No sound is compared (`song_match.h`).

**The holder's rule for versions** (2026-12-29): "let's say the shazam had a
radio or original mix, then I may have opted only for the extended mix, so
match them like that." So a radio edit, the original, an extended, an
album's or a remastered one are one song; a named remix is its own,
whatever its length; and a remix where the original was asked is a third
answer, "another version", not a no. A fourth, "not sure", is for a rare
title in a file that names no artist, and for a name that goes on after the
title with what may be a label or more of a title.

What names took, from a list of 727 songs against 146,000 files:
- **Compared with the spaces out, and "and" with them**: yt-dlp writes
  `Don_t`, and "Me & U" as `Me_U`. Letters of every script are kept: folded
  to ASCII, a Thai title is empty and like any other.
- **yt-dlp's names also lose their brackets and the "&" between
  artists**, so in a name with no space a version is looked for in the words
  after the title, and an artist within the run of names.
- **Brackets are not always a version** ("(Do You Want It Right Now)"): only
  with a word that says so (mix, edit, dub, ...).
- **Artist and title apart, the title's words in their order.** The
  `same_tune` of #known-tunes, which is for neighbours in a set, counts words
  of both together: it takes "You" for "You Don't Know Me", and accepted a
  file for 63 of 470 songs that are not there. Left as it is, for its use.
- **An artist's name may be a letter wrong** from eight letters on, two from
  twelve: "Marcos Lys" is Marco Lys.

Measured against answers given by hand, names only, no tags: of 208 songs
held, 169 held, 6 another version, 13 not sure, 20 missed; of 470 not held,
2 said to be held, and both were there, missed by the hand. Reading the
names took 13 s for 146,000 files on the loaded ml350, the 727 looked up in
0.3. Not caught: another alias of an artist, a word more or fewer in a
title, "2nd" for "Second", a cover by the artist's own name with a guest.
The landmarks of #known-tunes could settle the unsure ones; not tried.
Tested with made-up names in `a_song_is_told_by_its_name_and_its_version`,
`a_list_of_songs_is_read_however_it_is_written` and
`a_list_of_songs_becomes_a_playlist_of_those_here`.

**The list's text size (2026-12-25)** {#browser-zoom}
Status:  settled 2026-12-25
Decides: browser-zoom

rekordbox's, Serato's and VirtualDJ's browser zoom: **Ctrl++** (and
Ctrl+=, where + takes Shift) and **Ctrl+-** step the list's letters --
its rows, its header and the related tunes with them -- through a
browser's steps, 50 to 200 %, and **Ctrl+0** goes back to the usual
size; "Text size" in "More" and on the header's right-click has the
three, for a phone with no keys. The columns are fitted by the list's
own letters, so they widen with it. **Kept per the config rule**:
`library/zoom` holds the per cent only once a step is taken -- a step
back to 100 is the person's 100, kept -- and Ctrl+0 ("The usual size",
ticked while followed) takes the key away. Following, the list has no
font of its own, so a desktop's larger letters (#accessibility) are
followed as before; zoomed, it is the library's own font scaled, made
again when that changes. A phone's rows grow with the letters past a
finger's height. Rejected: a size in points, which would pin the
desktop's of the day it was chosen; a setting for the row height apart
from the letters, which none of the three asks for. Tested in
`the_librarys_text_is_zoomed_by_the_keys_and_kept_once_chosen` (with
Ctrl+0 keeping the size it left, it fails: `library/zoom` still there).

**Open, the holder's (2026-12-24): the browser beside the foremost DJ
programs** {#browser-beside-others}
Status:  open
Decides: browser-features

Compared from what is known of rekordbox 7, Serato DJ Pro 3, Traktor Pro
4, Engine DJ 4, VirtualDJ 2025 and Mixxx 2.5 (not re-read from their
manuals this time). **Where snurra is ahead already:** three views of one
list (a DJ's rows, a file manager's folders, Traktor's tree) switched in
one press; no import step -- a folder is the library, looked through
again as files come and go; full scans that fill BPM, key, cues, how
catchy, the year it sounds like and genre heard, none written into the
files; AcoustID names and LRCLIB lyrics asked only when asked; a mix
opened into its tracks, and "Find my tunes in it" making a tracklist by
ear; playlists as plain `.m3u8` other programs read; history crates by
the night; the deck heard's matching keys and tempos tinted; a phone's
browser by a finger (of the six, only rekordbox has a phone's app, and
it is another program); and now a search by column and range as
Mixxx's. **What they have that snurra lacks, ranked by what a DJ meets
first, with a cost:**

1. Ratings and colour tags on a tune (all six), sorted and searched by --
   **done 2026-12-24** (#library-rating), kept beside the tunes.
2. Smart playlists by rules (rekordbox's Intelligent Playlists, Serato's
   Smart Crates, Engine's, VirtualDJ's filters) -- **done 2026-12-24**
   (#smart-playlists), by the search's words; rules picked from menus,
   as rekordbox's dialog has them, are not there: the words are typed.
3. A play count and "last played" column (all), and "date added"
   (rekordbox, Engine, Mixxx) -- **done 2026-12-24** (#library-plays),
   searched by age or date as none of the six can be typed.
4. A "related" or "matching" pane: tunes that mix with the deck heard,
   one press (rekordbox's Related Tracks, Engine's Similar, VirtualDJ's
   sideview) -- **done 2026-12-24** (#related-pane), with the tune chosen
   or the deck heard, ranked by tempo, key, genre, year and catchiness,
   its words a search to keep as a smart playlist.
5. A preparation list (Traktor, Serato, Engine) -- **done 2026-12-25**
   (#prepare-list), Ctrl+P, those played kept and marked until taken
   out in one press.
6. Comment, label, remixer, bitrate and file type columns (all) --
   **done 2026-12-25** (#library-tag-columns), searched by each.
7. Playlist folders (subcrates: Serato, rekordbox, Traktor) -- **done
   2026-12-25** (#playlist-folders), directories under the playlists'
   folder, nested in the menus and in the Traktor tree.
8. Energy level (Mixed In Key, Engine DJ's) -- **done 2026-12-25**
   (#energy), a scan step of what the full scan heard already, 1 to 10
   as Mixed In Key's, per part where the sound moves; an Energy column,
   `energy:>=7`, the related pane's nearness and "Energy 7" in the
   rekordbox file's comments, as Mixed In Key writes it.
9. History exported as a tracklist with times (Serato, rekordbox) --
   **done 2026-12-25** (#history-export), as text, CSV or .m3u8, the
   times kept in the crate as HLS keeps a segment's.
10. The browser's font size and row height as a setting (rekordbox,
    Serato, VirtualDJ have zoom) -- **done 2026-12-25** (#browser-zoom),
    Ctrl++, Ctrl+-, Ctrl+0, kept only once chosen.

Which of these, and in what order, is the holder's. Of the first three,
done 2026-12-24 (the holder, the same day: "snurra should exceed them
in every metric"):
4, the related pane, came next by the same ranking, and is done
(#related-pane); then 5, 6, 7, 9 and 10, done 2026-12-25 (#prepare-list,
#library-tag-columns, #playlist-folders, #history-export,
#browser-zoom). 8, an energy level, done the same day (#energy); of the
ten, none is left: 7's Traktor tree is built too (#playlist-folders).

**The browser's folders, a slot of the view (the same day):** `folders`
is the file system's folders as a tree (`snurra_library_folders`),
opened to the browser's folder and following it; one pressed becomes
the browser's folder, kept as "Folder..." keeps it. Traktor's places it
left of the browser, the width between them dragged by a handle; the
other layouts leave it out. The file system is read only once the tree
is first shown: the model watches every folder it has read and re-reads
one on each change, on the main thread, and made at once in every deck
view it re-read /tmp as other tests' files came and went there, slow
enough that a deck playing missed being marked played (in the suite,
after the render test; not alone). Shown, it watches the folders on the
way to the music, a home directory's few hundred entries at most where
music is kept in one; a music folder inside a directory of thousands
-- /tmp here held 10,737 -- is read slowly. Rejected: rooting the tree
at the home directory, which would leave music on other disks
(/media, /mnt) out of reach. Tested in
`the_decks_take_a_layout_from_a_designer_file`: hidden in snurra's; in
Traktor's left of the browser, opened to its folder and in sight, a
folder pressed becoming the browser's, and the browser's folder set
elsewhere followed (without the press reaching the browser, it fails).
**The waveform and the tile's own bar too (the holder, the same day:
"make the waveform and title row slots too"):** `waveform` and `bar`
(the file's name, which drags the tile, the video's button and close)
are lent as the other rows are, and given back over the controls, the
bar over the waveform. The waveform keeps its one height (sec 3b)
wherever it goes, so the deck's spare height stays the tile's part's.
Traktor's puts the waveform under the deck's title and the bar at its
foot beside the jumps; compact's at its foot beside the tools, a line
of each deck's height given back. The bar is a widget of its own now, so in a
window, whose bar has its buttons, it is hidden while nothing on it is
shown rather than left a gap of the column's spacing. Tested in the same
test: in Traktor's both in their parts, the waveform between the title
and the tile, the bar at the foot; back in snurra's, the bar over the
waveform over the controls (without the controls among the rows'
order, the two went back under them and it failed); and in
`a_window_has_one_bar_for_its_tiles`, the row hidden in a window and
shown while a listener's button is on it (with the hiding taken out,
it fails).
**How a waveform looks, chosen (the holder, the same day: "make the
stripe waveform like traktor's, we want several choices of looks and
renderers"):** every waveform -- a tile's, which is a deck's stripe, the
whole track a deck wide, and the deck view's scrolling lanes -- is drawn
in one look, chosen on the lanes' right-click menu: its **colours** and
its **shape** (`snurra_wave_style`, wave_style.h), kept as
`waveform/colours` and `waveform/shape` only where chosen, "Default"
writing nothing. Colours: the deck's own (A blue, B orange, ...; a
window's tile its palette's two, as before), spectrum (Traktor's: where
the sound sits, low red through yellow and green to high blue, the
default), red-green-blue for low-mid-high mixed (Mixxx's RGB), and two
palettes of the spectrum's place, infrared and ultraviolet. Shapes:
filled (mirrored about the middle, the default), three bands (each
band mirrored, the widest under, as Mixxx's filtered and Rekordbox's
three-band), bars (a gap after every two pixels) and half (rising from
the bottom, as Serato's and Rekordbox's). Colouring by sound needs the
sound split, so **a peak is a column of four** (`snurra_peak`, peaks.h):
the loudest sample, as before, and the loudest of each band of the
channels' mean, split at the EQ's own 250 Hz and 4 kHz by
Linkwitz-Riley pairs -- so a low killed on the EQ is the low the
waveform shows; Mixxx splits at 600 Hz, rejected for that reason. A
band is a byte, the square root of its level: a column is eight bytes
where it was four, kept so (the cache's files are named `-<columns>b`;
the old one, four bytes a column, is removed when the new is written), so a three
hour set's scrolling peaks are some 8.6 MB a deck where they were 4.3.
Where the sound sits is weighed by those square roots, so a hi-hat's
quiet top counts against a kick's loud bottom more nearly as an ear
weighs them (chosen, not measured against the levels themselves). A tile's waveform is drawn whole into two images, to
come and played, again only when its peaks, size, look or palette
change; played is dimmed toward the ground, as Traktor's stripe greys
what has gone by, except in a window's plain look, whose played part is
its highlight as before. The look is chosen on the lanes' right-click
menu, on the deck view's "layout" menu (compact has no lanes), and on a
player window's right-click menu beside About -- not in a host's window,
which has its own menu, as About is not (tested in
`about_is_in_the_right_click_menu`). Tested in
`a_waveforms_bands_hear_low_mid_and_high` (80 Hz, 1 kHz and 9 kHz, each
in its own band by far, and kept and read back with them; with the low
filter swapped for the high, it fails) and
`a_waveforms_look_is_chosen_and_kept` (nothing kept untouched; a low
column red and a high one blue in the spectrum; a lane and a tile drawn
again when the look is chosen, the half shape empty above the middle;
with either not drawn again, it fails).
**The lanes as Traktor's too (the holder, the same day: "make the
scrolling waveforms look like traktor's too"):** what has played is
drawn as brightly as what is to come, a lane being one image rather than
two; the playhead is red; and a deck's marks are on its lane as on its
stripe -- the cue an orange point at the top, each hot cue a blue line
numbered at its foot, a loop playing a green band. A mark set while the
deck stands still is drawn at the next frame (the lanes repaint only
when something moved, and a mark is now something). Tested in
`the_lanes_mark_cues_and_loops_as_traktors_do` (each mark its colour at
its place and nothing elsewhere, played and to come alike, the red
playhead; a hot cue set on a still deck drawn; with the marks left out of
what counts as moved, it fails).
**And the stripe boxes what the lane shows**, as Traktor's does: each
frame the deck view's lanes are drawn they say what stretch of each
track they show (`on_window`), and the deck's stripe draws a box round
it; hidden -- a layout without the lanes, as compact -- they say none,
and the box goes. Tested in `the_decks_waveforms_scroll_stacked_above_them`
(two seconds of four around the playhead: the stripe drawn with the lanes
shown and with them hidden differs, and only inside the stretch; with
hiding left unsaid, it fails). Its first version crashed one run of the
suite: the deck view's destructor hides the lanes after its own state has
gone, and their hiding said so into it -- a read of freed memory, which
AddressSanitizer names in the jump test's teardown every time. The deck
view now drops the lanes' hooks first; under ASan, clean.
**Effects (the holder, 2026-12-08: "we want all the standard FX found
in most DJ software and the stuff typically done on units like RMX1000
and its follow ups and copies").** Step 1, the unit (`snurra_fx`,
fx.h): one effect at a time on a stereo stream, worked in place in the
callback, which never allocates -- its record of what came in and its
delay line, four seconds each (a bar at 60 BPM), are made with it, off
the callback. Its times are in beats, a beat as long as it is told and
its steps on the grid's phase where one is known. Sixteen kinds, the
set common to Traktor's, Serato's, rekordbox's and a DJM's beat effects
and to the RMX-1000's scene, X-pad and release effects: echo, ping-pong,
reverb (Freeverb's), flanger, phaser, a swept resonant filter, a gate
(the "transformer"), roll, bit crusher, ring modulator, drive, vinyl
brake, backspin, noise, siren, and spiral (an echo whose repeats rise).
Each has an amount and one knob of its own. They are heard three ways:
echoes, reverb, noise and siren are added to the sound; roll, brake and
backspin replace it while held, the stream going on underneath, as a
mixer's slip roll -- a roll starting at the step it was pressed in, from
the record; the rest blend by the amount. In and out glide over 10 ms;
an echo's or a reverb's tail rings on when it is turned off, until it is
under hearing for half a second; off, the sound is passed by exactly.
Tested offline in `the_effects_do_what_they_say` (an echo's click
repeated half a beat on whole and then fainter, ringing on when off; a
reverb's tail; a gate open and shut on the beat; a roll repeating its
step and the stream after it; a brake slowing a tone to nothing, a
backspin gone after its beat; a crusher's four steps; noise and siren
over silence; the rest changing the sound and bounded; every kind
passing the sound by exactly once off; with the gate inverted, it
fails). **Step 2, in the deck:** two units after the deck's fader, in a
row, as an RMX-1000's sections -- the effect chosen and turned on, then
the pads' -- where a DJM's beat effects sit, so an echo or a reverb
rings on after the fader closes or the deck stops. They are made at the
first asking, off the callback; a deck never touched has none and pays
nothing. Once it has one, its frames always go through them (a roll
pressed begins at the step it was pressed in, which a unit knows only
from what it has been given), and off they pass the frames by exactly.
A beat is the tile's grid's at the deck's tempo, given to the deck in its
own frames; with no grid, 120 BPM. Tested in
`a_decks_echo_rings_on_after_it_stops` (a tenth of a second of tone,
the deck stopped after it, the echo a quarter second on heard, and
nothing without it; with the units left out of the callback, it fails).
**Step 3, on screen:** a deck part of its own, `fx` (`snurra_fx_panel`),
a Traktor effect unit's row -- on, which effect, its amount and its own
knob, its beats -- over an RMX's pads: rolls held at a sixteenth to a
beat, a gate held at an eighth, and the release effects: a vinyl brake
over two beats, a backspin over one, and an echo out, each ending with
the deck stopped (the deck first, the pad let go 60 ms later, or the
track glided back in for the pad's 10 ms). Roll, brake and backspin are
the pads', not in the effect list. The panel keeps its settings while
tracks come and go and gives them to each deck loaded. snurra's,
Serato's and the side layouts place it under the deck's tools,
Traktor's over each deck where its units sit; compact leaves it out.
Each control is learnable on a controller by name (`ch_N_fx_on`,
`fx_amount`, `fx_knob`, `roll_1_16` to `roll_1`, `fx_gate`, `fx_brake`,
`fx_backspin`, `fx_echo_out`), a pad held for as long as its key is.
Tested in `a_decks_effects_are_on_its_panel` (nothing made until an
effect is first turned on; the unit taking the panel's choice; a roll
held and let go; a brake stopping the deck after its beats; the names;
hidden in compact; with the brake's end not stopping the deck, it
fails). The panel never holds its deck wide: its pads are short words
that may be cut and its lists narrow, so at a phone's width the mixer
still hides (its first version, nine pads' words, held each deck some
540 px wide and three tests of the narrow view failed). **Step 4, the
master:** two more units over the whole mix before the master section
(`snurra_engine::master_fx`), where an RMX-1000 sits between a mixer
and its amplifier, on the beat of the deck the room hears most --
playing, its gain the highest -- kept a few times a second. Its panel is
a slot of the view, `master_fx`: in the header beside the buttons in
Traktor's, Serato's and the side layout, at the end of snurra's row of
buttons, left out of compact. Its release effects end the set: every
deck stopped. Tested in `the_master_shapes_all_that_goes_out` (none
made until asked; a gate open half of each step takes a tone to
1/sqrt(2) of its level, off it is back; with the engine not running
them, it fails). **Step 5, the drum pads** -- an RMX-1000's X-pad drums:
a kick, a snare, a clap and a hi-hat, made as they sound rather than
played from samples (a sine falling from 150 to 50 Hz; a 180 Hz body
under bright noise; three bursts of noise and a tail; noise above
7 kHz), each gone within half a second, added to whatever the pads' unit
does; a row of the panel, learnable as `fx_kick` and so on. Tested in
`the_effects_do_what_they_say` (each heard over silence, the kick
crossing under 30 times in a tenth of a second and the hi-hat over 300,
all gone after half a second; with a hit never started, it fails) and
`a_decks_effects_are_on_its_panel` (a kick pressed sounding through the
deck). **And two more kinds**, common in DJ software and missing from
the first set: reverse (Traktor's reverser, Serato's reverse roll), a
pad, the sound played backwards from the press while held -- two seconds
of it, half the unit's record, the other half being written meanwhile --
and freeze (Traktor's Iceverb), in the effect list, a quarter second
taken into a reverb that does not fade while it is on. Tested in
`the_effects_do_what_they_say` (a ramp read back from the press; a tone
stopped a second and a half ago held at over ten times the power of a
reverb's tail of it). **And three (2026-12-10):** a delay, the beat
repeated once; pitch, up to an octave either way by the semitone with
the time kept, two taps of the last fifty milliseconds crossfaded as a
mixer's pitch effect has it (not the deck's stretch, as this entry first
said it would need); and a build-up, as an RMX-1000's scene effect: a
high pass climbing from 20 Hz to 2 kHz and noise swelling over four times
its beats, held there until let go for the drop. Tested beside the rest
(a click once and not again; a tone an octave up and down by its
crossings; a bass gone under the noise after four beats). Not kept
with a set, a performance's (#set-files). **In a player window
too, the same day:** its master section has the same panel over its own
engine's master units, on the beat of the track heard most, a release
effect stopping the player as its pause does -- the holder, 2026-11-25:
"maybe compressor/limiter, FX etc also ... In the player we mess around
mostly with the master section". Tested in
`the_players_master_opens_from_its_bar`. **In a render since the same
day** (sec 3, "Recording or exporting a mix"): the effect chosen, never
the pads, which are a hand's.
**Under a hand too (2026-12-10):** the units go round the whole of a
deck's rendering, so an echo rings on as the record is scratched; at
first a held deck went round them and its tail was cut off at the
touch. Their beat is then their own count, the hand running either way.
Tested in `a_decks_echo_rings_on_after_it_stops` (the record held still
instead of the deck stopped; with a held deck going round the units, it
fails). **What is always in sight, the same day:** the unit's row alone.
The pads' two rows fold behind its "pads" button, closed unless opened
(`decks/effect_pads`, every panel following), and the master's effects
open with the MASTER section, its button saying "master FX": all open,
they left a 768 px screen two rows of tunes in the browser. The master's
are learned on a controller as a deck's are, as `master_fx_on` and so
on. Tested in `a_decks_effects_are_on_its_panel` (with the master's
shown whether or not the layout places them, compact's check fails).
**The rest of them, 2026-12-10** (the holder: "then we add FX, all the
standard ones and RMX-1000 style features"), from the RMX-1000's manual
and the lists of the DJM mixers, Traktor and Mixxx:
- **Its ten scenes**, five up (BPF echo, echo, noise, spiral, reverb) and
  five down (HPF, LPF and crush echo, spiral, reverb), by its own rule:
  one large knob, the amount, takes the sound from untouched, sample for
  sample, to the scene whole; the beats are its echo's, the second knob
  what the manual gives it. Turned off, the sound is itself at once and
  the echo dies away. The two
  scenes with a third knob there, the noise's volume and the reverbs'
  degree, show one while they are chosen (2026-12-11).
- **Its isolate section**: three knobs, low, mid and high, say how much
  of each part of the sound the effects work on, the chosen one and the
  pads' (they were on or off for a day; 2026-12-11), split as the decks'
  EQ is -- a gate or a roll of the highs over the bass left whole, a
  DJM-900NXS2's "FX frequency" -- and with all three full nothing is
  split. The RMX's five isolate functions are kinds here, each taking the
  same three knobs, where it gives them a button each.
- **Its X-pad**: a drum pad held strikes at each step chosen, and a loop
  of four beats takes what is struck, at the nearest eighth of a beat,
  each pass over the last; "mute" makes a pad silence its sound in it;
  off, it is gone, as the RMX's overdub. It goes round on as the deck
  takes its next track. The drums have a level and a pitch.
  **It is a strip there**, a finger sliding along it to another repeat:
  so here a roll held slides over the other roll pads, going round from
  where it began, and a drum held slides to either side of its step
  (2026-12-11, `a_held_roll_is_slid_to_another_length`).
  Any pad plays a file of one's own instead, as the X-pad does from its
  card ("sounds", `snurra_drum_sounds`): its first ten seconds, on every
  deck, remembered as `drums/kick` and so on, with snurra's own keeping
  nothing; struck again, the one before goes in milliseconds rather than
  with a click. On Android the picked file is copied among the program's
  own, since it may not be readable after a restart
  (`a_drum_pad_plays_a_sound_of_ones_own`,
  `a_drum_pad_is_given_a_file_on_every_deck`).
- **The standard ones snurra had not:** tremolo, auto-pan, wah, vowel,
  chorus, helix, mobius, slicer, shimmer, a noise gate, and beats of a
  third and three quarters. The list is in groups now, thirty-seven to
  choose from.
A loop of drums, like the pads, is a hand's and in no render; a
recording has it. Each tested by what it does to a signal made for it
(`the_units_and_the_scenes_do_what_they_say`,
`an_effect_works_on_the_part_of_the_sound_it_is_asked_for`,
`drums_repeat_while_held_and_go_round_in_a_loop`,
`a_decks_drums_and_parts_are_on_its_panel`); **measured, not listened
to**. On a phone the drums are a section of their own, the knobs have their
names on them, and a list opens as menus, its groups first
(`snurra_choice`), its rows as high as a finger asks. Qt's own list
opened nothing on the API 34 emulator under `adb`'s tap, which has no
length; beerssh has since measured that a list loses a tap of 60 ms and
not one of 120, so a slower finger would have opened it.
Each control there takes a finger of its own (`snurra_take_fingers`): Qt
makes a mouse of the first finger alone, so a roll held left nothing to
pull the crossfader with. Proved with two fingers on the emulator, the
1/4 roll and the crossfader. Seen once and not again in five starts: the
app came up full screen, its first start after the emulator's own.

**A touch pad, after Korg's Kaoss pads, 2026-12-11** (the holder: "a kaoss
pad style fx"; `touch_pad.h`): an effect heard while the surface is
touched, across and up its two knobs. Eighteen programs: standing low,
high and band pass filters (effects of the list too now, under
"filters"), two delays and a looper whose time is across in steps of the
beat, gate, slicer, rooms, flanger, phaser, crush, distortion, ring,
pitch, siren and noise. "hold" keeps it as the finger leaves it; "loop"
plays what the finger drew again and again in whole beats, its pad
motion. **A unit of its own**, the third on each deck and on the master,
so it goes over the chosen effect and the pads; on one deck at a time or
on all that goes out, and over to a deck's next tune. One pad for the
view rather than one a deck: a section of a phone's, and on a desk the
"X-Y FX" button's own window, since a surface worth playing takes more room
than a deck has. Named "X-Y FX" and "X-Y effects" on screen since
2026-12-15 (the holder: "not everyone knows kaoss pad"); "pad" already
meant the hot cues, the effect pads, the drum pads and the chord pad. Like the pads, in a recording and in no render.
(`a_touch_pad_plays_its_effect_where_it_is_touched`,
`a_filter_stands_where_its_knob_says`.) **From a controller**
(2026-12-11): `pad_across`, `pad_up` and `pad_touch`, learned on the
pad itself -- a knob or strip on its upper half is "up", below "across",
a button anywhere its touch. A way moved touches the pad there, the
other kept, and lets go 400 ms after the last move unless the touch is
held, so two knobs alone can play it and a touch strip's own touch
holds it (`a_controller_plays_the_touch_pad_across_up_and_by_its_touch`,
failing with a button learned there taken for a way). The KP3's "FX
release" -- a delay ringing on as the finger lifts -- is what the pad's
delays and rooms do already: a unit's trailing kinds play out when let
go (`snurra_fx::trails`). **Its sampler** (2026-12-11), on the drum
pads, whose sounds are what a KP3's sample bank is for: a deck's
effects panel offers, under "sounds", each pad "the last bar played"
or "the last beat played" -- four beats or one by the deck's grid
(half seconds without one), ending on the last beat gone by, so it
plays round in time. The deck's callback copies the frames from its
history (`snurra_deck::ask_sample`, no allocation there), so it is the
track as played, before the EQ and effects; kept as a float WAV among
the program's own, chosen as a file is and removed when replaced. The
master's panel samples the deck the room hears most
(`a_drum_pad_samples_the_last_beat_a_deck_played`, every frame of a
beat from its first, failing with the end not put on the beat).
Measured, not listened to.

**Not yet, and where it stops:** Mixxx's default skins arrange as
snurra's own does.

**2 or 4 decks**, a choice in the view: two layouts of slots. **Where
the decks sit, 2026-11-20** (built; `snurra_dj::arrange`, and a deck's
right-click menu): by default two to a row, A and B above C and D; or as
the person arranges them, letters in order and "/" between rows -- the
menu offers A B C D and C A B D in a row, the order many four-deck
controllers have. Only an arrangement chosen is written
(`decks/arrangement`); with two decks only, those named sit where named.
Tested in `the_decks_sit_as_the_person_arranged_them` (default grid,
"C A B D" in one row, kept and read again, two of them in place, the
default writing nothing); with the arrangement ignored, it fails. Each
deck's side button begins with its letter ("A: left (default)"): a loaded
deck shows its track, not its name, and seen in Xvfb arranged C A B D
nothing said which was which. **Each
deck's side of the crossfader, 2026-11-20** (built): a small button on
each deck goes from its default -- A and C left, B and D right, shown as
"left (default)" -- to left, right and thru (out of the crossfader's
reach, as a mixer's assign switch), and round to the default again. A
side chosen is kept (`decks/<letter>/crossfader`); a deck on its default
writes nothing, so a later default reaches it (working-practice.md, *A
config file records choices*); the crossfader's ends name the decks on
each side. Tested in `each_deck_has_its_side_of_the_crossfader` (C to
thru full at either end, D to left with A, both kept and read by a deck
view made again, D round to its default forgotten); thru taken as left,
it fails. The phone gets the cut-down one:
two decks, the controls that fit (sec 3b's fold-cover measures stand).
**Hardware control on the desktop**: every deck and mixer control is a
typed control (sec 3a kept the string bus out; a name per control is
layered on the typed ones), reachable from a controller's MIDI and from
the wire, so a controller drives the deck view and a window's train
alike.

**The order it is built in**, each step usable before the next:

1. `snurra_timeline`: the window's timeline as data, the window drawing
   it; nothing heard changes (the suite is the proof). **Built
   2026-11-20** (`timeline.h`): lanes by row, each a begin and tiles of
   length, tempo, offset, chosen overlap and grid; `start`, `overlap`,
   `at` and `time_of`, with the train's two overlap functions moved in
   beside them. The window takes a snapshot of its tiles
   (`snurra_node::timeline`) and asks it. The suite passed whole on it,
   and `a_timeline_places_its_tiles` holds the model alone -- with the
   overlaps left out of `start` it fails. **Reworked the same day** to
   tracks free or following another, and channels seated (above): a
   window's lane is a train whose first is free, so it asks as before.
   `channels_are_seated_so_none_overlaps`: a train of five alternates
   0 1 0 1 0; a second train connected after it flips to start on 1;
   two trains 10 s apart take three channels, the most sounding at once;
   a channel kept, a pin kept and its collision named -- with what still
   sounds ignored, or the kept channel ignored, it fails.
2. A timeline as a source, so a deck plays a player's output -- a
   channel with a prepared mix. **Built 2026-11-20**
   (`snurra_open_timeline`, `src/timeline_source.cpp`): a tile state
   holds a player (`player`, its tiles' states, a tree), and a tile so
   given plays their sum on its deck, the deck opening it through a
   factory (`start_t::open`) so it knows nothing of timelines. Each
   track is read as a deck reads it -- straight at tempo 1 with no key
   lock or shift, through its own stretch otherwise -- at its level and
   envelope, crossing over on the quarter circle a train's decks use;
   a nested player is a track whose source is a timeline in turn. A
   handover carries the tree, and a state read off the wire nests no
   deeper than `SNURRA_PLAYER_DEPTH` (16), each level being a call.
   Tested sample by sample through the test ramp
   (`a_player_sounds_as_its_tiles`: a train of two, the second at half
   level and tempo 2, the crossfade, a seek landing on the very samples,
   and the same player nested inside another), and on a real deck and the
   wire (`a_tile_plays_a_player_and_the_wire_carries_it`); the crossfade
   or the level left out fails the first, the depth limit or the deck's
   factory left out the second. Found on the way: a track read through
   the stretch at tempo 1 lost its last two frames, the cubic wanting
   frames past the end -- why a deck reads straight there, and now this
   does too. **A nested track's EQ, 2026-11-20:** the deck's isolator
   is a type of its own now (`snurra_isolator`, moved out of
   `snurra_deck` unchanged), and each nested track runs one at its
   state's bands, as its deck would -- an 8 kHz tone with its high band
   killed comes out frame for frame as the isolator makes it, below -40
   dB (`a_nested_tracks_eq_is_the_decks`; with the isolator left out it
   fails). **And its level match, 2026-11-20:** a nested track whose
   analysis is kept takes the trim its deck would (`snurra_loudness_gain`
   toward -10 LUFS) while `loudness/match` is on; one not yet analysed
   plays as it is, as a deck's does until its analysis comes -- nested
   tracks are not analysed of themselves yet. Tested by a tune kept as
   -20 LUFS: nested, every sample at the deck's gain with the match on,
   as it is with it off (`a_nested_track_is_brought_to_the_level_its_deck_would_give`;
   without the trim it fails). **A player's beat, 2026-11-20:** a tile
   holding a player takes as its own grid the kept grid of the track it
   sounds -- in a crossfade the one coming in -- mapped into the player's
   time (its start, its tempo, its offset), its loudness not the tile's;
   so sync onto or from a deck holding a player follows whichever track
   is heard. Tested with two tunes kept at 120 BPM and at 128 played at
   1.25: standing in each, the tile's beat is that track's where it falls
   (`a_player_in_a_tile_beats_with_the_track_it_sounds`; unmapped, it
   fails). A track never analysed gives the tile no beat there. **A player's
   waveform, 2026-11-20:** a tile holding a player draws its whole mix,
   read over the timeline on the peaks' own thread (a `snurra_peaks`
   given a function opening its source); tested by a tone coming in at
   1 s on a player of 2 s -- silent columns before, 0.2 after
   (`a_players_waveform_is_its_mix`; measured over half, it fails).
   **A player's tracks analysed in its tile, 2026-11-21:** a tile
   holding a player analyses its tracks never analysed -- one after
   another on the analysis's thread, each kept as a deck's would be -- and
   takes its beat again as each comes, so sync follows a prepared mix of
   tunes fresh from the folder (tested by two such tunes at 120 and 128
   BPM: the tile's beat becomes the second's and it is kept;
   `a_players_tracks_are_analysed_in_its_tile`, without the analysis it
   fails). Its tracks' level match comes from what is kept when the
   player's sound opens, so a track analysed later is matched the next
   time it opens.
3. The deck view on the wire as a peer, 2 or 4 decks: a tile or a whole
   player handed onto a deck and pulled off it, gapless. **Built
   2026-11-20.** `snurra_dj` takes two decks or four (`set_deck_count`,
   `--decks 4`; A and B above C and D, A and C on the crossfader's left)
   and, in the player, listens on `<pid>.decks.sock` (`listen`). It
   answers WHERE with its frame and its deck count, so a window knows a
   deck view from a window; a tile let go over it is offered to it with
   the point (`message::deck`, else `frame`), and lands on the deck under
   that point -- the tile, or with Shift the whole player, which arrives
   as one tile holding the group (`snurra_player_state`: as long as its
   timeline, at the group's time). On Wayland a deck takes the tile's
   drag and asks its window, as a window does (MERGE_INTO with the deck).
   The handover is the window's own -- held silent and in step, READY,
   COMMIT, faded in -- with its times moved into `wire.h` so both sides
   share them. A deck's title dragged out of the window opens a window
   of its own that takes it (ADOPT, as a pulled-out tile). The crossfader
   is a gain of its own in the deck now (`set_mix`): it was `fade()`,
   which a handover's fade-in would have overwritten. An embedded tile
   can hand its deck a retire time (`retire_deck_at`), so a deck given
   away sounds on through its fade. A deck view does not count as a
   player already running, so a file opened beside one still opens
   first and playing. Tested between real processes
   (`tiles_go_onto_decks_and_back_out_in_step`: a playing tile onto deck
   C of four, its position carried within 2 ms and the crossfade taken,
   the empty window gone; a train of two onto deck A as one player at
   the group's time; deck C out into a window that plays on); taking the
   first tile alone in place of the whole player, or ignoring RELEASE,
   fails it. Seen in Xvfb at 1100 x 760 with two tones on A and B: the
   four decks in two rows, the crossfader's ends "A C" and "B D", the
   browser under them. **A player out of a deck is tiles again**
   (2026-11-20, `snurra_player_tracks`): a window that is empty when it
   takes one tile holding a player unpacks it, each track a tile where
   the player stands -- the one sounding playing at its frame, those to
   come at their start, those past at their end -- so a deck pulled out
   is an editable train again; into a window with tiles it stays one
   tile, a channel with a prepared mix. Tested by deck A's train of two
   pulled out: two tiles, the first playing within 5 ms of where the
   player stood, the deck left empty; without the unpacking it fails. A
   player taken out inside a crossfade goes on along it (2026-12-10;
   both tracks had played full until the overlap ended): each fades in to
   where it is in the crossing, read from what the decks play, then the
   quarter circle to its end -- a window merged mid-crossing the same.
   Tested in `a_player_taken_mid_crossfade_goes_on_crossing`; without it,
   it fails. The giver, and decks folded, fade out from where each is in
   the crossing (`snurra_deck::fade_at`) and not from full, 3 dB up for a
   tenth of a second (`decks_folded_mid_crossfade_do_not_jump_up`). **Not yet:** the deck view's own
   look at four decks on a small screen. Measured 2026-11-21 offscreen at
   412 x 892 (a phone upright): the width fits -- two decks to a row, the
   view's minimum 338 wide -- but each loaded deck is given 286 px of the
   301 its tile needs, cutting its EQ off, and the view's minimum is some
   800 px tall: more than a phone has under its bars. So the phone's view
   has to be cut down, not merely laid out; which controls stay was the
   holder's ("an optimized cut down version").
   **The phone's deck view, built 2026-12-10** (the holder: "build the
   phone's deck view as you guessed"). Always there: the lanes, and each
   deck's title, numbers, play, cue and sync, its own waveform, level and
   tempo, what is pressed 42 px high. Of the rest one section at a time,
   chosen along the bottom where a thumb is: the music, the cues with the
   jumps and the loop, the EQ with the key, the decks' effects, their
   drums, the master's. The mixer's strips, "player", "MASTER" and "render" are left
   out, none of them any use there. A deck has a "load", for the tune
   chosen in the music, since there is no room to drop one. Two layout
   files, `layout/phone.ui` and, for a phone on its side, with no lanes,
   `phone-wide.ui`; a layout file may say two things for it, a
   container's `section` and the top widget's `touch` (layout.h), so one
   drawn in Designer can too. **Which layout is by the screen**
   (`set_layout_by_screen`, the phone's app alone): the phone's where
   either side is under 600, Android's own line, snurra's otherwise, as a
   phone is turned or a fold opened; a layout chosen is kept whatever the
   size. Fits 412 x 683 and 860 x 364 with every section
   (`a_phones_decks_fit_and_show_a_section_at_a_time`), and was driven on
   an API 34 emulator, which found what the test had not: the view held
   to the upright layout's height once the phone was turned. **The
   section buttons readable, 2026-12-15** (the holder, on the Fold3:
   "the weird row of unreadable buttons at the bottom"): with the
   followers there were ten, in one row of equal buttons allowed down to
   a pixel, so each name was cut to a few letters. Each now asks its name
   and four pixels a side (the style's padding made ten 442 wide at a
   bar of 404), is given the row's room in that measure, and the row
   becomes two or more, as even as they can be, only where the names do
   not fit; on its side the bar has three parts of the foot to the
   crossfader's two (438 of 860). The test asks every name whole at both
   sizes; with equal buttons in one row it fails ("music" 39 of 41). At
   320 wide the bar takes two rows. **The Fold3's cover screen** is
   832 x 2268 at density 420, 317 x 864 to Qt (read by beersshd's
   `dumpsys display`, 2026-12-15), and there the EQ section asked 376: a
   deck's EQ row put its name, line (119 at least) and knobs side by
   side, 173 in a deck of 155. The row now puts the knobs on a line of
   their own under the EQ line where they do not fit beside it, and asks
   only the wider of the two lines. The test fits every section at 317 x
   790 too, and in the EQ section asks each part of the row whole, inside
   it and over no other; with the knobs kept beside the line it fails
   ("snurra-eq over snurra-eq-knobs at 317"). Only on a touch screen:
   off one, a row that wrapped let a player's window open narrower,
   knobs under the line, and pads opened and closed left it 36 short
   (`a_players_pads_opened_and_closed_leave_it_as_it_was`). **The jumps
   always there, 2026-12-12** (the holder: on a phone "the bwd ffwd
   buttons sometimes don't exist, they are important"): they were in the
   cues' section, so gone whenever another was chosen. Now beside each
   deck's level, upright, and on the faders' row on its side; a row of
   their own cost 45 px the FX section did not have at 683 high, and
   beside play, cue and sync a deck at 412 wide was 15 px short. The
   upright deck's rows are 2 px apart for it, not 3. A jump's face is
   close-set where the deck has not the room, "‹4b" for "‹4 bars"
   (`jump_button`): the Fold3's cover screen, 317 wide, had Qt cut it to
   "‹...s". Seen on an API 34 emulator at 1080 x 1920 and at the cover's
   832 x 2268. **The cover's other cuts, the same evening:** the position under
   the cues had a few pixels beside its time and loop, and now has a line
   of its own on a phone held upright (`place_position`), the time
   close-set under it, "0:07/1:30"; the effects' pads go ten, five, four
   or three across as their words fit (`pads_across`, measured from the
   panel's width rather than told by the layout: five to a deck cut
   "brake" to "b...e", the master's ten all its drums to "..."), and
   below five the drums' rate takes a line and loop and mute half one
   each. Tested in the same test at 317 x 820: the position half the deck
   or more, no word of the decks' or the master's effects or drums cut
   (with the layout's count kept, "brake in 28"). **The jumps' faces, 2026-12-13** (the holder, on the Fold3's
   cover: "there are no fwd/back buttons?"): they were there, as
   "‹4b" and "4b›", a thin quote mark that did not read as back and
   forward. They carry the media keys' seek arrows now, the step beside
   them where it fits -- "4 bars", then "4b", then the arrow alone on the
   cover (`jump_button`, three faces, the first that fits). **Fonts on
   Android, the same night:** its fonts are sized in pixels, their point
   size -1, so every word set larger or smaller as `pointSizeF() * k` was
   refused (191 warnings in half a minute in the Fold3's log): the decks'
   BPM was never large, the pads' words never small. `snurra_scale_font`
   scales by pixels where there are no points
   (`a_font_sized_in_pixels_is_scaled_too`). **A deck's numbers whole
   or not at all, 2026-12-13:** with the BPM large at last, the cover's
   head had the tempo moved as ").0%" between BPM and time -- a label
   narrowed below its text draws the part that fits, and a BPM cut so
   would read 24.0 for 124.0. The head's BPM, key, tempo moved and time
   now draw nothing where they do not fit whole
   (`a_decks_numbers_are_shown_whole_or_not_at_all`, its fonts made a
   phone's size so that one does not fit).
4. A train unfolded onto the decks, its automation driving them, a hand
   taking over. **Built 2026-11-20** (`snurra_dj::unfold`, the deck's
   "Unfold across the decks"): a deck holding a whole player spreads it
   over the decks, its tracks seated on channels (`seat`), channel c on
   deck c, two decks becoming four where the player needs them. The deck
   view conducts it on the shared clock: each track loaded and started a
   lead (1.5 s) ahead of its moment, as a window's train starts its next;
   its crossfades the deck's fade, in then out, on the quarter circle; a
   deck whose track has ended shows the next to come there, cued. The
   decks' play and seek are the player's (`set_grouped`, as in a
   window's group). A hand on a deck's fader (`level_held`) takes that
   deck from the automation -- no fade, no envelope -- while held, and
   gives it back when let go. The deck that held the player stops on
   the frame the decks come in on (it had faded out over them, the same
   sound twice, 6 dB up for 50 ms; 2026-12-10,
   `a_player_unfolded_while_it_plays_stays_as_loud`). A tune loaded by hand ends the
   conducting. Tested in `a_player_unfolds_across_the_decks`: a train of
   three tones over the wire onto deck A, unfolded onto A, B, A -- B cued,
   then in at 2 s half a second into its track by 2.5 s with A fading
   out; the third cued on A once A's track ended at 3 s and still at its
   first frame at 3.7 s, half a second in at 4.5 s; B's fader held lifts
   its fade and let go restores it. Without the hold, or without the
   automation, it fails. A started track's tile says playing from the
   moment it is started, a lead before it sounds -- as a train's next
   does. **The automation seen, 2026-11-21:** a conducted deck shows a
   thin meter under its fader of what is heard of it -- the gain the
   deck's callback last gave a frame (`heard_gain`: level, trim, mix,
   fade and envelope together) -- so the automation is seen moving while
   the hand's fader stays where the hand left it, and a hand taking over
   sees what it takes over from; tested mid-crossfade in the unfold test
   (B's meter part of the way in, A's part of the way out; with the gain
   never published, it fails). (A hand on the crossfader is not
   recorded in the player: the crossfader is the hand's, never automated,
   above. A render from the decks has it as it moved, sec 3.)
5. Moves on the decks written back into the train. **First part built
   2026-11-20**: a fader ridden on a conducted deck -- held, moved, let
   go -- is recorded against the track's own frames (a point each 50 ms
   or each move) and, when let go, written into that track's envelope in
   the player: the ride where it was, the envelope as it was on either
   side, thinned to the deck's 64 points; the fader goes back where the
   hand found it, so the automation plays the move from then on, at the
   gains heard (the ride's level over the level found). Tested in
   `a_fader_ridden_is_written_into_the_track` (a fader pulled from 100 to
   50 while playing: the envelope ends its ride at half, then 1 as it
   was, the fader back at 100; not written, it fails). **A
   crossfade by hand on the channel faders becomes the overlap
   (settled by the holder 2026-12-10, "cut the silent tail", and built
   the same day).** An outgoing track whose fader is pulled to nothing
   while the next one sounds ends there (`end_us`, tile_state.h): the
   overlap runs from where the next came in to where the hand let this
   one fall silent, the rest of the set where it was. Their gains over it
   are what was heard, automation and hand together, in both envelopes,
   and the train does not fade them over again (`hand_faded`). Only where
   the train can say it, at most half of either track; else the silence
   stays in the envelope. A deck ends at `end_us` as at its source's end,
   and the waveform shows as much as it plays; in a window the track's
   right-click menu has "Play it to its own end". **The mixer's faders
   and a controller's were not kept at all before**, only the tile's own
   slider, which hides where the mixer shows: each is noted now as the
   track plays (ride.h), stays where the hand left it, and is written in
   when the track leaves its deck, the player is folded or the set is
   rendered. Tested in `a_crossfade_by_hand_ends_the_track_it_faded_out`
   (each track's own tone in the render within a hundredth of what was
   captured, each tenth of a second; a move is noted where it is heard,
   the output's latency on) and `a_ride_is_the_last_hand_on_the_fader`; each part
   taken out, its test fails. Known: the tile's own slider, held, is out
   of the automation, which the cut then counts in all the same.
   **A deck started by hand, 2026-11-20** (`snurra_dj::start_now`;
   Shift with a cued deck's play): the track cued there comes in now
   from its start, and where it follows another and the train can say
   it -- inside the one before, at most half of either -- the overlap
   that brings it in then is written into the player and the score's
   times taken again (its channels kept: decks do not change places
   mid-set); elsewhere it starts all the same, unwritten. Tested by two
   6 s tones crossing 1 s, the second started by hand at 3 s: it plays
   from its start, and folded the player has it crossing by some 2.8 s;
   not written, it stays at 1 s and fails. **And the
   rest of the hand's moves:** a conducted deck's EQ, tempo, key lock and
   key as the hand left them are written into its track in the player
   when the track leaves the deck and when the decks are folded
   (`keep_moves`); tested by a band cut and one killed on a conducted
   deck, found in the folded player (without it, it fails). **And folded
   back** (`snurra_dj::fold`, a conducted deck's "Fold back into one
   deck"): the conducting ends and deck A holds the player again, as
   edited -- its rides in its envelopes -- where it stands, crossing over
   on the shared clock as unfold did; pulled out from there it is the
   whole player, and an empty window unpacks it into tiles. So the round
   trip is whole: a train dropped onto a deck, unfolded and played by
   hand, folded, taken out, edited as tiles. Tested at the end of the
   ride's test: folded, deck A holds both tracks with the first's ride in
   its envelope, standing past where the track stood and within the
   crossing, deck B empty; folded from where nothing is unfolded, false;
   folded at 0, it fails.
6. Slots and the person's layout; controllers: MIDI in, bound to slots.
   **First part built 2026-11-20** (`midi.h`, the deck view's
   `take_controllers`, on in the player's `--dj`): MIDI in through
   ALSA's sequencer -- a client "snurra" connected from every port that
   sends, and from each that appears (the system's announcements), clock
   and active sensing never read. The deck view's controls are named by
   slot, `ch_1_play` ... `ch_4_eq_high` and `crossfader`, each widget
   found by what it says it is. A hardware control is named by its index,
   "<client:port>/ch<n>/cc<n>" (or `note<n>`, `bend`), by the port's name
   so a replug keeps it. **Learning:** Alt held with the pointer pressed
   on a control listens (the EQ's band is the third under the pointer);
   what moved in the second before is chatter and set aside unless it now
   moves far more; a binding is made as soon as exactly one control moved
   plainly -- a note, or a run of four or more over 12 of 127 -- and on
   letting go, two or none bind nothing and say so. The same movement says
   what it is: button, absolute, relative (about 64, or 1 and 127), fine
   (a controller and its partner 32 above), bend. A binding is a line,
   `ch_a_gain -> ch_1_level (absolute)`, either side an alias or an
   index; only bindings and names the person made are written
   (`controllers/` in the settings). Applied: a button on its press (play,
   cue, sync), a level 0 to 100, a tempo over the deck's +-16 %, an EQ
   knob killing at its bottom, flat at its middle, +6 dB at its top, a
   relative step adding. Tested pure (`the_control_moved_is_told_from_the_noise`)
   and the whole way through the sequencer
   (`a_controller_learned_by_holding_moves_the_deck`: a sender of the
   test's own, deck A's level held with Alt while a pot wandering 14 of
   127 chatters and a fader moves -- the fader bound and then moving the
   level, the pot moving nothing); without the chatter rule both fail,
   the second binding the pot. **Each player its own names, 2026-11-20**
   (`snurra_controller`, shared by the deck view and a window): a window
   started with `--name <player>` takes controllers too -- an emergency
   mix, its own process -- its controls `play` (the group's, both ways)
   and `stop`, learned on a tile's play button. A binding names the
   player it reaches, `emergency:play`; one naming none is the deck
   view's. Every process with controllers reads the same device (ALSA's
   sequencer lets each subscribe) and takes only what names it, reading
   the bindings again at most each second, so one learned in another
   process is heard. Tested in one process with the deck view and two
   named windows (`each_player_takes_the_bindings_named_for_it`):
   `emergency:play` plays that window and neither deck A nor "backup",
   `ch_1_play` deck A alone, a note learned on the window's play button
   replaces what played it; without the player's check, "backup" plays
   on the emergency button. **Both ends named, 2026-11-20:** snurra's
   controls take names of the person's as hardware controls do
   (`set_control_name`, the settings' `controllers/names`, lines
   `deck_a_volume = ch_1_level`), so a binding reads
   `ch_a_gain -> deck_a_volume (absolute)` and is read back through both
   names; nothing named writes nothing (tested in
   `the_control_moved_is_told_from_the_noise`; without the names read
   back, it fails). **A fine control's both halves, 2026-11-20:** a
   control learned as fine (a controller and its partner 32 above) is
   moved by either half, the two read as one value of 0 to 16383 and
   given on as a bend's, so a 14-bit pitch fader is not stepped in
   128ths (tested by feeding the controller the halves in turn; with the
   finer half ignored, it fails). **The browser on a controller,
   2026-11-21:** `browse` steps the browser's choice by a relative
   encoder, or puts it at its place down the list by a knob, and
   `ch_N_load` puts the chosen tune on deck N; learned by Alt held on the
   list and on a deck's frame. Tested by an encoder stepping down three
   and back one, then deck B's load (with the steps ignored, it fails).
   **An encoder's step, 2026-11-21:** controllers send a step about 64
   (65 up, 63 down) or as two's complement (1 up, 127 down); the step was
   read as two's complement below 64, so a turn down sent as 63 went 63
   steps up. Small steps tell the two apart (`snurra_relative_step`: up
   to 31 up from 0, 33 to 95 about 64, over 96 down from 128); tested by
   65, 65, 65, 63 on the browser (with the old reading, the choice ran to
   the list's end).
   **Not yet:** slots other than the decks, their strips, their effects
   (`ch_N_fx_on` and the rest, 2026-12-08) and the browser -- the decks' own are arranged and sided
   below -- and HID. **On a phone, 2026-12-10:** Android's MIDI devices
   come through a small class of snurra's in the package
   (`android/src/.../snurra_midi.java`; a program embedding snurra carries
   it to have them, and has none without), their bytes read by
   `snurra_midi_bytes` (`a_ports_bytes_are_read_as_messages`). "learn" is
   in the phone's row once a controller is. Tried on an API 34 emulator
   with a virtual MIDI device: play and the crossfader learned by finger
   and moved, kept over a restart, and over the device gone and come
   back. Not tried: a real controller on a cable, Bluetooth's (not
   opened), and the lights. Those only a Mixxx mapping tells of, which
   "Mixxx mapping..." on "learn"'s menu takes since 2026-12-11, there and
   on a desktop, as `--import-mapping` does, and says what it did not bind. Trying it found the decks' large cue, play and
   sync, the only ones a phone shows, and "load" were not to be learned on
   any screen (`what_a_phones_deck_shows_can_be_learned`). **Learning
   without Alt, 2026-11-21:** a window manager that takes Alt with the
   pointer to move windows -- TDE's and KDE 3's do by default, so the
   holder's desktop would likely never pass the press to snurra -- is met
   by a "learn" button by the crossfader: while it is on, a control
   pressed learns as Alt held with it does (`snurra_controller::set_learning`).
   The end-to-end test learns its fader that way; with the mode ignored,
   it fails. In a window with controllers (an emergency player) Ctrl+L
   turns the same mode on and off -- free among mplayer's keys -- and the
   emergency player's test learns its play button so; with the key
   ignored, it fails.

7. Taps and listeners: a listener's output, the sockets, the plug moved.
   **First part built 2026-11-20** (`snurra_dj::add_listener`, `plug`;
   the player's `--listen <output>`, as many as wanted): a listener is a
   second engine on an output of its own (`snurra_engine(output, ...)`),
   plugged into one deck at a time. It hears a mirror of that deck -- the
   same track opened again on its own deck, anchored on the shared clock
   where the deck will be heard, its tempo, key lock, key shift and EQ
   followed, re-anchored when the deck is played, paused or sought or
   drifts past 10 ms -- at full level, so before the deck's fader and the
   crossfader, as a cue channel is. States travel, not sound (sec 3b):
   the mirror reads the track itself, so two devices' clocks never meet in
   one buffer. A deck's track replaced -- a tune loaded, a player's next
   track -- the plug stays in the deck and hears the new one. Each deck
   shows "listen" while a listener exists; clicking it moves the first
   listener's plug there, again takes it out. Tested in
   `a_listener_hears_the_deck_its_plug_is_in` against a capture: deck A
   at 440 Hz with its fader down and the crossfader all on B (1320 Hz);
   plugged into A it hears 440, moved to B 1320, unplugged nothing; a
   mirror at the deck's fader, or an old mirror left sounding, fails it.
   The mirror takes the deck's level-match trim as well: a cue hears the
   deck after its gain staging, as the room does, and before its fader
   (tested by a trim of a half on A, heard at half in the headphones;
   without it, full). **The browser's preview** (2026-12-12, rekordbox's,
   Serato's, Traktor's): a tune heard in the chosen listener's
   headphones without a deck, from a third of the way in -- past an
   intro -- at its level match; the browser's right-click "Preview in
   the headphones", a controller's `preview` (Mixxx's
   `[PreviewDeck1],LoadSelectedTrackAndPlay`) on the chosen tune; the
   same again, or loading it on a deck, stops it. With no listener it
   is refused: a preview is never sent to the room
   (`the_browser_previews_a_tune_in_the_headphones`). **Seen**
   (2026-12-13, rekordbox's small waveform): while a preview plays, the
   tune's whole shape lies under the list, what has been heard drawn in
   the highlight; a click or a finger on it is heard from there, so an
   intro longer than a third, or the drop, is reached without a deck.
   Tested by an intro of silence: the strip flat there and drawn at the
   tone, a click into the intro heard as silence, one past it as the
   880 Hz tone (with the seek taken out, the first click still hears
   the tone, and it fails). A deck's socket is a control, `ch_N_listen`, so a controller's cue
   button learned onto it is a plug with a fixed place: pressed, the
   first listener's plug goes there, pressed again out
   (`a_controller_learned_by_holding_moves_the_deck` learns a note onto
   deck A's socket and plugs and unplugs with it; with the control
   ignored, it fails). **A window's tile is a socket too, 2026-11-20:**
   a deck view says in its answer to WHERE how many listeners it has; a
   window asks its peers that every two seconds (a question no peer
   answers is given up after 1.5 s), and while one has, each of its tiles
   shows "listen". Clicked, the window sends the deck view LISTEN with
   its socket and the tile; the deck view plugs its first listener in
   there and follows the tile by its status, asked each 50 ms on one
   socket -- the mirror anchored where the tile's state says it is heard,
   at its tempo, key and EQ, its level match from the track's kept
   analysis -- states travelling, not sound, as everywhere. Tested in one
   process with a window and a deck view on the wire
   (`a_listener_plugs_into_a_windows_tile`: the socket appears, the
   headphones hear the tile's 440 Hz, silent when it pauses, the plug out
   when clicked again); ignoring LISTEN, or the tile's pause, fails it.
   With two listeners or more, a chooser by the crossfader says whose
   headphones a deck's "listen" moves (`choose_listener`); tested with a
   second listener, chosen there, its plug moved and the first's left
   (with the choice ignored, it fails). **A nested player's track is a
   socket too, 2026-11-23:** on a deck holding a player, "listen" has a
   menu -- the whole deck, then each track by name -- and a track chosen
   is heard as the player sounds it: its own file mirrored where the
   deck's player will play it, silent before it comes in (the mirror
   started at its first frame for the moment the deck reaches it) and
   after it ends, at its tempo in the player times the deck's, its own
   key, EQ and level match -- before the player's envelope and the deck's
   fader, as a deck's socket is before its fader. A tune loaded in place
   of the player puts the plug back on the whole deck
   (`snurra_dj::plug_track`, `SNURRA_EMBED_VERSION` 6). Tested in
   `a_listener_hears_one_track_of_a_decks_player`: two tones, 440 Hz and
   880 Hz coming in at 2.5 s, deck A's fader down; the first track heard
   at 440, the second silent before it is in and 880 after; with the
   mirror taken from the whole deck, or the second started at once, it
   fails. Not yet: a socket inside a nested player's nested player (a
   track that is itself a player is mirrored as that whole player).

**Mixxx's mappings: plain, no JavaScript** {#mixxx-mappings}

Status:  settled 2026-11-21
Decides: mixxx-mappings

The holder, 2026-11-21: "plain Mixxx mappings, no JavaScript" (QJSEngine
is in QtQml, which this player does not link). `snurra --import-mapping
<file.midi.xml>` reads a mapping's `<controls>` into the bindings
(`snurra_bindings::import_mixxx`) and says, a line each, what it did not
take: a control bound to a script, one snurra has no control for, a
note on a fader. A fader or knob marked `<invert/>` -- ten mappings'
crossfaders and tempo faders -- is taken upside down, written
`(absolute, inverted)` in its binding's line (2026-11-21; tested by an
inverted tempo fader at its top giving the slowest tempo, which without
the inversion gives the fastest). Mixxx's controls map to the deck view's
slots: `[ChannelN]` volume, play, cue_default, pfl, rate,
LoadSelectedTrack, beatsync and sync_enabled, keylock, filterLow/Mid/High
to ch_N_level ... ch_N_eq_high (`ch_N_key_lock` a deck control from
2026-11-21, its press turning the tile's key lock over); the EQ rack's parameter1 to 3 to the same
EQ; `[Master]` crossfader; and the library's SelectTrackKnob and
MoveVertical to `browse`, SelectNext/PrevTrack and MoveDown/Up to the new
`browse_next` and `browse_prev`. Options decide the kind: selectknob,
diff, rot64, spread64 and the jogs are relative; fourteen-bit-msb on a
controller under 32 is fine (its partner 32 above, as snurra pairs them);
a note a button; a bend a bend. A mapping does not know which port the
controller is on, so the import binds from any port (`*/ch1/cc7`); a
binding learned for a port wins over it there, and a second import
replaces the first's while what was learned stays. Several hardware
controls may move one control, as in Mixxx -- and learning that control
afterwards replaces them all, as a learn does. Of the 132 MIDI mappings Mixxx
2.5 installs, 108 give bindings, 1501 in all; the rest are their scripts.
`rate` is taken in Mixxx's raw direction (0 slowest). Mixxx itself
turns it by the person's slider-direction preference -- its speed is
`1 + rate_dir * rateRange * rate` (`ratecontrol.cpp`, 2.5) -- so a
mapping cannot say which way its fader runs: a guess, to be put right
on a real controller, where `(absolute, inverted)` in the binding's line
turns it. Tested in `a_mixxx_mappings_plain_bindings_move_the_decks`
(with the any-port lookup removed, it fails).

**The rest of a controller's plain controls, 2026-12-10.** `pregain`
had been the binding most left untaken (157 in the installed mappings),
open until decks had a gain of their own; they have since 2026-11-24, and
no controller reached it, nor others on the screen. Now: a channel's gain
(`ch_N_gain`, +-12 dB, its middle caught), the loop (`ch_N_loop`, from
`reloop_exit`, `reloop_toggle`, `beatloop_activate` and `loop_enabled`;
its sizes and a loop by hand since 2026-12-11, below at *A beat loop*), the
jumps (`ch_N_jump_back`, `_forward`) and the master's level and EQ
(`master_level`, `master_eq_low` and so on), each learned on its knob or
button as the others are; and two a mapping alone names, having nothing
on the screen: an EQ part killed and put back (`ch_N_eq_low_kill`), and a
bend held (`ch_N_bend_up`, from `rate_temp_up`, in 34 mappings: the deck
four per cent faster until let go, its tempo as it was). The loop and
the kills have lights. Still untaken: loops under half a beat, and the
flanger's old names (`headMix` and `headVolume` are taken since
2026-12-25, below). Tested in
`a_mappings_mixer_and_transport_reach_the_decks`.

**The controller's lights, 2026-11-21:** a mapping's `<outputs>` light
the buttons with the states snurra has -- a deck playing (`play` and
`play_indicator`), a listener's plug in it (`pfl`), its key lock -- kept
as `controllers/lights`, a line each (`ch_1_play -> ch1/note59 127 0
0.5 1`: the message, `on`, `off`, and the range of the value lit). The
sequencer is opened both ways, with a second port, "lights", unexported,
that sends only to a controller that has been heard from and takes
messages -- so no other program is sent lights unasked, and a
controller plugged in gets every light again once it is first heard.
The deck view's states are looked at ten times a second and a light
sent only as it changes. Other lights (VU meters, hot cues, effects)
are not taken, and the import says so. Mixxx's mapping format makes
`<minimum>` required (its wiki, *Midi Controller Mapping File Format*);
where one leaves it out -- 75 of 2257 installed outputs -- 0.5 is taken,
so a stopped deck is dark. An `<off>` of 0xFF sends nothing, as the
format says (4 outputs, one mapping); taken as 127 it lit the button
while off, which the test's key lock light now guards. Of the installed
mappings, 54 give lights, 306 in all. Tested in
`a_mappings_lights_show_the_deck_playing`: an ALSA client as the
controller, nothing sent before it is heard, then its play light off,
on as deck A plays, off as it pauses (with the play state not read, it
stays off and fails).

**dj-box's surface, 2026-12-25** {#surface-bindings}

Status:  settled 2026-12-25
Decides: surface-bindings, cue-mix, controller-layers

dj-box (the standalone deck snurra runs in) asked for what its surface
has and snurra could not take. **snurra's own lines from a file**:
`snurra --import-bindings FILE`, and "Bindings file..." on a right-click
of "learn" -- the lines `snurra_bindings::lines()` writes, a binding
each (`*/ch1/note127 -> ch_1_jog_touch (button)`), a light each in the
settings' form (`ch_1_sync -> ch1/note23 127 0 0.5 1`), `#` a comment.
A Mixxx mapping cannot name a platter's touch, a stem's key or a turn's
steps; these can. Each line binds its index on top of what is bound --
an imported mapping's and what was learned stay, so the two files go
together -- and is the person's choice as a learn is, written as such;
what is no line is said, a line each (`import_lines`).

**One stereo output is enough** (2026-12-31) {#split-cue}. Headphones were
only to be had with `--listen` and a second output, so on a phone, which has
one, a deck could not be heard before the room heard it, and on a desktop
nothing on screen said that it could. Now **PHONES**, among the decks'
buttons, and a strip's CUE where there are none, open a dialog
(`headphones_dialog.h`): none, *this output's right side* or *left side* with
the mix on the other, each in mono, for a splitter cable, as the phones' DJ
programs have it, or another ALSA device; and the level and the mix of cue-mix, which only a controller could
turn.
  - The split is an output of the room's engine (`snurra_engine::split`): the
    headphones' engine is rendered in the room's own callback, block for
    block. So the two never drift, and they are heard at one moment: by noise
    on both sides, the deck listened to is 0 frames from the room, and the
    room in the headphones 48, the master's look ahead. (Read from the ring,
    as for another output, the room is kept 50 ms behind to be safe: beside
    the room itself, an echo.)
  - It is laid over the output after everything that listens to it, so a
    recording, the meters and the input's own echo removal have the mix whole
    and in stereo. *What this computer plays*, as an input, does hear the
    headphones' side, and cannot take it out.
  - On a phone its other outputs are listed as well (`aaudio:device=`):
    headphones on the wire while the room is a Bluetooth speaker. Which of
    them the mix goes to is Android's choice, the one connected last as a
    rule. Unplugged, Android would give the default instead: refused, so the
    cue is never heard by the room, and asked for again. Not kept, the ids
    being another device's after.
  - Another output chosen is kept (`decks/headphones`) and taken at the next
    start, `--listen` aside; gone, it stays the choice. A split is not kept:
    its cable is not always there, and without it each ear has half.
  - On a phone "listen" takes "continuous"'s place, whose choice is on its
    menu, held: with all of them the crossfader's side was out of sight on
    phones 360 px wide and less.
  Not tried: a real splitter cable, or a real phone with two outputs. Tested in
  `one_output_split_is_the_mix_on_one_side_and_the_headphones_on_the_other`.

**The headphones hear the room as well, by choice** (cue-mix). Every DJ
mixer and program has a cue mix and a cue level -- Mixxx's `headMix`
and `headVolume`, rekordbox's, Serato's, Traktor's, a DJM's knobs -- and
a master cue; snurra's listener heard only its plug, which was right for
a second pair preparing apart, and wrong for a DJ with no booth monitor,
who needs the room beside the cue to beat-match by ear. So:
`phones_mix` (0 the plug alone, as before and by default; 1 the room
alone; both whole at the middle), `phones_level` (the listener's own
level) and `phones_master` (the room whole beside the plug, lit while
on), for the chosen listener. The room is read from what the room's
engine sent out (`snurra_own_sound`, now counted by its readers), at the
frame the room hears at the moment the headphones do. Live as the knob
stands, not kept: a knob's place is not a setting. Tested in
`the_headphones_hear_the_room_by_the_cue_mix` against a capture: A at
440 Hz plugged in with its fader down, the room hearing B's 1320; the
mix at each end hears one, at its middle both, the master cue both, the
level down nothing (with the room's share left out, the right end hears
nothing of 1320 and it fails).

**Taken as controls**, each bindable by name: `ch_N_crossfader_assign`
(a deck out of the crossfader's reach and back to its default; lit on
it), `ch_N_tempo_range` (a CDJ's range button: the next of 6, 10, 16
and 50 % on that deck, a move rather than a setting), `ch_N_fx_select`
(the deck effect's choice, a step an encoder's click, a press the next;
`master_fx_select` likewise), `browse_open` (the browser's push, as
Enter: a folder entered, a tune loaded on the free deck) and
`browse_back`, `view` (the layout's next section, where it has them),
`input_on` (the microphone heard in the mix, opened first where it is
not; lit while heard), `input_level` and `input_gain`. Already there,
named for dj-box: the effect amounts (`ch_N_fx_amount`), effect on
(`ch_N_fx_on`, lit now), the loop encoder's turn (`ch_N_loop_size`,
relative). Reverse is the deck effect's held reverse (`ch_N_fx_reverse`,
from Mixxx's `reverse` and `reverseroll`): snurra reads a track forward
only, so a reverse that stays where it led is not had. A mapping's
`GoToItem`, `MoveFocusBackward`, `headMix`, `headVolume`, `[Microphone]`
`talkover`, `volume` and `pregain`, and `[EffectRack1_EffectUnitN]`
`mix` and `enabled` import as these. **Lights with a state now**: sync
(lit while the deck's beat goes as the deck it would sync to, or twice
or half, within 0.05 %), cue (lit paused on the cue point), slip,
effect on, assign, input and master cue. **Not taken: booth** -- snurra
has one room output; a booth is the amplifier's, or the board's own.

**Layers stay on the board** (controller-layers). Shift and the pad
modes are layers; whether snurra keeps them (a shift note held, pads
read again by it) or the board sends other notes while one is held is
decided by the bindings' design: one hardware message, one control,
learned by moving it. A layer kept here would make a binding depend on
what else is held, a learn guess which layer was meant, and a light on
a pad belong to whichever layer showed last. With the board sending
shifted pads and each mode's pads on notes of their own -- as Pioneer's
DDJ boards do in their firmware, so Mixxx's plain mappings take them --
every layer is learned, imported and lit exactly as a button is, and
the board, which owns the mode keys, lights them itself. So snurra keeps
no layer; a controller whose firmware will not do it is served by its
mapping's script in Mixxx and not here, as before. Tested by a learn
with shift held: the shifted pad's own note binds, the shift's press
before it is no part of it (`a_surfaces_mixer_and_deck_buttons_reach_snurra`,
which tests the controls above too).

**The decks' keys, 2026-12-24** {#deck-keys}

Status:  settled 2026-12-24
Decides: deck-keys

Each of the six programs snurra is measured against ships a keyboard
map for its decks that the person can change (Mixxx's, Traktor's and
VirtualDJ's mappers, rekordbox's and Serato's shortcuts); the deck view
had Space alone. **Built** (`snurra_key_map`, key_map.h): every action
of the decks named as a controller names it -- `ch_1_play`, `ch_2_hotcue_3`
-- and the few only a key has (`ch_N_tempo_up` and `_down`, a per cent;
`_small`, a tenth; `crossfader_left`, `_right`, a tenth of the way,
`_small` a hundredth, `crossfader_centre`), moved through the same
`apply` as a controller's button, so a key does what the hardware does.
**The build's map is Mixxx's** (its manual's *Keyboard mapping table*),
the best known and the only one written as a whole for two hands:

| | deck 1 | deck 2 | decks 3, 4 |
|---|---|---|---|
| play or pause | D | L | Ctrl+D, Ctrl+L |
| cue | F | ; | Ctrl+F, Ctrl+; |
| sync | 1 | 6 | -- |
| tempo down, up | F1, F2 | F5, F6 | -- |
| a tenth | Shift+F1, F2 | Shift+F5, F6 | -- |
| nudge slower, faster (held) | F3, F4 | F7, F8 | -- |
| load the browser's tune | Shift+Left | Shift+Right | Ctrl+Shift+Left, Right |
| hot cues 1-4 | Z X C V | M , . / | Ctrl+ the same |
| clear them | Shift+ the same | Shift+ the same | Ctrl+Shift+ |
| loop in, out, on or off | 2 3 4 | 7 8 9 | -- |
| 4-beat loop, halve, double | Q W E | U I O | Ctrl+ the same |
| jump back, forward | A S | J K | Ctrl+ the same |
| headphones | T | Y | Ctrl+T, Ctrl+Y |
| kill the lows | B | N | Ctrl+B, Ctrl+N |

and the crossfader on G and H (Shift a little), Ctrl+G its middle, which
Mixxx gives no key. **Decks 3 and 4 are the left and right hands with
Ctrl, on the letters only**: Ctrl with a digit is the browser's view
(library.cpp) and with an F key a desktop's (TDE's Ctrl+F1 to F4); their
sync, tempo, nudge and loop in and out are the person's to give. A deck
the view does not have takes no key, which goes on as it would. Hot cues
5 to 8 are listed without one.

**The arrows wind the mix** {#wind} (the holder, 2026-12-30: "arrow keys do
not ffwd/rwd[.] They should behave as if they are controlling the entire
automated mix, not a single channel"). Left and right the step of the track
that leads (4 bars, or 10 s with no beat), down and up four times it, page
down and up ten minutes, in the deck view and in a window of tracks alike:
- **A set** -- unfolded on the decks, or a window's -- goes along its own
  timeline, over the join from one track into the next, its fades and rides
  with it. A window's arrows moved the one track last touched before, and
  stopped at its ends.
- **Decks played by hand** have no timeline: every deck that plays goes by
  the same time heard, so they stay in step, and back no further than the
  first of them to come to its start. Paused, those that Space paused.
- **Continuous play**: forward, to 4 s before the end, so the next is found
  and joined as ever; back past the start, into the tune it came from
  (`dj_deck::before`, forgotten when a tune is put on by hand).
- In a list up and down are the list's, in a tree also left and right on a
  folder; a knob, slider or combo with the keyboard in it keeps them all.
  Six actions of the map (`mix_back` ...), so each can be given another key.
**A jump asked before the last is heard** starts from where that one goes
less its lead (`snurra_deck::aimed_at`): from the target itself, a key held
slid some 60 ms off the beat at each repeat, the jump buttons' too.
Tested in the four `the_arrows_wind_...`.

**Where a key goes.** An application event filter takes a key pressed
anywhere in the view before the widget with the focus -- so a list that
types into its search field (library.cpp) plays deck 1 on D, as Mixxx's
does -- except one typed into a text field (a line edit, a spin box, an
editable combo, a key editor), which is the field's. A shortcut does not
see a key the map has (ShortcutOverride taken). **Held:** play, cue, a
hot cue, a loop and the rest do not repeat; a tempo step, a jump and the
crossfader's steps do; a nudge is held as a controller's bend button is,
from the press to the release, and a hot cue let go goes back in slip.

**Changed two ways, both.** The holder's rule for learning (above) is
that "the gesture is the same for MIDI, HID and a key": with "learn" on,
or Alt held, the pointer held on a control and a key pressed binds that
key to it, Alt no part of it -- any control a press moves, one the build
gives no key included (`ch_1_key_lock`, a stem's pad, an effect's), so
the map is not limited to the list. A control that stands along a way
(a fader, a knob, the tempo, the crossfader) is not bound, and the hint
says so, since a key goes one way. **And a window, "keys" on the row**,
lists every action with its key, each changed by pressing another,
cleared to none, put back to the build's one at a time ("default") or
all (Restore Defaults) -- because the actions only a key has have no
control to hold the pointer on, and because a learned gesture is
invisible: a list is where a person reads what the keys are, as
Mixxx's and Traktor's mappers are. The learn gesture alone was rejected
for that; the window alone for breaking the rule above. Learning needs a
controller (MIDI or an S4) for its listening state; without one, the
window. **Rejected too:** QShortcuts (no release, so no held nudge or
hot cue in slip, and fired inside the search field's own shortcuts);
the node window's keys (mplayer's, a window's own, untouched); the other
programs' maps, not looked up in full here -- Mixxx's is published as one
table, which is why it was taken.

**Stored as choices** (the config rule, working-practice.md): `keys/`
holds a line only for an action the person chose -- "none" an empty one
-- and a key taken from another action pins that one to none, so a key
moves one thing. An untouched window writes nothing; a key the build
moves reaches whoever left that action alone, and one chosen stays, even
chosen as the build had it then. Tested: `the_decks_keys_play_the_deck_they_name`,
`a_key_typed_into_the_search_is_the_searchs`,
`a_deck_key_chosen_is_written_and_one_left_is_not`,
`a_deck_key_the_build_moves_reaches_who_left_it`,
`a_key_pressed_while_learning_is_bound_to_the_control`.

## 3g. Generators: the bass follower {#bass-follower}

Status:  open 2026-12-13
Decides: generators

**The holder, 2026-12-13:** "start work on one of the planned generators,
bass follower ... supposed to have an innovative set of parameters to
control a model that generates basslines or phrases that follow the music
being played in real time." The other planned generators are written down
nowhere this tree or its siblings hold (project.md, the journal, git, the
transcripts kept): **which they are is the holder's**, asked in the open
register's sense here; the bass follower does not wait on it.

**What it is.** A bass voice that listens to what a deck plays, beat by
beat, and plays a line under it in its tempo and harmony. **Its parameters
say what the line is to do, not which notes** -- the innovation asked for:

| parameter | 0 | 1 |
|---|---|---|
| follow  | the key's root throughout, a drone | each beat's own chord |
| density | one note a bar | every sixteenth |
| push (-1..1) | between the kicks, house's off-beat bass | on them, locked to the kick |
| motion  | the root only | octaves, fifths, the third, the scale |
| tension | chord tones | the scale, then approach notes into the next root |
| memory  | a new phrase each time one ends | one phrase kept, carried through the chords (past the middle, let go only where eight bars begin: #patterns-judged) |
| phrase  | one bar | two or four, each bar after the first answering it |
| space   | over the track's own bass | only where it is quiet: an answer |
| length  | short notes | held; past 0.9 tied and glided |

and the sound: tone, bite (the filter envelope), glide, sub, level, and
the lowest the root sits (E1 to A2).

**How, and why not a learned model.** Three parts, each tested alone
(`bass_follower.h`): *hearing* -- one beat of audio to a chroma (Goertzel
filters A2 to B5, folded into pitch classes), the low end on each
sixteenth (a four-pole low pass at 150 Hz: the kick, the bass) and the
bass's share of the beat's level; *composing* -- four beats to a bar of
sixteenths: the chord of each beat (major and minor triads fitted to the
chroma, pulled toward the key's tonic by 1 - follow), a rhythm weighed by
the bar's metre, the kick (push) and the track's own bass (space), the
notes' parts of the chord (motion, tension), a riff kept and varied
(memory); *the voice* -- a saw and a square through a resonant low pass
with an envelope, a sine an octave down, glide -- since 2026-12-15 one of
five instruments (below). A learned model was not
chosen: none ships with snurra, it would need a runtime and weights on a
phone, and its knobs would be a latent space nobody can name; the rules
here run in microseconds a bar and every parameter means one musical thing.
A model could later sit behind the same parameters.

**Real time without latency:** the deck plays a file, so the follower can
read the music just ahead of the playhead -- a bar is composed from what
the deck is about to play, not from what it played (step 2).

Built 2026-12-13, step 1: the three parts, in `bass_test` -- a chord and a
kick heard (A minor's three notes loudest, the kick's sixteenth, the
bass's share; silence nothing), the chords followed or the key held,
density as notes a bar, push between or on the kicks over 20 seeds, a
riff kept through a chord change and changed with no memory, tension's
strays and approach notes, space clearing the track's bass, length's ties
and glides, the voice's pitch, glide and release. With the follower deaf
to `follow` and push-back removed, three fail.
**Step 2, the same day: heard under a deck.** The engine takes
*generators* (`snurra_generator`, engine.h): sounds it makes rather than
reads, added by the callback after the decks and before the master's
effects, so they are recorded and limited with the mix; kept until the
engine goes, quietened by their own means, so the callback never holds
one that is gone. The follower is one: `snurra_dj::bass_follower()`,
on the shared engine. It follows the deck heard most that has beats (as
the phase meters do), told twenty times a second where that deck is
heard, its tempo and how far it is pitched. A thread of its own reads the
deck's file a bar ahead of the playhead -- the whole of the bar coming,
before it is heard -- hears it beat by beat and composes it; the
callback plays the bars' sixteenths on the deck's beat, from four bars
held lock-free (a word a sixteenth, the bar's number written last). The
notes follow the deck's pitch: a deck moved two semitones moves the line
two. A bar is read as four beats from the grid's beat 0, so a grid whose
first beat is not a bar's first puts the line's bars off by beats -- the
chords still followed, the riff's downbeat elsewhere. Parameters reach
the bar now and the next, composed again; the sound's at once.
Tested in `the_bass_follower_plays_the_chords_roots_under_a_deck`: a tune
of Am, F, C, G, a bar each, nothing below 196 Hz; through the main
output, 23 of 24 half beats with a bass in them have it on the root of
the chord heard with them (the one off where A rings into F); with
`follow` forced to 0, 10 of 24, and it fails. Off, the low end is quiet
within a beat.
**The deck followed is held** (2026-12-23; the holder: "there might be
some feedback loop problems between the followers ... There might also be
scanning of the other track that is quiet, if it's playing"). Chosen
afresh twenty times a second, the deck heard most changed with every
step either way of two decks heard alike -- a crossfader in the middle,
a controller's fader jittering a step -- and each change opened the other
file in every follower, forgot the bars composed and sought the first
beat again: the followers turned between two tracks. Now the deck
followed stays the lead while it plays and is heard, until another is
heard 3 dB over it (`SNURRA_FOLLOW_OVER`), and it is looked at first, so
a quieter deck playing beside it is not read for its beats at all.
Tested in `the_followers_keep_to_their_deck_as_another_comes_level`: B
stepped over and under A five times, no turn; with no margin, five.
Looked at and not a loop: a follower makes sound and hears none --
each reads the deck's file, and the loudness `dynamics` follows is
measured before any follower is added; the kicks heard in the output
light the meters only; the first beat found is shared between the
followers of a file, the first found kept and only one set by hand put
over it; and live input takes snurra's own sound out, followers
included, where it is this computer's own output.
**Home is the key the bars are in** (2026-12-23; the holder: "how is tone
measured for each segment of a track? Is it prescanned with the beat
detection? does it need to be more granular?"). The track's key is one,
read in the beat detection's own pass: a chromagram of 8192-frame blocks
(G2 to C7, each block weighed by its loudest note) summed over the whole
and fitted to Krumhansl and Kessler's profiles. The followers' harmony was
already per beat -- a chroma of each beat read a bar ahead, a chord fitted
to it -- but their home, the key a `follow` under 1 pulls them to, was
that one key: a bass at `follow` 0.3 (the holder's) is held to its root
throughout, so wherever the file's key is not the music's -- a mix of
many tunes, a last chorus a step up, a key read as its relative -- it
played a wrong drone. Now each follower tells its beats' notes to the
base (`heard_notes`), and `key_at` fits the last eight bars' notes, each
beat counted alike; the file's key stands with fewer than four bars heard,
and where the bars' own fits less than 0.05 better on those notes, so a
key and its relative minor do not turn bar by bar. Measured live, not
prescanned: nothing in the library is scanned again, and it is there for
a mix, a player's tracks and live input alike. Tested in
`its_home_is_the_key_the_bars_are_in`: eight bars of C major then eight of
E major, the file saying C, are E at the sixteenth; Am7 held is whichever
the file says. Held to the file's key it fails there, and with no margin
at the Am7.
**And the scan finds where the key moves** (the same day; the holder, on
whether it is worth scanning every tune again for it: "We are developing
a world class piece of software, not just my library, of course we rescan
for any additional benefit, especially one as important as this").
`snurra_find_beats` keeps `key_parts`: a bar at a time, the chromagram's
blocks of the eight bars about it, a key changed only where another fits
0.05 better four bars running, a stretch under eight bars the one
before's; none where it is all the track's key. A tune of C major then E
major, which as a whole reads E minor -- neither half -- is C from 0 s and
E from 41.1 s (E begins at 40). Kept in the cache's key group (version 2:
its parts after the fit) and in the scan (`key` full version 2, `parts`
and their rate), so every tune is scanned again; one kept by version 1
keeps its whole key, shown, until it is. A deck says and matches the key
where it plays (`key_here`, the label changed as it crosses into another
part), and a follower's fallback home before it has heard four bars is
its part's key. A glance (the quick scan of two pieces) finds no parts.
Tested in `where_the_key_moves_within_a_track_is_found_and_kept` (with no
change ever clear enough, it fails) and
`a_tile_says_the_key_of_the_part_it_plays` (the deck held to the whole's,
it fails).
**On the deck's beat, measured** (the same day): the drum follower's kicks
against a deck of clicks on its grid, in what goes out, are 3.0 ms after
them at tempo 1 and 1.0 to 2.5 ms at +8 % with key lock (WSOLA), the
measure's own lag some 3 ms of that -- a grid moved 10 ms reads -7.0. So
where a follower is heard off the music, it is the grid it was given --
the beat detection's -- and not how it plays to it
(`the_drum_followers_kicks_land_on_the_decks_beats`, under 5 ms).
**And the grids, on real music** (the same day, a minute of 40 tunes of
the holder's at random, then whole tracks; measured outside snurra, with
ffmpeg and filters of its own): the tempo is right -- over a whole track
the kicks drift from the kept grid by under 1.5 ms a minute (138.000,
123.000, 127.975, 134.004 BPM) -- and so is the phase: averaged over every
beat, the attack above 4 kHz and the body from 150 Hz to 4 kHz rise
through half height within 5 ms of the grid's beat, mostly 2.5, in the
tunes that looked late and the ones that did not. What comes 28 to 78 ms
after is the sub under 150 Hz -- a kick's long build or a sidechained sub
bass -- which a first measure of the low band alone took for the beat and
read as grids up to 47 ms early; a step setting the phase by the strong
onsets moved none of them, and is not kept. Not measured: music without a
kick on the beat (breaks, a band), where that measure found nothing to
judge by.
**Step 3, the same day: its panel.** A BASS button on the decks'
row opens it in a window of its own, as the touch pad's: a switch, the
line's eight knobs above and the sound's six below, each with its word
above it as the mixer's knobs have (a caption on the knob's light grey
face was read poorly, seen on Xvfb) and saying in its tooltip what it
does at either end; a double-click
puts one back. Each is a controller's to learn (`bass_on`, `bass_follow`,
`bass_density` and so on, held with Alt or in learn mode, as the master's
knobs are). **What is kept is a choice:** a knob turned is kept as
`bass/NAME`, and one put back at its default keeps nothing, so a default
changed later reaches whoever never chose -- the switch itself is not
kept, so the decks never start with a bass playing. Tested in
`the_bass_followers_panel_and_controller_set_it` (the button showing it,
the switch turning the follower on with the knobs' parameters, a
controller's CC at 95 setting `busy` to 75 and the follower hearing it,
the note learned as `bass_on` turning it off, the knob back with the next
decks and nothing kept at its default; with the decks not passing `bass_`
controls on, it fails at 40).
**On a phone, a section** (the same day): a layout may place the panel
as the slot `bass` (`followers`, the whole rack, since 2026-12-16:
#follower-rack below), as it places the touch pad, and then BASS leaves the
row; the phone's two layouts give it a section of its own, "bass", beside
the pad's. Its knobs, two and a half lines across (40 px at a phone's
font, a finger's size), flow to the width they get: all on one row where
they fit, the sound's on a row of their own where the line has one, and
flowing on from the line's where narrower -- so it asks one knob's width,
and a phone upright holds it in three rows. Found by the phones' own
test: the section asked 533 px of a 412 px screen with the knobs in two
fixed rows, then 5 px too tall, then on its side 7 px too tall; it fits
both now. And the row's fold had to tell a button a layout leaves out
(the phone's BASS and PAD, the player and render for a finger) from one
it folded itself, or it put them back: those are said not offered
(`button_row::offer`).

**Phrases, the same day** (the holder's words were "basslines or
phrases"): a phrase of one, two or four bars, each bar after the first an
answer -- the first bar's first half, a second half of its own -- and
memory keeping or renewing the phrase as a whole, at its start; the
rhythm's knobs (busy, push, space) renew it at once rather than at the
phrase's end. Tested in `a_phrase_of_two_bars_answers_its_first`: over
20 seeds bars 0 to 3 play A B A B, B opening as A does; with every bar
taken as a phrase's first, no bar answers and it fails.

**The decks' buttons fold** (found by the suite the same day: BASS made
the row too long for a phone upright, "player" squeezed to 30 px under
its word). What the row has no room for goes into a "more" button's menu,
the last first, as a window's bar folds (node.cpp `fit_bar`); a recording
going stays; a folded button acts from the menu as on the row -- its own
menu, or a press. The row wishes for every button's room, folded or not,
so it unfolds as the window widens. Tested in
`the_dj_player_loads_two_decks_and_crosses_them`: at 412 px every word
shown whole, "more" shown, and BASS reached through it opening its
window.
**Step 4, the same day: stems.** Where the leading deck's track has
stems (a stem file played as its mix, or a plain track separated, sec
3e), the chords are heard from the stem named "other" -- no drums, bass
or voice in it -- and the beat and the kick still from the mix; and the
track's bass counts for `space` only as far as its "bass" stem is up, so
a DJ who turns the track's bass stem down on the deck hands the low end
to the follower. Tested in `the_bass_follower_hears_the_chords_in_their_stem`:
a mix whose drums are a cluster (C#, F#, B) at twice the chords' level,
which reads as F# minor; with the stems kept beside it, 8 of 8 notes on
the chords' roots; heard from the mix alone (before the stems were
passed on), 0 of 8, all F#. A stem file played as its mix reads its
track as 0 once open, which the follower treats as the mix (checked once
with the stem file loaded itself: 8 of 8).
**A bar's first beat, the same day:** "one" on the panel (a controller's
`bass_one`) takes the beat heard now as a bar's first -- the nearest beat
to the press -- where the grid's beat 0 is not one, as a DJ program's
"set downbeat"; kept until the deck followed plays another file. Tested
in `one_moves_the_bars_to_the_beat_pressed`: the follower told the deck
is at beat 5.4 of a file whose chords change every four grid beats, a
bar one chord throughout; pressed, its bar 1 is F, F, F, then C; with
the shift ignored by the reader, it stays F and fails.
**In a player's window too, the same day:** its right-click has "Bass
follower...", the same panel in a window of its own, on the window's
engine, following the lane heard most -- each lane a file it reads ahead,
chosen as the decks choose (`snurra_bass_lead`, shared). Tested in
`a_players_window_has_the_bass_follower_too` (the entry showing the
panel, the follower composing Am, F, C, G's roots under the lane; with
the window telling it nothing, it never starts and fails).
**A bar's first beat by ear, 2026-12-14:** when the follower first
follows a file, it reads the 32 beats from the one playing and takes as
a bar's first the position of the four where the harmony changes most
(`snurra_bass_downbeat`: 1 - the cosine of each beat's chroma against
the one before, averaged per position; it answers only where the best is
twice the next and a real change, so a drone or a two-chord vamp keeps
the grid's beat 0). Some 16 s of sound read once on the worker's thread;
"one" pressed is kept over it, and a new file is heard again. Tested
alone (bars starting at each of the four positions found, a drone and
six beats unanswered) and live in
`the_follower_finds_the_bars_when_the_grid_starts_mid_bar`: a grid whose
beat 0 is a bar's second, nothing pressed, one() 3 and bar 1 on C
throughout; with what is heard discarded, one() stays 0 and it fails.
**One bar for both followers, 2026-12-14** (the holder: "the bass and
drum follower need to sync automatically"): each found its own first
beat -- the bass from the harmony stem, the drums from the mix, over
32 beats from wherever each was turned on -- so the two could start
their bars a beat or two apart, and "one" pressed moved only the one
pressed on. Now the first beat is one per file (and sound track) for
every follower in the process: found by ear by whichever follows the
file first, always from the harmony (the "other" stem where there is
one, the drums too), or pressed on either, and taken by the other at
its next pass. Tested in `the_bass_and_the_drums_keep_one_bar_between_them`:
"one" pressed on the drums is the bass's when it starts after them
(not the 3 it would hear), and pressed on the bass, the drums'; with
nothing taken from the other, the bass keeps 3 and it fails.
**A deck playing a whole player** (2026-12-15) is followed through the
track it sounds now -- the latest come in of those sounding, a
crossfade's next, as the tile's own beat is -- read ahead in that track's
file, in its own frames and grid, at the deck's tempo times the track's,
its key moved by both, its stems at the track's levels. A track that is
itself a player is that player's mix, and is not followed. Tested in
`a_follower_reads_the_track_a_players_deck_sounds` (with the player's
decks skipped as before, the lead is nothing and it fails).
**Heard by the holder, 2026-12-14:** "working", after the stutter was
fixed (ALSA's periods, sec 4).

### In time with the track {#beat-map}

Status: settled 2026-12-17
Decides: follower-time

The holder, 2026-12-17: "very often the followers, especially the drums
seem to be in the wrong time." Two faults of the beat, not of the drums,
each measured:

- **The grid stood half a beat off**, on the open hats, in 21 of 52 club
  tracks of the holder's (Toolroom, Yotto, Leger, Kolev and the like),
  told by where the kick is. The fold takes the line where the most rises,
  in log magnitude and over every high bin, and a hat fills them. So once
  the grid is found, seven bands each say whether they rise more on it or
  between, and count alike (`on_the_beat`, beats.cpp): none of the 52
  then, and no worse on the 523 clips of the Ballroom set in four time. All
  that stands on the grid was as wrong -- sync, cues, loops, trains -- so
  beats found before are found again (`TEMPO_VERSION` 2).
- **One tempo from end to end is not how people play.** Against bar lines
  marked by hand (McGill's Billboard set, CC0, matched by name and length
  to forty of the holder's songs) the grid had 53 in a hundred and a beat
  that moves 74; eleven of the forty had no grid, and so no followers.
  `beat_map.h` has every beat where it is, by Ellis's dynamic programming
  over the same seven bands, smoothed over eight either side. Where the
  grid does as well it is kept, right to the frame (`steady`), and a grid
  a person set is theirs. The followers go by it, **and so does a deck**
  (2026-12-17): its loops, hot cues, phase meter, BPM, waveform, effects
  and SYNC ask for a straight grid laid along the moving beats where it
  stands (`snurra_tile::beats_here`), so each is right there without
  knowing of a map; a steady track's is its grid, to the frame. SYNC
  matches once unless it is told to hold (#sync-holds). A window's tiles, which
  are laid out by their grids, keep to them.

**SYNC can hold** (2026-12-31) {#sync-holds}: every other DJ program's SYNC
stays on until pressed again, and here it matched once: the other deck's
tempo turned, or a band that drifts, and the two parted. *Hold it until
pressed again*, last on the sync button's menu, is for every deck and kept
(`decks/sync_holds`), off unless chosen: how SYNC has worked stays the
default until the holder says otherwise. A deck held (`keep_synced`, dj.cpp) is
put on the lead's tempo and bent back onto its beat four times a second, as
SYNC DECKS does to the input, its button lit, and a controller's light with
it. The lead follows nobody, held or not, so two held never chase each
other; where the lead passes over with the faders the one that led follows.
A hand on a held deck's own tempo lets it go; on the lead's it turns them
all. It is the deck that holds, not the tune: the next one on it is put in
time as it plays. Not in an automatic mix, which moves the tempos itself, nor in a
window's lanes, where a sync moves the lane. Tested in
`a_sync_that_holds_follows_the_lead`.
Found on the way: **a deck at half the other's tempo was synced to anywhere**,
87.5 BPM and 175 counting as one tempo while each one's place in its own
beat was compared, which go round at different speeds. It is now on the
faster's beats at every press (`match_beat_of`, by `match_beat`, which had it
right for the input), started from standing too, and the phase meter and the
rating's *in time* know it (`beats_apart`; test
`sync_puts_half_a_tempo_on_the_beat`: 23 ms off, and 162 from standing,
before).

**The bar's first beat** is told by what sits on a bar's four beats,
learned from the Ballroom clips' marked bars: 85 in a hundred right on
clips left out, where the chords alone had 56. On sixteen whole songs it
was no better than the grid's first beat, 9 of them, so it is not yet
trusted further than followers; "one" pressed, or a beat of the view, is
over it and **kept with the track for good** (`bars.ini`), where it was
forgotten at the next file.

**The beat is the track's, not what is heard of it** (the holder, the same
day: "if a beat has been excised from a track via stems, we can assume that
the beat information scanned from that is still valid"): it is read from
the whole file whatever stems are down. Open: what to keep to where two
decks are mixed on each other's backbeat; now the one heard most leads.

**The view** {#follower-view} (the holder: "it would help if I saw the beat
it was trying to adhere to, and another view next to it for the triggers it
produces ... a scrolling view with upcoming patterns overlayed on top of the
waveform it was using"): `follower_view.h` in each follower's panel, now a
fifth of the way across and three bars to come, which are composed that far
ahead for it. Grey is what it listened to, for the drums a row each of hat,
snare and kick as it tells them apart; over it what it plays. A beat
pressed is a bar's first from then on.

**How far they see:** the sound of three bars to come, and the chords in
it; and the whole of its parts, once they are found (#follow-parts).


**Half-beat "slips" are mostly the music's own: not mended** (2026-12-18;
the holder: "the drums are getting half 1/4 beat off occasionally
still"). In 54 of the 72 moving maps kept here the beats run short or long
for 1 to 3 beats, adding up to 0.3 to 0.5 of a beat, and go on steady
after -- 256 times. A mend putting the minority phase back (a4669d2) was
reverted the same hour, on measuring against the audio: in Something Good
(Lenno remix) the map sits on the kick in every stretch, before and after
each jump (1.39 to 1.61 on the beats against 0.75 to 1.08 halfway), and
the mended beats were off it (0.58 to 1.16) -- the track itself moves half
a beat, at edits. In Universe of Love (Joey Negro) the low band cannot say
(disco's offbeat bass): on the map 0.9, halfway 0.9 to 1.1, mended no
better. So a jump is not by itself a fault. Still open: which drift the
holder hears, and on which track; asked (#asked-2026-12-17).
### The drum follower {#drum-follower}

**The holder, 2026-12-14:** "we also want a drum follower", next after
the bass follower; tried 0.12, "working ... then continue with the
rest". A drum kit that listens to what the deck heard most plays, beat
by beat, and plays with it in its tempo (`drum_follower.h`). As the
bass's, **its parameters say what the drums do, not which hits**:

| parameter | 0 | 1 |
|---|---|---|
| follow  | a groove of its own | the track's own drums' pattern, doubled |
| busy    | a kick and a snare a bar | every sixteenth's hat, a busy kick and snare |
| broken  | four on the floor | a broken beat, its kicks off the beat |
| swing   | straight | the off sixteenths a third of one late, a triplet's shuffle |
| space   | over the track's drums | only where its part is quiet: an answer |
| ghost   | none | quiet snares on off sixteenths, away from the backbeat |
| fill    | none | the phrase's last half bar a rising snare roll |
| memory  | a new pattern each phrase, bars varied | one kept |
| phrase  | one bar | two or four, a fill ending each |

and the sound: tone (an octave either way), clap (the snare's share of a
clap), kick, snare and hat levels, and the level. **Hearing:** one beat
to each part's level on each sixteenth -- the kick below 100 Hz (four
poles: a snare's body at some 180 Hz stays out), the snare a band about
2.5 kHz, the hats above 8 kHz (four poles) less three times the snare
band, since a snare's noise reaches up there too and a hat's hardly the
snare's (measured on the voice: a snare's high band is 2.4 to 3 times
its mid, a hat's 5 to 6) -- each the loudest of eight blocks of the
sixteenth, so a hit counts at its attack. A hat one sixteenth after a
loud snare is buried in the snare's ringing, twice the hat's level above
8 kHz, and is not told apart; not needed to play well. From the stem
named "drums" where the track has stems; the track's drums count as far
as that stem is up, so turned down they are quiet to `space`.
**Composing:** each part's weight on each step is what it is expected
to do (four on the floor or a break, blended by `broken`) against what
the track's same part does (`follow`), less where the track's part hits
(`space`), plus a small leaning the pattern keeps (`memory`); the
busiest steps of each part are taken, as many as `busy` asks. **The
voice** is the drum pads' own sounds (fx.cpp), at `tone` -- since
2026-12-15 one of four kits (below). Tested in
`drum_test` (each part heard where it hits and a snare not taken for a
hat; the track's broken kick followed or four on the floor; hits rising
with busy; space off the track's kicks; broken's kicks off beats 2 and
4; ghosts quiet on off sixteenths; a fill ending a phrase; memory
keeping or moving the hats; the voice's low kick and high hat, rung out)
and live (`the_follower_plays_with_a_deck_and_swings`: kicks on the
track's 0 3 6 10, sounded on their sixteenths, the off one a third of a
sixteenth late with all the swing). With follow ignored, space ignored,
the snare not taken from the hats, or the swing ignored, its test fails.

**One way of following** (`follower.h`, the same day): the live part
the bass follower had -- what it follows, the thread reading the file a
bar ahead from a stem, the bar's first beat by ear, the clock, four bars
held lock-free in words, and the callback stepping through them -- is
`snurra_follower`, and each follower is what it hears, how it composes
and how it sounds. Their panels are `snurra_follower_panel` with a table
of knobs (WORD/NAME kept, WORD_NAME learned). The decks' row has DRUMS
beside BASS, a player's right-click "Drum follower...", and a phone's
two layouts a "drummer" section beside "bass" ("drums" is the pads').
Tested in `the_drum_follower_plays_under_a_deck_and_its_panel_sets_it`:
a track of off-beat hats alone; its panel's switch on, kicks composed on
0 4 8 12 and heard as a low end the track lacks; a controller's knob
learned as `drum_density` heard by the follower and kept; off, the low
end gone within a second. With the deck view not telling the drum
follower, it never composes and fails. The bass follower's tests pass
unchanged on the shared part (23 of 24 half beats, 8 of 8 from the
stem).
**The pads' own sounds** (the same day): where a sound of one's own is
chosen for a drum pad's kick, snare or hat (drum_sounds.h), the
follower's part plays it, at the tone, through to its end -- given when
the follower is made and again whenever the pads' sounds change, kept
until the follower goes since the callback may be in one. Tested alone
(1 kHz recorded at 44.1 kHz heard as 1 kHz at 48, 2 kHz an octave up,
none of the made kick's low end) and in the deck view's test (a kick
file chosen for the pads is the follower's; chosen none, none).
**Not yet:** heard by the holder.

### The chord follower {#chord-follower}

**The holder, 2026-12-14:** "next generator should be a chord pad
follower". A pad that listens to what the deck heard most plays, beat by
beat, and plays its chords with it in its tempo, held under it or in
stabs (`chord_follower.h`). As the others', **its parameters say what the
chords do, not which notes**:

| parameter | 0 | 1 |
|---|---|---|
| follow  | the key's own chord throughout | each beat's own chord |
| busy    | one each time the harmony moves, held | a stab on every sixteenth |
| push (-1..1) | between the beats, house's off-beat stabs | on the beats, with the kick |
| colour  | triads | past a third sevenths, past two thirds ninths |
| spread  | close, within an octave | open, every other note an octave up |
| smooth  | each chord from its root, moving as a block | each voiced nearest the one before |
| space   | over the track's own harmony | only where it is quiet: an answer |
| length  | stabs | held; past 0.9 into the next, shared notes not struck again |
| memory  | a new rhythm each bar | one kept |

and where it sits (its lowest note, C3 to C5) and the sound: attack (a
swell up to two seconds), release, bright (the low pass), width (two saws
a note detuned up to 14 cents, the notes set apart in the stereo field),
level. **Hearing** is the bass follower's -- the chroma, the kick on each
sixteenth -- from the stem named "other" where there is one, and the
harmony's level beside it, measured against the loudest lately (halving
in some twenty bars), so `space` answers a track's quiet passages; the
track's harmony counts as far as its "other" stem is up. **Composing:**
each beat's chord as the bass reads it (`snurra_bass_chord_of`); a rhythm
weighed by the metre and the kick as the bass's, kept or renewed by
memory; every chord heard sounds -- a beat whose chord moved and has no
chord in the rhythm gets one on its first sixteenth -- unless `space`
leaves it to the track; a seventh is a minor chord's flat one and a major
chord's major one, unless the flat is heard more. **Voicing** is a bottom
note and the chord's pitch classes rising from it, so a sixteenth's word
holds a chord of up to six notes (`snurra_chord_step`); smooth chooses
among the bottoms near the register by how far the notes move from the
voicing before, against standing on the root. **The voice:** twelve
voices, a new chord keeping the notes it shares with one held and letting
the others ring out.
Tested in `chord_test`: Am F C G followed as triads on their roots, or A
minor's chord the bar through; chords a bar rising with busy; pushed
back the off-beat eighths over 20 seeds, forward the beats; A minor's G
and C major's B as sevenths, the ninth on top; open voicings wider than
an octave, close ones within; smooth's notes moving under half as far as
a block's; space's chords only on the quiet beats; held into the next
chord and the bar's last into the next bar, or short; one rhythm kept
over eight bars or more than four renewed; the voice's three notes the
loudest heard, a slow swell quieter at first, silent after its release;
and a file of Am F C G read a bar ahead, bar 1 F's triad. With follow,
space or smooth ignored, its test fails.
**Its panel** (`snurra_chord_panel`, the same day) is the others': the
chords' nine knobs and the sound's six (low, attack, release, bright,
width, level), kept as `chord/NAME`, learned as `chord_NAME`, `chord_on`
and `chord_one`. CHORDS sits on the decks' row beside DRUMS (folding into
"more" as they do), a player's right-click has "Chord follower...", and
the phone's two layouts a section "chords" beside "drummer". Tested in
`the_chord_follower_plays_a_decks_chords_and_its_panel_sets_it`: a track
of Am F C G a bar each, all A4 or above; its panel's switch on, the low
set to C3, the bars composed are each bar's triad, heard in the main
output between 120 and 330 Hz where the track has nothing; a
controller's knob learned as `chord_colour` heard and kept; off, gone
within a second.
**Not yet:** heard by the holder.

### The guitar follower {#guitar-follower}

Status:  settled 2026-12-16

The holder, 2026-12-15: "We want another Funky Guitar Follower (It
needs to be able to do Funky guitar like in disco house) Or can it be
combined as a single Guitar follower?" **One follower, its playing a
choice of style**: funk and any other guitar part hear the same chords
and strum a pattern over them; what differs is the pattern and the
touch, which are its knobs (`guitar_follower.h`). Hearing is the chord
follower's (the "other" stem where there is one); the chords each beat's
own as `follow` asks, coloured to sevenths and ninths, voiced close --
four notes at most, a hand's -- low or **high** on the neck, nearest the
voicing before.

**The hand**: strokes on the sixteenths as **busy** asks, **down** on
the beat's own sixteenths and **up** between, as a strumming hand moves;
accents between the beats, even, or on them (**push**); every stroke off
the accents **muted** to a scratch as far as asked -- disco's "chicken
scratch" -- but a chord's first stroke where it moves always rings;
**pick** at the right plays a note a stroke up and down the chord, an
arpeggio; **length** chops a ringing stroke short or lets it ring;
**swing** as the bass's and the drums'. The pattern and its mutes kept
by **memory**. **The voice**: six Karplus-Strong strings -- a pluck
a period long running round a low pass -- strummed 6 ms apart, low
to high down and the top three high to low up, a note picked leaving the
chord's others ringing (each was played on the lowest string and stopped
the one before), a muted stroke struck and damped within a few periods, a string let go damped over some 30
ms; then a **wah**, a band pass swept up by each stroke and falling back
over 120 ms; **tone** and **attack** the pluck's brightness and edge.
A pluck is the pulse a string drawn aside a sixth of the way along gives its
pickup, with a pick's noise over it; only a muted stroke is noise alone.
Until 2026-12-31 all were, as the plain Karplus-Strong has it, and the note
itself was up to 12 times as loud at one pluck as at another; it is within
1.15 now (`a_note_plucked_again_sounds_the_same`). What the loop holds is
set to none to one side, the filters' own part counted.
A string's period is a line of whole samples and an all pass for the rest
of it: by whole samples alone the strings were up to 18 cents out above
the middle of the neck, each its own way, and a chord of them sour
(2026-12-31). What the noise has of one side is taken out of the pluck,
which ran round as long as the note; the two took the guitar from 0.6 dB
of the balance's faults (#balance) to 0.15.
Styles: **disco scratch** (every sixteenth, three in four muted, the
off-beats ringing, small chords high up), **funk chops**, **house
stabs**, **arpeggio**. GUITAR on the decks' row (on a phone in "more" --
the phone layouts have no section for it), "Guitar follower..." in a
player window's right-click, `guitar_NAME` for a controller. Tested in
`chord_test` (`the_guitar_scratches_disco_sixteenths_over_the_chords`,
`the_guitar_picks_an_arpeggio`, `the_guitar_rings_and_a_muted_stroke_does_not`,
`the_guitar_follower_plays_a_files_chords`) and in the decks' chord
test (GUITAR, a style, its strokes the bar's chord);
`SNURRA_GUITAR_HEARD=folder` writes each style over Am F C G as WAV to be
heard. **Not yet:** heard by the holder.

A phone's row of buttons shares the turned phone's foot with the
sections' bar: wishing for every button's room, a third offered button
put the ten section names on a second line past the phone's height
(SCREEN first, which a phone's layouts no longer offer; then GUITAR).
On a finger's layouts the row now wishes for one button and "more".

### The organ follower {#organ-follower}

Status:  settled 2026-12-16

The holder, 2026-12-15: "Then we want Organ Follower too." **Its own
follower and not an instrument of the chord follower's**, so an organ
and a pad can play together; hearing and composing are the chord
follower's (`snurra_chord_composer`, its step words shared as
`snurra_chord_pack`), the sound its own (`organ_follower.h`): each note
nine sines at the drawbars' footages, the organ chosen by a list --
**gospel** (88 8800 000), **jazz** (88 8000 000, percussion sharp),
**house stab** (the bright upper bars, each note dying to a third while
held, as the M1's organ stabs do), **full** -- with **percussion** (the
third harmonic struck and dying in 200 ms), the **click** of the key,
a **rotor** (still; then 0.8 Hz, chorale, to 6.7 Hz, tremolo, getting
there over a second: level, place left to right, a little pitch), and
**drive**. A chord's notes it shares with the one before stay down, not
struck again. Styles: gospel held, house stabs (off the beats), jazz
comping. ORGAN on the decks' row ("more" on a phone), "Organ
follower..." in a player window, `organ_NAME` for a controller. An
organ follower derived from the chord follower was rejected: the engine
finds its generators by `dynamic_cast`, and asking for the chord
follower would have found the organ. Tested in `chord_test`
(`the_organ_sounds_its_drawbars_and_the_house_organ_dies`,
`the_organ_follower_plays_a_files_chords`) and the decks' chord test.
**Not yet:** heard by the holder.

### The voice follower {#voice-follower}

Status:  settled 2026-12-19
Decides: voice-follower

The holder, 2026-12-19: "We need a voice synth that talks/sings in time too.
With many different voices, robot to people." One more kind in the rack, so
the beat, the chords, fills, several at once, a render and the input's lead
came with it. What is typed in its head is said line by line, in bars.

- **Words to sounds** (`speech.h`): English by letter-to-sound rules after the
  Naval Research Laboratory's (1976) and some 300 words no rule gets right.
  Against festival's dictionary, which is only measured with: of the
  thousand commonest words of our own documents 71 % right to the sound and
  98 % with the right number of syllables, which is what timing hangs on.
  `{HH AH L OW}` says the sounds themselves. Other languages are read as
  English; not yet otherwise.
- **Where espeak is installed, it reads the words** (2026-12-20;
  `snurra_espeak_words`): one run of `espeak -x` for a text, a word a line,
  its sounds named as ours and its stress taken. Of the thousand commonest
  words of project.md, against festival's dictionary: espeak 788 of 875
  right to the sound (90 %), the rules 695 (79 %); syllables 99 and 98 %.
  Not asked: the words written out here (they were written for being
  right) and those nobody leans on, which it reads as though they stood
  alone, "a" as "ay". A sound it gives that is not named here, a line count
  that does not match, or no espeak: the rules. Ryan's voice, "the colonel
  sailed his yacht to the island / we laughed through the beautiful
  night", written down by Whisper as "The Colonel [d]ailed his yacht to the
  island ... through the beautiful night"; by the rules, "Columnal sailed
  his yachts to the Istlan ... ruined the beautiful night".
- **Syllables onto sixteenths** (`snurra_voice_composer::rhythm`): the best of
  every way of placing them, what is leaned on on strong places, none closer
  than 110 ms.
- **On the beat is the vowel**: a syllable's consonants are begun before its
  sixteenth, by as long as they take, as a singer does. Measured: 36 vowels
  13 ms after their places, all within 4 ms of that, ten of it the
  measure's own window.
- **The tune**: SING from talk through one note to a walk by steps of the
  scale, home at the line's end, strong places on the chord heard; PARTS
  sings chord notes over it.
- **The sound** (`voice_synth.h`): a source and five resonances, after Klatt
  (1980), nothing sampled: fifteen voices -- robot, vocoder, toy, machine,
  alien, giant, whisper, radio, old man, deep man, man, woman, diva, child,
  choir -- each a row of numbers, and knobs over them. Whisper (the
  recognizer, large-v3-turbo) wrote down four odd sentences from each
  nearly word for word. A breath after a stop as loud as half its vowel was
  found by the timing test, and made quieter.
- **How human**: a formant voice is understood and is plainly a synthesizer,
  its people as well. A voice taken for a person's is a trained network's
  work: Piper's, where it is installed (#voice-person).

### A person's voice {#voice-person}

Status:  settled 2026-12-20
Decides: voice-person

The holder, 2026-12-20, asked whether a neural speech program may be
installed: "Yes. we need better speech synths." Piper (piper-tts 1.9.2,
onnxruntime, on the processor) is in a venv of its own,
`~/.local/share/piper`, apart from Demucs's, with ten English voices in
`voices/` (673 MB): Ryan, Lessac and HFC's man (US), Alan and a northern
English man (GB), Amy, Kristin and HFC's woman (US), Jenny (GB), and
LibriTTS-R, a model of 904 speakers, of whom eight are offered.
`voice_person.h`.

- **Our syllables are its sounds.** Piper is not given the text: each
  syllable the composer placed goes as espeak's IPA for its sounds (the
  ARPABET mapped, the stressed vowel marked), a line at a time, so it says
  what was placed and nothing else, and its alignment output -- the samples
  each sound took -- gives every syllable's start, vowel and end. The vowel
  is put on the sixteenth, the consonants before it, as the formant voice's
  are. Its own phonemizer would say the words better than our rules (71 %
  of words right) but in syllables of its own, which the rhythm could not be
  laid on; better rules help both voices.
- **Made once a text, by a thread of its own**: a run of Piper's
  interpreter with a short script (in `voice_person.cpp`) reading JSON and
  writing the samples. Five to nine seconds for a text of nineteen
  syllables, the voice's loading most of it. Silent till then -- no formant
  voice in its place -- and a bar runs along the words' foot. A take
  replaced is kept five seconds, as the callback may be saying it.
- **A render waits for it** (a set's, `timeline_source.cpp`, through
  `conduct()`): rendered faster than it plays, it was over before a voice
  was made, and the voice was not in it. Tested with a voice that takes
  1.5 s: its first syllable heard; without the wait, silence.
- **Only English voices are offered**, as the words are read as English.
- **Sung** (SING from a fifth of the way): what is voiced is laid down a
  period at a time on the note (TD-PSOLA). The take's periods are found
  once, when it is made -- pitch frame by frame by autocorrelation, 60 to
  400 Hz, and a mark on each period's peak -- and in the callback each
  grain, two periods wide and Hann-windowed, is taken from the mark a
  period ahead and laid down as often as the note asks. The note is moved
  to the octave nearest the voice's own (its median: Ryan 190 Hz, Jenny
  197, Lessac 210 -- YIN, measured apart, the same), so a man stays a man.
  VIBRATO is a third of a semitone either way at its middle. Talking keeps
  the voice's own pitch, as said.
- **Held**: where a syllable is to last longer than Piper said its vowel
  -- LENGTH, or "~" -- the vowel's periods are laid down again, up to four
  times as long.
- **PARTS**: the chord's notes over it, each laid from the same periods
  at its own rate, a little softer -- a singer doubled, as a harmonizer
  does it. Measured with 300 ms of a held vowel: the note and the part a
  third to a fourth over it both heard, between them a hundredth.
- **The sound's knobs answer a person too** (2027-01-02; until then only
  level and vibrato did), at their defaults as it was said but that a part
  goes to its side by WIDTH. SIZE: each period read up to 1.35 times faster
  or slower and laid down as often, so the mouth moves (974 Hz to 1291 and
  722) and the pitch does not; the hiss of an "s" stays. BREATH: half
  periods of what is being said laid at random times, as often turned over
  as not, a hiss in the mouth's own shape. ROBOT: one pitch, and the period
  taken from held up to 22 ms. BRIGHT: what is over 1 kHz up to five times
  up or down, and as loud as before (real voices came out twice as loud
  first). GLIDE and WIDTH as the formant voice's. Five real voices, every
  knob at its end, talking and sung, 80 takes: Whisper read all the words
  of each. At most some 2% of a processor.
  `a_persons_voice_answers_every_knob`.
- First, grains were laid where the playhead was and a period later than
  their marks: vowels 10 ms late. Then from the playhead's own sample:
  every grain read what plain playback read, and the pitch did not move
  (174 Hz heard for 131). The mark a period ahead, its grain begun a period
  before its centre, is right: vowels 1.8 ms from their places, the pitch
  on every note.
- Measured: four lines through the follower, Ryan's and Jenny's, written
  down by Whisper (base.en) as "the music / move your body / all night
  long / hello there, how are you today" and "feel the music ... who are
  you today"; sung (SING 80), "kill the music / move your body / all
  night long / hello there, how are you today" and "feel the music ...
  hold it long ...". `a_person_sings_on_the_note_and_holds_it`: twelve
  vowels on their notes within 3 %, talk at the voice's own 150 Hz, "~"
  heard 400 ms on and a plain one not. In the test (`a_person_says_its_vowels_on_the_beat`) a script
  stands in for Piper, each syllable 60 ms of hiss before its vowel: 12
  vowels 2.4 ms after their places, all of it the measure's own filter; with
  the vowel's place left out of the player's sum, 62 ms, and it fails.

### The rack {#follower-rack}

Status:  settled 2026-12-16
Decides: follower-rack

The holder, 2026-12-16: "Make the followers an increasable array of
devices in a row or stack, and allow for multiple of the same, which
order the audio passes through them is up to you in the best way." One
`snurra_follower_rack` (`follower_rack.h`) holds every follower: one
FOLLOWERS button on the decks' row in place of five, "Followers..." in a
player window in place of five entries, one section "followers" on a
phone (slot `followers`; `bass`, `drummer` and `chords` are gone, and the
guitar and the organ, which had no section, are there too). Wider than
tall it is a row, each device as narrow as its knobs fit in at that
height; else a stack. "+" adds one of any kind, up to 16; each has its
own line and knobs, and folds, moves and goes by its head.

- **The order sound passes through them: none.** A follower makes sound
  and takes none in, so they play side by side, each added to the decks'
  sum before the master's effects, EQ and limiter. A chain would have
  nothing to pass on; moving a device moves only where it stands.
- **Named by a word and a number**: `bass`, then `bass2`, `bass3`, the
  lowest free -- settings `bass2/NAME`, a controller's `bass2_NAME`. The
  first keeps the names it had, so what was set and learned holds. Which
  there are is `followers/devices`, kept once changed; until then one of
  each. One taken out keeps its knobs for when it is added again.
- **Each number draws from a seed of its own**: from one seed, two basses
  set alike were one bass twice as loud.
- **Taken out, it is turned off, left four seconds to die away, and
  deleted once the callback cannot hold it** (`remove_generator`), as a
  deck is. Closing the decks takes theirs out of the shared engine.
- **What a device costs the callback**, measured 2026-12-16 on the ml350
  with other work beside it, of the 21.3 ms a block of 1024 frames has:
  bass 0.09, drums 0.17, synth pad 0.14, guitar 0.11 ms -- and the organ
  0.94, nine sines a note by `std::sin`; read from a table instead it
  takes a fourth of that, the sound within 98 dB of what it was. So a
  full rack of sixteen fits.
- **The engine held four generators and there were five followers**:
  the fifth turned on was refused and its panel said it was on. It holds
  64, a refusal is logged, and the switch goes back off.

The chord follower is called **synth pad** where a person reads it (the
holder asked, "should we call it pad follower?"): the guitar and the
organ play chords too, and a bare "pad" is the drum pads' and the cues'.
Its word in settings and for controllers stays `chord`.

**Wherever the deck goes, 2026-12-16** (the holder: "when the followers
are on and I jump they often switch off"). Bars were composed only
onwards from the last composed, so after a jump back there was nothing
until the deck came up to that bar again; and four bars were held, so a
loop of four lost its first to the one composed after its last. Now the
bar playing and the next are composed wherever they are, sixteen are
held, and one composed since nothing changed is played again: a loop
repeats its own bars. And what would be sounding where the deck lands --
a chord held through its bar -- is taken up there (`lasts`) rather than
waited for. A grid moved by hand makes the bars again too. Measured on
ten files of the holder's library (mp3, m4a, opus, flac, mkv), composing
one follower: back 0 to 130 ms after a jump, 0.3 to 0.8 s after being
turned on, no gap between. Where they are on and have nothing to follow
-- nothing playing, its level or fader down, no beats known -- the rack
says which over its foot, after half a second of it. Tested in
`a_follower_plays_on_wherever_the_deck_jumps`, which fails with either
half taken out, `the_rack_holds_as_many_followers_as_are_added` and
`the_rack_is_a_row_or_a_stack_and_folds`.

### The overview, and what the knobs say {#follower-overview}

Status:  settled 2026-12-23
Decides: follower-overview

The holder, 2026-12-23: "making the followers better ... better controls
... better overview." Seen first on a virtual screen, the rack over the
decks at 1600 x 900 with a deck of Am F C G at 120 BPM: two of the six
devices were in sight, the other four a scroll away, so which were on could
not be told without scrolling; each device's own view (#follower-view) was
one row 30 pixels high; the knobs had a word each and no value, all of them
alike whether turned or as made; nothing said which part of the track a bar
was in or what chord was played, though the deck's pads named the part.

- **The overview** (`follower_overview.h`): over the devices, a lane each
  in the rack's order -- its name, lit while it is on, its level a line
  under the name; across it, what it will play in each sixteenth of the
  four bars to come, as tall as it is hard, the drums a row each of hat,
  snare and kick, as the devices' own views have them. Over the lanes each
  bar's number, the part it is in with how they play it there ("breakdown,
  thin", "verse, held back"), "fill" where one comes by itself, and the
  chords the pad -- else the organ -- plays, named ("Am", "G7"). A name
  pressed turns its device on or off; a lane pressed scrolls the rack to
  it. It asks the followers that are made and makes none: a follower is
  made in the engine at its first turning on, and a view is no reason.
- **Where it is shown**: where a device's least height still fits under
  it, so on a phone on its side, or a rack pulled low, the knobs come first;
  and in a row only where the devices' own views still fit too, if they
  would have been there without it -- each has what its follower heard and
  takes the beat pressed as a bar's first, which the overview does not. The
  first version took their room in the rack's window over the decks, and
  `the_drum_follower_plays_under_a_deck_and_its_panel_sets_it` found its
  view gone; the window is now as much taller as the overview is.
- **A knob's value where its word is**, while it is pointed at or turned
  and 1.5 s after, as a person reads it: a number, signed where the middle
  is nothing (push), a note (how low: "E1"), the bars of a phrase. A
  count is not spelled out: "%n bar(s)" reads so in English until a
  catalogue is written, too long over a knob. Its tooltip says
  it too, and where it was made. Not a value line under every knob, which
  would make the bass's panel some 45 pixels taller -- a phone's section
  has none to spare (#follower-instruments).
- **A word lit is a knob turned from its default**: which are the person's
  choices, at a glance.
- **reset** on each device: every knob and the instrument back as made,
  keeping nothing, so a default changed later is followed. Its level and
  dynamics are left: they are the mix's, set while playing, beside the
  decks' faders. Off while nothing is turned.

Not built: a mute apart from off (a follower off dies away and composes
nothing; a mute that went on composing would need a gain of its own in
each follower); the heard grey in the overview's lanes, which would hide
the notes at that height. Tested in
`the_racks_overview_shows_every_follower_on_the_bars_to_come` and
`a_followers_knobs_say_their_values_and_reset`.

### A fill by all of them {#fills}

Status:  settled 2026-12-17

The holder, 2026-12-17: "we also want a fill feature that can affect all
the followers always giving good results". FILL on the rack, beside the
faders by the mixer, and a controller's `fill`: every follower that is on
plays one fill together, at the next half bar, and all of them are in on the
next bar's one. Beside it, "by hand" or by itself each 4, 8 or 16 bars
(`followers/fill_every`, kept only where chosen).

**Why it cannot come out badly** (`fill.h`): nothing about it is drawn.
There are four gestures, each written as a band plays it, with a part for
every instrument, and they are taken in turn:

| gesture | drums | bass | pad, organ | guitar |
|---|---|---|---|---|
| roll | snare, eighths then sixteenths, rising; kick on the beats | root, then the next root's fifth, whole tone and semitone under it | held, then a stab | muted sixteenths rising, the last rings |
| hits | kick and snare, 3 + 3 + 2 | the root with them | stabs with them | strokes with them |
| break | silent, then two snares | silent, then two steps up into the root | silent | two scratches |
| linear | kick and snare in turn, quiet snares between | on the kicks | on the snares | rings on the snares |

The chords are the bar's own as they were already voiced; the bass's walk
home is the only note outside them. Where it is asked for decides where it
starts (`snurra_fill_at`): before a bar's half, its second half; before its
last beat, that beat; later, the next bar's second half -- never late and
never begun in its own middle, reckoned 60 ms and the output's latency past
now, which is as soon as a follower can be told. A per-follower chance of a
fill was rejected: each would fill alone, at its own time, and the drums'
own `fill` knob already does that.

**Laid over, not composed** (`snurra_follower::filled`): a bar is kept as
composed and the fill put over the copy the callback reads, so asking for
one changes nothing before it and draws nothing from what memory keeps; a
render has the ones that come by themselves. Tested in `drum_test` (each
gesture's silences shared, its notes the chord's, its end full, the landing
by all) and `a_fill_is_played_by_every_follower_that_is_on`, over Am F C G
on a deck. **Not yet:** heard by the holder.


**A fill pressed starts on the next beat, any of the four, or at once**
(the holder, 2026-12-18, answering what "the earliest opportune moment"
meant: "it could start on any one of the 1/4, like how a fill function
often works on digital performance keyboards, on some they start
immediately and work themselves up to the end of that 1/4 or 4/4"). Each
gesture is written for any start from the bar's 1st sixteenth to its 15th
and works up to the bar's end: the roll's eighths and its last beat's
sixteenths rising from where it began, stop-time's hits three apart back
from the 15th, the linear one's kicks and snares the same in each half
bar, the bass's walk home on the last beat. FILL's menu (the right button
or a held finger) chooses *from the next beat*, the default, or *at once*
(the next sixteenth; `followers/fill_at_once`, kept only when chosen).
Pressed in the last beat -- or past the 15th sixteenth at once -- it is
the next bar whole. Fills into a part and every N bars keep their half bar
and last beat. Not built: a fill that ends with its quarter, the other
reading of "to the end of that 1/4"; a fill lands on a bar's one.
### Their levels and dynamics {#follower-levels}

Status:  settled 2026-12-16

The holder, 2026-12-16: "a knob for how much to follow the amplitude of
the followed music ... the volume of the different followers could maybe
stack next to the A/B(C/D) volume faders as a pullout drawer that goes
over the channel views next to it? They should be long faders on the side
of each follower too, and with that follow amplitude (better name) knob on
top or below."

- **Each level is a long fader down its device's side**, a mixer's, in
  place of a knob; its name for settings and a controller stays `level`.
- **Under it "dynamics"** (`WORD/dynamics`, 0 until turned: as it was):
  0, always as loud as its level; 1, as far under or over that as the
  music is under or over its usual -10 LUFS. **The music is what the
  decks sound together**, measured in the engine's own block before the
  first follower is added (`snurra_power`), not the file's loudness: so
  a fader pulled, a band killed or a stem taken off takes the followers
  with it, at no delay, and a render does the same. Up within 0.1 s, so
  a drop is met; down over 0.6, so it holds between kicks; 6 dB over at
  the most. "Follow" was taken (how closely the chords are), and "ride"
  is a fader's written moves.
- **The drawer** (`follower_drawer.h`): a handle at the mixer's edge
  pulls out a strip a device -- switch, fader, dynamics -- in line with
  the channels', over the deck beside it, or on the mixer's left where it
  stands at the window's right. The controls are the panels' own, either
  moving the other. Out or in is kept (`followers/drawer`); it goes with
  the mixer on a phone, whose section has the devices' own faders.

Tested in `dynamics_takes_a_follower_down_with_the_music` and
`the_followers_levels_pull_out_beside_the_mixer`.

### Instruments, kits and the panels' groups {#follower-instruments}

Status:  settled 2026-12-15

The holder, having played the bass and the drums for hip hop: "what is
lacking is a variety in the bass instrument or the drums". **The bass has
five instruments** (`snurra_bass_instrument`, the panel's list `voice`):
the first synth; an 808 -- a sine with a drop in pitch at each note's
start (bite: how far and how long), rounded into overtones by tone, no
filter, a longer release; finger -- a triangle with some saw, dark, its
level and brightness dying while held; reese -- two saws a third of a
semitone and more apart (tone), beating; acid -- the filter's resonance
high and swept hard by each note. **The drums have four kits**
(`snurra_drum_kit`, the list `kit`): electro, the drum pads' own sounds
and the first kit; an 808 (a kick
booming up to two seconds, a clap of three bursts with `clap` the snare
drum under it, hats of six squares out of tune); a 909 (a punchy kick
with a click, a two-tone snare and bright rattle, a brighter hat); boom
bap (a short thumping kick rounded by a soft clip, a fat dark snare,
soft band-passed hats). A sound of one's own given a drum pad plays in
every kit. Synthesised, as the first ones: nothing to ship or license.
The choice is kept as its word (`bass/voice`, `drum/kit`), the first
keeping nothing, and is learned as `bass_voice` and `drum_kit`, a knob
picking its place along the list. Tested in
`every_instrument_plays_the_note_its_own_way` and
`every_kit_makes_each_part_its_own_way` (in range, rung out, the kick
low and the hat high, and each unlike every other; with the choice
ignored, the last check fails).

**Funk and disco on the bass, 2026-12-16** (the holder: the bass "needs
to have some way of making it more funky/disco too. It is great as it
is but it can be even better with more settings"): five knobs, each 0 as
before them -- **octaves** (each off-beat eighth the beat's root an
octave up, the beat under it on the root: disco's bounce), **ghosts**
(muted notes, quiet and a quarter sixteenth, on empty off sixteenths),
**the one** (the bar's first sixteenth sure, the root, heavier),
**early** (a beat's note a sixteenth before it, its chord already:
funk's anticipation), **swing** (the off sixteenths up to a third of a
sixteenth late, as the drums'). Each by draws kept with the riff, so
memory keeps them as it keeps its notes. A **slap** instrument (the
filter thrown open and shut in some 20 ms, a sine at the note under
the bright saw -- without it the octave was the loudest, 110 Hz over
55). A **style** button sets knobs and instrument together (house,
disco, funk, hip hop, dub), each then the person's to move and kept as
their choice (a "preset" since 2026-12-23, choosing a pattern too:
#follower-patterns). With the bass's twenty knobs, a panel's knobs
scroll by a bar where it has less height than they ask -- a turned phone has 364
pixels for the whole view; by the bar only, since a finger dragging
turns a knob. (`funk_and_disco_touch_the_line`,
`swing_sounds_the_off_sixteenths_late`, and the panel test's style.)

**The knobs stand in two groups with a line between** (the holder:
"group the knobs with lines"): what the follower plays and how it
sounds, side by side with an upright line where both fit with their
knobs in a row, else one above the other with a level one; the
instrument's list sits beside "one". Framed and titled groups were tried
first and dropped: on a phone (412 x 683) the frames, titles and the
list's own row made the bass section 100 pixels taller than the screen,
where the decks above had left it some 16 to spare.

**"?" on the decks' row** (the holder: "a question mark cursor button to
tell us what the buttons do"): Qt's what's-this mode, answered for every
widget from its tooltip, or its name where it has none, by one filter on
the application -- not a what's-this text written for each of some
hundreds of controls, which would be a second copy of every tooltip to
keep. On a phone, with no hover, it is the one way to read a tooltip.

### Patterns and presets {#follower-patterns}

Status:  settled 2026-12-23
Decides: follower-patterns

The holder, 2026-12-23: "making the followers better. More types of
patterns, better controls, more presets, better overview." This is the
patterns and the presets; the controls and the overview are another
piece of work.

**A pattern is a family of lines the knobs shape, not a fixed bar.**
Each follower but the voice has a list `pattern` in its head beside its
switch, taking the head's spare room -- in sight folded too -- and down
to a letter or two on a phone, its list saying each whole: beside "one",
with the instrument and the presets, the bass panel needed 321 pixels
where a 317-pixel rack has 303, and in the head with five letters 306
(`the_rack_is_a_row_or_a_stack_and_folds`). Kept as `WORD/pattern` by
its word, the first keeping nothing, and learned as `WORD_pattern`.

The first is always **the follower's own**, composed exactly as before
there were others: the four composers are held to digests of what they
composed before (`the_default_pattern_composes_as_before`,
`the_default_patterns_compose_as_before`: eight bars from one seed over
bars made by hand, several asks each), so that no change to a pattern moves
a person's settings unseen. The bass's and the drums' were recorded again
when riffs were made to return (#patterns-judged). Every other
pattern is a line of sixteen leanings in the source -- `X` sure, `x`
likely, `o` possible, `.` rare, `-` hardly; 1, 0.7, 0.4, 0.15, 0.03 --
and busy takes the steps leaning at least `0.85 - 0.9 * busy`: the sure
ones alone at none, sure and likely at the default, all but the hardly
at the most (kick, snare, bass and chords never below 0.1, so busy at
its most puts no kick on every sixteenth; the hats then play every
one). A line is read at a glance and a pattern added is a line, which
is why it is text rather than numbers. Follow, space, memory, length,
the funk knobs and the sound work on a pattern as on the first. `push`
(bass, chords, guitar) places the first pattern's notes and does nothing
in the others, whose places are their own; `broken` (drums) pulls a
pattern's kicks toward the broken beat's.

- **Drums** (`snurra_drum_pattern`): house (kick each beat, clap two and
  four, off-beat hats); breakbeat (the amen's kicks on one, one's and,
  three's and; snares two, four, two's a and three's e); two-step garage
  (kicks one and three's and, none on two and four); half time (the
  snare on three alone); trap (half time, sixteenth hats, the 808's
  kick skips, and **hat rolls**: a step's `roll`, 2 to 4 strokes evenly
  through what the swing leaves of the sixteenth, a little harder each,
  in the word's last byte -- by the pattern's own draws on its off
  sixteenths and last beat, more as it is busier; trap alone rolls); son
  clave 3-2 (1, 1a, 2&, 3&, 4 on the snare at 0.65, a rim's lightness);
  dembow (a kick each beat, the snare on each beat's last sixteenth and
  the next's and: 3 6 11 14); drum and bass (kicks one and three's and,
  snares two and four, eighth hats); rock (kicks one, three, three's
  and). Thirteen presets: deep house, techno, disco, funk, breaks, hip
  hop, garage, dub, trap, latin, reggaeton, drum and bass, rock.
- **Bass** (`snurra_bass_pattern`; a second line says which part of the
  chord each step plays): walking (a note each beat: the root where a
  chord comes in, a step or a semitone into the next chord's root on the
  beat before it -- the bar's last into its first, the riff's own turn --
  else its third, fifth or octave, never the note before; busier, a scale
  step before each beat); disco octaves (root on the beat, octave on the
  and); rolling (the three sixteenths after each kick, the kick's own
  left); reggae one drop (the bar's root, the third and fifth answering,
  a lead into the next); acid (sixteenths of root, octave, minor third,
  flat seventh and fifth, accented and slid by the riff's draws -- a
  slide is a tie with a glide); dub (the root and, after a space, the
  fifth). Presets added: deep house, techno, acid, walking jazz, reggae;
  disco and dub now choose their patterns.
- **Chords and organ** (`snurra_chord_pattern`, one list for both, as
  they share the composer): off-beat stabs, reggae skank (two and four
  and their ands), held pads (one at the bar's start and each chord
  change, held into the next: busy does nothing), comping (the
  Charleston: one, two's and, four's and), arpeggio (a voicing's notes
  one at a time, up and down, the whole voicing kept for `smooth`), and
  pumping eighths. Stabs, skank and pump are short whatever the length
  -- at most the length in sixteenths. The synth pad gets its first
  presets (deep house, ambient pads, reggae, jazz, trance, piano house),
  the organ four more (reggae bubble, soul Charleston, rave stabs,
  church pads).
- **Guitar** (`snurra_guitar_pattern`): reggae skank (an upstroke each
  off-beat eighth, short), strummed eighths (down, down-up, up-down-up),
  power chords (root and fifth, low on the neck, all down, palm-muted
  short), funk sixteenths (one and the ands of two and three ring, the
  rest scratched as far as `mute`), arpeggio (picked whatever `pick`
  says). A pattern's sure and likely strokes ring; the rest are scratched
  as far as mute asks. Presets added: reggae, pop strum, rock, funk
  sixteenths, folk picking.

Memory keeps a pattern's draws as it keeps a riff: the less sure steps
are nudged by draws renewed as memory lets go (and only then), so a
pattern is the same from one seed and varies by another while its sure
places stay (`a_pattern_is_kept_by_its_seed`). A pattern's draws are
made only when it is chosen, so the first pattern's sequence of draws is
untouched.

**The style button is now "preset"** -- "style" beside a list called
pattern read as one thing twice. It sets the knobs it names and the
instrument and the pattern, each then the person's to move and kept as
their choice, a knob at its default keeping nothing; a preset that
names no pattern means the follower's own, so the older presets sound as
they did. A preset sets only what it names, as before: knobs it leaves
are the person's. Tested by `each_pattern_plays_its_own_places`,
`busy_takes_in_a_patterns_less_sure_steps`,
`trap_rolls_its_hats_and_only_trap`,
`a_roll_strikes_the_hat_through_its_sixteenth`,
`a_pattern_is_kept_by_its_seed`,
`a_preset_chooses_the_pattern_and_keeps_only_choices` (drums),
`each_pattern_plays_its_own_line`,
`walking_moves_each_beat_by_a_chord_tone_or_into_the_next`,
`acid_is_accented_and_slid_by_its_seed` (bass),
`each_chord_pattern_plays_its_own_places`,
`each_guitar_pattern_plays_its_own_strokes` (chords, guitar).

Not done: the voice follower has no patterns (its rhythm is its words');
a pattern's roll or rest is not drawn differently by the follower view.

### The patterns judged by the meter {#patterns-judged}

Status:  settled 2026-12-31
Decides: patterns-judged

The holder, 2026-12-31, asked whether more followers were wanted: "We need to
make the existing ones work better before we add more, possibly by using the
catchiness evaluator to eliminate poor patterns  (beforehand during
development or continuously)".

**How they are judged** (`test/pattern_test.cpp`, by hand:
`SNURRA_TEST_CLASS=pattern`, `SNURRA_PATTERN_FILES` a list of tunes). Each
pattern plays along with a tune as its follower would, 9 dB under it, and
the meter (catchiness, with the balance of #balance) rates the tune alone and
with the part. One verdict says little -- it moves by 5 to 10 points from tune
to tune -- so a knob is judged by pairs, the same tune and pattern with it and
without, over 10 to 20 of 40 tunes for each pattern. The figures are means in
points and their standard error.

| | was | now | the difference |
|---|---|---|---|
| drums, ten patterns | -2.9 | -1.7 | +1.2 +-0.5 |
| their breakbeat | -5.9 | -1.2 | +4.8 +-2.1 |
| bass, seven patterns | -4.0 | -1.2 | +2.8 +-0.7 |
| its dub, its reggae one drop | -1.0, -1.9 | +6.6, +2.8 | +7.6 +-2.4, +4.7 +-2.3 |
| guitar, six patterns | -9.5 | -6.6 | +2.9 +-1.0 |
| its arpeggio | -10.6 | -3.8 | +6.9 +-4.2 |
| chords, seven patterns | | +1.5 | only their riff |

**What was wrong was mostly not the patterns**, but what every pattern went
through:

- **A riff did not return.** Each bar's small change was kept, so a riff
  wandered off for good, and it was thrown away on any bar at all. Now a
  bar's changes are that bar's alone, and past the middle of `memory` a new
  riff begins only where eight bars do (`snurra_riff_renewed`, the bass's,
  the drums', the chords', the organ's and the guitar's), as likely by then
  as it was before. Under the middle it is as restless as it was
  (`a_riff_varied_comes_back_until_eight_bars_begin`,
  `a_groove_varied_comes_back_until_eight_bars_begin`). The meter's own
  gain from this alone was small: +0.4 +-0.3 the bass, nothing the drums.
- **The bass followed too closely**: 0.5 for 0.8 (+2.9 +-0.9 over 0.8, and
  0.6 only +1.2). A line that takes each beat's chord jumps where the
  tune's harmony only passes.
- **The drums followed too little**: 0.6 for 0.4 (+1.2 +-0.5). 0.8 gains
  more (+2.0 +-0.6), but a pattern chosen is then hardly heard for the
  tune's own, so it stays at what still sounds like the pattern.
- **The guitar was a poor instrument, whatever it played**: its strings were
  out of tune, no two plucks of a note sounded the same (#guitar-follower's
  voice), and an arpeggio was played on one string, each note stopping the
  one before. A string plucked to a shape gave +2.9 +-0.7 and took the
  spectrum's fault from +0.2 dB to nothing; ringing under the notes after
  it gave the arpeggio +2.7 +-2.0.

These are the defaults only: a knob a person has moved stays where it was.

**None was taken out.** The poorest are dembow (-6.4) and every pattern of the
guitar's. Dembow loses it on groove, for being more syncopated
than the meter likes best (0.27), which is what dembow is. **The guitar's
loss is not a pattern's but that it is struck**: what it still loses is
groove, 0.1 to 0.2 of it, and the chords, on the same harmony at the same
level but swelling in, lose none. Its strokes are counted among the drums'.

**What did not help**, so that it is not tried again: holding the
key's chord throughout for the guitar (+0.3 +-0.6 at follow 0.5) and the
chords (-0.1 +-0.9); the guitar's wah off (+0.4 +-0.3, not worth its
sound), its tone darker, its attack softer (-0.2 +-0.1), shorter and more
muted (0.0 +-0.6); the bass's memory at 0.9 (-0.1 to +0.2).
Nor is the guitar better played sparser (density 0.15: -0.3 +-0.9; 0.25:
-0.2 +-0.8) or accented on the beat (-0.1 +-0.1).

**What the meter cannot judge**: a bass played late is rewarded, as
syncopation, so timing is not to be set by it. It hears a part a semitone off
(1 to 18 points).

**Tried and not kept: choosing while it plays** (2026-12-31), as the holder
names too. Of the spread between riffs a quarter is the riff: seeds judged on
two separate minutes of one tune agree by r 0.27 +-0.06 (the bass, 110 tunes)
and 0.26 +-0.08 (the guitar's arpeggio, 99), where one minute and the same
less its first 7 s agree by 0.73. So the best of six by the meter itself,
heard for a minute, gains 1.5 +-0.5 and 1.8 +-0.6 on another minute, which is
the most a choice could: judged on the minute that chose it, it looks like 5.6.
How well a bass riff sits in key with what is heard foretold it on tunes not
used to find it (+2.9 +-0.6 of six), but mostly by choosing riffs that move
more; held to as many notes off the root, and built into the follower as it
plays by default, it gained +0.25 +-0.24 over 79 tunes. The
guitar's had no such sign that held on new tunes.

**Nor is the bass's `motion` to be set by the meter** (2026-12-31): it likes
the bass better the less it moves, down to the root alone (0 for 0.3: +1.9
+-0.3, 0.15: +0.8 +-0.2, 80 tunes; 0.5: -1.0 +-0.4, 0.8: -1.9 +-0.5, some 57
others). At 0.3 it leaves the root for 28 notes in 100 and one bar in ten is
all root, at 0.15 for 16 and one in three, at 0 every one is. It hears what a
part disturbs, not that it bores, so the default stays 0.3 until somebody
says otherwise by ear.

### What is known of a tune, in its own file {#notes}

Status:  settled 2027-01-01
Decides: notes-in-files

The holder, 2027-01-01: "Why are we storing metadata in directories? that
doesn't follow individual files. and it will tend to mount up as files are
added and removed", "the main authority of metadata should be around the
files themselves and read asynchronously", "why are we storing them as
json? why not s-expr?", and of beat and key maps: "They should also be
stored next to the file. We index only things that are needed during scans
and searches." `notes.h`, `sexpr.h`; `beside.h` is the way in, as before.

One field, `snurra`, in the file's own tags, holding a form:

    (snurra 1
      (genre "Speed Garage" (by hand))
      (genre "UK Garage" (by discogs) (release own) (unsure "House"))
      (rating 4)
      (cue 2 (at 62.5) (name "drop"))
      (added "2024-05-01T12:00:00.000Z")
      (bar 1.0101)
      (beat-map (version 3) (grid "500000/1000") (steps "100 5000*480") ...)
      (lyrics (voice "lead" (line 12.3 14.1 ("music" 12.3 13 (0 12.3 0.9)))))
      (sound "1f0c...")
      (scans (beats ...) (key ...)))

A format TagLib writes no tags in -- Matroska, WebM, FLV, MPEG-PS, modules
-- has `song.vob.snurra` beside it, the whole name and `.snurra`. One for a
file, never one for a folder.

- **The file wins.** The store (`notes` in snurra.db) has each tune's notes
  as they were at the file's size and time, so nothing is opened twice; a
  file changed since is read again, off the GUI's thread with its tags.
- **What is new is read at once and written later**: laid over the file's
  in the store, where it outlives snurra ending, and written by the
  writer's thread -- a person's after 15 s, what was scanned after ten
  minutes with no more of it, since each writing writes the whole file.
  Written by another meanwhile, ours is laid over theirs, field by field.
- **The sound is not touched.** The write is into a copy in the same folder;
  every packet with its time, the chapters and all other tags are held
  against the file's before it is renamed over it, so a deck playing it
  plays on, and a write cut short leaves it as it was, its copy removed a
  day later. The copy is on the disk before it takes the tune's place. A link is followed.
- **It is the same tune afterwards**: its size and time are others, and
  everything kept goes by the ones before (`snurra_stamp_before`), moved
  files included. Its time is made its old one and a second: lists by date
  stay, and a copy elsewhere is still seen to be older. Its birth is lost
  with the copy, so `added` says when it came.
- **What was scanned is of a sound** (`sound`, a hash of its first 256 KB of
  packets, as the stems' key): a file converted takes its tags along, and
  its cues and a person's words hold, but its beats are some ms elsewhere.
- The key map, where a tune changes key, is the key scan's `parts`, and is
  in the notes with it. The index takes the one key, which searches want.
- A tune with no notes yet has what its folder's `.snurra.json` says, and
  takes it along at its first writing. Those files are left where they are.
- An MP3 with only the older tags after its sound gets them copied into the
  new ones, which would hide them. Notes of a later format are left alone.

**Off until the holder has seen it on copies** (`scan/notes_in_files`), and
only where snurra was built with TagLib (Debian's libtag-dev): without it
every tune would have a file beside it. Android has none yet. Tried on 79
copies of 11 formats: no packet, time, chapter or other tag changed.

Rejected: FFmpeg writing the tags (it remuxes, and an MP4 or an Ogg comes
out another file); one file beside every tune (ten thousand more files); a
database as the authority (it does not follow a file to another machine).

Open: play counts, which stay in the store; `.cue` tracklists; Matroska's
own tags, which TagLib 2.1 writes.

## 3h. Lyrics and the screen for the dancefloor {#lyrics-screen}

Status:  settled 2026-12-15

The holder, 2026-12-15: "We also need a subtitle/lyrics model that can
create files that can be displayed on the dancefloor screen while
mixing. On top of video or on an animated visualization or black screen
etc." Asked, the holder chose Whisper's large-v3-turbo put into the
Demucs environment, sharing its CUDA torch, and a picture moving with
the music as the default behind the words.

**Lyrics files** (`lyrics.h`, always built): LRC, the form lyrics are
shared in -- a line's time in brackets, in its enhanced form each word's
in angle brackets -- so what snurra makes opens elsewhere and what is
found beside a track is shown as it is. A file beside the track
(`song.lrc`, `song.*.lrc`, then `song.srt`, `song.*.srt`) comes first,
since somebody put it there to be shown; else what was made, kept in the
cache under the same key as the stems (`lyrics/KEY/song.lrc`, by path,
size and time). An empty timed line ends the one before; a line is held
through a gap of under two seconds, so the screen does not blink between
lines.

**Words that hit, and voices at once** {#lyric-hits} (`lyric_hits.h`; the
holder, 2027-01-01: "We want multiple lyrics to be active simultanously
(like front singer and simultaneious chorus/backing) and their sub word
hits and intensity to be encoded alongside the words. We should be able to
present them as impacful scaled/rotated hits on the screen, not just plain
karaoke"). A line is of a voice, and each voice sings its own; a word has
hits: when, how hard (0 to 1), and the letter it begins at. In the form the
notes hold, a word is `("music" 12.3 13 (0 12.3 0.9) (2 12.6 0.4))`; in an
`.lrc`, the voices behind are `[bg:<12.90>ooh <13.40>]`, as others write them.
- **The voices**: what stands in round brackets in lyrics is sung by others,
  and is the voice "backing", at the same time as the lead. Two singers in
  one stem, neither in brackets, are still one: telling them apart by sound
  is not done.
- **The hits** are heard in the vocals stem: where its level rises 5 dB
  within 60 ms, at least 90 ms apart and within 26 dB of its loud; as hard
  as it gets, against how loud its hardest get. Each falls to a syllable
  of the word sung then, by its vowels, and those left over to its last --
  a note held and pushed again. A line with no times within has its words
  spread by syllables, each drawn to a hit near it. With no stems they are
  spread so and as hard as spoken.
- Heard when a tune's lyrics are first judged or shown, in a few seconds,
  kept as `.hits` beside the lyrics in the cache and in its notes.
- **On the screen** a word is not there until it is sung; it comes down from
  nearly twice its size and off level, by how hard it is sung, and settles
  in a fifth of a second; the next syllable comes with its own hit. Hard
  words stand larger. The voices behind are smaller, tilted, above and
  below, in their own colours. "Each word thrown in as it is sung" in its
  menu (`screen/words_as`) turns back to lines with their words lit.

**Making them** (`lyrics_maker.h`, part LYRICS): the vocals alone --
the stem Demucs makes, the track separated first where it has no stems,
and kept as stems are -- taken out by ffmpeg as 16 kHz mono (Whisper
reads sound through ffmpeg anyway), heard by `whisper --model turbo
--word_timestamps True --output_format json`, run as an outside tool as
Demucs is; found as `$SNURRA_WHISPER`, on the path, in `~/.local/bin`, or
beside Demucs's own program (where it was put here). The vocals and not
the mix, since drums and a bassline under the words are what Whisper
mishears most. A segment Whisper itself doubts is speech (its own test:
no-speech probability over 0.6 and mean log-probability under -1) or
one looping on its words (compression over 2.4) is left out: over an
instrumental it hears "Thank you." Measured on the ml350's RTX 3060:
Demucs 36 to 46 s a track, Whisper some 2.5 minutes for a 4-minute
track with the model's load; "Get Up, Stand Up" and "Bring da Ruckus"
both heard as English and mostly right ("heaven is on the deer" for
"heaven is under the earth"). An instrumental is kept with no lines, so
it is not heard again. Asked from the browser's right-click ("Make
lyrics", one after another, a progress with Stop) or the screen's, for
each track loaded where that is chosen (`screen/make_on_load`), and from
the command line for a crate before the night (`snurra --make-lyrics
FILE...`). Whisper finding the graphics card full -- on the ml350 other
sessions' models take 8 of its 12 GB at times, seen the first time it
was run -- is run again on the processor (`--device cpu`), slower; a
failure is said in a box that blocks nothing, the decks going on.
The first real run, 2026-12-15: "Get Up, Stand Up" separated, its
vocals heard and kept as 68 timed lines in 90 seconds.

**The screen** (`screen.h`, part LYRICS): SCREEN on the decks' row (a
desk's layouts only: on a phone's it pushed the row of sections onto a
second line, 18 pixels past a turned phone's height) opens
a window of its own -- to be put on the projector or the second screen,
double-clicked (or F) full screen, Esc back; a right-click has "Full
screen on" each screen there is. It follows the deck heard most, and
the time in its track (through a whole player's deck to the track it
sounds). Behind the words, as chosen (`screen/behind`, the default kept
as nothing): the video where the deck has one, else a picture moving
with the music -- 48 bands of the deck's sound as rays round a ring,
turning, the glow pushed by the low end -- or black; or always the
moving picture, or always black. Over it the line being sung, as large
as fits in two rows, each word lit as it is sung, with a dark edge so it
reads over a film; over a film low, where subtitles are, else in the
middle; the next line under it, smaller and dimmer. Its sound is kept
for the picture by a flag of its own on the deck (`set_watched`), apart
from the mixer's spectrum choice, so neither turns the other's off.
Tested in `subtitles_test` (LRC read and written back, Whisper's JSON,
which file comes first) and `embed_test`
(`the_screen_shows_the_line_sung_by_the_deck_heard_most`,
`lyrics_are_made_from_the_vocals_whisper_hears`, with stand-ins for
Demucs and Whisper). **Not yet:** seen on a projector, and Whisper's
words read by the holder.

### Only what is sung is kept {#lyrics-sung}

Status:  settled 2026-12-20
Decides: lyrics-sung

The holder, 2026-12-19: "What's with all the "Thank you"s in lyrics, seems
like a bug ... The offline processing should be fixed to not have problems,
run as long as it takes"; "Try to do proper stem separation before lyrics
detection". Of the 413 tunes heard by then 312 had "Thank you." in them,
5430 lines of it, and many nothing else: what Whisper writes where nobody
sings, from the ends of films. It was heard from separated vocals already.
Measured on tunes whose words LRCLIB has, words right in their order:

    heard as it was      Ghost Town   0 of 136    Cinderella  29 of 258
    each passage alone              118                      173
    and vocals by htdemucs_ft       114                      187
    and large-v3 for turbo          120                      182

- **Whisper was told what it had written last** (its own default,
  `condition_on_previous_text`), and once that was "Thank you." it went on
  with it through the singing. Told nothing, it hears the song. That was the
  fault; the rest is small beside it.
- **Nobody sings, nobody asks**: the vocals' loud passages 30 dB or more
  under the tune's are what leaks from an instrumental (43 dB in one whose
  singer is taken out, 1 to 5 in songs), and Whisper is not run.
- **What is left is gone through** (`snurra_lyrics_sung`): a line where there
  is no voice, and filler (`snurra_lyric_filler`), but for a "Thank you"
  amid lines that stand.
- **All of it is heard again** (lyrics version 2): the old ones are not shown
  from the moment this is installed, kept or beside the tune, and the scan
  ahead makes them anew, writing over them or, where nobody sings, taking
  the file beside the tune away -- only those that say snurra wrote them.
- **Not taken up:** large-v3, three to six times slower and no better here;
  htdemucs_ft, four times slower for some words more in one of two;
  `clip_timestamps`, Whisper given only the passages with a voice: no better
  than going through it after.

### In sight, and made unasked {#lyrics-in-sight}

The holder, 2026-12-17: "i still haven't seen any lyrics". None were
kept for any tune of theirs: they were made only by a right-click in the
browser, and shown only on the dancefloor's window, which a phone does not have. So:

- **The line sung stands over the decks** in every built-in layout, a
  phone's too (`snurra_lyric_strip`, the layouts' slot "lyrics"): of the
  deck heard most, each word lit as it is sung, the next line in grey
  beside it; a tune cued up shows its first. No height where there are no
  words. A phone's FX section goes without it, for its room.
- **A tune loaded has its lyrics made by itself** where Whisper is
  installed (`screen/make_on_load`, on unless turned off): the stems first
  where there are none, then the words, the strip saying how far. The
  first: "At Night" by Shakedown, 24 lines, in the holder's library.
- **The words a file carries are shown**: timed lyrics in its tags, after a
  song.lrc beside it and before none (`snurra_lyrics_of`).

A plain player's window has the line too, under its bar.
Tested in `the_line_sung_is_shown_over_the_decks`. **Words without
times, 2026-12-17**, as most tags that carry any have them: shown at a
guess, their rows spread over the tune, in the next line's grey and with a
"~", never as the line sung and never on the dancefloor's screen. A click
on the strip opens all the words, timed or not. On a
phone, where there is no Whisper, they come from LRCLIB (below).

### Fetched from LRCLIB, when asked {#lrclib}

Status: settled 2026-12-17
Decides: lyrics-online

The holder, 2026-12-17: "add a button to fetch lyrics from LRCLIB".
`lrclib.h`: **Lyrics** in the browser, beside Identify or under "more",
for the tunes chosen, a second press stopping it; and "Fetch the lyrics
from LRCLIB" in a player window's menu. **Never by itself**, not on a load
and not in a scan, since LRCLIB.net is told what is played: the artist and
the title and, as it asks of every caller, the program's name and version.
Nothing of the person, the file or the machine, and no link to a project
page, which it would like as well.

- **Who to ask for** is the AcoustID name, then the tags, then the file's
  name, each without "(Official Video)" and its like. A video's title
  holds both names and its artist tag a channel's, so the title comes
  first. A remix is another tune and stays in the title.
- **Its times only from a recording as long, within 3 s.** The search
  answers with up to twenty of a name -- for "One More Time" from 225 s to
  322 -- and another edit's lines come at other times. Without one as
  long, its words alone are kept and shown at a guess ("~").
- Every word of the title and one of the artist's has to be in what it
  answers, or it is not taken: its search is a loose one. Asked by field,
  then by all the words anywhere, which finds names written in one field.
- **Kept in the cache** beside Whisper's, under names of its own
  (`fetched.lrc`, `fetched.txt`): after a file beside the track, before
  Whisper's, since somebody asked for it. No music file or folder is
  written to. A wrong one is taken away in the browser's menu.
- Busy (429, 503) is waited for as long as it says and a little more,
  three times, a minute at most; 300 ms between requests.
- **On Android through `snurra_web.java`**, the phone's own HTTPS. Qt's
  wants an OpenSSL, which the kit has not and which is only found with
  every library of the app unpacked, some 60 MB more on the phone
  (bbq-predictor measured it) for one request. Identify would need the same
  way, had the kit's FFmpeg fingerprints.

**A part of its own**, `CONFIG_SNURRA_LRCLIB`, buttons and code both, the
same day: fuzzypickles promises its users no third party's server, and a
player window's menu in a messenger had one. Identify's AcoustID is the
browser's alone, which a host's tile does not reach.

Run against the real service on the desktop and on the API 34 emulator
(timed, and words alone); the tests have a stand-in for it.

### Judged by the voice, and mended {#lyrics-judged}

Status:  settled 2026-12-17

The holder, 2026-12-17: "When we download lyrics/subtitles we should
evaluate them for quality and even attempt to fix them. Else we scan the
data ourselves. The process should be fairly automatic." `lyric_fit.h`: a
line is sung where a voice comes in, so right lyrics laid over the vocals
stem fit at one place and much worse at any other, and another song's fit
nowhere. How far over chance the best place is says whether they are the
track's, and where it is says how far off.

By itself, once for each set of files a track has, off the GUI's thread:
when it lands on a deck, when LRCLIB has answered, when Whisper is done, and
in a scan. Then, in this order:

- they fit, within a quarter of a second: they stay;
- they fit moved by up to three seconds: a copy moved is shown
  (`mended.lrc` in the cache). **The file beside a track is never written
  to**;
- another of LRCLIB's copies fits, one of another length moved by up to
  twenty seconds too: that one. All it answers with, twenty at most, are
  kept (`offered.json`), so it is not asked again;
- words with no times, or right words at wrong times: each row where Whisper
  heard it, half of them at least;
- fetched or in the tags, and they fit nowhere: shown no more, and Whisper
  makes them, where it is and a load may ask it (`screen/make_on_load`).
  Those beside the track stay, as somebody put them there.

**Measured** on the vocals of 16 songs, 12 of them through the program,
against LRCLIB's copies and other songs' words: of copies as long as the
recording 86 in a hundred are sure, of other songs' seven in a thousand; by
the wider search none of those. 11 of the 12 had a sure copy. Of the sure
ones 42 in a hundred were over a quarter of a second off, 19 over a half.
Beside the times Whisper hears the same words the moves agree within a song,
all some 0.4 s later, as Whisper begins a word in the silence before it.

**By the mix alone it does not work**, so a track with no stems is not
judged, and its lyrics stay as they came: it finds the place nearly as well,
39 of 43, but another song's words pass 18 times in a hundred where 61 of
the right ones do. Whisper alone is the worse text: 48 words of one song's
several hundred. **LRCLIB is still asked only at a person's press**
(#lrclib): automatic is what is done with its answer.

Tested in `lyrics_are_judged_and_mended_by_the_voice`; `SNURRA_FIT_FILES`
prints how files named fit.

### The estate on a phone {#estate-on-a-phone}

Status:  settled 2026-12-31
Decides: estate-on-a-phone

The holder, 2026-12-31: "Android apps cannot share data dirs, so they
necessarily each have their own servers". Nor sockets: SELinux keeps one
app's from another. So the phone app carries fuzznet's daemon and joins
the estate as one more host, called "snurra on" and the phone's model.

- **Off until asked for**: "More", *Your other hosts...*, *Show the music
  on my other hosts* (`estate/on`, written only when chosen). Before that
  there is no process, no folder and no traffic. It is stopped with the
  app, and while the app is at rest (`snurra_app_state::resting_changed`,
  behind something else with nothing playing for five seconds): Android
  refuses an app at rest the network anyway.
- **A program of its own, not a library in the player** (`app/estate_node`,
  fuzzypickles' choice): a join has fuzznetd start itself again in place
  with `exec`, which would take the player with it. Android runs only what
  it unpacked at install from `lib*.so`, hence the name `libfuzznetd.so`
  and `-PlegacyPackaging=true`: every library is then compressed in the APK
  and unpacked on the phone, so the download is smaller and the room taken
  larger.
- **The page's words are fuzznet's** (its `gui/devices_view.cpp`), as the
  other hosts show them; the page is ours, since fuzznet's would bring its
  whole client. Joined by looking for a host on this network, or by a code
  made there. The phone's camera app reads the code's picture as text to
  paste; reading it here is not built.
- **Keys stay in the app's own files**, in `estate/`, for this user alone
  (0700). Android's backup and its move to a new phone leave that folder
  out by name (`android/res/xml/`), the rest of the settings still going:
  fuzzypickles forbids backup altogether, whose store is all it has. A
  copied folder would make two phones one host. No code, key or address is
  logged; what the node says as it ends has them taken out.
- **Any free port of fuzznet's span**: fuzzypickles' node on the same phone
  has the usual one.
- **Android 9 and later**, where `getrandom` begins; before, the page says
  so. The app itself still runs from 8.
- **A tune's name comes a round, a minute, before where its bytes are.**
  One opened between them was asked for once, refused, and waited for ever,
  on a desktop too: now asked again until the node takes it
  (`snurra_estate_bytes::fetch_wanted`).
- Measured 2026-12-31, the APKs of 0.57 for arm64 and x86_64: 87.5 and
  91.0 MB before, 40.5 and 41.8 after, the node 1.0 MB of it; unpacked on
  the phone about 100 MB more. On the emulator (API 34) it joined in 3 s
  and used 8 MB. A WAV played as it came ran dry there again and again,
  on a machine at load 100, where the same 8.6 MB took 4 s between two
  nodes outside it. Not tried on a real phone.
- **Left from its page**, *Leave my other hosts...*, pressed twice as
  fuzznet's page unlinks a host, the first press saying what it does.
  Another of the hosts is asked to take this one out (fuzznet's sec 2256,
  pinned at 5d6e179f for it), which took seconds between two nodes here;
  then the node is stopped, its store erased with its keys and what it
  fetched, and another begun that is in no estate. Where no host answers in
  half a minute it leaves all the same, and the page says that they name it
  until one of them unlinks it. What only the phone's node holds goes with
  it: that is its own name and what it fetched, the phone's music being none
  of the node's. Not turned off by it: the choice to show their music is the
  person's, and joining again is what comes next. A host taken out stays on
  fuzznet's list, marked, and is not named among the others.
- **Joined by another app on the same phone** {#app-beside}: where one of the
  person's apps with a node is there, fuzzypickles today, the page has *Join
  the hosts fuzzypickles has on this phone*. That app's node gives a code,
  asked through fuzznet's own `FuzznetHere` (`android/src/se/vibes/fuzznet/`,
  a copy `make android` holds to the pin's), and it is joined as any. Whose
  app it is goes by its signing certificate, named in the manifest: a
  stranger's that offers the same is passed over. At a press and not by
  itself, since joining makes this phone's snurra one of the person's hosts.
  While snurra is in front the other app is kept awake, or Android freezes it
  and the two nodes cannot speak. Both sides judge each other, so
  fuzzypickles has to name snurra's certificate too, asked of it 2027-01-01;
  until it does the page says that it did not let snurra join. snurra offers
  the same to nobody: it holds nothing another app would join it for.
- Not built: reading a code with the camera.

### The Android app updates itself {#self-update}

Status:  settled 2026-12-19
Decides: self-update

The holder's rule for every app (the `android-build` skill), after
beerssh's: `make android-update` builds an app that looks for a newer one on
the holder's server a minute after it starts and each six hours, fetches it
where the network is not metered, and puts up a notice whose tap opens
Android's installer.

- **No other build has a trace of it.** The class lies in `update/`, outside
  `android/`; `tool/update_source.py` copies it in and adds its manifest
  parts. It is a ContentProvider, which Android starts with the app, so
  nothing in snurra names it. (beerssh's idles in every build, Play's too.)
- **What is offered is believed only where it is signed** by the publishing
  key, whose public half the app carries (`update/publish.pub`); then the APK
  fetched is read, and deleted unless it is this package, the version said,
  newer, and signed as the app installed.
- **Two keys, made once, outside every tree** in `~/.android-keys`: `make
  android-release-key` and `make android-publish-key`. Neither asks for
  anything, so a release is signed and put on the server
  (`~/.claude/tool/android-publish`) by the session that makes it; the
  holder, 2026-12-21: a step of theirs in each "defeats the purpose of the
  auto-update feature". `tool/update_out.py` refuses an app
  that can be debugged, which Android lets go back to an older version.
- **Nobody uninstalls** (the holder, 2026-12-21). Every APK until 0.45-001
  was signed with the machine's debug key; an updating build carries that
  key's signed word for the release key (`~/.claude/tool/android-carry-key`,
  in `make android-update`), so it installs over such a copy and keeps its
  data. Every later one carries it too, or the updater, which Android gives
  the oldest certificate, deletes it. The keys stay as they are.
- **A server not reached is asked again in fifteen minutes**, not six hours:
  Android 16 cuts the network of an app that has left the screen.

## 3j. The scans: a pipeline, quick and in full {#scans}

Status:  settled 2026-12-17
Decides: scans

The holder, 2026-12-17: "We want almost all these song scanning features to
be implemented in two versions, the batched version which offers unfailing
accuracy (and trumping by better versions), and is exported to other
software, and a realtime very fast scanner that fills in when scans haven't
been done yet. Replaced by a slow scan when it completes"; "the: 'sounds
like' year, bpm, beats, catchiness, stems etc, more will follow and they
will develop over time"; "Make them a pipeline so that steps that depend on
others come out right etc."; "Oh and the lyrics one too".

**A value, a step, two ways** (`scan.h`). A step gives values by name and
says which it needs and which it uses where they are there; the pipeline
puts the steps in an order in which each follows what it takes from, and
leaves out, saying so, one that waits for what never comes. Each value has
a version for each way, raised when it would come out differently.

| step | gives | from | at a glance | in full |
|---|---|---|---|---|
| hearing | beats, key, loudness, repeats | the file | two pieces of 24 s | all of it |
| separating | stems | the file | - | Demucs; asked for |
| voice | voice | stems | - | its share of them |
| sections | sections (the cues) | beats, repeats | - | all of it |
| lyrics | lyrics | the file; in full, stems | a file beside it, its tags | Whisper; asked for |
| catchiness | catchy | repeats, key, voice, lyrics | from those | from those |
| year | year | the file | the two pieces | all of it |
| strikes | strikes | the file; beats and year (its parts) where they are | - | all of it, and each part's (#genre) |
| genre | genre | year (its bands), beats, strikes | from those | from those, and each part's (#genre) |
| energy | energy | year (its bands), loudness, beats, repeats | from those | from those, and each part's (#energy) |

**What makes a better input count**: a value is kept with a stamp of what it
was made from -- each input's tier, version, own stamp and content -- and is
as good as it can be only while that is what its inputs are now. So better
beats make the sections found on the old ones stale, and what stands on
those, to the end of the line and nothing beside it; stems that come later
make the catchiness again; a grid set by hand does the same, and is never
itself taken over. Stale, it is shown until its better is there. Rejected:
a list of what to redo in each step, which every new step would have to be
added to, and forgetting one would show nowhere.

**Which wins** (`snurra_scan_pipeline::better`): full over quick whatever
their versions, then the newer version, so what a newer snurra kept is not
made worse by an older one.

**Two lanes** (`scanner.h`): one thread for the glances, the last asked for
first, and some for the full ones, behind the rest of the machine (nice
10). The browser glances at the rows in sight that nothing is known of,
dimmed until the full scan (`scan/quick`, on unless turned off); this takes
the place of the rule that nothing is analysed unasked, the holder's word
above. A deck takes its beat at a glance as it is loaded, a third of the
time of the full one, its cues only on the full grid. "Scan" in the browser
and `snurra --scan all FOLDER` do a whole list in full; `--scan lyrics`
takes what needs Demucs and Whisper too.

**Ahead, and the tunes in use first** (the holder, 2026-12-18: "we have a
heavy scan function and a light one that runs in real time. We run the
heavy one on the library in advance or we use the faster than realtime one
on the tunes in use"; "Whisper probably should run last on every track").
Three more lanes, in this order of who goes first:
- **A tune put on a deck** is glanced at at once and scanned in full before
  anything else waiting (`snurra_scanner::first`).
- **The library**, once a folder is read, is scanned in full ahead, behind
  everything asked (`ahead`, `scan/ahead`: on, but not on a phone, for its
  battery); a tune done is passed over quickly the next time.
- **Then, last, each tune's lyrics by Whisper** (`scan/lyrics_ahead`, on),
  where it has none: one tune at a time, once nothing in full is waiting,
  and only while nothing has been heard going out for ten seconds
  (`snurra_heard_last_us`), as Demucs and Whisper take the graphics card
  and the processor some half a minute a tune. **Its vocals alone are
  separated for it and not kept**: the stems this library had cost some
  290 MB a tune, terabytes for all of them; Demucs is asked for two stems,
  in the lyrics maker's scratch (`set_vocals_only`). What it hears is
  judged by the voice as any lyrics are (#lyrics-judged).
Both are under "Scanned ahead" in the browser's menu. Tested in
`a_library_is_scanned_ahead_and_its_lyrics_heard_last` (stand-ins for
Demucs and Whisper: nothing heard while playing; one separation and one
hearing a tune; no stems kept). The suite turns both off.

**Kept** in the store, one SQLite file in the cache (`snurra.db`, `store.h`;
the holder, 2026-12-18: "we also cache all of this in an sqlite db for
faster loading"), by path, size and time; the file a tune it was kept in
before (`scans/`) is read once and moved in, and what was in beats.ini, and
stems made before, are taken over as they are. **A tune's tags are kept
there too**: the browser opened every file with FFmpeg at each start to
read them, 10,714 over NFS; from the store all were in after 12 s and 9.3 s
of processor, where reading them took 33 s and 29.8 s. Where Qt has no
SQLite (a host built without it), nothing is kept and all is read as
before; the package depends on Qt's SQLite plugin.

**Nothing but SQLite opens the store's files** (2026-12-25). On Linux,
closing any descriptor of a file ends every POSIX lock the process holds
on it, SQLite's included -- and several snurras share the store (decks,
windows, MPRIS players). Qt's file system model asked its icon provider
for each file's type, and Qt's reads the start of every file: the
Traktor layout's folder tree, or Qt's own file dialog, looking into the
cache folder opened and closed `snurra.db`, `-wal` and `-shm`, the
process held no lock on the store from then on, and the next snurra to
close it took it for unused, checkpointed it and deleted the WAL under
this one's connections -- "file is not a database" at every save after
(found as four scan tests failing only in the full run, `cfce251`). Now
the folder tree and every file dialog list with `snurra_icons_by_name`
(`file_dialog.h`: icon and type by the name alone, nothing opened), and
every file FFmpeg is asked to read passes `snurra_store_keeps_out`
(`store.h`), so the store given by name, dropped or chosen is refused,
not opened. SQLite's own defences do not reach this: `locking_mode =
EXCLUSIVE` would lock the other snurras out. Tested by
`the_store_keeps_its_locks_while_its_folder_is_looked_into` (the tree,
the dialog and a tune's opening each, alone undone, ended the locks; with
the locks' check left out, a second snurra deleted the WAL).

**A folder opened again is shown as kept, and holds still** (the holder,
2026-12-18: "The updating of files each time snurra browser is opened
needs to be fixed, some sort of cache and heuristic and background
updater. It should not move or jump around if a file is updated"). Each
opening walked the whole tree, file by file over the NAS, then read each
file's tags and re-sorted as they came, and a sorted list moved a row
whenever anything of it changed -- the proxy sorted dynamically. Now:

- **The listing is kept** in the store (`listings`): the folder's tunes,
  and every folder under it with its change time. Opened again, it is
  shown at once with its tags as kept, so it is sorted once.
- **Then, behind it**, each file's size and time against the kept stamp:
  only what changed is read again, and updated in its row. What came or
  went is `look_again`'s, by the folders' times -- a folder whose time is
  the same has the same entries, and is not read.
- **Sorted when asked, never by a change**: while a folder first fills,
  each batch is sorted in; once filled, sorted once; after that only a
  header pressed sorts, and new tunes wait at the end.
- Tested by `a_folder_opened_again_is_shown_as_kept_and_holds_still`
  (with dynamic sorting back, the changed row moved and it failed).

**Written beside the tunes** (`beside.h`; the holder, the same day: "Write
everything into files next to the files or into the files tags"): a
hidden `.snurra.json` in each folder holds its tunes' full scans by file
name, with the size and time each had then, and the hot cues a person set
(no stamp: a file retagged keeps its places); a glance's guesses are not
written. Read where nothing else is kept -- another machine, a reinstall --
and then put in the store. Written a folder at a time, at most every 20 s
while scans come in and as snurra ends: a write for each step of each tune
would be gigabytes over a network's disk. **Lyrics are written as
`song.lrc`**, the form other players read, once judged (#lyrics-judged),
marked as snurra's in their first line: snurra takes its own only where it
has nothing else, writes over them as they get better, and never writes
over a person's. A folder that cannot be written to is said once and left.
`scan/beside`, on unless turned off; it governs stems beside the tracks
too (sec 3e, *Stems kept beside the music*). **Into the files' own
tags, nothing yet**: rewriting ten thousand files on a network's disk
changes their size and time, and so every stamp kept of them; and the
files beside are what the holder asked for as well.

**For other software** (`scan_export.h`): rekordbox's XML -- tempo, first
beat, key, the person's pads or else the sections, the rest in the comment
-- and JSON with everything; from a right-click, or `--export-scans FILE`.
Full values only. rekordbox's was taken since most DJ software reads it or
a converter of it; Traktor's NML and tags written into the files are not
done, the latter being the holder's to want: snurra writes into no file.

Tested in `scan_test`, and
`what_is_in_sight_fills_in_at_a_glance_and_then_for_good`. Adding a step is
one entry in `scan_steps.cpp` and a row above.

### The year it sounds like {#sounds-like}

Status:  settled 2026-12-17

What was measured before it was built, on 100,000 tracks of AcousticBrainz
(CC0; first release dates from their tags) with artists held apart, and on
696 dated tunes of the holder's library:

- CLAP, a large audio model: over a minute of processor a tune on the
  ml350, a week for the library. Not tried further.
- All of AcousticBrainz's 1139 features: correlation 0.67, half within five
  years. Its Bark bands alone (27 bands' mean, spread, median, and change
  from frame to frame): 0.62, half within six -- and computed here in one
  pass. Taken.
- On the holder's tunes: 0.60, the decades in order (the sixties' middle
  guess 1982, then 1988, 1991, 1999, 2003, 2005), the error evened over the
  decades 11 years where one guess for all has 18.

So it told an old sound from a new one and not a year from the next, and
pulled towards the middle; it is shown with its spread.

**Taught on, 2027-01-01**, by Discogs' dates of the holder's own tunes
(#genre-said): the first release each very version is on, for 5,601 of them
found on their artist's own. Judged by those, the network above was better
than its 696 tags had said, and as squeezed as it looked; going on from it
(`tool/year_train.py`), each tune judged by a network taught without its
artist:

| | before | taught on |
|---|---|---|
| correlation | 0.71 | 0.78 |
| half are within | 6.8 years | 4.7 |
| within five years | 38% | 52% |
| half the 1960s' within | 18 | 11 |
| 1970s | 13 | 7 |
| 1980s | 6 | 3 |
| 1990s | 6 | 5 |
| 2000s | 3 | 4 |
| 2010s | 10 | 5 |
| 2020s | 18 | 15 |

How hard it is held to where it began, how long it is taught and how much is
left out moved none of this by more than half a year. Taught on one
person's collection, it is that music it knows best. The bands it reads are
the same, so a year kept by version 3 is made again from them, the file not
read, but for a tune whose year moves within it. Of 60 tunes one had parts
of the year by it: the squeeze undone finds no crowd of them. A better one
raises `SNURRA_YEAR_VERSION` again.

### A badge for each thing scanned {#scan-badges}

Status:  settled 2026-12-31
Decides: scan-badges

The holder, 2026-12-31: "We should have tiny little icons/badges for each
thing that has been scanned about a track, beats/lyrics/stems/genre etc. Then
show those somewhere suitable they could also be pressed to do a rescan of
that type or to object to the result?"

Nine signs (`scan_badges.h`): beats, key, parts, stems, lyrics, the year it
sounds like, genre, catchiness, energy. Whole where scanned in full, dimmed at
a glance, faint where not yet, struck through in grey where it was looked for
and is not there, in red where a person refused it. Loudness and repeats have
none: a measurement nobody argues with, and a step on the way to another.

- **Where:** a *Scanned* column in the browser, shown unasked where there is
  room after all the others, and in the row of a deck's buttons, in the space
  that was empty -- as many as fit, asking no width. Where neither has room, a
  phone, the tune's menu has *Scanned* with the same lines.
- **A press opens a menu, and does nothing by itself**: what was found, *Scan
  it again*, *This is wrong*. Separating is minutes of every core, too much
  for a press that missed.
- **Again** goes before all else asked, and is made whatever is kept
  (`snurra_scan_input::anew`), a grid set by hand among it. Where it fails --
  no Demucs, no Whisper -- what was there stays. Lyrics fetched and refused
  are let go of then, or they would be shown again before the new ones.
- **Wrong** is kept with the value (`snurra_scanned::refused`), so it goes
  beside the tune to other machines, and the same answer found again, by a
  newer version too, stays out; another answer stands. Nothing goes by it any
  more: the decks' grid and key, the parts and the cues set by them, the
  lyrics, the stems. **No file is deleted**: stems refused stay where they are
  and are not used until others are made. *Right after all* puts it back.
- Of the year only the year goes: the numbers it was told by are what the
  genre and the energy are made of.
- What a person set by hand cannot be refused, only scanned again.

## 3k. Sound effects played by hand, a kit for each music {#sound-fx}

Status:  settled 2026-12-18
Decides: sound-fx

**The holder, 2026-12-18**, after a video of a dub siren: analyse what the
device does and build such a device into snurra; "Those sirens are so
common, ubiquitous and very useful for anyone who'd be DJing dub that it
would completely mind-blowing for them to have them built in to
DJ-equipment, Maybe make it one of several categories of sound-FX for
different genres of music, like the horns for 90s-2000s trance and hard
house"; "Many of these can be synthesized instead of holding samples. Then
we can have parameters and save space"; "a quantize-to selector for
anything that is triggered like this. Default off"; first "(32?)" sounds
at once, then "reduce to 16".

**The device** is Oficina de Sonido's *La Golden Acapulco* (Mexico): an
analogue siren with pitch and rate knobs, a depth knob, three waveforms
and three trigger modes (the toggles: manual, held, latched), a volume
for the siren and one for a sampler of 12 sounds on an SD card in three
banks of four (the L/G/A switch), five arcade buttons -- the big one the
siren, LGA 1 to 4 the bank's samples. Matched by its panel against the
maker's and sellers' listings; its successor adds a delay and a
microphone. In the video it is played over a dub track: the siren at
about 1.0 to 1.4 kHz, swept up and down a few times a second, then
samples -- the sweep and its rate moved by hand.

**What snurra makes of it** (`sound_fx.h`): five pads to a kit, the first
the big one, every kit's on one page in a group of its own (the holder,
2026-12-18: "instead of the different combobox choices, put them all on
one page. Just categorized in groups"; until then a list chose the kit,
as the device's switch chooses its bank), 15 pads, `sound_pad_1` to
`_15` for a controller; three kits in place of the banks -- dub (siren, air horn, gunshot,
laser, a two-tone alarm), trance and hard house (hoover, horn, riser,
fall, horn stabs), jungle (the rising whoop, horn, gunshot, hoover,
zap). **Nothing is sampled**: eight kinds are made as they play, each
from up to six settings 0 to 1, the device's own names kept where it has
them (pitch, rate, depth, wave). Held, latched or played through, as the
device's triggers. An echo over them, in beats of what plays, its
repeats darkening and crossing sides, its time sliding when moved as a
tape's does -- the device's successor's delay, which dub plays a siren
into.

- **The usual sounds are the measured ones** (the holder, 2026-12-18:
  "The pads don't sound exactly like those dub sounds ... they should
  default to the recognizable sounds"; "siren sounds like an 80s phone
  ringer by default"; "the air horn sounds like a toy car not the typical
  rave horn, it should stay as long as the button is held"). Measured
  from the video's sound, here: the siren's tone near square (odd
  harmonics; the 3rd 14 dB under the 1st through a phone's microphone,
  the 2nd 35 dB), falling along a saw from 1.41 to 1 kHz 1.9 times a
  second and back up at once; later a whoop rising 645 Hz to 1 kHz 3.75
  times a second, gliding back down in some 0.09 s; and a falling one,
  1.23 kHz to 880 Hz, 3.7 a second. The first is the siren's usual, the
  second the dub kit's other siren and the jungle kit's; the first
  defaults were a near sine warbling up and down, and a two-tone trill,
  which is a telephone's. The horn is held now, and made as a canister
  horn sounds: a narrow pulse (a reed), two a hair apart beating and a
  third a minor third up, through the bell's ring near 1.8 kHz, driven
  hard; played once, its blasts. Its sound is not measured against one:
  none is in the video.
- **16 sound at once**, every press its own sound so a pad pressed again
  plays over itself; a press beyond them ends the one sounding longest.
  Two at full level, more made room for (16 at a third), and rounded off
  rather than clipped beyond -- 32 summed raw measured 8.9 RMS.
- **Quantize, off by default**: a press waits for the next quarter, half,
  one, two or four beats of the deck leading; one up to 25 ms late plays
  at once, so a press on the beat is not pushed a whole grid away. A held
  sound let go before its beat plays a grid's length from it.
- **Played from the DJ view's SOUNDS button**, a window of its own
  (`sound_fx_panel.h`): the kit, the quantize, the pads -- a pad lit while
  it sounds -- and the settings of the pad last played, with the echo and
  level beneath. A pad's settings changed by a hand are kept for it whole,
  and only then (`sounds/kitK/padP/...`); *Usual* forgets them.
- **A controller plays them**: `sound_pad_1` to `_5` (a note on to its
  note off, lit while sounding), `sound_level` and `sound_echo`, learned
  as any control is.
- **On a phone, a section of its own, *sfx***: the pads a row a group,
  33 pixels high and in a smaller letter, and a *Q* button whose sheet
  chooses the quantize; a pad's settings are the desktop's. Tried and
  measured by the phone tests first: in the touch pad's section, and
  then under the master's effects, three rows clipped what was there
  (the master's own effects to 18 of 36 pixels); a section named
  *sounds* wrapped the section bar into a row more at 360 by 640 and at
  412 by 683 with larger letters (the EQ asked 685 of 683). *sfx*, the
  DJ's word, fits the bar's rows.
- Rejected: samples on a card, as the device has (the holder: synthesized,
  with parameters, and small); the effect units' own *siren*
  (`fx.h`), which stays a beat effect with one setting.

### The sampler: slots of one's own files {#sampler}

Status:  settled 2026-12-25
Decides: sampler

The first of the gaps below (*fx-against-market*, 1): rekordbox's 16
slots a bank and Serato's 32, here **64 slots**, a page of 16 at a time
on a small screen or for a finger, 32 on a large one (1200 by 700 and
up, read from the screen the Sounds window opens on), under the sound
pads in the same window and the phone's *sfx* section.

- **The pads' engine, not a second one** (`sound_fx.h`): a slot is
  pressed as a pad is, `SNURRA_SOUND_ALL + slot`, a `snurra_sound`
  whose `sample` is the file's sound; the pads' quantize, the event
  ring and the lighting are the slots' too. Its trigger read for a
  file: *once* plays it through, *held* gates it (sounding while
  pressed), *latched* loops it until pressed again. Pressed again, a
  file starts again rather than sounding twice; a press ends in 10 ms
  rather than the pads' 80. Files have voices of their own, 16 beside
  the pads' 16, so a siren never ends a loop; they are added dry --
  out of the echo, out of the pads' room-making gain and soft clip,
  at their own level alone -- since a loop is a part of the mix, not a
  sound over it.
- **Synced** where the file has a beat, the default: played faster or
  slower by the ratio of its beat to the deck heard most's, moved by
  whole octaves of tempo to the nearest (a 70 a minute loop over 140
  plays at its own speed), from its first beat, looped round its whole
  beats. Not synced while no beat is told: never to a guess. Varispeed
  by default, so the pitch moves with it, as a turntable's; or with its
  key kept, below. The beat is the library's kept grid where
  it has one, else heard on the reading thread (`snurra_find_beats`);
  a file of less than two beats has none.
- **Its key kept, chosen per slot** (`snurra_sound::key_lock`, 2026-12-25;
  *Key* beside *Sync* in its row, *Its key kept* in its menu): synced
  through the decks' own key lock, `snurra_stretch`'s WSOLA with its
  search spread over the segment before ({#period}), its tempo moved
  and its pitch read at the file's own rate, so a 120 a minute loop
  over 126 is in its key rather than 84 cents high. A stretch for each
  of the files' 16 voices, made on the pressing thread at the first
  press that asks for one (256 KB each) and kept until the maker goes:
  the callback takes them as it finds them and makes nothing; each
  pulls its file from the voice, round its loop where latched, silence
  past its end where not, and a voice played through ends where what
  its stretch gives reaches the end. Off unless set, and kept only then
  (`sampler/slotN/key_lock`): the settled varispeed stays the usual.
- **Decoded off the callback**: on the thread pool, its first 32 s
  (`snurra_decode_sample`, the drum pads' decoder made shared), the
  callback reading only a pointer the maker keeps alive
  (`snurra_sound_fx::keep`) and allocating nothing.
- **To the master or the headphones**: a slot set to the headphones is
  played by a maker in the chosen listener's engine (the cue's), made
  at its first press there and made again when the headphones change;
  with none, it is not heard -- never the master in its place, which
  would put a cue in front of the room.
- **Loaded** by a drag from the library or a file manager onto a slot,
  a click on an empty one (a file dialog), *Load...* in its row, or its
  menu's first line; a file Android's picker gives is copied among the
  program's own through `qtkit_open_picked` (`snurra_keep_picked`),
  since it may not be read after a restart. A right click, or on a
  phone *set* and a tap, opens a slot's menu: load, the three ways of
  playing, master or headphones, synced, a level, clear. An empty slot
  tapped by a finger opens that menu too, rather than a file dialog: a
  window of its own on a desktop used by hand, which
  `nothing_on_a_phone_opens_a_window_of_its_own` refuses.
- **Kept per the config rule**: a slot's file (`sampler/slotN/file`);
  its mode, output, sync and level only where a hand set them away from
  the usual (once, master, synced, 100 %), and forgotten when set back;
  cleared, nothing of it.
- Rejected: a sampler deck of its own (Mixxx's), a second machinery
  beside the pads'; loading at a press (silent the first time);
  mixing the files under the pads' echo (a loop's tail smeared under
  a dub delay set for sirens).

Tested in `a_sampler_slot_plays_its_file_once_gated_or_looped`,
`a_synced_slot_plays_to_the_beat_of_what_plays` (a two-beat file at
120 over 150 a minute plays 1.25 times as high; over 240 at its own
pitch; with no beat told, unsynced; quantized, silent to its beat)
`a_key_locked_slot_keeps_its_pitch_and_lands_on_the_beat` (a 441 Hz
loop of four beats at 120 over 126, key-locked: its pitch within 5 cents,
each of its 13 beats in six seconds within 20 ms of the deck's; played
through, it ends) and
`the_sampler_takes_a_dropped_file_plays_it_and_keeps_only_what_is_set`,
each failing with its part taken out; seen on a virtual screen at 760
by 560 and on phones of 360 by 640 and 412 by 683, light and dark.

### A unit's chain: three effects in a row {#fx-chain}

Status:  settled 2026-12-25
Decides: fx-chain

The second gap below: Traktor's group mode, Serato's three a unit,
Mixxx's chains with a knob over all. **A deck's effect unit takes two
more after its own** (`snurra_fx::link`, `fx_panel.h`): *chain* beside
its knobs shows two boxes, *FX 2* and *FX 3*, each its effect, on, and
a *mix* of its own ("amount" did not fit its knob); a reverb and a low pass where none was chosen, so the
first chain made is an echo into a room into a filter. In series, each
fed what the one before it made, its release included.

- **The unit's switch and mix over them all**: a link sounds while its
  own switch and the unit's are on, at its mix times the unit's
  -- so one knob brings the whole chain in or out, as Mixxx's
  super knob and Traktor's D/W. Turned off, each rings out as its kind
  does, as the unit's own. The beats and the parts it works on are the
  unit's.
- **A link is a unit of its own** (`snurra_fx`), made at the first
  turning on from the GUI thread and kept until the unit goes: the
  callback runs what is there and makes nothing. A chain never turned
  on costs nothing; folded away, its links are off.
- **In a render of the set** (2026-12-25): `snurra_fx_settings`
  carries each link as it stands -- kind, on, its mix already under the
  unit's, beats, parts -- and `set()` makes a link only where one is
  heard, so a render's own unit plays the chain the room heard, a
  deck's and the master's alike. Until then the settings held the
  unit's own effect alone, and a chain heard live was missing from the
  file.
- **On the master's units**: the master's panel, in the decks' view and
  the player's, is the same panel over `snurra_engine::master_fx`,
  whose units run their links as a deck's do; its *chain* is there, and
  its render carries it as above.
- **Kept across a start** (`snurra_fx_panel::keep_as`): each panel of a
  place -- `effects/deck_a` to `_d`, `effects/master` (the decks'
  view), `effects/player` (the player's master) -- keeps the effect
  chosen, its knobs, beats, parts, release and chain, each only where a
  hand set it away from the usual and forgotten when set back, as the
  sampler's slots are; untouched, nothing is written. Not its switch: a
  set begins with nothing sounding that nobody turned on. A phone keeps
  and plays the chain as a desk does.
- **On a phone** (2026-12-31): two boxes more are two lines more of a 360
  by 640 screen, as the release's choice was, so both are on the menu of
  the effect's own switch, held: how it ends when turned off, and *FX 2*
  and *FX 3*, each on or off, which effect, and a quarter, half, three
  quarters or all of it. The switch says "FX+" while one is on, since a
  finger sees no box of it. Rejected: a page of the section of their own,
  one more tap for the two that are set once and left.

Tested in `a_units_chain_plays_its_links_after_it_in_a_row` (a high
pass chained to a crush and a low pass sounds bit for bit as the three
units one after another; a link made but off, as the unit alone),
`an_effects_chain_is_two_more_under_its_switch_and_mix`,
`a_sets_render_plays_a_units_chain` (a set rendered through a high pass
chained to a crush, on the master and on a deck, is the high pass's
render crushed after it, within 1e-5; the settings carry a link made and
off as off, and make none for it) and
`an_effects_chain_is_kept_across_a_start_only_where_set` (a panel's
switch alone keeps nothing; what was set comes back in the next panel
of its place and is heard once on; set back, nothing is kept; the decks'
and the master's each their own), each failing with its part taken
out.

### A bar of drums written by hand {#drum-steps}

Status:  settled 2026-12-25
Decides: drum-steps

The third gap below: Traktor's Pattern Player and rekordbox's
sequencer let a hand write a bar; the drum follower only composed.
**"steps" on the drum follower's panel** (`drum_panel.h`) opens a
window -- a sheet over a phone's -- with the bar as a grid
(`drum_steps.h`), sixteen steps a part, the hat on top, the snare, the
kick at the foot, as the follower's view has them, the step playing now
lit.

- **Written by a click or a tap**: an empty step turns on at what it had
  there before, or 0.8; one on, pressed and let go, turns off; pressed
  and drawn up or down, louder or softer, 80 pixels from nothing to all,
  its height filled from the foot as how hard. The keys do as much --
  the arrows from step to step and part to part, Space on or off, Page
  Up and Down (or + and -) a tenth louder or softer -- and a screen
  reader is told the step with the focus: "kick, step 5 of 16: 80 %".
- **Played as written** while *as written* is on (`snurra_drum_params::
  written` and `steps`): the follower's `compose` gives the person's bar
  for every bar from the next not yet begun, in time with the deck it
  follows and swung as asked, a phrase's fill over it as *fill* says;
  the composer and the pattern it keeps are left as they were, for when
  it is let go. *from what plays* takes the bar playing now into the
  grid, to be written on from there; *clear* empties it.
- **Played in, on pads** (2026-12-31; rekordbox's recording of pad
  presses): under the grid three pads strike the follower's own kit at
  once (`snurra_drum_follower::strike`), by a finger, the keys 1, 2 and
  3, or a controller's pads (`drum_strike_kick`, `drum_strike_snare`,
  `drum_strike_hat`, `drum_record`). While *record* is on each strike is
  written at 0.8 on the sixteenth nearest to where the deck was *heard*
  as it was struck, an off one late by the swing, over what is there, and
  the bar is played as written, so it builds up as it goes round. Struck
  a little early it is written 30 ms after its step has gone by: the bar
  playing is composed again at every change, and at once the drums would
  play it again on the hand's heels. Off with the drums, whose clock it
  needs, and with the window closed, where nobody would see it on.
  A controller's button on a panel's own switch ("steps") turns it since
  then too: it was pressed and let go, which a switch does not hear.
  Tested in `what_is_struck_on_the_pads_is_heard_and_written_on_its_step`.
- **Kept as the person's**: the bar once a hand has written it
  (`drum/steps`, each part's sixteen velocities in hundredths), and
  `drum/written` only while it is played so -- off keeps nothing, and
  the bar is there for the next time. A second drum follower is
  `drum2/...`, as its knobs are.
- Rejected: writing into the composer's kept pattern (memory would
  renew it a phrase later); a grid in the panel itself (the rack sizes
  each panel to its knobs, and a phone's has no room for 48 cells more).

Tested in `a_bar_written_by_hand_plays_as_written_in_time` (over a track
whose kicks are elsewhere, the written kicks and snares are the bar,
at their velocities, and heard on their steps) and
`the_steps_are_written_by_a_click_a_drag_and_the_keys_and_kept`, each
failing with its part taken out.

### The effects, the sounds and the followers beside the market's {#fx-against-market}

Status:  open
Decides: fx-against-market

The holder, 2026-12-24: "compare with the foremost DJ software on the
market ... snurra should exceed them in every metric." Compared from
their manuals as known, not run here: rekordbox 7 (Beat FX, Sound Color
FX, Release FX, Pad FX, the sampler and its sequencer, Stem FX, Groove
Circuit), Serato DJ Pro (iZotope FX units, the sampler, Stems FX),
Traktor Pro 4 (four FX units, group and single, Pattern Player, stem
and remix decks), Engine DJ (Touch FX, pad FX, sampler), VirtualDJ
(pads' pages, stems FX, sandbox) and Mixxx (effect chains, metaknob,
quick effect, sampler decks).

**Where snurra is ahead**: the followers -- bass, drums, synth pad,
guitar, organ and a voice composed to the deck heard most, its chords
and parts, filling together on a beat -- have no counterpart: Pattern
Player and Groove Circuit play back patterns somebody wrote, none
composes. The X-Y surface records the finger's motion and plays it
round in whole beats, which Engine's Touch FX and a DJM's X-Pad do not.
A live input is beat-tracked, named by ear and the decks synced to it
(SYNC DECKS), where Traktor's and rekordbox's inputs are only routed.
Effects by band (low, mid, high, as a DJM-900's beat FX) and per stem
are there; about as many kinds of effect as Traktor and more than
rekordbox's Beat FX.

**What they have that this area lacks**, the most asked-for first, each
with what it would cost:

1. ~~A sampler of one's own files~~ -- built 2026-12-25 (*sampler*,
   above): 64 slots, once, gated or looped, synced, to the master or
   the headphones, its key kept where *Key* says so.
2. ~~More than one effect a unit, chained~~ -- built 2026-12-25
   (*fx-chain*, above): three in a row, the unit's switch and mix over
   them; on a phone on the switch's menu since 2026-12-31.
3. ~~A step editor for a drum pattern~~ -- built 2026-12-25
   (*drum-steps*, above): sixteen steps a part on the drum follower,
   played as written, or played in on its pads.
4. ~~A one-knob colour effect a channel beside the filter~~ -- there
   since 2026-12-11 (sec 3f, *The channel's knob*: space, dub echo,
   noise, crush), which this list had missed; **sweep** and **pitch**
   added 2026-12-25, rekordbox's and a DJM-V10's last two, so the knob
   has every colour of both. Below.
5. ~~An effect's knobs saying their values~~ -- done 2026-12-25, below.
6. ~~Release FX~~ -- done 2026-12-25, below: at every turning off, not
   only from a pad, and the deck going on beneath.

**Built 2026-12-25**:

- **A knob says its value on its face** (`snurra_knob::set_shows_value`,
  `controls.h`): while pointed at, held, or for a second and a half
  after it moves, its value in place of its caption, and its caption lit
  while it stands away from its home -- the followers' rule (their words
  above their knobs, `follower_panel.h`), the lit colour one function for
  both (`snurra_lit_colour`), drawn on the face to 4.5 to 1. On the
  decks' effects (mix, tone, the last knob, the parts' and the drums'
  knobs) and the sound pads' (each setting, echo, repeats, level); a pad
  chosen shows its settings without flashing them as turned. The effect
  unit has a **reset**, as a follower's: its knobs, beats and parts back
  as made, offered only while one is turned; a finger's reset is a knob
  tapped twice, the phone's row having no room for one more button.
  The pads', chain's and reset's buttons are a box of their own beside
  the knobs', so a deck too narrow for both puts them on the next line:
  in one box, at 412 wide with two decks, the reset had 37 of its 44 px
  and the chain 29 of 45. Only where that line holds them whole: on one
  narrower still they stay beside the knobs, as in one box -- a phone's
  sections are measured by the panel as a desk's before it is a
  finger's, and with the buttons on a third line there they narrowed,
  wrapped and cut the phone's controls.
  Tested in `an_effects_knobs_say_their_values_and_reset` and in
  `the_panel_plays_its_pads_and_keeps_only_what_is_changed`.
- **Sweep and pitch on the channel's knob** (`snurra_fx::play_colour`,
  where the knob's colours are now played, out of the tile): sweep, a gate
  on each sixteenth cut shorter and deeper the farther left (open nine
  tenths of it near the middle, a tenth at the end, to silence from
  halfway), and a band pass climbing right from some 200 Hz to 10 kHz,
  faded in over the first third; pitch, the key moved a semitone a twelfth
  of the way, an octave at either end, the time kept, the whole sound
  shifted rather than mixed under it. Every colour passes the sound by bit
  for bit at the middle and within 2 % of it, and again once what it left
  ringing has ended. Tested offline in
  `the_channels_colour_knob_plays_each_colour_and_nothing_at_its_middle`:
  a room and an echo ring on after the sound, noise is heard over silence,
  crush makes a smooth tone twenty times rougher, the gate cuts a steady
  tone, the band pass takes 60 Hz away and passes 4 kHz, and 440 Hz at 0.8
  is ten semitones either way within 4 %.
- **Release FX at every turning off** (`snurra_fx::release`): a choice
  beside the effect, *rings* (as before, the default, kept nowhere) or
  *brake*, *spin*, *echo out*. Turned off, the effect's own sound -- what
  the unit added, kept frame by frame in a ring as long as its input's --
  is played out over the effect's beats (a beat at least, four at most)
  and stops on the grid's beat line that many after the one the press is
  on, an eighth of a beat late still counting as on it; the track goes on
  beneath untouched, and nothing of the effect is left ringing after. A
  brake lets the effect go on making its sound while it slows, read
  behind it slower and slower to a stop; a spin plays it backwards from
  the press, three times as fast and slowing, fading; an echo out plays
  its last beat again on each beat, 0.6 of the one before. Asked of a
  unit not heard, nothing. rekordbox's Release FX ends the deck's sound
  or an effect from a pad; here every switch-off can be one, and the
  pads' brake, spin and echo out still end the deck. On a phone the choice
  is on the switch's menu, held (#fx-chain): beside the effect it put the
  master's section a line over a 360 by 640 screen. Tested in
  `a_release_plays_the_effect_out_to_the_beat_line` at 90 to 128 BPM and
  one to four beats: its last sound within 6 ms before the beat line and
  none after, the sound untouched from there, a brake's pitch falling, an
  echo out's beats each fainter.
  The panel's choice is tested in
  `an_effect_turned_off_is_released_as_chosen`.

UI, measured on a virtual screen 2026-12-24: captions on knob faces
were white on the light grey face on a dark desktop, a word lit over a
turned knob and the overview's names were near invisible on a light
one, and the X-Y surface's grid vanished on a dark one -- fixed, below.
What stays for the holder: the area's buttons are capitalised three
ways ("FILL", "PARTS" and "SYNC DECKS"; "one", "reset", "preset",
"record"; "Usual", "Held"), and a follower is "bass follower" on its
switch, "bass" in the overview and "Bass" in the add menu.

**Words that read on either desktop, 2026-12-24**: a knob's caption is
drawn in the button text where that is half the scale of lightness off
the face the style draws, else in black or white, the face read from
the style's own drawing once a size and palette; a word too wide for the
face is set smaller until it fits. A turned knob's word is lit in the
highlight made darker on a light window and lighter on a dark one; the
overview's names of followers that are off, and a device's view's
words, are two parts text to one ground, not the disabled text; the
X-Y grid is the text at 18 per cent. The overview is drawn again when a follower is turned on or its level
moved, not only while a deck plays: the bass turned on by its own
switch was shown off. The drum pads' "vol" is "level", as everywhere
else. Tested in `a_knobs_caption_reads_on_its_face_and_fits_it`,
`a_followers_words_read_on_a_light_and_a_dark_desktop`,
`the_racks_overview_is_drawn_again_when_a_follower_is_turned_on` and
`the_touch_pads_eighths_show_on_a_dark_desktop`, each failing with its
fix taken out.

## 3l. Headroom kept by turning up what comes after snurra {#headroom}

Status:  settled 2026-12-18
Decides: headroom

**The holder, 2026-12-18:** "We also want headroom remote control so if
we run out of headroom we reduce main output and increase the amp volume
instead. Like on this machine the amp is controlled by a normal local alsa
mixer. But it could be hooked up in various other ways, regardless we take
into account the possibility of having multiple stages."

**What it does** (`headroom.h`): the stages after snurra, in the order the
sound goes through them -- a sound card's mixer, then an amplifier's
volume. Ten times a second it reads what went out, the limiter's work
added back (its own measure: the mixer's meter *takes* the master peak, so
a second reader would have robbed it). Above -1 dBFS it turns the first
stage with room up by whole steps, enough to bring the level to -4 dBFS
or as far as the stage may go, and snurra's output down by exactly that:
a trim on the master below the person's fader, which the fader never
shows. As loud in the room, the headroom back. The next stage takes over
when one is at its ceiling (6 dB above where the person left it, unless
told). Quiet for 20 s (below -10 dBFS), the last stage turned up comes 3
dB back down and snurra's output up as much.

- **Timed so the louder never comes first**: whichever is heard later
  goes first -- snurra's output is heard its output latency after it is
  set, a stage its own latency after, a motor-driven knob over its move
  time -- and snurra's own lowering 20 ms early. A stage that turned less
  than asked (read back where it can be) is followed: the trim takes back
  the difference. While a slow stage moves, the room is briefly quieter,
  never louder.
- **Given back** when the keeper ends, and what was turned up is written
  down (`headroom/raised/ID`) until it is: a run that crashed leaves it,
  and the next start turns that stage down first. An amplifier left up is
  the next program's surprise.
- **Off unless set**: in the dialog *Headroom...*, on the menu of the
  master's LIMIT button (right button, or a held finger) -- on or off, and
  the stages in order, an ALSA control picked from those the machine's
  cards have (read, never set) or a command, each with its ceiling. OK
  writes them and makes the keeper again, the old one giving back first.
  The stages scroll and the rest stays (2026-12-24): with three the dialog
  was taller than a phone, OK under its edge; the wheel goes to the page,
  not the numbers it passes (qtkit's wheel guard), and the sentence on top
  is qtkit's wrapping label, whole at any width
  (`the_dialogs_buttons_stay_on_a_phone_with_many_stages`). As written:

      [headroom]
      on=true
      stages\1\kind=alsa
      stages\1\card=NVidia
      stages\1\control=Master
      stages\1\ceiling_db=6
      stages\2\kind=command
      stages\2\up=technics-ir up {steps}
      stages\2\down=technics-ir down {steps}
      stages\2\step_db=1.5
      stages\2\move_s=0.5
      stages\size=2

  An ALSA control without dB of its own (technics-ir's slider is in per
  cent of the knob's travel) takes `db_per_percent`, and is refused
  without it. Optional: `trigger_db`, `aim_db`, `give_back_s`, an `id` per
  stage.
- On the ml350 the chain is snurra, softvol's *Master* (dB, at its top of
  0 dB, so no room), the Dell's line out, the amplifier: the amplifier is
  the stage with room, through technics-ir.
- **Tested with pretend stages only** (`test/headroom_test.cpp`): the
  ALSA stage has not turned a real control, since the one here is the
  holder's amplifier chain. Not yet: a measured dB per step for
  technics-ir's knob, which needs sound through the amplifier.

### A tune's genre, found from what was heard {#genre}

Status:  open 2026-12-31
Decides: genre

The holder, 2026-12-18: "we should try to find the genre very carefully
based on scanned properties"; "For genres we need to use a much richer set
than any of the databases out there have, most genres have subgenres for
example". `genre.h`: a taxonomy of families and their subgenres -- house
alone some 25 of them, techno, trance, breakbeat, drum and bass, UK
garage, dubstep and bass, hardcore, downtempo, ambient, electronica,
synth, disco, funk, soul, R&B, hip hop, reggae, jazz, blues, rock, pop,
folk, Latin, world -- each with the tempo, beat, voice and years it
usually has, and the spellings file tags use for it ("Minimal/tech house"
is Tech House; "House / Deep House" the more particular). A tune is weighed
against each -- a tempo read at half or twice allowed for, a wide range
saying less than a narrow one -- and named only as far as one stands
clearly above the next: a subgenre, or its family, or nothing. A file's own
tag is the strongest sign, and is never written over.

**Measured on the collection, 2026-12-18**, the tags held back
(`the_genres_of_files_named`): 6,623 of 10,714 tunes are tagged, in 228
spellings; 1,354 have both a tag it knows and a kept grid. From the grid
alone -- a tempo and the beat's clarity; syncopation comes as the scan
reads each again -- it named 2: **a tempo cannot tell house from techno,
disco or dance pop**, and its "likeliest" was a coin toss. So the grid
alone names nothing in the browser: what is heard is named by what was
taught (below), and what is said of a tune by Discogs (#genre-said). Its
own tagged tunes as examples, the other way thought of, were not used:
their tags are not to be gone by.

**By hand meanwhile** (the holder, 2026-12-18: "Genre can stay in the
browser, not filled in or manually filled in. But I want our detector to
eventually be good enough to replace manual inputs, as many of them are
simply wrong"; "My collections metadata is pretty much useless for these
purposes"). The list's right-click menu has *Genre*: the families and
their subgenres, *Other...*, and *Not by hand*; given, it is kept
beside the tune (`.snurra.json`, no stamp, as the cues are), shown over
the file's own tag with a tooltip saying so, and the file is not written.
So a file's tag is a weak sign, not the truth, and an evaluation against
tags measures agreement with them, nothing more. Folder names are no
better: where a folder's name and the tag both name one, the family
agrees 760 times of 2,108 -- a compilation "From a Funky House
Perspective" holds pop and funk. The holder: genre "needs all aspects of a
track to be weighed in, there are no shortcuts. It's a messy and big
deal."

**Taught as the year is** (the holder: "This should be similar difficulty
level as 'sounds like'-year"): the same 135 Bark-band numbers, which
AcousticBrainz's features give as `barkbands` mean, var, median, dmean
and dvar. The AcousticBrainz Genre dataset (MediaEval 2018, Zenodo
2553414, CC BY-NC-SA 4.0: Discogs, Last.fm and tagtraum labels with
subgenres; AllMusic's, for research only, left out) kept on the NAS at
`~/nas/snurra-data/acousticbrainz-genre` (the holder: "keep the data this
time"). First whether its sources can be authoritative at all (the
holder: "Need to check first"), by how they agree with each other.

**Whether the sources can be authoritative** (measured 2026-12-18, their
spellings evened out): none can alone. Pairs agree on the family 65 to 76
per cent of the time, all three 60; on the subgenre 33 to 55. Discogs
labels a release, not a recording. So a recording is taught by
agreement (`tool/genre_train.py`): the most particular entry two sources
name alike; where one source alone speaks, its entry at half the weight;
where they disagree, nothing. Rock is most of the dataset, so each entry's
examples weigh 1/sqrt of their number.

**Taught, 2026-12-19**: 1.77 million recordings' numbers read
(`tool/genre_features.py`, from the dataset's ten archives, 37 GB), 890,037
taught and the network judged on the 190,967 of the validation half, never
taught on: a family right 61% of the time when made to answer; **86% where
it stands 0.4 above the next family, which it does for 46% of them**; 93% at
0.6 (a third); the very subgenre 38% where there is one. 135 in, 128 hidden,
186 out, `src/genre_weights.inc`, 420 kB of source. snurra hears the genre in
the same pass and from the same numbers as the year (`snurra_hear_bands`),
and names a family only where it stands 0.4 above the next, a subgenre of it
where that holds over half the family. `the_heard_genres_of_files_named`
measures it against the collection's tags -- agreement with weak labels, not
rightness: **on 255 of the holder's tunes, 2026-12-19, it named 47 and agreed
with the tag for 33 (70%)**; the likeliest family, named or not, agreed for
36%. Its disagreements were mostly plain mistakes -- Techno as Reggae, R&B as
Rock, House as Trance -- and electronic music, most of the collection, is
what the dataset has least of. So it is **not shown as an answer**: the
Genre column keeps what was given by hand or the file's tag, and the heard
genre is only told in that cell's tooltip ("Sounds like ..., a guess").

Its own scan step since 2026-12-19: the year step keeps its 135 numbers
beside the year (`year.bands`), and the genre step makes the genre from
those and the beats' tempo, reading no sound -- so a network taught again
costs a pass over what is kept, not over every file. Measured the same day,
on 1,182 of the holder's tunes heard and kept (`--collection`): where the
family stands 0.4 above the next, 17% named, 57% agreeing with the tag;
weighing the rare entries more (`--rare 0.8`) moved that to 61% and cost
the validation half 4 points: the bands alone are what limits it. Nor is
it a fault in how snurra reads them: its tunes' frame-to-frame change sits
one spread above the dataset's mean, and so does the dataset's own House
(+0.9), Techno (+1.0) and Trance (+0.7).

**With the tempo**, the same night: the dataset's tempos (Essentia's
`rhythm.bpm`, `genre_features.py --bpm`) taught beside the bands, as the
octave's log and where the tempo falls within an octave -- alike for one
read at half or twice; in snurra the beats' tempo, the taught's mean where
there are no beats. The validation half hardly moved (86.3% right where it
stands 0.4 above the next, 47% named); the holder's 1,182 tunes did: the
likeliest family as the tag says 38% (33 without), and where it stands 0.4
above the next 22% named and 63% agreeing (17% and 57%). House as Trance,
the commonest disagreement, is what a tempo tells apart. A wider network
(256 hidden, 14 passes) learned the dataset closer and the holder's tunes
worse -- 58% agreeing where it stands 0.4 above, not 63 -- so 128 stays.
The dataset's ReplayGain, dynamic complexity, onset rate and danceability
(`genre_features.py --more`) gave a point at most and are not measured.

**The top genre first** (the holder, 2026-12-31: "Did you use discogs? We
should try to be more certain for top genres and then subgenres can be
slightly weaker. so we get the data and training sets to start heading in
the right direction."). Discogs was used, as one voice of three. Now the
network answers at three levels, each weaker than the one above, and is
taught at each what is known of it (`tool/genre_train.py`):

- **the wide kind**, as Discogs' top genres are: Electronic, Rock, Pop, Hip
  Hop, Soul and Funk, Folk and World, Jazz, Blues, Reggae, Latin,
  Classical, Soundtrack, Spoken (`WIDE_KINDS`, `genre.cpp`). Named from
  where that very kind was right nine times in ten on the validation half;
- **the family**, by the three sources' votes, one that says two split
  between them. Named from where families together were right nine times in
  ten too, but not each of them: rock and hip hop carry it, and House and
  Techno where named are right some 70 times in 100 (counted at a slightly
  lower margin);
- **the subgenre**, within its family, where it holds over half of it.

A recording Discogs calls only "electronic" was left out; now it teaches the
wide kind and no more. And **some labels had taught another genre**:
Discogs' "hardcore" under rock is punk, and 20,643 of its recordings were
said to be gabber's Hardcore; "lo-fi" under rock was hip hop, "dance" was
Dance Pop (tagtraum's house carries it), "trap" under hip hop was the
electronic one, "folk, world, & country" was all three (`LABELS`).

Measured on the validation half and on the holder's own kept scans (tunes
whose tag names a family, or only "electronic", "dance", "club"; weak
labels, so agreement), the network before and after, both against the mended
labels:

| | before | after |
|---|---|---|
| wide kind right when made to answer | 69.2% | 71.2% |
| the same, the mean over the kinds | 54.1% | 59.3% |
| wide kinds named at 90% right, one margin for all | 50.9% | 55.1% |
| family right when made to answer | 62.3% | 64.3% |
| the same, the mean over the families | 41.0% | 43.8% |
| families named at 90% right | 40.5% | 43.7% |
| family, told that it is electronic | 55.2% | 56.2% |
| subgenre, told its family | 56.2% | 68.9% |
| the holder's: wide kind as the tag, made to answer | 70.8% | 73.3% |
| the holder's: wide kind named, and as the tag | none | 59.5%, 87.4% |
| the holder's: family as the tag, made to answer | 41.4% | 43.6% |
| the holder's: family named, and as the tag | 24.2%, 70.1% | 26.6%, 71.1% |

Drawn again by whole albums, 200 times, the gains spread by 0.1 (the wide
kind and the family) and 0.3 (their means); by whole folders, the holder's by
0.7: +2.4 the wide kind, +2.2 the family. Not all are better: Breakbeat, UK
Garage, Electronica and Synth are told less often than before.

**Most of what the holder gets is the wide kind itself, not the teaching**:
the old network's, had it been asked, agreed with the tag nearly as often.
A deck and the list now have something to say of 69% of the holder's 10,663
tunes heard, where it was 22%: "Electronic" where no family stands out.
What comes in live (live_input.h) is named the same way: a family or a
genre of it, else its wide kind.

**The holder's figures above were read wrongly**: `--collection` split
"Drum & Bass" at its "&" and took it for Bass Music, and "R&B" for nothing.
Read as snurra reads a tag, the network before agreed for 70% where it stood
0.4 above the next, not 63. `--store` judges by a copy of the store's kept
scans, thousands of tunes and no sound read, and `--judge` a network already
taught.

The families were first asked to be right 85 times in 100: 42% of the
holder's tunes named, 63% as the tag, less certain than before; so 90.

The network is 256 and then 64 hidden now (512 and 64 since the strikes,
below), taught with a rate that falls to nothing over its ten passes: so
taught, the wider one is no longer worse on the holder's tunes. Tried and
not taken, all of it taught, 192 and 64 hidden where not said (a family
right when made to answer; the mean over families; a family of the holder's
right):

- Discogs' votes counted double: 64.1, 43.7, 43.7, against 64.0, 43.6, 43.7
  -- nothing;
- only what two agree on, with the family and the wide kind taught so:
  62.5, 46.3, 44.6 -- better to the rare, worse to the rest;
- the rare weighed up further (power 0.75): 61.9, 45.4, 44.5; with the
  agreed besides 60.0, 47.6, 43.9;
- the wide kind taught at three times the weight: 64.2, 43.1, 42.7;
- twenty passes for ten: 64.5, 44.6, 44.1;
- the old network taught again on the mended labels alone: 62.3, 41.7, 42.7.
  So most of the gain is the votes and the second layer (256 and 64), not
  the labels;
- a margin of its own for each family: House, Techno and most electronic
  families are never right nine times in ten among so much rock, and would
  never be said;
- the families' odds moved towards what the network hears over the whole
  collection, no tags used: it raised the old network's agreement on the
  holder's tunes and lowered this one's (60 to 57% of the half it is surest
  of, moved a quarter of the way), so it was luck;
- a family judged against the others of its wide kind only: no better on
  the holder's tunes at the same number named.

**Calibrated already**: what it says is 65% likely is right 75% of the time,
95% is 98 -- a little too modest throughout, so no temperature is applied;
the margins do it.

**How its beat is made** (2026-12-31). Until now it heard the bands and a
tempo, and a tempo does not say whether the kick is on every beat or a snare
on every other one. Essentia measured that for the dataset
(`beats_loudness_band_ratio`, `beats_loudness`): at each beat the twentieth
of a second from its loudest sample on, looked for a twentieth either side,
and how its energy lies over six bands. Taken from it, 28 numbers
(`genre_features.py --strikes`, `features/*.strikes` beside the rest on the
NAS): each band's share of a beat, its spread, how much it changes from one
beat to the next and how much that change turns about (twice it, where two
strikes take turns), and the same four of how strong the beats are.

**snurra measures the same** (`strikes.h`), at its own beats. Against
Essentia run on 404 of the holder's tunes: at one and the same beats each of
the 28 correlates by 0.998 or better (129 of them). The beats are what
differ: the two have one tempo for 87% of tunes and half or twice for 9, and
where the tempo is one, Essentia's stand on the hats, half a beat out, for a
third. Over all of it the 28 correlate from 0.61 to 0.96 (most by 0.8 to
0.9), and the genre comes out as well by snurra's as by Essentia's own (33%
of those tunes against 34, chosen alike from each family; the error 2).

It is **a step of its own** (`strikes`, in full only), after the beats: it
reads the sound once more, some 2.5 s of one processor for a tune of four
minutes with what is below, and nothing kept is thrown away for it. A tune
scanned before is named again at once by the new network without it, and
once more when it comes. One recording in three is taught without, so a
glance and what comes in live, which have none, are heard as well as before.
A part of a tune (#sound-parts) has its own strikes.

Judged on the validation half, the same recordings for all three, errors by
whole albums drawn again 200 times:

| | before | 384 hidden, no strikes | with them | without, by the same network |
|---|---|---|---|---|
| wide kind right when made to answer | 71.2% | 71.5% | 72.8% | 71.5% |
| the same, the mean over the kinds | 59.3% | 59.7% | 61.9% | 59.3% |
| wide kinds named at 90% right, one margin for all | 55.1% | 55.9% | 59.0% | 55.9% |
| family right when made to answer | 67.6% | 67.9% | 69.3% | 68.0% |
| the same, the mean over the families | 45.6% | 46.0% | 48.5% | 45.6% |
| families named at 90% right | 51.1% | 51.7% | 54.4% | 52.0% |
| subgenre, told its family | 68.1% | 68.4% | 69.4% | 68.6% |

The errors of the gains are 0.1, of the means 0.2. By family, before and
now: Breakbeat 5 to 15 (+-2), Drum and Bass 72 to 78 (1), House 57 to 61
(1), Trance 77 to 81 (1), Dubstep 53 to 57 (2), Electronica 22 to 27 (2),
Synth 36 to 37 (0.6), Soul 41 to 46 (1), Latin 28 to 34 (1), Reggae 67 to 71
(0.5). None is lost beyond its error; **UK Garage has not gained** (8 to 5,
+-3, of 120 recordings).

(The table under *The top genre first* has the family at 64.3% for what is
67.6 here: the tool as committed says 67.4 of that same network, on half of
them. What the earlier figures left out is not known; the holder's agree.)

**On the holder's own tunes the gain is smaller**: by their tags, made to
answer, the family 43.6 to 45.7% (+2.1, by whole folders +-0.5) and the wide
kind 73.3 to 74.0. Some 1.3 of it is the strikes: taught again twice without
them the family is 44.5 and 43.8, with them 45.2, 45.4 and 45.7. Breakbeat 7
to 18 of 72 tunes, House 68 to 72, UK Garage 22 to 21; Disco 23 to 13, of 98
tunes, which the dataset's own disco does not bear out. Named of its own
accord: a family for 30.1% (26.6), as the tag 70.0% (71.1); a wide kind for
61.7% (59.5), 87.3% as the tag (87.4).

It is taught on the graphics card since, with PyTorch (the separator's
Python has it): under ten minutes and 5 GB of it. By numpy on the loaded
machine a tenth of the recordings took 209 s a pass.

Tried besides: 256 hidden, a family right 68.9% with the strikes; none held
back while teaching, which cost the holder's tunes 4 points while three in
four of them lacked them; a number saying whether they are known, nothing.

**And how sharply it moves** (the same day), in the same pass: of each of
the 27 Bark bands, frame by frame, how much its change from one frame to the
next turns about, that turning's spread, and its loudest frame, each against
the band's mean; and how many things begin in a second, as Essentia's
OnsetRate counts them. 82 numbers (`genre_features.py --sharp`,
`features/*.sharp`), which need no beat, so the tunes with none found (18%
of the holder's tagged ones) have these. The year step has the same bands
and could have kept them, but hearing it anew costs a library hours, and the
strikes step was in no release yet: a library is read once for all of it.
Against Essentia's own extractor on 187 of the holder's tunes each of the 82
correlates by 0.998 or better but for the topmost band's (0.97 to 0.999),
and the onset rate is the same to a thousandth.

Judged as above, but **each the mean of three networks taught from other
beginnings**, as one network's rare families move by two points from the
next's; errors by albums:

| | strikes, 384 hidden | with how sharply, 512 | gain |
|---|---|---|---|
| wide kind right when made to answer | 72.7% | 73.6% | 1.0 +-0.05 |
| the same, the mean over the kinds | 61.9% | 63.3% | 1.5 +-0.1 |
| wide kinds named at 90% right, one margin for all | 58.8% | 60.9% | 2.1 +-0.2 |
| family right when made to answer | 69.2% | 70.3% | 1.1 +-0.06 |
| the same, the mean over the families | 48.5% | 49.7% | 1.2 +-0.15 |
| families named at 90% right | 54.2% | 56.5% | 2.3 +-0.15 |
| subgenre, told its family | 69.4% | 70.5% | 1.2 +-0.1 |

World gains 5 (+-0.8), Soundtrack 4 (0.5), Funk 4 (1.5), Ambient 3 (0.6),
Electronica 3 (0.8), Blues 2 (0.4); House, Techno, Breakbeat, Drum and Bass,
UK Garage and Dubstep nothing beyond the error, Trance loses 0.6 (0.45) and
Hardcore 2.7 (+-1.4, 1.5 between beginnings). With neither the strikes nor
these it is right as often as the network before was without strikes (67.8%
both); with these and no beat 69.1%.

On the holder's tagged tunes, five such networks against four: the family
45.4 to 45.7% (+-0.3), the mean over the families 35.9 to 36.8 (0.3), the
wide kind 74.2 to 74.6 (0.2). Soundtrack gains 8 (3), Disco 6 (2); Rock
loses 3.5 (1.6), back to where it was without the strikes. These are 21
families looked at together, so of the smaller moves some are chance. The
one in use, by itself, is no better there than the one it replaces: the
family 45.4% for 45.7 (+-0.55), the wide kind 74.5 for 74.0 (0.4); named of
its own accord, a family for 34.0% (30.1 before), as the tag 71.2% (70.0),
and a wide kind for 65.2% (61.7), 87.0% as the tag (87.3).

**The strikes did cost Disco there**, and it was no one network's chance:
24.5% of its 98 tunes told without the strikes, 15.6 with them (-9 +-3),
22.0 with how sharply it moves too. The dataset's disco moved the other way.

Tried: 384 hidden, 0.25 less of the family and of the mean 0.3, and the
glance's 0.2 below the network before; 256, 0.6 less; the strikes alone with
512, 0.2 more than with 384, so it is the numbers and not the width. Without
the onset rate a family right 0.15 less and, with no beat, 0.3; it stays,
since the pass is made anyway. Held back from one in five in place of one in
three, 0.2 more with everything known and 0.4 less with nothing (one network
each). All of it was chosen on the half it is judged on, by differences
larger than its errors.

What limits it still is the labels, whose sources agree on a family 65 to 76
times in 100, and how little electronic music there is among them.

**Judged, and taught, by Discogs' word on the holder's own tunes**
(2027-01-01). The holder: "existing tags on tracks are completely
unreliable". So agreement with them, every "the holder's" figure above, is
no measure, and is not one again: what is is the genre Discogs gives the
tunes it has on their artists' own releases (#genre-said), 4,838 of them
with their bands and strikes kept. Judged so, and by groups of artists left
out of the teaching, since a network that has heard an artist knows more
than its genres:

| artists left out | | before | taught on |
|---|---|---|---|
| a fifth, 828 tunes | family right, made to answer | 44.9% | 47.0% |
| | named | 27.9% | 35.9% |
| | right where named | 71.9% | 73.7% |
| another, 841 | family right, made to answer | 60.8% | 68.7% |
| | named | 42.6% | 55.9% |
| | right where named | 88.8% | 88.7% |

"Before" is the same teaching with the tunes left out of it, not the network
that was in use. How far apart the two fifths are is the artists' doing:
a few with many tunes sway a fifth of the collection.

Each tune counts as 40 of the dataset's recordings in the teaching
(`genre_train.py --store COPY.db --labels FOUND.jsonl --own 40`, and `--fold
K/5` to judge). At 10 and 150, on the first fifth, 33.0 and 33.3% were named,
74.0 and 75.7% of them right: it matters little within that. It costs the
dataset's own validation half 1.2 points of the family (70.1 to 68.9%
right): that half is mostly rock, and the collection mostly is not. The wide
kind hardly moves (74.0 to 75.1, 88.5 to 87.5% right).

**"House" is taken as weak evidence against garage, 2027-01-02.** The
holder: "many people don't know the genre and will have erroneously labeled
it as house even when its clear". The dataset says how often: of 1,145
recordings one of its sources calls UK garage, another calls 391 house. So
where a recording is said to be house and garage is what the network hears,
the lesson is believed by that much less (`genre_train.py --mistaken 0.34`):
what it gives garage counts, by 0.34, as an answer of house. Taught both
ways, each judged by a fifth of the artists it was not taught (three
fifths of the collection, 179 tunes Discogs calls garage and 1,029 it calls
house):

| | at its word | 0.34 |
|---|---|---|
| garage named garage | 52 | 65 |
| garage named house | 35 | 23 |
| garage named one of the two | 32 | 28 |
| called house, named garage | 11 | 25 |

Of every family, as many are right as before (within 1%), and some 1.5%
more of them named. The last line is a fault only where "house" is the
truth, which is the question; nothing here can part the two.

**And "House / UK Garage" is an answer.** Where the two together stand out
by the margin a family needs and neither does over the other, both are said,
the likelier first, in the place of "Electronic" or nothing: 75 to 90% of
those are one of the two by Discogs. A search for either finds it, and no
family is kept for it, as none was settled.

A genre kept is made again from the numbers kept beside it, no file read.

### What Discogs says of a tune {#genre-said}

Status:  settled 2027-01-01
Decides: genre-said

The holder, 2027-01-01: "existing tags on tracks are completely unreliable";
the source they name is Discogs. Its monthly dump of every release (CC0,
12 GB packed, 19.7 million of them) is read here, so that no name of a tune
leaves the host; asking its server tune by tune would tell it the
collection, and at 60 a minute. `tool/genre_discogs.py read` keeps of each
release what matching needs, and `match` finds each tune of the collection (`name` says again
which genre each is, after a change of the rules, without the dump):

- **by its artist, its title and its version**, from the file's name, its
  tags' artist and title, and its folder; a remix is another tune than what
  it was made from, and says so by who made it;
- **best on the artist's own release** ("own"): that very version, its
  length within 15 s where Discogs has one. Another version on the artist's
  own ("other"), and a compilation ("compiled"), whose genres are those of
  the whole record, are told apart and not shown;
- **each pressing once**: pressings of one record are counted as the one
  (its master), or a hit's forty pressings would outvote its first;
- **its genre is the style most of those releases have**, among equals the
  one its artist is mostly called; its wide kind where no style leads.
  "Hardcore" under rock is Hardcore Punk. **The family first** -- House,
  Techno, UK Garage, Drum n Bass, Trance -- then the style within it: House,
  Deep House and Tech House, said once each, lost to one Techno (47 tunes
  named clearly against most of their own styles, as many again at a tie);
- **garage is not outvoted by house.** The holder, 2027-01-01: garage is
  "notoriously similar to house at the speedgarage end, practically
  inseparable", and "many people don't know the genre and will have
  erroneously labeled it as house even when its clear". So UK garage said by
  a fifth is enough, and House alone is no evidence that it is not garage:
  nothing is to be judged or taught as if it were;
- **another family with a fifth of it leaves it "unsure"**, and is named in
  the field.
  Held against the tempo of the grids, which had no part in it: of those
  called drum and bass 156 of 180 run as it does (155 to 185, or half), and
  of the unsure ones 11 of 27. Between garage and house the tempo says
  nothing;
- **the first year of that version is kept too** (#sounds-like).

Of 10,714 tunes 5,616 are found on their artist's own release, 856 in
another version and 675 on compilations. Two faults of the first match:
a folder that bears the title stood in for an artist and found a band of
that name, and a version of another length passed as the same.

`snurra --import-genres FILE` takes what was found into the data folder
(`discogs.jsonl`; `discogs.h`), by path, and by the file's name where only
one tune has it. The Genre column shows, in this order: what a person gave
by hand, Discogs' word, the file's tag; its tooltip says whose word it is,
what else the releases are called, and when it was first released. Nothing
is written into a file.

**A source's word has a field of its own** (the holder, 2027-01-01: "Make a
special field called discogs-genre when we use auth sources, tag them as
such so we can compare with other sources later"). `discogs-genre` in the
`.snurra.json` beside each tune holds all it said -- the genre, every style
and its share, the first year, and whose release it was found on (`by`:
own, other, compiled), the `family` and what it is `unsure` of -- never mixed with `genre`, which is the person's.
Another source is another field of that form, its name before `-genre`. It
is written as the tunes are listed, goes where an import no longer tells of
the tune, and is read where nothing was imported, so the folder carries it
to another machine. In the browser it is a column, "Discogs genre", not
among the usual ones, and a search, `discogs-genre:house`; there the other
version's and the compilation's are shown too, and say so. The music files
are not written.

Rejected: showing "compiled" ones as the genre, a guess at a whole record's; the
network's own word in the column, which is wrong too often still (#genre).

### Where the year and the genre move within a track {#sound-parts}

Status:  settled 2026-12-24
Decides: sound-parts

The holder, 2026-12-23, after the key's parts (#bass-follower's *And the
scan finds where the key moves*): "we need the genre and sounds as year
also". A mix of many tunes, a track that changes character, has no one
year or genre. `snurra_hear_band_parts` (`year.cpp`) finds them in the
year step's one pass, as `key_parts_of` does the key:

- **A step of ten seconds, a window of seventy** (the three steps either
  side). Both networks were taught on whole tracks' numbers, so a window
  must hear a song and not one sound of it -- its break, its chorus; the
  live input, which can wait for nothing, hears its last thirty
  (#direct-input). Seventy is some 36 bars at 124 BPM, and the numbers over it are
  still those of a track: means, spreads, medians and changes, now of that
  stretch.
- **A part changes only where another is clearly else three steps
  running**: a year a decade from its part's mean so far (the network tells
  an old sound from a new one and not a year from the next; a steady made
  sound's windows stay within two or three), a family named -- 0.4 over the
  next -- other than its part's. A window naming no family is no sign
  either way.
- **Where a part begins is looked for again.** A window reaching across a
  change hears both sides blended, and a blend is not the average: a chord
  pad then a kick is heard as IDM between, and a pattern louder than what
  went before is heard from its first ten seconds in. So each change is
  placed, from a window's length before where it was seen to half one
  after, where the thirty seconds before sound most like the part before
  and the thirty after most like the part after.
- **A part is at least eighty seconds**, longer than a window, so a blend
  cannot stand as a part of its own; a shorter one is the one before's,
  the first the next's. A track needs 160 seconds to have parts at all.
- **Each part is heard again over all of it**, and neighbours a decade
  apart no more are one: the value kept is the part's own, not its
  windows'.

The genre's parts are named by the genre step, from the numbers the year
step keeps for each (`year.genre_parts`), what is struck on the beats of
each (`strikes.parts`, #genre) and the beats' tempo, which is the
whole track's -- a mix's parts have their own, which the grid does not
know; a part named as the one before it is that one's. Kept in the scan:
`year.parts`, each `[from s, year, spread]`, and `genre.parts`, each its
genre, family, likeliest, sure and `from`; none where it is one
throughout, and a glance finds none. **`year` full version 3 (quick stays
2) and `genre` version 3, so every tune is scanned again**, as the holder
chose for the key ("of course we rescan for any additional benefit").
The genre's versions 4 and 5 (#genre) name the parts anew from the numbers
kept, and find no new ones: where they begin is the year step's.
Shown: the list keeps the whole's in its column, and its tooltip says the
parts ("Within it: 1975 from 0:00, 2005 from 3:12"); a deck's beat label's
tooltip says the year and the genre where it plays ("Sounds like music of
2005 here"), changed as it crosses into another part
(`snurra_sound_parts`, read with the grid).

Tested on made sound, as the networks hear it: two minutes of a muffled
swish then two of a bare kick, 1987 and 2012 by the year's network of
2027-01-01, have two parts from about 120 s, the genre Techno from there;
four minutes of a drum pattern under chords have none
(`where_the_year_and_genre_move_within_a_track_are_found`). Chords through
a radio's band, the old sound until then, are 2007 to that network: made
sound says little, and real tunes are what it is judged by. `where_the_year_and_genre_move_the_scan_keeps_their_parts`
holds the scan to what is heard and the genre step's naming;
`a_tile_says_the_year_and_genre_of_the_part_it_plays` the deck. On real
tunes and mixes, `the_sound_parts_of_files_named` with
`$SNURRA_SOUND_PARTS_FILES`, a list of paths. **Measured 2026-12-24** on
13 of the holder's tunes, three to eight minutes, and two mixes of one and
one and a half hours: one tune has parts of the year (1986, then 1998 from
210 s); one the genre's (Trance, a stretch of no one family from 130 s,
Trance again from 320 s); three more had windows naming a family where
their parts, heard whole by the bands alone, name none either side -- the
genre step, naming them with the tempo too, makes one of such. Of the mixes, neither year moves -- 1995
and 2004 throughout, every window within a decade -- and the longer one's
genre is no one family throughout; the other's is Reggae twice for 150 s
and no one family between, a confusion the whole-track genre already makes
(Techno as Reggae, above). So the parts are as good as what they are heard
by: the year's decades and the genre's margin, which named a family
for a fifth of the holder's tunes then, find little in a mix of one kind of
music. What would find more is a better genre network (#genre's next
steps), not other windows.

### A tune's energy, 1 to 10 {#energy}

Status:  settled 2026-12-25
Decides: energy-measure

The last of the browser's ten against the foremost DJ programs
(#browser-beside-others, 8): Mixed In Key's Energy Level, which DJs
carry into rekordbox, Serato and Engine through its comments and
colours, and which the related tunes stood in for with catchiness until
now. `energy.h`, a scan step `energy` (#scans) made of what the full
scan has heard already -- **no sound read again** -- kept in the store
and beside the tune as every value is, version 1.

**What the others measure.** Mixed In Key: a 1 to 10 scale, lower
relaxed and higher intense, "how danceable" in its own guides; its
pages say brighter hats and percussion, sharper synths, a more intense
arrangement and the frequency content raise it, and a 2014 review that
it listens for hat patterns and the white noise of build-ups. It is
patented (US 8,865,993, "Musical composition processing system for
processing musical composition for energy level", Vorobyev and Douglas,
2014); the claims were not read, and the weighing is not published
anywhere found (looked up 2026-12-25). From memory, not re-read: the
Echo Nest's and Spotify's "energy", 0 to 1, "a perceptual measure of
intensity and activity ... fast, loud, and noisy", from dynamic range,
perceived loudness, timbre, onset rate and general entropy; and the
research on music heard as arousing -- Schubert (2004), Gabrielsson and
Lindstroem's review, Eerola, Lartillot and Toiviainen (ISMIR 2009),
whose three dimensions have "energy arousal" as one -- which ranks
loudness first, then tempo and the rate of events, then a bright timbre.
Engine DJ's and rekordbox's own energy were not looked up; what this
replaces is Mixed In Key's number in their comments.

**The measure**, five parts each 0 to 1 and weighed in that order:

- **loud** 0.30: the hearing's integrated LUFS, -20 to -6.
- **busy** 0.20: how much the 27 Bark bands change from one 23 ms frame
  to the next against their own mean, weighed by each band's share --
  the year step's bands (#sounds-like), their fourth number, kept since
  year version 2. The onset rate's stand-in, and the hats Mixed In Key
  listens for.
- **pace** 0.20: the tempo, 70 to 140 BPM, times the beat's clarity
  (the repeats' pulse, 4 to 14): an ambient piece whose detector still
  says 120 has none.
- **strike** 0.15: the same change below 200 Hz, by how much lies there
  -- a kick on a full bass, where a pad's held bass has none.
- **bright** 0.15: the share above 2.7 kHz, as a logarithm, -5 to -1.5:
  hats, cymbals, noise.

The level is 1 plus nine times their sum, rounded. **Each range is the
holder's tunes', about the tenth to the ninetieth of a hundred, widened
a little** -- so a tune at the top of every part is 10 and at the bottom
of each 1. The weights are the research's ranking put in numbers, not
fitted: there are no ratings of the holder's tunes to fit them to.
**Where the sound moves** (the year step's genre parts, #sound-parts),
each part is weighed by its own bands with the whole's loudness and
tempo, kept as `parts`, each [from s, level], one the same as the one
before it that one's, and none where all is one. At a glance (#scans)
it is made from the glance's bands and loudness, dimmed as every guess.

**Rejected:** catchiness, which stood in for it and measures something
else (#catchiness); the loudness's spread over time (EBU's loudness
range or the short-term distribution) and an onset count from the beat
detector, which would need the hearing step to keep more -- a new
version of loudness and beats, every tune heard again -- where this
needs nothing heard again; a model taught on listeners' arousal ratings
(DEAM, MediaEval's 1,802 excerpts) or AcousticBrainz's mood classifiers,
which would be measured rather than ranked but need their audio and
features remade here -- the next step if the scale is found wrong; the
genre's usual energy, which would be the genre's guess twice; a
spectral centroid in Hz, which says what the high share says.

**Where it is used.** An Energy column, hidden until asked for (#library-tag-columns),
its tooltip the parts and where it moves; searched and kept as smart
playlists by `energy:>=7`, `energy:5-8` (#browser-search,
#smart-playlists); in the related tunes, the energy apart in place of
the catchiness apart, the catchiness still where either's energy is not
known (#related-pane); and in the rekordbox file written for other
programs, "Energy 7" first in the comments, as Mixed In Key writes it
there (`scan_export.h`, #scans). "Find tempos" counts a tune without one as not
done.

**Judged on made music** (`a_quiet_pad_has_little_energy_and_a_full_beat_much`):
a quiet held chord is 1; a soft kick and snare at 90 BPM over it at a
middling level between; a full four-to-the-floor at 128 -- kick, bass
between, clap, sixteenth hats, an open hat, a chord stabbed on the
eighths -- 7 or more. And `where_the_energy_moves_the_scan_keeps_its_parts`:
the pad's bands then the beat's are two parts, low then high.
**On the holder's music, 2026-12-25** (`the_energy_of_files_named`, 99
tunes, 90 drawn at random from the collection and nine named, read only,
the cache in scratch): levels 1 to 10 were 0, 1, 2, 8, 14, 39, 31, 4, 0,
0 -- a dance collection, its middle 6. The calm end: Caldera's
"Reflections of Don Quixote" (1979) 2, the Lou Stein Trio (Easy Tempo)
3, Eelke Kleijn's "Harpy" 3, a LocoRoco jingle 4, Bob Marley's "It's
Alright" 4. The top: Nazca Nine's "Anglo Saxon 99" 8, three of the
Balkan Club Nights 8, Infected Mushroom's "Yahel remix", Junkie XL's
"Billy Club", Gesaffelstein's "Nameless", Terranova's "Labrador" and
Mark Knight's "All 4 Love" 7. Two DJ sets, Richie Hawtin's Boiler Room
and Tita Lau's, each found two parts a level apart. **What it gets
wrong:** an old master is quieter, so Bob Marley's and the Prodigy's
1992 "Hyperspeed" (6) stand lower than they feel; Camo and Krooked's
"Climax", drum and bass at 175, is 6 -- its reese bass held under the
break reads as little change. Loudness is a third of the number, as in
the research; whether to take the mastering era out of it is the
holder's to say.

### Where a desktop's crashed, written down {#crash-trace}

Status:  settled 2027-01-01

The holder, 2027-01-01, of 0.62: "snurra crashes when file browsing now".
The kernel's line was all there was -- a general protection fault in
libc's `strcmp`, on the main thread, 18 s after the decks were opened from a
playing film -- as no core is dumped on a desktop and the program said
nothing. So `app/crash_trace.cpp` writes the signal, version, thread and
frames to stderr, which a desktop keeps in `~/.xsession-errors`, and lets the
program end as it would have. An offset there becomes a line by

    addr2line -Cfipe .../.build-id/XX/YYYY.debug 0xOFFSET

with the `.debug` of `snurra-dbgsym_VERSION`.

**The cause of that crash is not found.** Made to browse under folders at
random on the holder's own list and settings (copies), with the film on the
decks and a virtual screen: 0.62 in 81 starts of 25 s, and a build that
checks its memory through 608 acts, without it. What that did not have was
the NVIDIA driver's OpenGL. Found beside it:

- **A sort that lost a tune read folders no longer there**
  (`library_folders_model::relayout()`), and crashed; fixed, by the path of
  names. No way to it from the window was found, as every filtering holds
  the list, so it is not claimed to be theirs.
- **The X server gone** (a logout), Qt calls `exit()` with the film's
  reader and the scanner still running, and they crashed in what the exit
  had taken down. Now ended at once, and said (2027-01-02,
  `snurra_end_at_once_on_exit()`): an object of the main thread's own,
  which `exit()` destroys before any static one, whichever library called
  it. Rejected: knowing Qt's message for it, as Xlib has another.
- **A whole MP3 told "its sound ends at 10.9 s where its header says
  198.7 s"**: its end was come to by bytes, where an MP3 does not know its
  time and FFmpeg counts on from the start. So retagged it did not match the
  stems beside it. Fixed: come to by time (`real_length()`), and a length
  written down wrong before is put right from the stems themselves.

### What a phone's app was doing, written down {#hang-watch}

Status:  settled 2026-12-19

The holder, 2026-12-19, of 0.43 on the Fold3: "snurra is hanging on the
phone", "can't you see what it's doing?" Nobody could: debugging is off
there, and Android shows one app nothing of another. So the Android player
writes into Download/, which can be fetched:

- `snurra-hangs.txt` (`app/hang_watch.cpp`): the event loop not come round
  for four seconds, the frames its thread stands in, as library and offset,
  and the last 60 lines logged; again at 20 and 60 s; and when it went on.
  Not where the watch's own thread did not run either: the Fold3 had seven
  "hangs" from 2026-12-30 to 2027-01-01, up to 55 minutes, each the idle
  event loop of an app Android had frozen behind another.
- `snurra-exits.txt` and a `.trace` each (`app/hang_watch.cpp`, by qtkit's
  `qtkit_ends_since()` since qtkit 8d2bed8): how the app ended before, as
  Android 11 and later keep it and tell the app alone, with a hang's trace
  as text and a crash's as a tombstone. At the next start, into the log too.

- `snurra-crashes.txt` (`snurra_crashes.java`): what a crash in Java said,
  which Android's record leaves out.

Nothing is sent. **Within the hour they had found both faults** (0.43-004):

- **The hang: closing waited for a reader that did not stop.** The thread
  that looks for new files asked the rights of every file of a folder at once,
  stopping only between folders: thousands of photos, on a phone's storage.
  Opened again meanwhile, the app met the one still closing. Made again here
  with 20,000 files and a millisecond each: 23.5 s to close, and now at once.
- **The crash: a button of the notification left behind**, pressed with the
  program gone, starts the service alone, and that called into a library not
  loaded; Android tries once more, so it crashed twice. The notification goes
  with the program now, and a service alone ends itself.
- Beside them: **a thread's id is used again once it has ended**, so a new
  thread found a dead one's database connection, 99 times of 100 in the test;
  each has a number of its own now, closed as it ends. And Qt on Android can
  neither fold case nor count in sorting, so it sorts by `name_order.h`.
- Still slow there: 11,767 tunes take 12 s to be listed at a start.

**Nothing is scanned unasked on a phone** ("I did not tell it to scan
anything."): neither what is in sight nor what is put on a deck, unless
turned on under "Scanned ahead" (`snurra_scanner::quick_on`). A deck still
hears its own tune's beat. **A narrow list goes by name**: by folder, its
column hidden there, it looked to be in no order. **No playlist is a tune**:
Android's Qt files .m3u under audio, and 96 stood in the holder's list.

### Behind, at rest {#behind}

Status:  settled 2026-12-28
Decides: behind

**Android ended snurra for the processor it took out of sight** -- twenty
times on the Fold3 from 2026-12-19, `snurra-exits.txt` saying `excessive
cpu 70150 during 300108 ... limit=10`: importance 400, cached, nothing
playing, 4 to 25 % of a core over five minutes against Android's 10 %, and
later 2. The manifest's `android.app.background_running` keeps Qt's event
loop going behind (for a train's next tune), so every timer went on.

Measured on the emulator (API 34, x86_64, 4 cores; 30 tunes; per thread
from `/proc`, the GUI thread by simpleperf), 0.52 as it was:

| state | processor | where |
|---|---|---|
| behind, nothing loaded | 7.4 % of a core | GUI thread 4.6: each deck head's 100 ms tick read the play icon from its resource and made a QSettings for the sync word (42 % of the thread), now_playing's tile search four times a second (17 %); the AAudio callback rendering silence 1.7; a follower's 30 ms wake 0.8; the output's watcher 0.2 |
| behind, scanning ahead | 64 % | the scan threads |
| behind, a tune loaded, paused | +2.8 % | its reader looking for room every 4 ms |
| in front, nothing loaded | 18.8 % | the GUI thread, the same ticks |

**Now behind with nothing playing it rests** (`app_state.h`): five seconds
after Android says Hidden or Suspended with no tile playing, no set being
mixed, no input listened to, no recording made (`snurra_dj::at_work`; the
last two said here and not in the code until 2026-12-31, so a phone rating a
room through its microphone was put to rest) and nothing heard going out for two
seconds, the windows' repeating timers are stopped (single shots and what is
not a window's -- the hang watch's beat -- left), the scanner is paused (a
tune halfway given up and put back first in its lane, its finished steps
kept), and the AAudio stream paused. In front again, or something playing
-- the notification's play, a controller -- all of it goes on within half a
second, the timers it stopped started again. Each is said, in
`snurra.app_state` and `snurra.scanner`. Rejected: stopping each timer by
name, twenty-odd in a dozen files, which the next one added would miss.

**Behind but playing it does not rest**, the scans included: Android keeps
snurra then as a foreground media service (`fg-service`, importance 125),
which it does not end for its processor. Measured: scanning on behind a
playing deck; paused from the notification it rested five seconds later,
played again it woke.

**A desktop never rests**: only Android's state is followed
(`snurra_follow_app_state`); a window minimised, or without the focus
(Inactive, all X11 says), goes on scanning as before.

**The panels' windows stay while another program is in front** (holder,
2026-12-31: "Why do the windows close when snurra isn't active? ...
everything that isn't purely visual shouldn't pause in the background. That
includes the catchiness rating system"). RATE, FOLLOWERS, SOUNDS, INPUT,
X-Y FX, the drum steps and the player's master were `Qt::Tool` windows,
which X11 calls utility windows, and TDE's window manager, as KDE's, takes
those of a program down while another is active
(`HideUtilityWindowsForInactive`, on by default). They are dialogs now
(`SNURRA_PANEL_WINDOW`, in_window.h), over their player as before. Seen
under twin in Xvfb with that setting: of 0.55 all were unmapped at the
other window's first click, now none. What stops when a panel is not shown
only draws; the rating, the followers' lead, the sounds' beat and the
input are told by timers and threads that do not ask what is shown.

Beside it, what was waste in front too: the deck head keeps its icon and the
sync word read once a second, and empties a label only where it is not
empty -- `QLabel::clear()` draws again, so an empty deck's head had the
whole window drawn and sent to the screen ten times a second, which on
Android is the whole window uploaded; a follower with nothing to follow
waits to be told instead of waking every 30 ms. **A deck's reader still
looks for room every 4 ms, except at rest**, where nothing can take its
blocks and it waits to be woken by a seek, playing or stems: looking every
20 ms instead made a render faster than heard -- a test's second of audio,
a train's next deck at its crossing -- wait 20 ms per refill, and a
train's next deck failed to play 5 times in 12 on the NAS, where master
passed (2026-12-28). The callback frees the blocks and may wake no one.

| after | processor |
|---|---|
| behind, nothing loaded | 0.31 % |
| behind, scanning ahead | 0.37 % (paused, 13 tunes waiting) |
| behind, a tune loaded, paused | 0.33 % (its reader 0.05) |
| in front, nothing loaded | 4.8 % (the GUI thread 3.0, the output 1.6) |

Tested by `behind_with_nothing_playing_it_rests` (scan_test), through the
seam `snurra_app_state_changed` the real signal calls: a library's timers
stop and start again, a tune halfway in full is given up and scanned after,
something playing keeps it awake, Inactive never rests, and the process
takes 0.03 s of processor in three seconds at rest. With the scanner's
threads not pausing it took 0.47 s and failed; with the timers left, the
library's three ran on and it failed.

**The hang of 0.49 (2026-12-24, 4 to 60 s) is Qt's**: the GUI thread in
`QEGLPlatformContext::swapBuffers` waiting for a surface Android had taken
away, under `QGuiApplication::applicationStateChanged` -> the Android
plugin's own flush of window events -> an expose -> a repaint. No frame of
snurra's is in it. Resting stops snurra's own drawing behind (the
`makeCurrent(): no EGLSurface` lines before it were timers repainting out of
sight), but the expose is Qt's, sent as the state changes; what runs on
that signal here only stops timers and draws nothing. Not chased further.

### In front, still {#front-still}

Status:  settled 2026-12-28
Decides: front-still

**A display's timer runs only while its source moves.** In front with
nothing loaded, nothing playing and no scan, the decks' view still woke
some 240 times a second: about twenty repeating timers -- the waveforms'
16 ms, the mixer's 33 and 100 ms, the pads', lyrics' and followers' 50 ms,
each deck's head and tempo slider (100 ms), the controller's lights, the
voice panel, the record button, the media session's tile search (250 ms,
a `findChildren` over the window, the most of the GUI thread's time), the
view's matches, lit buttons and beat (150 to 500 ms), the library's
glances -- each looking at what had not moved: 2400 timer events in ten
seconds, counted by an event filter on the application. On the desktop
the search field's cursor also had the window drawn twice a second. And
the output rendered silence for nobody: AAudio's callback, the
`AudioTrack` thread, 250 times a second.

Measured on the emulator (API 34, x86_64, 4 cores, per thread from `/proc`
over 60 s; the host at a load of 100 to 170, so a figure is good to a
factor, not a decimal) and on the desktop (offscreen, `SNURRA_OUTPUT=null`,
60 s):

| state | before | after |
|---|---|---|
| emulator, in front, nothing loaded | 3.1 to 3.3 % (GUI thread 1.8 to 2.2, AudioTrack 1.0, the output's watcher 0.1 to 0.2); 4.8 % measured earlier the same day | 0.03 % (the GUI thread); 0.27 % before the library's look for new files followed too, when simpleperf took 183 samples of the GUI thread in 30 s, against 3463 in 20 s before |
| emulator, two decks loaded, paused | 7.5 % (GUI 2.8, the readers 1.5 and 1.4, AudioTrack 1.5) | 3.8 to 5.7 % (GUI 0.06 to 0.08; the readers 1.0 to 2.0 each and AudioTrack 1.6 to 1.9, which this leaves as they were: below) |
| emulator, one deck playing | 16.5 % (GUI 9.5) | 14.7 to 15.2 % (GUI 8.8 to 9.9): everything moves, as it should |
| desktop, nothing loaded | 1.93 to 1.98 % (GUI 1.35 to 1.43, the null output's thread 0.53 to 0.57) | 0.00 to 0.02 % |

**`snurra_motion` (motion.h)** says whether anything moves: a tile playing,
held by a hand, being read (opened, its waveform, beats, parts, stems) or
yet to say it failed; a set mixed, a tune previewed, the input listened to,
stems being made, a recording going, the library being read, a person's
voice reading a follower's words; sound heard going out in the last two
seconds. Still 1.5 s after the last of those and the last wake, the display
timers that follow it are stopped; a key, a press, a touch, a wheel, a
window resized, a controller's message, a tile made, played, sought, its
tempo set or its stems begun wakes them, and each says so in
`snurra.motion`. A followed timer its owner starts while still -- a strip
shown, a preview begun -- wakes it too, so a display begun some way not
foreseen never runs alone. Each timer is named where it is made (`follow`);
a timer that does a job -- a hand-over's, a learning's, the listeners' taps
-- runs as its owner says. What a display says must be drawn when it
changes, not at a tick: a phone turned put a deck's time in its other form
only at the next tick, and held the deck wider than its section until then
(`place_position`, found by
`a_phones_decks_fit_and_show_a_section_at_a_time`); and a paused player's
tracks, analysed one by one, had each grid noted for the next tick, which
a still window never gave (`a_players_tracks_are_analysed_in_its_tile`,
on the NAS): it is taken as it comes now.

Rejected: stopping every window's repeating timer, as behind does
(`#behind`) -- in front a hand-over or a controller's learning is under
way while nothing plays, and a timer stopped mid-job breaks it; and
asking what moves on a timer of its own while still, which is the cost
being removed. `an_idle_window_runs_no_timer_and_draws_nothing` is the
guard against the next timer added: it fails on any repeating timer that
runs in a still window.

**The text cursor stands after ten seconds with no key or press**, as
GTK's `gtk-cursor-blink-timeout`, and blinks again at the next.

**An engine with nothing in it to sound holds its output** (engine.h,
`empty`): no deck, generator, recording or tap, nothing leaving, and
nothing heard for two seconds -- a fade's or an echo's tail dies first.
A deck is added as a tune is loaded, long before it plays, so playing
waits for nothing; a preview's deck is added as it plays, and waits for
AAudio's start, a few tens of milliseconds. AAudio's stream is paused as
behind, the null output's thread sleeps, a capture never rests; ALSA and
Qt's sink are as they were -- a desktop's card is not opened here to try
it. A generator once made -- the pads', a follower's -- keeps the output
going, as before; so the voice panel no longer makes its follower to draw
its bar, which its first tick did, nothing switched on, and with it a
sound in the engine that kept the output going with nothing loaded.

**Left as they were, on purpose**: the estate's look at the network every
60 s, which nothing else tells of; on Android the hang watch's beat every
500 ms, which is how a hang is seen. The library's look for new files
every 15 s follows motion: a file come in while nothing moves is listed
at the next touch, looked for then if the last look is a tick old. The
marks another process makes are watched by the system (QFileSystemWatcher,
the file and its folder, QSettings writing a new one) where they were
looked at every two seconds.

**A stopped deck's reader looks ten times a second**, 2027-01-02, where
each looked every 4 ms (#behind, d655c1c), 230 wakes a second a deck on the
desktop. The callback, which frees a seek's stale blocks and gives what a
hand on a stopped deck scratches through, may wake no one; so it looks
quickly for 50 looks after a block read or a seek, and only then a tenth of
a second at a time, woken at once by a seek, playing or stems. Two seconds
are read ahead, more than a hand takes in a tenth. Tested in
`a_stopped_decks_reader_rests_and_misses_nothing` (202 looks a second with
the rest taken out). Still: the output renders the stopped decks' silence.

Tested by `an_idle_window_runs_no_timer_and_draws_nothing` (a still
window of decks, offscreen: no repeating timer and nothing drawn for 2 s;
a tune loaded draws and runs them, played without a hand on the window
its waveforms are drawn, stopped it is still again, a press wakes it) and
`an_engine_with_nothing_to_sound_holds_its_output`. With the waveforms'
timer not following, the first failed (118 timer events in 2 s, all
`16 ms under snurra_deck_waves`); with the hold taken out, the second.

### Played on, cut to, synced and paused {#onward}

Status:  settled 2026-12-20
Decides: onward

The holder's list of 2026-12-19, as built (`test/onward_test.cpp`):

- **A folder in order, and on into the next** (`sound_ends.h`,
  `in_next_folder`): a folder's own files, then the folders in it, then the
  one after it. A deck with "continuous" on does so past the last of what
  the browser lists where that is the whole of the tune's folder; a search,
  a playlist and a list of many folders are what was asked for and end where
  they end. The player has "Play on through the folder" in its menu, off
  unless chosen and kept (`player/play_on`), and `snurra FOLDER` plays one
  through; > goes to the next at once, and what has been played leaves the
  window. Never further than the music folder, or for a file outside it its
  own folder: what is beside a file in Downloads is nobody's next album.
- **A file dropped on a deck that plays** is cut to (`cut_to`, `set_cut`):
  its beats found, at a glance where not known, its tempo matched, and the
  one playing ended to the frame where its next part begins, or on a fourth
  bar's line, the new one's first beat straight after. By the engine, as
  continuous play joins. Another drop, or a tune loaded, takes its place;
  stopped meanwhile, the deck is simply loaded. Put on with "load" it is
  still loaded at once: that is how a deck is taken over on purpose.
  **A set dropped** is opened as "load" opens it, at once (2026-12-24): no
  tune to cut to, it went to the cut's search for a next part, which said
  it could not be played (`a_set_dropped_on_a_playing_deck_opens_as_loaded`).
  **A window's tile dropped** is asked of its window over the wire, and a
  deck view not on it refuses the drag rather than take it and ask nothing
  (`a_tile_dragged_to_decks_off_the_wire_is_refused`). **Refused, the
  tile stays where it was** (2026-12-24): the drag ended with nothing
  taking it, which the window took for one let go over nothing and tore
  the tile out into a window of its own at the pointer, on the decks.
  Over a widget of its process, or a peer's window or deck view it has
  heard of, it stays; over nothing, or another program's window, it is
  pulled out as before (`drag_tears_out`,
  `a_tiles_drag_refused_over_the_decks_leaves_it_where_it_was`). Taken, it replaces
  what the deck plays at once (`take`), not by the cut: left open, as a
  tile comes playing from where it was and a cut would hold it unheard
  until the bar.
- **Sync plays** a deck that stands, from where it is, when its place in the
  beat is the other's. A right-click chooses the tempo alone or the place
  alone, one choice for every deck, on the buttons, kept (`decks/sync`).
  Nothing limits how far the tempo moves, nor Auto DJ's: the nearest of a
  tempo, its half and its double is never more than 41 % off.
- **Space** pauses every deck, or the mix, at one moment, and plays them
  again in step. A recording going waits, taking up with the next sound, so
  its file has no gap (`snurra_recording::hold`). In a field it is typed; on
  a button come to by Tab it presses that.
- **Tone matching**, "tone", a switch a deck (`tone.h`, `decks/tone_N`): bass,
  middle and treble, split as the EQ is, heard in sixteen places through
  each tune with the quiet ones left out; the deck's brought to the one that
  plays, at most 6 dB, under its EQ and not shown on it. Set while the deck
  is not heard, and then left: a change under the ear is the hand's. How
  loud a tune is stays the loudness match's. On a phone, whose decks have no
  room for the button, it is in the menu of "continuous", held.
- **A host's list told again touches only what changed** (2026-12-31):
  the estate and a program embedding snurra tell their whole list as each
  thing comes (`set_entries`). Every row was taken out and put back, its
  kept scans read from the disk again on the drawing thread, and the row
  chosen lost. What is as it was now stands. The phone's browser under a
  finger with a tune arriving every 120 ms, load 60 to 80: not through in
  200 s and 72 s of processor time, then whole in 115 s and 19
  (`a_hosts_list_told_again_touches_only_what_changed`).
- **A playlist is made in the browser**: "crates" until now, and not found by
  the holder, who asked for one. Named "Playlists", in the order given, a new
  one made empty, tunes dragged to a place in it, Alt+Up and Alt+Down.
  **What a drop puts in one** (2026-12-24): files of sound and video, as
  it lists only those; a link from a browser and a set are left out, and a
  drag of a link alone is refused as it comes over -- taken, a link was
  written as a path under the folder snurra ran in, `.../https:/www...`,
  and never listed (Xvfb; `a_link_dropped_on_a_playlist_is_refused`).
- **A drop of files is a copy** (2026-12-24), on a deck and a playlist:
  answered "copied" whatever the giver offers, since under XDND a giver
  answered "moved" deletes what it gave, and a file manager offers a move
  with Shift. Both took the proposed action, and a drag offering copy or
  move came back a move in Xvfb
  (`a_file_dropped_on_a_deck_or_playlist_is_copied_not_moved`). A tile's
  drag stays a move, as a window's drag of it asks. The
  player window and its tiles since the same day
  (`a_file_dropped_on_a_player_window_is_copied_not_moved`), the sampler's
  slots since 2026-12-31: every place that takes files answers "copied".
- **A loading bar** along the foot of what is still being made ready:
  the list's over its first pixels, a deck's under its waveforms
  (`snurra_tile::loading`: opening, stems made, waveform, beats; a stem's
  lane while it is read), and the list's for its tunes read, the scans asked
  for and Identify (`show_loading`). It is worked out from what is there
  each time rather than set and cleared, so no way of ending leaves one
  standing. The lyrics strip, the followers and LRCLIB say how far in words
  of their own, already there.

### Sound coming in: a microphone, a line, another player {#direct-input}

Status:  settled 2026-12-19
Decides: direct-input

The holder, 2026-12-19: "We need to add features to add mic or other input
and ensure the rating and other features work on direct input. The mic on
mobile needs to work too"; "Also to listen to the other players on the same
PC"; "And then a feature to synchronize to the input music (and optionally
not play it)".

**Listened to and heard are two things** (`live_input.h`). A
`snurra_live_input` is what a capture gives -- levelled, metered, kept for
43 s -- and a thread that finds its beat and key; a `snurra_input_channel`
puts it in an engine's mix, and is off until told: a microphone before its
own speakers howls, and a phone rating a room plays nothing. Not a deck,
though that would have brought a deck's controls: a deck reads half a second
ahead, and a voice cannot be half a second late. The channel reads as close
behind as the two devices' blocks allow, by both's filtered times, so their
clocks' drift is taken up (300 ppm either way, 44.1 and 48 kHz, tested for
20 s with no step in a sine). It goes in as a generator, so the recording,
the master, the limiter and the meters have it. The talkover takes down what
is in the mix before it.

**Its beat** is snurra_find_beats on the last 16 s, every other second
(measured: within 3 ms of the beat and 0.02 BPM, with a hiss a tenth of the
kick's height over it; at half the rate, 9 ms and 0.1 BPM), nudged half the way each time; one that is elsewhere
has to be found twice. Under -55 dBFS it is quiet, and has none.

**The followers** read a file a bar ahead, and what comes in has no ahead: so
it is given to them as a file (`snurra-live:`, opened by
snurra_open_source) whose beats to come are those sixteen before, a phrase of
four bars ago -- a bar ago until a phrase has come. They then hear, compose
and play as they do with a deck; what they miss is a change until it has been
once.

**Captures** (`capture.h`): `alsa:`, `aaudio` -- its preset left at voice
recognition, the one Android's compatibility rules hold to a flat response
with no noise suppression or automatic gain -- and `file:` for the tests.
The suite opens none unless a test names it (`SNURRA_INPUT`).

**On a phone with its screen off** (2026-12-19) Android silences an app's
microphone once it has been out of sight for a minute, unless a foreground
service of the type microphone was started while it was in sight:
`snurra_listening.java`, for as long as LISTEN is on, its notification with a
Stop. Apart from `snurra_session`, which is for what plays. Measured on API
34, the same minutes with and without: silenced after 59 s, and not after
100. A declaration of it is Google Play's to ask for. Not yet: a real
microphone; the emulator gives silence, and its injectAudio crashes it.

**In the decks' view** (`input_panel.h`, INPUT): LISTEN opens it, HEAR puts
it in the mix, CUE in the headphones, SYNC DECKS keeps every deck that plays
on its beat, heard or not: four times a second the deck's tempo is the
input's and what is left to its beat is bent out (`keep_to_input`). Held
within 3 ms over six seconds on a tune of 120 against an input of 124. SYNC on one deck, with no other playing, meets
the input once; "in key" its key. Where no deck plays, the followers, the
beat of the effects and sounds, the browser's marks for what mixes, and the
rating take the input; the rating can be told which (`rating/of`). OFFSET is
how much later the room hears the input than it comes in, for what is down a
long cable. Not while an automatic mix moves the decks, whose tempos are
its. LISTEN is never kept: a program that opens a microphone as it starts is
none to trust. On a phone it is a sheet from the row's menu, as RATE is: an
eleventh section wrapped the bar and cut the cues and the EQ off at 360 and
412 wide.

The year it sounds like is heard of its last half minute, every quarter,
and shown ("like 1998"); the genre, where one stands out, in that line's
tooltip as a guess (#genre).

**An empty room is not rated**: sound in no key and with no beat has no
number, where a hiss had 0 of 100.

**What the computer plays** (`system`, `capture_system.cpp`): the ml350 has
neither PulseAudio nor PipeWire, and ALSA's dmix, which its players share,
has nowhere to listen. But the kernel opens a stream that is open once more
when asked with O_APPEND -- dmix's own clients share one so -- and its
buffer, the mix of every program, can be read before it sounds. Rejected:
routing the players through a loopback, which wants every machine's ALSA
set up and the players started again; and a monitor of PipeWire's, which
the ml350 has not got and whose mix ends in the same buffer. **Opened, copied
from and closed again every 5 ms, never held**: held, it would keep the next
player out once the last had gone ("device busy"), and mapped, it would
refuse a player a new format. Tested on a dmix of the test's own on the
loopback card: two players at their levels to four figures, and one opening
the card alone, twenty times over, never refused. Never in the mix itself:
it is heard already, and would go round.

**snurra's own sound is taken out of it** (`own_sound.h`, `find_own`), or a
deck kept on "what the computer plays" would be kept on itself. The engine
keeps what it sent; where that is in what comes in is found once a second by
the phases' correlation, to the frame, about where the output's times say,
and taken out at the level it is there. A dmix adds samples, so it goes out
exactly; resampled on its way, in part. Found at one place twice running
before anything is taken out. After that the ear hears only what has come since,
and a read too late is a silence of exactly as many frames: lost uncounted,
they put it out of line for a second or two, and that stayed in the sixteen
the ear goes by (one run in six said the deck's own 120). Tested: a deck of 120 BPM, louder than another
player's 133, found at 0.5995 of 0.60 and the beat heard 133.00.

### Which of one's own tunes comes in {#known-tunes}

Status:  settled 2026-12-31
Decides: known-tunes

The holder, 2026-12-19: identify over the input, "like Shazam". AcoustID,
which Identify asks, knows a tune from its beginning and not a piece out of
the middle; a service that does (AudD, ACRCloud) is paid and is sent the
sound of the room. Built 2026-12-21: the person's own tunes, here, asking
nobody (`known_tunes.h`). Asked whether a paid service should stand beside
it, the holder, 2026-12-31: "Snurra is supposed to become a world leading
tool, so it must support full audio fingerprinting, and no it cannot be
based on partial or incomplete fingerprinting. We need to have whole
fingerprints and maybe fingerprints of subdivisions to detect snippets or
partial files mixed with others." **So: no paid service, and every tune is
kept from its beginning to its end**, so that any three seconds of it can be
found, and two at once.

**Two steps: landmarks say where to look, points say whether it is so.**
- **Landmarks**, as Shazam's published method has them: the loudest points
  of the spectrum, seven a second, each with the three after it -- two
  pitches and the time between, 24 bits. What is heard has more of them,
  closer together: a tune mixed under another has few that are the loudest
  about. The 32 places most of them agree on are tried, moments counted and
  not landmarks, since a held chord is many at once.
- **Points**: the twelve loudest of every second, all through the tune, two
  bytes each. A tune is laid on what is heard at that place, and each of its
  points tells for it where it was heard, the more the fewer would be there
  by chance, and against it where it was not. The stretch over which that
  comes to most is where in what is heard the tune is: so it is known from
  when to when it was there, and not only that it was.
- **Chance goes by the moment and the pitch**: a point on a beat, or at a
  bass note's pitch, is there often in any tune. Without that, two tunes on
  one drum machine's pattern were taken for each other.
- **Several**: what a tune explains is taken out of what is heard, and the
  rest looked through again, up to four times. Another copy of the same
  recording explains nothing more, and is no second tune.
- **At a DJ's tempo, or in another key**: a per cent slower and faster at a
  time, to twelve, with its pitch as a turntable has it and with the pitch
  kept, and one and two semitones up and down. What was heard is moved, not
  analysed again: each peak's pitch is known closer than its bin.
- **When it is told**: at 7 nepers over chance and 0.8 more a second heard, if
  the next look finds it as much further on; at 1.9 times that, at once.
  INPUT looks from five seconds on, and names two while one is mixed into
  the other: one that is not found where another has come goes at once,
  which is also how a copy of the same recording does not stand beside it.
- **What was heard is kept** {#heard-list}: a tune named for ten seconds on
  end is put in the night's playlist "Heard 2026-12-31", dated as the history
  is (#history-export) and with the time it was first named, so it can be
  written as a tracklist too. Each once a night, and not one a deck here is
  playing, which a microphone hears back and the history has. A list of what
  one heard is what such a program is used for: the name on the panel was
  gone with the tune. Tested in `the_tune_heard_is_shown_in_the_browser`.
- **Learnt as each tune is scanned in full** (`scanner.cpp`), a decoding of
  its own, some 3 s of a processor and 40 KB a tune. No step of the
  pipeline: a value there goes beside the tune and to other machines, and
  this is one index over all of them. `landmarks.idx` in the cache is
  mapped, not read: 8,822 tunes are 356 MB of disk, so some 400 MB for
  10,000, and little memory. Tunes learnt since lie one to a file in
  `landmarks/` until they are run together, at the start of listening, every
  ten minutes of it and every 500.
- **The form kept has its number**, `snurra-landmarks-3`. What an older snurra
  learnt is not read, and learnt again as the library is gone through at the
  next start: some ten hours of one processor for 10,000 tunes, during which
  INPUT knows those done so far, and says how many.
- **How many it knows is said**: the line's tooltip has the count, and where it
  is none the line says so.

**Measured** (2026-12-31, `known_test.cpp`, by hand: the environment names the
files), on the holder's tunes: pieces from anywhere in a tune, one look each,
named right (a copy of the recording under another file's name is right).
The room is made up: echoes, a telephone's band and pink noise so far under.
"Before" is snurra 0.57 with 10,336 tunes learnt, "now" with 8,822.

| heard | s | before | now |
|---|---|---|---|
| as it is | 3 / 5 / 10 / 20 | 0 / 46 / 97 / 99 % | 95 / 99 / 100 / 100 % |
| room, noise 10 dB under | 5 / 10 / 20 | 2 / 29 / 75 | 77 / 88 / 94 |
| room, 5 dB under | 5 / 10 / 20 | 2 / 22 / 71 | 73 / 85 / 93 |
| room, as loud | 5 / 10 / 20 | 1 / 16 / 57 | 66 / 83 / 88 |
| room, 5 dB louder | 5 / 10 / 20 | 0 / 9 / 40 | 41 / 63 / 74 |
| MP3 at 32 kbit/s | 5 / 20 | 22 / 99 | 97 / 100 |
| Opus at 16 kbit/s | 5 / 20 | 17 / 97 | 95 / 100 |
| turntable, 3 and 6 % either way | 10 / 20 | 90-95 / 98-99 | 100 / 100 |
| turntable, 8 and 12 % | 10 / 20 | 0-1 / 0-1 | 100 / 99-100 |
| pitch kept, 3 and 6 % | 10 / 20 | 95-98 / 97-100 | 100 / 100 |
| pitch kept, 8 % | 10 / 20 | 46-67 / 73-86 | 100 / 100 |
| pitch kept, 12 % | 10 / 20 | 0 / 0-1 | 100 / 100 |
| one or two semitones off | 10 / 20 | 0 / 0 | 100 / 100 |
| turntable 4 % and the 5 dB room | 10 / 20 | 22 / 68 | 84 / 89 |
| two mixed, as loud: both named | 10 / 20 | 0 / 0 | 65 / 72 |
| the second 6 dB under | 10 / 20 | 0 / 0 | 54 / 63 |
| the second 10 dB under | 10 / 20 | 0 / 0 | 39 / 43 |
| the last three, each at its own tempo | 10 / 20 | 0 / 0 | 31-55 / 39-63 |

237 pieces a row, 150 mixes. Files made of pieces, 40 of each: a minute out of
one tune, 38 found before and 39 now; three of half a minute faded into each
other, 98 of 120 pieces and 117; three of 12 s, 33 and 111; and the worst end
of a piece is out by 1.7 s in the middle case and not by 10.

- **Tunes not learnt**: 130 of them, from two places each, 259 looks a kind and
  1,813 in all. 52 to 82 of the 259 as they are were named, 48 to 59 of those
  by a file whose name says it is the same tune. Told at once as a file of
  another name, 16 of the 1,813: ten are one tune against a "Track 01" that
  fits it four times better than has to be, so the same recording; four are
  the neighbour on the same mixed disc; two are wrong. What was only likely,
  and would need a second look to agree, had another name in up to 21 of 259
  (at ten seconds).
- **Time for a look**, on a busy machine: 0.1 s for three seconds heard, 1 s
  for twenty as they are, 2 to 3 s where every tempo has to be tried;
  before, 0.2 and 2.6 s.

- **Weak still**: noise louder than the tune; the quieter of two, six and more
  dB under; another key and a tempo far off at once, which is not searched
  (one semitone at 4 %: 95 %). No real microphone in a real room has been
  tried.
- **AcoustID's own fingerprint stays at two minutes** (`fingerprint.cpp`):
  its service compares the first 120 s and no more, so a longer one would
  serve nothing. The whole tune's is the points.

**Rejected**, each measured or read:
- *Counting landmarks alone*, as until 0.57: it knew one tune, of ten seconds
  or more, to 6 %; two at once were never both named, since each was the
  other's chance.
- *Four peaks a second kept, not seven*: 25 KB a tune and not 40, and three
  points of a hundred fewer named over the hard kinds.
- *Hashes of three or four peaks that do not change with tempo and pitch*:
  Panako's of three find 83 % at 10 % faster where pairs found 18
  (https://archives.ismir.net/ismir2021/latebreaking/000039.pdf), and
  Sonnleitner and Widmer's of four go further, at some 1500 a second asked
  and down to noise 15 dB under
  (https://www.cp.jku.at/research/papers/preprint_TASLP2509248.pdf). A piece
  in a room has not that many of its peaks left; trying the tempos costs
  time, and only where nothing is found at once. From theirs come the check
  of each candidate by the tune's own peaks, and more peaks asked than kept.
- *Chance by its band alone*, or by the larger of moment and pitch: strangers
  on the same drums came to 58 where the bar was 44.
- *The sound analysed again at each tempo*: moving its peaks does as well.

### One's own tunes in a DJ set {#tunes-in-a-set}

Status:  settled 2026-12-21
Decides: tunes-in-a-set

A set with a tracklist opens into its tracks and is marked on every
waveform; a downloaded one mostly has none. "Find my tunes in it", in the
browser's right-click menu, listens it through against the tunes known by
ear (#known-tunes), twenty seconds every ten, on a quarter of the cores
(`snurra_known_tunes::parts_of`).

- **A tune counts where two looks agree on where in it they are**, or one is
  sure: in a mix two take turns while one goes over into the other, so a
  look need not follow the last. Not the set itself, which the library has
  learnt too, nor anything over twenty minutes, which is another set.
- **Any file can be asked about** (2026-12-31; until then only what is longer
  than twelve minutes): an edit made of several tunes comes apart into them,
  each with where in the file it is and where in the tune that is. A look
  says from where to where in it a tune was heard, so an end is known to a
  second or two and not to a look's ten, and what is left after the last
  whole look is heard too. Of a file no longer than a set with one tune in
  it, that is said below the list -- "from 0:00 to 0:30 it is ..., from 0:30
  on" -- and no tracklist of one is written.
- **Mixed over each other, both are named** where both were heard at once in
  half the looks or more; else what lies under a longer one is taken for a
  copy of it, and lengthens it.
- **What is found is the set's cue sheet**, beside it as the holder has what
  is worked out ("Write everything into files next to the files"), or in the
  cache where that is off or cannot be: so all that reads tracklists has it,
  other programs too. It says in its first line that snurra wrote it. A
  sheet or chapters from elsewhere are never written over. Where nothing is
  known for a minute there is a track called "?".
- Rejected: searching each set unasked. It is worth no more than the tunes
  learnt, and done before the library is, it would have to be done again.
- **The library's copies and versions of one tune take turns** in it: a run
  that lies mostly under one with more looks is that one, and neighbours
  whose names say the same tune are one track. Without that a radio mix of 97
  minutes came out as 22 pieces of seven tunes.
- **Measured** (2026-12-21). A set made of nine of the holder's tunes, each
  at a tempo from 0.96 to 1.05 with the pitch kept or not, crossfaded over 16
  s: the seven of them in the part looked through were found, each within ten
  seconds of its place. With 529 garage tunes learnt, that radio mix from
  the holder's folder gave the seven, three to six minutes of each, at 1.01
  to 1.04 of their tempo, in 96 s on a busy machine; one of 100 minutes with
  a host talking over it, found too. Nobody has compared these with what was
  really played.
- **Measured against what is known to be in it** (2026-12-31): two mixes sold
  with the tunes they are made of, 8,822 tunes learnt. Of one of 73 minutes
  all fifteen that were learnt were found, of one of 77 twenty, and in
  neither any other tune; the neighbours overlap where one is mixed into
  the next. 178 and 163 s, on six threads of a busy machine. Each tune once:
  where a DJ goes back in one while the next comes in over it, that is one
  part still.

### A deck's waveform opened into its stems {#stem-lanes}

Status:  settled 2026-12-18

The holder, 2026-12-18: "In each waveform view we should be able to
expand them to show the 4 stems so we can do time operations on them
later. Also it's a row/place to put direct operations on too."
`deck_waves.h`: a deck's lane, by its right-click menu (*Show its stems*,
for a deck that has them), opens into its own waveform above and a row a
stem under it, on the same time and playhead, each stem's peaks read
from its stem file's track (the file's own, or Demucs's kept) only once
opened, and shut, read no more. Each row begins with its name and its
controls -- *on* (heard or not: its level on the deck) and *FX* (sent to
the deck's effects) -- which is where operations on a stem go, the time
operations to come among them. In lanes along the width (stacked, side
by side); vertical lanes would want their stems as columns, not built.
The view grows a line a stem while one is open.

### Loudness on what goes out {#out-loudness}

Status:  settled 2026-12-18

The holder, 2026-12-18: "we want RMS/LUFS measurement on the outputs of
total and each channel". `meter.h`: on the callback, without a lock or
an allocation, each deck's own part of the mix (what it adds, as the
engine already told it apart) and the master after its stage: RMS over
300 ms, and EBU R128's loudness -- K-weighted as BS.1770-4, the same
weighting as the library's reading of a track, now one function --
momentary (400 ms), short-term (3 s) and integrated, gated at -70 LUFS
and 10 LU under its mean through a histogram of its blocks rather than
a list of them. Checked against EBU Tech 3341's 1 kHz sine at -23 dBFS:
-22.99 LUFS, RMS -26.01 dBFS. Each mixer strip and the master show the
short-term LUFS small under them, the rest in the tooltip.

**Which for what** (the holder: "I believe we'd use RMS for the
headroom features, but LUFS for channel equalization right?"): LUFS to
match channels, yes -- loudness is what it measures, as the library's
integrated figure already serves a track's gain. Headroom is a matter
of peaks, not RMS: a track at -14 dB RMS can still reach full scale on
a kick, so the headroom's keeper watches the peak and what the limiter
takes (#headroom). RMS beside the peak is the crest factor, how much
room a sound's dynamics want -- what to turn up by, not when.

## 3i. The catchiness meter {#catchiness}

Status:  settled 2026-12-16
Decides: catchiness-weights

The holder, 2026-12-15: "can we create a catchiness meter?" Built as
part of the beat reading (`beats.h`, kept in `beats.ini` as its own
version, `c1`
with the grid), so the browser has it wherever it has a BPM. What the
listening research found catchy -- Burgoyne, Van Balen and others'
"Hooked" (2013-2016): a passage that comes back, a clear beat,
conventional harmony, the voice -- measured as far as one pass over the
sound can. **Not a model trained on listeners**, and said so.

**Its parts, each 0 to 1:**

- **repeat**: the share of sixteen-beat stretches (eight seconds where
  there is no grid) heard again elsewhere as harmony -- chroma with the
  track's own average taken out, so being in one key is not being alike,
  likeness 0.6 or more -- **after the music went somewhere less like it**
  (0.3 below the return), so a drone that changes slowly does not come
  back, never having left. Units are beats, or half seconds: a band's
  drifting tempo keeps to those better than to bars of a grid it lacks.
- Longer than 1500 units (twelve minutes and a half at 120 BPM) --
  a set, not a tune -- nothing is said: its two tables of likeness are
  units squared, 9 MB each there; 4000 was 128 MB, too much for a phone.
- **hook**: how often the passage most comes back to is heard (once 0,
  four times 1); and **hook_at**, where it is first heard -- chosen among
  stretches that start a section (where the four units before are least
  like the four after), placed at the earliest stretch 0.8 like it.
  Without the section starts, the run-up to the chorus (ten of its
  sixteen beats the chorus's) won on count; without the earliest, the
  last chorus.
- **pulse**: the beat detector's clarity, the middle of twenty-second
  stretches -- over a whole track a drummer's drift smears it (James
  Brown's "I Got You": 0.00 whole, 0.34 so).
- **tonal**: how well it fits a key's profile.
- **words**: where it has lyrics (sec 3h), the share of lines sung more
  than once.
- **voice**: where it has stems (sec 3e), the vocals stem's share of the
  stems' energy -- the research's strongest sign, a voice that stands
  out -- from 0.05 (what Demucs leaves in an instrumental) to 0.35 and
  over. Measured off the GUI's thread when a separation finishes and by
  "Find tempos", kept beside the grids (`voice/KEY` in beats.ini);
  the list only reads what is kept. "Get Up, Stand Up" 0.41; Wu-Tang's
  "Bring Da Ruckus" instrumental 0.25 -- it keeps the film dialogue and
  the shouts, which Whisper heard too, six lines.

**The meter**, 0 to 100, its parts weighed by what was measured, not by
taste (the holder, 2026-12-15: "I wanted to see if we can have objective
catchiness rather than one biased by me first"). Van Balen, Burgoyne,
Bountouridis, Müllensiefen and Veltkamp, "Corpus Analysis Tools for
Computational Hook Discovery" (ISMIR 2015, CC BY 4.0), had 973 people
recognise the sections of 321 songs against the clock; its Table 2 gives
each feature's effect on the log of that speed: **vocal prominence
0.14**, melodic repetitivity 0.12, timbral conventionality 0.09, melodic
0.06, harmonic 0.05, timbral recurrence 0.05. So: voice 0.14; repetition
0.12, the larger of repeat and words (a line sung again is nearly always
its melody again, which is what was measured); hook 0.05, for
recurrence; tonal 0.05, for harmonic conventionality. **pulse** and
**words** alone are shown and not counted: the study has no effect for
them (the first weights, the writer's, gave pulse 0.25 and put every
dance track at the top). Conventional timbre and melody are not
measured: they need a corpus of pop to be typical of. Without stems the
heaviest part is missing, so the browser shows such a number as "40?"
("Get Up, Stand Up" is 40 without its voice and 64 with).

**What no meter of the sound can do:** the study compares the sections
of a song. Between songs its authors call it "likely impossible to model
... from content-based features alone: it may arise from differences in
marketing, radio play, or social appeal". The study's own data are not
to be had (looked for 2026-12-16: the 2013 paper's 32 songs are said to
be at mcg.uva.nl, which has no such page now). So: good for finding a
song's hook, a hint for ranking songs.

**Measured on the collection, 2026-12-15, with the first weights** (32 tracks,
`SNURRA_CATCHY_FILES=list build-test/snurra-tests
the_catchiness_of_files_named`): Chris Malinchak's "If U Got It" 88 and
90, Aphrodite's "Spice" 86 and "Cross Channel" 80, Astral Projection 69
to 75; Arcade Fire 68 and 69, Ray Charles' "Hit The Road Jack" 73,
James Brown 63, The Troggs 59, Bob Marley 37 to 58, Curtis Mayfield 41
to 53, Solomon Burke 30; Coil's "Black Antlers" 50 to 68; Wu-Tang's
"Bring Da Ruckus" instrumental 11 (no harmony to come back). Tried and
dropped: likeness 0.75 (a band never plays a chorus the same twice:
Bob Marley's repeat fell to 0), an absolute "went elsewhere" line of
0.2 (a verse sharing its chorus's chords is 0.3 like it: a chorus went
uncounted), a "movement" part (drones moved as much as songs: no use).
**What it cannot hear:** a hook in the melody or the words over one
chord -- "Get Up, Stand Up" is nearly one chord throughout, its repeat
0.18 -- until it has lyrics or stems (with its stems, 62). A
dance track's loops and clear beat put it at the top, which is the
meter's sense of catchy, not necessarily the holder's.

**Where it is shown:** the browser's **Catchy** column (last, so a
list's columns as kept stay where they were; hidden with Folder on a
narrow list), sorted by number with the unknown last, its tooltip
saying each part and where the hook is first heard; filled wherever the
BPM is, from the same kept reading, and by "Find tempos" for the
rest. The words' part is read cheaply for a list of thousands -- a look
for `song.lrc` and for lyrics snurra made, no listing of the folder. On
a deck, the beat jump's menu (right-click a jump) has "To the hook,
1:04", which goes there: what to cue up for a mix. Tested in
`a_song_whose_chorus_comes_back_is_catchier_than_chords_that_never_do`
(beats_test: a verse-chorus song 92, chords drawn at random 41, the
hook at the first chorus, kept and given back) and
`the_library_shows_how_catchy_and_a_deck_jumps_to_its_hook`.

**Not asked any more:** which tracks the holder finds catchy, to set
the weights by; they wanted it objective.

**A voice adds, and none takes nothing away** (the holder, 2026-12-18:
"a good example for a catchy proghouse hit tune 'nick warren & tripswitch
- voight kampff (cid inc. remix)' ... no song, it repeats patterns that
are catchy enough to be repeated for a long track. I think the
catchiness meter weighs in voice. Most dancefloor hits have no voice so
it needs to affect the total +- a bad voice spoils an anotherwise good
track"). Measured: its voice, kept from its stems, is 0.00001 -- none --
and weighed in at 0.14 of 0.36 that took it from 84 to 51. Now the
number is repetition, hook and key alone, and a voice where there is one
pulls it toward 100 by its prominence and the study's share (0.14 of
0.36). The four Voight Kampff versions measure 84 to 93 by it, Chris
Malinchak's "If U Got It" 91, "Savannah" 78.

**A bad voice takes it down** (2026-12-19; the holder: "a bad voice
spoils an otherwise good track"). `snurra_judge_voice` follows the vocals
stem's pitch (YIN) through the notes it holds -- a tenth of a second and
more within 50 cents -- and says how far they sit from a semitone, the
song's own tuning allowed for (the median, in cents), and how much of the
held time is on the track's key's scale. `snurra_sung` makes one number
of the two, 0 to 1: in tune from 25 cents to 10, on the scale from half
to 0.85. Measured on the fourteen stem files kept, 2026-12-19: Chicane
with Bryan Adams 8 cents and all on the scale (1.0), AC Soul Symphony 9
and 0.94 (1.0), "Good 4 U" 18 and 0.83 (0.70), Bob Marley 19 and 0.77
(0.58, reggae's loose singing), The Globetroddas' "Love" 22 and 0.55
(0.16). A voice sung badly takes as much as 40 of the number away, scaled
by how much it stands out -- so a few per cent for those, all of it for a
voice that is most of a song. **In time is measured and left out**: the
notes' starts sat a quarter of a sixteenth from one, which is chance, for
Bryan Adams as for the rest -- a sung note's start is not where its
pitch settles. Kept with the voice's share (its version 2), so every
voice is heard once more.

**In time, in a mix** (the holder: "do we accurately detect on-timeness
also? Like off-beat beat-mixing?"; and "on-timeness needs to take into
account shuffle/2step beat and syncopation that often actually increase
catchiness"). Not from the sound: the beat's clarity is full from 12,
and two copies of a track a sixteenth or an eighth apart read 13.6 and
16.2 -- as full as one (beats_test). So the DJ view says it, twice a
second, from the decks' own beats: each other deck heard with the one
heard most, by how loud it is beside it, in time within 15 ms and wholly
apart at half a beat; the rating's 90 s window's mean takes the set's
number down to 60 of itself at worst (`in_time`). It compares two
tracks' grids, never a track's onsets with its own grid, so a shuffle,
a 2-step or a syncopation cannot lower it.

**Syncopation adds** (the holder: it "often actually increase[s]
catchiness substantially rather than reducing" it; Witek, Clarke,
Wallentin, Kringelbach and Vuust, "Syncopation, body-movement and
pleasure in groove music", PLOS ONE 2014: groove and pleasure highest at
a middle amount). Measured per track (`syncopation`, kept as its own
group, `s1`, so every kept reading is read again by the scan): below 3.5
kHz -- not the hats, whose offbeats are none -- each beat's sixteenths, a
strike on a weak one with the stronger after it empty, weighed by how
much weaker (Longuet-Higgins and Lee), a shuffle's late "e" and "a"
looked for up to a triplet's lateness; as a share of all struck. On the
collection, 2026-12-18: progressive house four on the floor 0.10 to 0.18
(Voight Kampff, Savannah), UK garage and 2-step 0.22 to 0.37 (Artful
Dodger's "Outrageous", MJ Cole's "Gotta Have It", Sunship's "Quilts"),
jungle and breakbeat 0.25 (Shy FX's "Original Nuttah", The Prodigy's
"Breathe"), the KLF's "It's Grim Up North" 0.40; James Brown none (no
grid: his tempo drifts). Its **groove**: none at 0.12 and under, most at
0.27, none again from 0.42; up to a quarter of the way to the top, never
down. Ten tracks are the whole of its calibration: say so where it
matters.

**The holder's test of the live rating** (2026-12-18): "KLF - It's grim
up north (Radio edit)" -- "purposely made uncompromisingly bad to see if
DJs would still play it", in the holder's account -- rated a steady 2 to
4 as it played, rising only at the end with its anthem: "the rating is
working exceptionally well". As a whole track it measures 57 (0.40 of it
comes back); a 90 s window of it, little. Measured again after the
voice's change: unchanged, its voice not known.

### The set rated as it plays {#live-rating}

Status:  settled 2026-12-16

The holder, 2026-12-16: "operate the catchiness rater in realtime over
the entire output constantly rating the performance of the DJ." RATE on
the decks' row (`rating.h`): the last 90 s of what the engine sends out,
after its faders, effects, followers and limiter, read as a track is and
given the same number, every 4 s from half a minute on. The button says
it; its window has the set's mean, its best moment, the parts and the set
as a line, and closed, the rating goes on.

- **The voice cannot be heard in a mix**, and weighs most: the deck heard
  most says its own where it is known; else the number has its "?", as
  in the browser.
- **Three seconds of silence end a stretch**: no number, and what comes
  after is rated without what was before.
- **What it costs**: 0.32 s of one core each 4 s at 90 s, on a thread of
  its own, the sound halved to 24 kHz first; the callback copies a block
  into a ring (`tap.h`) and waits for nobody. Off until pressed.
- It says how much of the last minute and a half comes back and how well
  it keeps to a key: a loop left running scores 100. It is the meter's
  idea of catchy, not whether the floor is dancing.

Tested in `the_set_is_rated_as_it_plays`: a loop 100, notes never the
same 17, silence nothing.

### A spectrum out of balance, heard and mended {#balance}

Status:  settled 2026-12-31
Decides: catchy-eq

**The holder**, 2026-12-22, wants the meter eventually to set the EQ by
itself. Asked whether that meant bringing a voice forward, 2026-12-31: "I
have no idea why this would be an alternative, when the problem is that
snurras catchiness algorithm isn't good enough to detect frequency problems
in music." And: "You should apply mastering theory to this. Lots of
literature available."

**It could not hear them.** 150 s of 24 tunes with the bass, the middle or
the treble moved by 3 and 6 dB read a median of 0 to 3 points different,
to neither side more than the other; listening from 0.4 s later moved it
by 2. What comes back comes back at any balance, and a key is a key.

**What mastering knows of it.** A released record's spectrum has a shape
the others share: over 772 number ones it falls some 5 dB an octave from
100 Hz to 4 kHz, steeper above, with differences between genres and decades
([Pestana, Ma, Reiss, Barbosa, Black, AES 135, 2013](https://joshreiss.github.io/documents/2013/Pestana%20Ma%20Reiss%20-%20AES135.pdf)).
The holder's 10,663 tunes, measured here: 4.8. One curve for all would call
a sparse recording faulty, though; most of what differs between genres goes
with how prominent the percussion is
([Elowsson and Friberg, AES 142, 2017](https://aes2.org/publications/elibrary-page/?id=18638)).
And the practice: seldom over 1.5 dB, wide, cut rather than raise
([Waves](https://www.waves.com/10-tips-effective-eq-mastering)); a tune
wanting over 3 dB has its fault in the mix
([Splice](https://splice.com/blog/mastering-101-eq-basics/)); mud at 150 to
350 or 250 to 500 Hz, boom at 100 to 150, harshness at 3 to 8 kHz.

**So a tune is held against what is usual for its kind, and its kind is
heard in what an EQ leaves alone.** The year's step keeps 27 Bark bands of
each tune, and for each its level, and how far it swings and moves against
that level. An EQ moves the levels only. A small network
(`tool/balance_train.py`; 125 numbers in, two rows of 48, 25 out) is shown
released recordings' numbers with a bell of up to 12 dB laid over them, or
none, and asked what was done. It is taught on AcousticBrainz's public
numbers alone, so nothing in it comes from the holder's files. What it says
is `snurra_balance` (balance.h): how many dB too much each band has, and
`fault`, their size together. It needs no new listening: 10,663 tunes had
their verdict from what was kept.

Taught on 362,028 recordings and asked about 4,000 kept from it:

| one fault of | told from another, whole tune | told from itself, whole | of the fault left once what it says is taken off |
|---|---|---|---|
| 3 dB | .58 | .67 | .92 |
| 6 dB | .76 | .80 | .70 |
| 9 dB | .87 | .88 | .59 |
| 12 dB | .94 | .94 | .52 |

(.5 is chance.) On the holder's 10,663, none of which it had seen: half
read under 0.58 dB, nine in ten under 1.4, one in a hundred over 2.5; the
same tune kept twice, in two encodings, gets one verdict. Taught on those
tunes as well it was no better to speak of (9 dB at .90).

Without the numbers an EQ leaves alone it is clearly worse (9 dB heard at
.84), and a straight line fitted in the network's place gives .85.

**What it does**, wherever the meter is:
- `balance` is a part of the catchiness: all of it to a fault of 1.0 dB,
  none at 3.5, and a tune with none keeps 0.6 of its number. The browser's
  tooltip and the rating window say it in the desk's words: "muddy (+4 dB
  around 350 Hz)". The catchy step's version is 2: worked out again from
  what is kept.
- The live rating hears it in what goes out (`snurra_band_ear`, the same
  bands at the output's rate over its 90 s).
- *Mend the balance* in a deck's EQ menu draws the EQ that puts it right:
  cuts of up to 3 dB, raised by up to 1.5, nothing for a fault under 1 dB.
  Of tunes spoiled by 6, 9 and 12 dB that it touches it brings 91, 98 and
  99% nearer to what they were, taking away a third of the fault; at 3 dB
  49%, chance, so a small fault's mend is no better than leaving it.
- *Mend each tune*, off until chosen (`decks/mend`), does so as a tune is
  loaded or its scan is done: while the deck is not heard, and never over
  an EQ set by hand. The mend is that tune's: the next one on the deck has
  its own, where an EQ set by hand carries on; one recording cut into files
  keeps it across the cut. It was first looked for by a display's timer,
  which stops when nothing has moved for 1.5 s (#front-still): a tune left
  paused was mended or not as its ticks fell, 4 times in 10 not.

**Not taken.** Bolder limits (6 and 3 dB) overshoot the small faults. The
whole EQ taken down so that nothing is raised past 1.5 dB mended no better
and cost up to 3 dB of loudness. One curve for each genre needs the genre
first, which is surer of its family than of itself (#genre).

**What it does not know**: it accuses homemade demos, cassette rips and
MIDI renderings, which are out of balance, and some old library records,
which were meant so; it cannot tell the two apart. Tones and test signals
have no balance (a band 70 dB down), and it says so rather than guess.
How crushed a master is weighs more on how good it is thought to sound
than its spectrum does
([Wilson and Fazenda, JAES 2016](https://salford-repository.worktribe.com/output/1407562/)):
not heard yet.

## 3n. How loud and how clean what goes out is {#stretch-sound}

Status:  settled 2026-12-31
Decides: output-sound

**The holder, 2026-12-31:** "the crossfader is weird and raises the total
volume at the ends and there is an issue with the total output being too
low, headroom should be handled by the user or the headroom feature. And
the sound quality in snurra is somehow worse than other players now."
Each had causes that could be measured, and all of them were snurra's:

- **The crossfader** stood on equal power, each side 3 dB down in the
  middle: a deck playing alone was 3 dB low where the crossfader rests and
  rose as it was moved to its end. The default is now *constant*, a deck
  whole from its own end to past the middle; *smooth* is still there to
  choose, and a choice made is kept.
- **The level** tunes are matched to. At -14 LUFS the match
  took 2.9 dB off the holder's 10,683 measured tunes on average and more
  than 3 dB off 54% of them, 6 to 7 off a loud one. Their median is -10.7
  LUFS as mastered, a quarter over -9.1. What it would do at each level:

  | to, LUFS | average gain | cut by over 3 dB | spread left (as mastered 3.4 dB) |
  |---|---|---|---|
  | -14 | -2.9 dB | 54% | 0.9 dB |
  | -12 | -1.4 dB | 23% | 1.6 dB |
  | **-10** | **-0.3 dB** | **4%** | **2.2 dB** |
  | -9 | +0.1 dB | 2% | 2.5 dB |

  So -10: a set comes out as loud as another player has it, and the match
  still takes a third off the spread. It does less than it did, since a
  tune under it whose peaks are at full scale is not raised: raising it
  into the limiter would be headroom spent for the person. `loudness/to`
  sets another level, `loudness/match` turns it off.
- **Key lock.** Its segments were matched within 15 ms, which is less than
  one wave of a 40 Hz bass (25 ms), and in a chord they can match one note
  only. What came out beside a 40 Hz tone at tempo 1.05 was as loud as the
  tone. It is a phase vocoder now (`stretch.h`). Nine of the holder's
  tunes, 20 s each, against the track itself read at the tempo -- how far
  the spectra agree, and how much of each attack is kept:

  | at 1.05 | agree | attacks | beside 40 Hz | beside a chord |
  |---|---|---|---|---|
  | segments (WSOLA), before | 15.6 dB | 0.62 | 0 dB | 0 dB |
  | Rubber Band (R2, crisp) | 12.6 dB | 0.76 | - | - |
  | vocoder, 2048 frames | 18.9 dB | 0.90 | -47 dB | -2 dB |
  | **vocoder, 4096, attacks afresh** | **20.9 dB** | **0.81** | **-45 dB** | **-52 dB** |
  | vocoder, 8192 frames | 18.6 dB | 0.60 | - | - |

  The attacks' share is from the treble alone (over 1.5 kHz) being given
  the track's own phase where it rises by half: over the whole spectrum it
  kept 0.85 and cost 3 dB of agreement. A tempo asked is heard 43 to 64 ms
  after, the segments' up to 32; what the tempos asked came to meanwhile
  is made up over the next tenths of a second, a sixteenth of a hop in
  each, so the track is where they put it. Without that a bend went on past
  its end, and a sync left two kicks 5 to 7 ms apart. A deck costs about 3%
  of an ml350 core, as before.
- **Without key lock** the frames between the track's were read by a cubic,
  which left folded tones 29 dB under one at 10 kHz and 16 under one at 15,
  and took 1.2 dB off that: now a sinc of 32 frames, -104 dB.
  A pad's file was read by a straight line between two frames; by the
  same sinc now (`snurra_read_between`).
- **A file at 44100 Hz** went to 48000 through FFmpeg's filter as it comes,
  32 frames long: at 20 kHz what folds back 25 dB under, at 19 kHz 45. At
  128 frames 98 and 106.
- **The limiter** jumped at each peak and let go in 100 ms at the most, 16
  for a peak 1.5 dB over, so it turned a bass's every wave; and 75% of the
  holder's tunes have peaks over full scale once decoded, 1.5 dB and more
  in a quarter. It looks a millisecond ahead now and lets go over 150 ms:
  a bass 3 dB over full scale comes out with everything else 46 dB under
  it. Under full scale it changes no bit. What the engine makes is made
  for that millisecond later, so nothing moves on the clock.

What was looked at and is right: at the track's own tempo a deck with its
stems all on plays the track, not the stems' sum; a flat EQ is passed by;
the default output is written as float. A card opened by itself at 16 bits
(`SNURRA_OUTPUT=alsa:hw:...`) is rounded without dither, not changed.

Tested in `a_tempo_moved_keeps_what_the_track_holds`,
`the_limiter_bends_no_wave`, `a_file_at_44100_keeps_its_top`,
`the_crossfaders_curve_is_chosen_and_kept` and
`a_nested_track_is_brought_to_the_level_its_deck_would_give`.

## 3m. Accessibility: a screen reader, the keyboard, contrast, text size {#accessibility}

Status:  settled 2026-12-24 (the pass; what dj.cpp needs is open below)
Decides: accessibility

snurra is to exceed rekordbox, Serato, Traktor, Engine DJ, VirtualDJ and
Mixxx in every metric (the holder, 2026-12-24), and accessibility, where
none of them is strong, is a place to lead. The rules, each held by a
test of `embed_test`:

- **Every control says what it is.** A button, knob, fader, list, field
  or drawn part a person can reach has an accessible name, in `tr()`
  (`a_screen_reader_names_every_control` walks the library, the player's
  window with its controls out, and the decks on a desktop and in each of
  a phone's sections). Qt reads no placeholder, so a field is named; a
  list's header and a splitter's handle are named too. A list to choose
  from (`snurra_choice`) is read by its own name, what is chosen as its
  value: Qt names one on Linux and Android by its choice alone -- the
  effect's beats were read as "1" -- leaving the name to a label's
  relation, which TalkBack never reads.
- **A knob and a fader say their value in words**, not a step of their
  range: `snurra_say_value()` (controls.h) gives one its words -- "-3.0
  dB", "killed", "low pass, 40 %", "75 %", "1:23 of 4:00" -- through an
  accessible interface of snurra's own for its knob, its fader and
  `snurra_slider`, which also turns one a step for a reader's gesture
  (`a_screen_reader_hears_values_in_words`). Its own classes, because Qt
  asks its accessibility factories by the class's name and QApplication
  puts its own in: Qt 6.8 asks them in the order they were put in, 6.12
  the last first, so a factory of snurra's answering for QSlider or
  QWidget wins on neither for sure, and one answering for a class of
  snurra's own wins on both (a stock QSlider given words was still read
  as its number). Qt's own
  said an EQ knob 3 dB down as -12. TalkBack reads the words as the value
  (Qt's android a11y reads a value's text); Qt's AT-SPI, to 6.12, has no
  words for a value, only its number, so on Linux the words lead the
  description, where Orca reads them after the number. A knob with no
  name is read by its caption.
- **What snurra draws says what it shows**: `snurra_say_state()` on a
  `snurra_drawn` -- the waveform the track and the time in it, the set's
  timeline its clock and bar, a lane's meter its level, the touch pad
  where the finger is.
- **The keyboard reaches every control, and shows where it is**
  (`the_keyboard_reaches_every_control_and_shows_where_it_is`): Tab from
  the first stop comes round again, nothing keeps it, every control that
  takes the focus is a stop, each drawn otherwise while it has it, in the
  order things are read. The player's window takes mplayer's keys, so
  nothing in a tile took the focus at all, and a keyboard could reach
  none of its controls: now each takes it from Tab alone, never from a
  click (`snurra_tab_only()`), so a knob clicked still keeps no arrows;
  a control Tab went to has its own keys, the rest going on to the
  window; Escape there gives the keys back to the window rather than
  closing it; and the window has the focus from the first, so the first
  control is not pressed by space. A pane that scrolls is no stop of its
  own. A list with the focus and no row in sight to show it on gets a
  line in the highlight round it (`snurra_paint_list_focus()`); the
  library's buttons go left to right as they are seen, then the list,
  then the related tunes (they were made in another order). A list's
  header takes no focus, as Qt has it: what a click on it does -- the
  order -- is on the list's own menu too, "Sort by", which the keyboard's
  menu key opens. Of buttons that exclude each other, the library's
  views, Tab goes to the one chosen and the arrows to the rest, as Qt
  has them.
- **Words and marks read**, as WCAG AA has it: 4.5 to 1 for words, 3 for
  a mark that has to be seen
  (`the_words_and_marks_read_on_a_light_and_a_dark_desktop`). The player
  keeps the desktop's palette readable (`snurra_readable()`,
  `snurra_keep_readable()`): a pair that reads stays as the desktop has
  it; one that does not is moved the least that reaches 4.5, its hue
  kept -- Fusion's light highlight #308cc6 under white was 3.7 (to
  #2a7bad), qtkit's dark #3d7eb8 4.3, Fusion's placeholder (the text at
  half strength) 4.0. A host linking the library keeps its own palette.
  snurra's own colours go through `snurra_mark_on()`, which darkens or
  lightens one on its ground until it stands 3 to 1, and
  `snurra_ink_on()`, black or white for words on a colour: a hot cue's
  number was white on its blue at 2.8, the cue's orange 2.2 and a loop's
  green 2.4 on a light waveform, the part of a waveform to come 2.8, a
  lane meter's yellow and green 2.2 and 2.9. `snurra_text_on()` holds a
  knob's caption to 4.5 now, by contrast rather than by lightness.
- **Letters as large as the desktop's or half again** fit:
  `nothing_is_cut_with_letters_half_again_as_large` looks at every label,
  button and list to choose from in the library (1000 x 700), the
  player's window (1400 x 900) and the decks (1600 x 1000) at 100, 115
  and 150 %, and found none cut (2026-12-24). On a phone qtkit follows
  Android's own text size (qtkit_follow_text_size, by qtkit_start).

The walks ask Qt for the interface of every widget there is, and in two
of three runs of some 120 tests were handed, at the last test, one
whose widget was gone: its object null, `text()` ended in
`QWidget::accessibleName` with SIGSEGV (2026-12-25, gdb; the likeliest
way is Qt's accessible cache keeping it past the widget, a new one
taking its address). Not traced to the widget: the walks pass over an
interface that is not valid, with a warning that names its class, and
snurra's own interfaces say nothing once their widget is gone.

**The decks', done 2026-12-25** (dj.cpp, deck_head.cpp, deck_waves.cpp),
held by the tests above with no expected failure left: the decks' tempo
faders say their change as the tile's tempo does ("+1.6 %"), the
crossfader where it stands ("middle", "40 % left", "all the way right");
the waveforms over the decks say each deck's place ("deck A playing, 0:12
of 4:00"), a `snurra_drawn` of their own. Tab goes as the decks are read
-- the waveforms, deck A (its head, then its tile and the rest of it),
deck B and any after, the mixer and the crossfader, what else the layout
places, the row of buttons, the music -- set again after the event loop
once a layout, a deck count or a tile changes what there is
(`order_tabs`); Qt's order had been the one widgets were made in. The
ring is read from the window's first control: the focus starts in the
music's search, for typing. Space on a button Tab came to presses it
there: dj.cpp's own Space shortcut does so for a button that takes the
focus from Tab alone, as the tiles' do. A hot cue's number is black or white,
whichever reads on its flag (`snurra_ink_on`); the flags, the cue, the
loop, the beat lamps and the red playhead go through `snurra_mark_on()`
on the lane's ground. The head's quieter words -- the artist, the beats
to the next cue, the tempo's range -- are the placeholder's colour moved
to 4.5 to 1 on their own ground, again at each palette change, so a
host's palette is read too. qtkit 8d2bed8 darkened its dark palette's
blue for its words (#3876ad), and it stood 2.93 to 1 on the window as a
mark; `snurra_readable()` moves it by the least that holds both, 3 to 1
there and 4.5 under its words (#3978b0, 3.02 and 4.67).

## 3o. On air: the mix to an Icecast server {#broadcast}

Status:  settled 2027-01-01
Decides: broadcast

Every leading DJ program broadcasts, and the holder's word is that snurra
should exceed them in every metric (#fx-against-market). The decks' **air**
button sends what goes out to an Icecast server, as they play it
(`broadcast.h`, CONFIG_SNURRA_BROADCAST). Pressed with no server set it asks
which, as its menu does (a right-click, a finger held): the address as a
station gives it, the password, the format, the quality, the station's name
and genre. Nothing is sent anywhere until a server is named and the button
pressed. Red with the time while on air, amber while nobody hears it.

- **Fed as the recording is**: the callback copies the samples it sends out
  into a ring of ten seconds, a thread encodes and sends them, so a slow
  network is never heard in the room. Silence is sent too, and the output
  kept going for it: Icecast lets go of a source silent for ten seconds.
- **Refused or not reached at the start, it says so and ends; lost later,
  it is come back to** by itself, after 1, 2, 4 ... 30 s, until stopped.
  Somebody is at the settings the first time and playing a set the next.
  What was played meanwhile is not sent late.
- **MP3, Opus, AAC or FLAC**, those this FFmpeg can make, MP3 first as
  every listener's player takes it. Ogg's pages are a quarter of a second:
  as they come by default, two seconds of it wait to be sent.
- **The tune heard most is told** to Icecast's own page for it, beside MP3
  and AAC; Icecast takes none for Ogg. It can be turned off. The request
  follows no redirect, as the password is in it.
- **FFmpeg's `http`, not its `icecast`**: both make the same PUT, but
  `icecast` opens the connection without the caller's interrupt, and a
  server that takes the connection and says nothing could not be let go of:
  the button hung for as long as it pleased.
- **The password is in snurra's settings as written**, and the file is made
  the person's alone to read before it goes in: Qt leaves it to the umask,
  which here let every user of the machine read it.

Tested against a server made in the test (`broadcast_test.cpp`): each format
decoded again is the tone that was played, at 44.1 and 96 kHz; and against
Icecast 2.4.4 in a hull machine with a listener, 2027-01-01, which took all
four, showed the tune's name to MP3's and AAC's, and refused a wrong
password (`SNURRA_BROADCAST_TO=... a_real_server_takes_it`).

**On a phone https is the phone's own** (`snurra_tls.java`, as the lyrics'
is `snurra_web.java`): the kit's FFmpeg calls Qt's stand-ins for OpenSSL,
which find none in the app, and its every https connection fails with "I/O
error" before a byte is sent. A port on 127.0.0.1 takes FFmpeg's plain
request and hands it on over Android's TLS, certificate and name checked;
it is gone to on a thread of its own, so that stopping never waits for the
server, and why it was not reached is said. a5b6d4c gave FFmpeg the phone's
authorities, which was not the fault, and is taken out again. Carrying an
OpenSSL was refused here as for the lyrics: 8 MB for each ABI, and a library
to keep current.

**And so is an https address that is played**, a playlist's or a radio's,
2027-01-02: `snurra_proxy.java` is an http proxy on 127.0.0.1 that FFmpeg
reads through (its own `http_proxy`), asked for `http://host:443/path` and
going there over Android's TLS. The seeking, the playlists within playlists
and the redirects stay FFmpeg's, where a reader of our own by
HttpURLConnection would have needed each written again. Given in
`snurra_avformat_open` by the format's `io_open`, which HLS and DASH open
their pieces by too, so a piece on another server goes the same way; what a
server points on to is told back as the address to be asked for here. A
request must carry a word made at the start, and is refused without: a port
of 127.0.0.1 is every app's on the phone. The word goes no further than the
proxy. Any system whose FFmpeg has no TLS can be given such a way
(`snurra_set_https_way`), and the test gives one. On the emulator,
2027-01-02: an HLS stream on a public server played, sound and film, opened
by an .m3u handed over as a file manager does (`snurra_dj::open`); an
expired certificate and a server that is not there were refused.

**Over https against a real Icecast**, 2.4.4 in a hull machine with an
authority of its own, 2027-01-02: all four formats taken, the tune's name
shown, heard by a listener over https; a certificate not trusted, one for
another name and a wrong password refused. FFmpeg calls every TLS that fails
"Input/output error", so the button now says what it may be: the certificate,
its name, or no https on that port.

## 4. State

### The period, for dj-box {#period}

**Asked 2026-12-25** (dirigent snurra/52, from dj-box): dj-box, the
standalone deck snurra will run in, holds 10 ms from a hand on a platter
to sound -- periods of 128 frames at 48 kHz, two buffered, on its own
USB audio interface opened as `hw:` (no dmix), a control acted on within
one period. Until then snurra asked ALSA only a latency
(`$SNURRA_LATENCY_MS`, 40 ms) and let the device choose the period, and
the null and capture outputs were fixed at 480 frames, so nothing could
run, or be tested, at 128.

- **The period is asked** (`snurra_asked_period`, output.h):
  `$SNURRA_PERIOD_FRAMES` and `$SNURRA_PERIODS`, else the settings
  `audio/period_frames` and `audio/periods`, which are written only
  where somebody pins them -- absent, each output keeps its own default,
  so a later change of default reaches everybody who never chose. Frames
  16 to 4096, two to sixteen periods; a value outside is taken to the
  nearest and said. Nothing asked, ALSA opens by latency as before, with
  its floor of three periods (sec 4, *Audio*).
- **ALSA by period** (`output_alsa.cpp`): `snd_pcm_hw_params` asks the
  size and the count -- three unless asked, so dj-box sets
  `SNURRA_PERIODS=2` -- starts at a full buffer, wakes at a free period,
  and says at info (`snurra.output`) what was asked and what was granted.
  A card opened as `hw:` has no plug to convert for it, so the nearest of
  float, 32-bit, 24-bit in three bytes and 16-bit is taken and the mix
  converted in the audio thread into a buffer made before it runs;
  channels past two are silent (a DJ interface's second pair); the rate is
  the card's nearest to 48 kHz and the engine runs at it.
- **The null and capture outputs render at the period asked**, so the
  engine, its tests and the bench run at 128; each counts an underrun as
  a period finished more than a period after it was due -- when a card
  buffering two would have run dry -- once a run of such, and its longest
  render (`snurra_output::underruns`, `worst_render_us`).
- **The audio thread asks SCHED_FIFO** (priority min + 10) where
  `audio/realtime` says so, which it does not by default since 2026-12-30
  (#queue-depth), for every output, and said once at info when
  `RLIMIT_RTPRIO` refuses it; its buffers are `mlock`ed where
  `RLIMIT_MEMLOCK` allows. Not `mlockall`: the process holds Qt, FFmpeg
  and the library's pictures, and `MCL_FUTURE` makes an allocation fail
  past the limit. The rtkit decision above stands -- this is the plain
  rlimit, which dj-box grants in its own `limits.conf`; on a machine
  without swap, as dj-box is meant to be, anonymous memory is not paged
  out anyway, and what could be is the program's code.
- **What assumed 480** (found by running `deck`, `sound_fx`, `headroom`,
  `input` and `embed` with `SNURRA_PERIOD_FRAMES=128`, and the bench):
  the deck tests' own clock and block counts and one check that read a
  seek's crossover as the track (f5edd9b), and
  **key lock's search**, the one fault in the program: WSOLA chose each
  40 ms segment by a search of 720 offsets over 384 frames, all of it in
  the period the segment fell due, and four decks at one tempo reach
  theirs in the same period. At 480 that
  fitted (worst render 3.8 ms of 10); at 128 it did not: 3.6 ms in a
  2.67 ms period, 631 underruns a minute. The search is now spread over
  the frames out of the segment before, the same sums in the same order.
  The phase vocoder in its place (2026-12-31, {#stretch-sound}) makes each
  of its spectra so too: some sixty steps over the hop before it is due
  (`snurra_stretch::work`). Nothing
  else in the engine, the decks, the effects, the followers or the
  sampler allocates or sizes by the period; the engine's per-deck copy
  holds 8192 frames, above the 4096 a period may be. At 128: `deck` 51
  of 51, `sound_fx` 14 of 14, `headroom` 10 of 10; `input` and `embed`
  failed only where they fail at 480 too, or alone passed at both --
  the machines at load 150 to 200 (the train started in its crossing,
  the waveforms' scroll, four decks in 900 pixels, the FX chain's
  width, the input's year and its noise; the phone browser's 412
  folders past QtTest's five minutes, which ended the class: its last
  183 were run on their own).

**Measured** on the NAS (two reserved cores of a Xeon X5675, the rest at
load), `make bench`'s slots at each period, 2026-12-25; the null output,
since nothing may sound here:

| What | 480 frames (10 ms) | 128 frames (2.67 ms) |
|---|---|---|
| Output latency, null (one period) | 10 ms | 2.67 ms |
| ALSA, period asked, three buffered (ALSA's null device) | 30 ms | 8 ms |
| Play press to its first frame rendered, median / worst | 4.7 / 9.8 ms | 1.3 / 2.6 ms |
| ... to heard on the null output, median / worst | 14.7 / 19.8 ms | 3.9 / 5.3 ms |
| Load a WAV and play, to its first frame | 59 ms | 56 ms |
| A deck of MP3, at its tempo / 1.08 / key lock (% of a core) | 1.1-1.6 / 1.6-2.0 / 3.4-3.6 | 1.1-1.4 / 1.7-2.0 / 3.6-3.8 |
| A stem file's deck, plain / key lock | 1.7-2.4 / 4.0-4.5 | 1.7-2.2 / 4.4-4.8 |
| The engine with nothing playing | 1.0 % | 1.7 % |
| Four decks, key lock at 1.08, 60 s: underruns | 0 (0 before) | **1** (631 before the stretch fix) |
| ... their longest period rendered | 2.5 ms, 25 % (3.8 before) | 1.2 ms, 46 % (3.6 ms, 135 %, before) |
| ... processor taken | 14 % of a core | 16 % |

The one underrun left at 128 came with no render longer than half a
period: the thread woke late, on cores hull keeps for the run but as an
ordinary thread, the NAS at load 200 around it. That is what real-time
priority is for, and dj-box's thread has it; 128 frames cost the
engine 0.7 % of a core more idle, and a deck nothing measurable.

**Not measured here, and left for dj-box's hardware**: nothing a session
runs may sound on this machine, so no real card was opened -- the `hw:`
path (the format and channel conversion, what the card grants, its
timestamps, real underruns) is checked by reading the code and waits for
dj-box's interface. In test-run the thread cannot gain real-time
priority, so the figures are an ordinary thread's; dj-box's has
`RLIMIT_RTPRIO`. The control-to-sound part of its 10 ms is the MIDI
input's path to the deck's atomics, read at the next period's start, and
was not timed here.

### Measured against the others {#bench}

**The figures snurra is held to, 2026-12-24** (the holder: snurra is to
exceed rekordbox, Serato, Traktor, Engine DJ, VirtualDJ and Mixxx in every
metric; until then there were no figures to hold it to). `make bench` runs
`test/bench_test.cpp` (`SNURRA_TEST_CLASS=bench`, not part of `make test`),
which says each figure as `bench: NAME VALUE UNIT` and writes them to
`$(BENCH_OUT)`, `build/bench.tsv`. Run where the processors are the run's
own -- figures from the ml350 at load 100 are not figures:

    ~/.claude/tool/test-run --on nas --guaranteed 2 --time 50 \
        --needs qt6-base-dev,qt6-multimedia-dev,libavformat-dev,libswresample-dev,libswscale-dev,libasound2-dev,libxcb1-dev,ffmpeg \
        sh -c 'make -j20 all tests-build >build.log 2>&1 || { tail -40 build.log; exit 1; }; make bench'

About ten minutes of bench after the build. Measured on the NAS (two
reserved cores of a Xeon X5675, 3.07 GHz, 2011; the rest of the machine
at load 300), at -Os as shipped, twice, on the commit that brought
`make bench` (master 9f230c1): the two runs agree to within a few per
cent; the second's figures:

| What | snurra | How |
|---|---|---|
| Output latency, null output | 10 ms (one 480-frame period) | `engine.latency_us()` |
| Output latency, ALSA as it opens by default | 40 ms, 10 ms periods | ALSA's null device, which grants what is asked; a dmix of 1024-frame periods gets three, 64 ms (sec 4, the three-period floor) |
| Play press to its first frame rendered | median 4.7 ms, worst 9.8 ms | 60 presses at random moments; the callback that first advanced the deck |
| Play press to heard | median 14.7 ms, worst 19.8 ms | the same, plus the output's latency (10 ms here, 40 ms + on ALSA) |
| ... at dj-box's period, 128 frames | rendered median 1.3 ms, worst 2.6; heard 3.9 and 5.3 ms | `SNURRA_PERIOD_FRAMES=128`, 2026-12-25; and four decks with key lock for a minute, one underrun (#period) |
| Load a WAV and play, to its first frame | 59 ms | five loads |
| Start-up to the first window, `snurra FILE` | 240 ms warm, 330 cold (offscreen); 409 warm, 824 cold (X, Xvfb) | process start to the first exposure painted (`SNURRA_SAY_SHOWN`), five runs; cold has nothing kept from before |
| Start-up, `snurra --dj DIR` (40 tunes) | 337 ms warm, 437 cold (offscreen); 505 warm, 672 cold (X) | the same |
| Analysis, the tempo alone | 619x real time at a glance, 134x in full | CPU time, four minutes from memory |
| Analysis, the scan quick (beats, key, loudness, repeats, year, genre) | 359x real time (0.67 s for 4 min) | the pipeline from a WAV, CPU time; wall the same |
| Analysis, the scan in full (and sections, catchiness) | 59x real time (4.0 s for 4 min: hearing 2.0, sections 1.2, year 0.8) | the same |
| A deck playing an MP3 at its tempo | 1.2-1.5 % of a core | process CPU over 10 s less the idle engine's 1.0 %, 1, 2 and 4 decks |
| ... at 1.08, no key lock | 1.6-2.0 % | |
| ... at 1.08, key lock | 3.8-4.0 % | |
| A stem file's deck (five FLAC streams) | 1.7-2.4 %; 4.5-4.8 % with key lock | |
| Tempo, 33 steady beats 70-180 BPM, in full | 100 % right (within 0.05 BPM; 76 % before #tempo-octave, 21 % a half or a double), mean error 0.0006 BPM, beat lines within 3.9 ms | two minutes each, a phase of its own |
| ... at a glance | 100 % right (79 % before) | |
| Tempo, played loosely (±15 ms a hit) | 100 % right (80 % before: 170 read as 85), error 0.01 BPM | five tempos |
| Tempo drifting 2 % over the track | 100 % within 0.5 % of its mean (80 % before: 170 read as 85.2) | five tempos |
| Key, 24 keys x 2 progressions x drums or none | 100 % exactly, MIREX 100 % (75 % and 82.5 % before #key-relative: i VI III VII read as its relative major) | 96 one-minute pieces; the same at a glance, which on a minute hears it whole; the same by the network, whose teaching had such loops among its made pieces (#key-net) |

**What the figures found.** The tempo is read wrong at 70 (as 140), 150,
165, 170, 171.5, 174.2 and 175 (as their halves), and 180 (as 120): the
detector's weighting toward 120 BPM takes the half of a drum-and-bass
tempo, which `a_beat_is_found_to_the_frame` passes at 164 and 172 only at
the phases it tries. Every key missed was i VI III VII, read as its
relative major -- the same chords as that major's vi IV I V, begun on
the minor; the cadences are all right. Both are the detector's to fix;
the bench is how a fix is shown. **Fixed, 2026-12-24**: the tempo by
#tempo-octave, the key by #key-relative; the accuracy rows above are
from after, on the ml350 (accuracy does not depend on load), case by
case: every steady tempo, loose and drifting one right in full and at a
glance; every key right.

**Where the others publish a figure**, beside ours; none publishes all of
these, and none was measured here:
- **Latency: Mixxx's manual** says an audio buffer of 23-64 ms is
  acceptable with a controller, under 10 ms for vinyl control, and that
  with 23 ms "it will take approximately 23 milliseconds for Mixxx to stop
  the audio after you toggle the play button"
  (<https://manual.mixxx.org/2.5/en/chapters/preferences/sound_hardware>).
  rekordbox, Serato and Traktor publish a buffer setting but no figure.
- **Key: DJ TechTools' 2015 comparison**: a 24-song control test of
  major and minor triads -- the nearest to our made pieces -- rekordbox
  3.3.0 96 %, Mixed In Key 7 75 %, Serato DJ 1.8 67 %, rekordbox 4.0.2
  46 %, Traktor Pro 2.10 42 %, KeyFinder 1.26 33 %, VirtualDJ 8.0.0 4 %;
  on 66 real tracks keyed by six listeners, Mixed In Key 86 %, Serato and
  rekordbox 4 70 %, KeyFinder 65 %, Traktor 47 %, VirtualDJ 41 %
  (<https://djtechtools.com/2015/11/16/key-detection-software-comparison-2015-edition>).
  Old versions, other material: a direction, not a match.
- No published figure was found for any of them's start-up, analysis
  speed, CPU a deck, or tempo accuracy.

**Not measured**: the stems' separation (Demucs, an outside program; 13
min 50 s on the ml350's processors for 3 min 42 s, sec 3, and the NAS has
no torch); the DJ window's own drawing as decks play (the figures are the
engine's; a deck's render is held to a budget by
`a_seconds_audio_is_made_within_its_budget`, the pictures by the video
tests); latency through a real card (nothing here may
sound); the holder's music (no test reads it with known answers).

**Against Mixxx on the holder's music, 2026-12-24**: no answers are known
for it, so the tempo and key are held to another detector's --
`the_tempos_and_keys_of_files_named` (beats_test.cpp), with
`$SNURRA_TEMPO_FILES` a list of path, BPM and key read from a copy of
Mixxx's library (`~/.mixxx/mixxxdb.sqlite`, read-only; the files on the
NAS, read only), each file heard whole and nothing kept. 74 tracks: the
48 Mixxx keyed, twelve of a drum and bass album (Liquicity's "Memoirs")
and those under 112 or from 140 to 170 BPM; mostly house otherwise. Mixxx
is not the truth, so these are agreements. Before #tempo-octave and
#key-relative, and after:

| | before | after |
|---|---|---|
| Tempo within 0.5 BPM of Mixxx's, of 66 | 47 | 56 |
| ... its half or double | 14 | 4 |
| ... two thirds or three halves | 2 | 2 |
| Key the same as Mixxx's, of 48 | 8 | 8 |
| ... its relative / a fifth off / the other mode | 6 / 7 / 8 | the same |

Nine drum and bass tracks Mixxx reads at 172 to 175, and Mitch Murder's
"Interceptor" at 165, read at their halves before and right after; none
read right before is wrong after. One reads 175 where Mixxx has 87 (a
Camo & Krooked drum and bass remix, whose 175 is the DJ's tempo); three
of the Liquicity album stay at their halves, as does a 150 read as 75.
The key's rule moved one track's key on real music (Fred V's
"Paradise", Bbm to Db, which Mixxx has not keyed), so the 8 of 48 that
agree are the profiles' as before: the key on real music is the weakness
left, and the bench's made chords do not show it (#key-relative).
**After #key-bass**, the same day, on those and 39 more whose files
state a key (87 in all, 55 tunes with a key in their tags): of Mixxx's
48, 18 the same (8), 3 its relative, 8 a fifth off, 3 the other mode;
of the 55 tags, 28 the same (19), MIREX 65 % (47 %), and what mixes --
the same, its relative or a fifth -- 43 (32). Half right where the
published figures for rekordbox and Serato are 70 % and Mixed In Key's
86 %, on another set: the key is still behind them.
**After drum and bass's two-step** (#tempo-octave), 2026-12-25, on 94 of
Mixxx's (its 48 keyed, all 30 of Liquicity's "Memoirs" but the
continuous mix, and those under 112 or from 140 to 170): of the 84 Mixxx
gave a tempo, 76 within 0.5 BPM (70 before), 1 at its half (7: the six
drum and bass tracks and "Traces To Nowhere", left at 75 for 150), 3 at
two thirds or three halves ("I'm Through" at 117.33 for 176, two copies
of "Remember" at 126 for 84), and 4 other: "Nocturne" 106.50 for 107, a
tracker module at 120 for 90, Yotto's "Ghost Signal" 95 for 71.3, and
Camo & Krooked's remix of "Candy" at 175, its DJ's tempo, for 87. The
key on the tags is as above: none of what was tried after it did better
than chance (#key-bass), until a network was taught it (#key-net).

**A player to the system too, 2026-12-11** (a walk of the aims: a phone's
decks stopped with another app in front, and a keyboard's play key did
nothing). `app/now_playing.h` says what this process plays and takes play,
pause, next, previous and seek, for the player alone: a program embedding
the library says what it plays itself.
- **On a desktop, MPRIS over D-Bus**, which desktops' media keys and
  applets talk to; one name a process, there once it has played; stopped
  on a pause of every deck or tile, all of which play takes up again. A
  window following the decks is none. Media keys sent to a focused window
  work without it. TDE has no listener for MPRIS, so there a media key
  reaches snurra only focused, or through a KHotKeys entry of one's own;
  not grabbed here, since several windows would fight for it.
  (`a_desktops_player_controls_play_and_pause_it`.)
- **On Android, a service** (`snurra_session.java`). Measured on an API
  34 emulator first: played on behind one app, and frozen mid-tune once
  two more had been opened. It stays awake with four and the screen off,
  shows the tune on the notification and lock screen with a seek bar,
  takes a headset's button, and holds the audio focus: a call pauses it
  and its end plays on, another player's start pauses it for good. A
  pause on headphones pulled out is written and not tried, the emulator
  having no way to pull them. Wanted no permission of the person's.
- **A file opened from another app**, a file manager or a share
  (`app/opened.h`, `snurra_dj::open`): by its path where that can be told
  and read, so its beats and cues are its own, else read as the content
  it was given as, which needs no access to the phone's files. Played
  where nothing plays; beside a deck playing it waits on the free one, as
  a second snurra does on a desktop.
- **Back closes a menu, a dialog or a full-screen picture first**
  (`qtkit_back_key.h` since 2026-12-17, snurra's own before), then goes out
  of a folder entered (`app/step_back.h`), and then puts snurra behind,
  playing on. **Back is taken from Android before Qt sees it**, by the Java
  qtkit brings: Qt delivered it synchronously on Android's main thread
  while its own waited on that one for a drop-down's surface, and the app
  stood still for good, at the first try in each of two runs on the API 36
  emulator and in none of 40 since (2026-12-11). qtkit's also has a Back
  swiped beside a dialog, which Qt dropped before our filter heard of it.
- **Auto DJ** (`snurra_dj::mix_list`, 2026-12-11): the decks stopped when
  a tune ended, so a phone could play one at a time. "Auto DJ" by the
  browser's search takes the tunes listed, from the chosen one down (200
  at most), reads their lengths off the UI thread and unfolds them over
  the decks as the train a window would make of them: crossing on the
  bars where their beats are kept, each in the tempo of the one before
  however far that is (within 6 % until 2026-12-20) -- told from the beats
  kept, or from those found while it waits on its deck. Decided so because it
  is one mechanism, not two: a hand takes any deck as it does in an
  unfolded player, and the set can be rendered, recorded, or folded and
  opened in a window. A tune playing becomes its first, on its own deck.
  Next and previous -- the lock screen's, a desktop's -- cross over at
  once, the one left cut there. Its button's menu has
  "Shuffled" and "Round again at the end", the list put on the player's
  end again as its last tune comes in, so it crosses into it
  (`a_list_goes_round_again_and_is_shuffled_if_asked`). Tunes added to
  the list while it plays join it (f9feaa3).
  (`a_list_plays_and_mixes_itself`,
  `a_tune_playing_is_the_first_of_the_list`.)
  **Added to as it plays** (2026-12-11, the handoff's next candidate):
  a right-click on chosen tunes in the browser, "Add to Auto DJ", puts
  them after the list's last (`snurra_dj::add_to_mix`), on the same
  alternating decks as the list going round again -- the one append both
  use -- and into the list it goes round with. With no Auto DJ playing
  the entry reads "Auto DJ these" and begins one of them. A tune that
  cannot be read is passed over; an Auto DJ ended or begun again while
  their lengths are read takes none of them. Tested in
  `tunes_are_added_to_auto_djs_list_as_it_plays`.
- **A phone looked over, 2026-12-17** {#phone-audit} (the holder: "on
  mobile there are a lot of UI bugs, make more tests, like it is not
  possible to select or open some dirs in the browser").
  - **Larger text, and the Fold3's cover screen** (2026-12-18). With a
    font a little wider than the emulator's the cue page asked 320 px of
    the cover screen's 317: a deck's loop row put the time, the shape and
    the loop side by side. On a phone it is two columns now, the slider
    over the time and the loop over the shape; CUE and SYNC give up their
    padding before a letter; a lying fader asks two and a half lines; and
    a deck's tools row puts "continuous" and the crossfader side one under
    the other where they do not fit beside (qtkit's flow layout), which on
    the EQ page asked 350 px. Every section fits the cover screen, the main
    screen and the phone on its side, with the font as it is and with
    Android's "large" text (15 % larger); the test has all six.
  - **No folder opened while the music was being read.** Each piece found
    or tagged remakes the list under folders, every index gone, and Qt
    tells a double click by the index pressed: 10,000 tunes on a phone are
    minutes of it. A row is told by its name now (`library_view`), for a
    mouse too; and on a phone **one tap opens a folder**, as its file
    manager has it, a second tap of who taps twice ignored.
  - **The list slid on under the finger** while tunes came in above, its
    scroll kept and not its rows, so two taps fell on two tunes. The row at
    the top is held there (`snurra_library::take_anchor`), taken before the
    view has the model's reset, which forgets its rows first.
  - **Two rows of the list could be seen**, under the waveforms, the decks'
    faders and a line of "Up" with nowhere to go. A layout's part may say
    `not_in`, the sections it gives way to (layout.h): the lanes and the
    tempo are gone from "music" and "followers" held upright, the faders on
    its side, the jumps moved beside play there, since they stay; six rows and three, at the least.
  - "record" and "more" showed 24 of their 42 pixels, the drums' loop, mute
    and sounds one pixel each of a deck's half screen, the one-beat roll
    13; on 360 x 640 the FX and the EQ ran off the deck; the rack's small
    buttons were 24 and its scroll bar a mouse's.
  Found, and held, by `every_control_on_a_phone_is_whole_and_within_reach`:
  five sizes, every section, two tunes loaded; each control inside the
  screen, uncovered, a finger's size, its words whole, and all that is
  wrong in one list (`SNURRA_SHOTS=folder` for the pictures). And by
  `a_phones_browser_opens_every_folder_by_a_finger`: touches, names of
  every sort, at rest and while tunes arrive. Neither sees Android's own
  font or dialogs.
- **Nothing on Android opens a window of its own, 2026-12-17** {#in-window}.
  Qt 6.12 there aborts a Widgets program that makes a second window while
  an accessibility service runs, and TalkBack is one: snurra ended at the
  first menu opened (the API 34 emulator, `Failed to acquire deadlock
  protector for QAndroidPlatformOpenGLWindow::eglSurface()`). hydra found
  it; qtkit has the sheets.
  - `in_window.h` is the one file that names qtkit: its sheets for menus
    and lists, and here a cover for what is ours, a dialog or tool window
    with its title and a button to close it, the hints and the pictures. A
    host without qtkit, or with one before its sheets, has windows as
    before, so beerssh and fuzzypickles need do nothing to build.
  - **Message boxes stay Android's own**, which Qt has for them, makes no
    window for, and TalkBack reads. A picture that fills everything goes
    inside only while a reader runs; by itself it has the bars' room too.
  - **What is open hides what is behind from the reader.** Qt answers what
    is under a finger by the first child there, and that was the list
    under the menu. Told to qtkit, whose sheets all have it.
  - **A reader's double tap only toggles the row in the selection**: a
    folder could not be opened, and tunes tapped one after another were all
    chosen (`snurra_library::reader_chose`). qtkit's own helper for this
    is for lists of one choice.
  - **Qt's, and left**: where a program is not drawn edge to edge -- before
    Android 15 -- a finger exploring finds what is a status bar's height
    above it, `QtAccessibilityDelegate` giving `hitTest()` the view's place
    and Qt reading it as the screen's. Swiping from one to the next is
    right.
  - Tests: `nothing_on_a_phone_opens_a_window_of_its_own` presses and asks
    of everything in the phone's view; it found the search field's menu and
    Auto DJ's, both made by Qt itself.
- **As compact as TDE's programs, 2026-12-17** (the holder, through
  claude-guidelines: "A lot of our Qt apps seem to initially be designed in
  a strange way where all the widgets are much taller than they'd normally
  be"). Looked at beside Konqueror at the holder's 8 point font: rows,
  buttons and fields were its size, the browser's rows 19 px to its 20; the
  margins were not, 11 px round the decks and 9 again round the browser in
  them, where it has none. Now 4 round a window and between its parts and
  none round a part (`snurra_library::set_margins`, the layouts' files).
  A finger's sizes come only with a layout made for one, which only
  Android chooses by itself.
- **A button lit while something in it goes** (2026-12-17; the holder: "any
  of the buttons that has something active inside it, like the followers or
  FX should be coloured or highlighted"): green, `snurra_show_active`,
  whether what it opens is shown or not -- a phone's sections, the desktop's
  MASTER, X-Y FX and FOLLOWERS, FILL until it has been played. What counts
  is heard or moves by itself: an effect or a held pad, a drum loop, a loop
  or slip, an EQ or filter moved or a deck set to continuous, a follower
  on, the master's EQ or effects or a recording, Auto DJ
  (`snurra_dj_private::going`). Green rather than the highlight, which says
  which section is chosen. `a_button_is_lit_while_something_in_it_goes`.
- **Continuous play on a deck** {#continuous-play} (2026-12-17; the
  holder, 2026-12-16: "if we have continuous play mode set on a deck it
  picks up the next tune after it, if it is a mix like this, or if it's cut
  up into files (all files not just mixes) they play straight after each
  other, try to ensure there is no pause from file format jitter or
  complete silence"). "continuous" in a deck's tools row, a controller's
  `ch_N_continuous`; off each time the decks open, as Auto DJ is, since a
  deck that goes on by itself should be asked to. Auto DJ mixes over two
  decks; this joins on one, crossing nothing.
  - **What comes after**: the track after it in the mix, where a track of
    one was loaded; else the tune after it in what the browser lists now;
    else as the browser listed when it was loaded; else the next playable
    file in its folder, counted as people count. One that cannot be played,
    or is silence throughout, is passed over.
  - **A mix's next track has no join**: the end is moved, and the same
    reader goes on.
  - **Another file is joined by the engine, to the frame**
    (`snurra_deck::start_t::after`, `waits_for`): opened up to 30 s ahead
    on a deck of its own, it is not rendered until the one it waits for
    finishes, and then from the frame after, in the same period.
    **Not by the clock, the way a train's next tile starts**
    (`start_at`): the moment would be worked out some 300 ms before from a
    filtered clock, a few frames off as often as not, and every pause, seek
    and tempo move until then would have to be followed by a UI thread that
    may be busy. Told by the frames, none of that can open a gap. The UI
    puts the new tile in the deck's place within 50 ms, after the fact.
  - **The silence left out** (`sound_ends.h`): a file begins at its first
    frame over -72 dB and the one before ends after its last, so an
    encoder's padding a file does not own up to (an MP3 with no gapless
    tag; FFmpeg drops what is declared) and a track's empty end go alike.
    A quiet passage, and a record's surface, is over that and is kept.
    Measured over encodings of three seconds of tone
    (`what_an_encoder_adds_is_left_out`): nothing left of an untagged MP3's
    1103 frames in front but 5 in all, nothing added by FLAC, tagged MP3,
    Opus or Vorbis; raw AAC keeps some 26 ms, its priming ringing above
    the line and the stream saying nothing of it.
  - **Off its own tempo too.** The stretch reads up to 55 ms ahead of what
    it plays, and a deck ended when the source's end was read: with the
    tempo moved and the key locked -- the default -- the last 40 to 55 ms
    of every tune were never played, on a deck or in a render. It reads
    past the end now: what follows, where something does (`set_beyond`),
    else silence, and the deck ends where the end is heard. The next deck's
    stretch goes on from this one's (`snurra_stretch::go_on`), its first
    segment placed where it meets the last, so a tone cut in two at +6 % has
    no step in it steeper than its own
    (`a_recording_cut_in_two_is_whole_off_its_own_tempo`; without it, one
    24 times as steep at the cut). At the very last track's end key lock
    still lacks up to 15 ms, its search's reach.
  - **The deck stays as it is set** -- fader, gain, filter, EQ, tempo, key
    -- up to the join and past it. One recording cut into files, side by
    side and sounding up to the cut on both sides, keeps the level match of
    the one before, which a file at a time would step at every cut.
  - A beat effect held over the join is the old deck's until then and the
    new one's from the tile's swap, up to 50 ms later, its tail ringing on
    under it: audible as a moment's dry on a gate, not on an echo.
  Tested in `a_deck_plays_on_into_the_next_tune_with_no_gap` (four files of
  noise and one broken, captured and compared to the sample; and at +6 %)
  and `a_mixs_track_plays_on_into_the_next_of_the_mix`. Not yet: heard by
  the holder; a window's train, whose tiles keep their silences.
- **A set is kept as a file, 2026-12-17** {#set-files}. What a window's
  lanes were laid out as could be rendered and handed over and was
  otherwise gone with the window. `set_file.h`: a `.snurraset` is JSON, each
  track's file, place, times, part, tempo, key, EQ, level, envelope, stems
  and player inside, and the master's level, EQ and limiter; a value at its
  default is left out, so a later default reaches it, and a file from a
  newer format is refused in words. The state's own stream is not used:
  it is by position, and changes with the program (0.26's did).
  - "Save the set..." in a window's menu, again to the same file at once;
    in the decks on "render"'s menu, with "Open a set...". Opened by the
    file manager (a MIME type of its own), on the command line, by a drop
    into a window -- lanes below those there -- or loaded on a deck: across
    the decks, and where one plays on the deck alone, so nothing is cut.
  - Music is found where it was, else from the set's folder as it lay
    then, so the two move together. A track gone stays in its place,
    silent and named, and nothing after it moves.
  - Not kept: the master's effect, the followers, and the decks' filters
    and effects, which are a performance's. Not asked about on closing.
- **Auto DJ takes one track out of a mix, 2026-12-17** {#auto-dj-parts}. A
  mix's track chosen gave Auto DJ the whole mix. The state has `from_us`
  and `to_us`, the part of the file it is: the timeline counts it as that
  long, read from there, its beats from its own beginning
  (`timeline_of`, `snurra_node::timeline`), so a render and a window do as
  the decks do. "Auto DJ these" takes each track chosen; the button, from
  a track, the mix from there on as it was made. The wire's state is
  longer by the two, so a 0.26 and an older snurra cannot hand a player
  over to one another. Tested in `auto_dj_takes_one_track_out_of_a_mix`.
- **An icon**, the record as Android's shapes take it; it had shown
  Android's blank one.

**Audio, built 2026-11-12** (the holder: "start on the audio output and
how it acts when windows are connected and disconnected"). The shape is
sec 3a's:

- **A deck per tile** (`src/deck.*`): a reader thread decodes ahead into
  96 blocks of 1024 frames; the callback takes them through two lock-free
  queues (`src/spsc.h`) and atomics -- no lock, allocation or I/O in the
  callback. A block not there yet is silence and the position holds.
  Play/pause and level are slewed over 5 ms, so neither clicks.
- **Sources** (`src/source.*`): a file through FFmpeg (resampled to
  stereo float at the engine's rate; a seek decodes forward from the key
  frame and drops to the exact frame); `tone:<hz>` for trying an output by
  ear; `snurra-test:ramp`, whose samples are their own frame index and
  gain, for the tests; anything else is silence, so an unplayable name is
  still a tile.
- **The engine** (`src/engine.*`): one per process, decks in 64 atomic
  slots summed in the output's callback; a deck leaves at a time to come
  and is deleted only after two callbacks without it.
- **Outputs** (`src/output*`): an interface called with the buffer and
  the shared-clock time its first frame is heard. **ALSA** (`alsa:default`,
  shared, the default; `alsa:hw:...` exclusive), latency asked for by
  `$SNURRA_LATENCY_MS` (40 ms by default) and taken as granted, unless a
  period is asked (#period, 2026-12-25) -- but
  by default **never fewer than three of the device's periods**
  (2026-12-14): a dmix fixes its period, the ml350's at 1024 frames, and
  40 ms of it is two, so the thread had to be back within 21 ms every
  period. The holder heard the decks stutter; the session log held
  "9850 underrun(s)" from one evening, and writing silence with no work
  at all through that dmix underran 348 times a minute at load 14 (136
  even under rtkit's real time), three periods none at load 25, four
  none at 30. Not the bass follower, measured the same night: two decks
  15% of a core, 16% with it on. Tested on a loopback dmix of 1024-frame
  periods (`alsa_keeps_three_of_a_dmixs_periods`). End to end on the
  ml350's own dmix, the player playing a silent file for 30 s at load
  26-29: at 40 ms 227 underruns and a worst clock error of 7.3 ms; with
  the floor none, and 74 us. (A loopback dmix of the same periods let
  snurra pass at 40 ms while a bare writer underran there, so the test
  holds the buffer's size, not the timing.) **Real time through
  rtkit was not taken** (2026-12-14): rtkit runs here and grants SCHED_RR
  10, but only to a process capped by RLIMIT_RTTIME, which kills the
  whole player if the thread ever runs 200 ms without blocking -- a
  player ended mid-set is worse than a stutter -- and three periods
  already held at load 36 without it. They came back at three, and the
  answer is the queue's depth, below, and no real time by default;
  **null**
  and **capture:<dir>**, paced by the clock, for no sound card and for the
  tests. `$SNURRA_OUTPUT` chooses; one that will not open falls back to
  null, said (`qWarning`: stderr here, logcat on Android). PortAudio was
  planned first, but its headers (`portaudio19-dev`) are not installed
  here; AAudio waits for its platform.
- **The queue's depth** {#queue-depth} (2026-12-30; the holder heard
  snurra stutter with music alone, the ml350 at a load of 150, its busiest
  threads waiting for a processor 73 to 81% of the time they wanted one).
  Three periods, 64 ms, asks the thread back within 21 ms, every time; the
  same dmix holds 384 ms. So the depth **follows how late the thread comes
  back** (`snurra_queue_depth`): three periods while it is in time, which
  keeps a fader quick; a period deeper each time less than one was left,
  before it runs dry, two where it did, up to a quarter of a second; and a
  period shallower after a minute that would have borne it. Not heard: the
  frames are one line whatever the depth, and every start and jump is
  placed by `latency_us()`, which says the depth now. Each change is said
  at info, with how late the thread was. AAudio goes deeper a burst at a
  time by its own count of underruns, and comes back only with a new
  stream. Where a latency or a period is asked
  (`$SNURRA_LATENCY_MS`, #period), it is held as asked.
  **Rejected**: a deep queue always (a DJ's fader a quarter of a second
  late on an idle machine); raising the thread's priority, which the
  machine's flaws would then be paid for with. Tested in
  `the_queue_deepens_when_late_and_comes_back` and, through a dmix with a
  render 30 ms long, `alsa_keeps_three_of_a_dmixs_periods`.
  **No real time unless asked** (the holder, by dirigent, 2026-12-30: "we
  don't want to use RT hacks to bypass issues in design and performance.
  We allow the user to set this of course but not by default as it is very
  dangerous if flaws exist"): `audio/realtime`, or `$SNURRA_REALTIME=1`,
  for the outputs' and the inputs' threads alike; dj-box is to set it.
  **A deck's reader is two seconds ahead**, not half of one: the other
  thread the sound waits for, held up as easily and by a sleeping disk or
  a network besides. A deck that runs dry all the same is counted
  (`ran_dry`) and said at info, which it never was; how deep the output's
  queue is does nothing for it.
  **And what snurra starts is behind the sound**: Demucs and Whisper ran
  at snurra's own priority, Demucs with a thread a core, and now run at
  nice 10 as the scanner's threads do (`snurra_step_back`).
- **`qt[:<device>]`, Qt Multimedia's QAudioSink** (`src/output_qt.cpp`,
  2026-11-12): the plain fallback sec 3a names, and Android's output
  until AAudio. Pull mode, on a thread of the sink's own; a pull is heard
  after what Qt still holds ahead of it, and what the platform holds below
  Qt is not Qt's to report, so this one plays late by that -- the trade
  sec 3a accepts for it. Built where Qt Multimedia is (`snurra.pri`;
  `SNURRA_QT_AUDIO=1` for `snurra.mk`), so "tiny" is not charged for it
  on a desktop that does not want it. **It cannot run on this machine**:
  Qt's audio on Linux is PulseAudio only, and no server runs here
  (measured: no outputs, with either backend asked for), so it falls back
  to null; it is proved on the Android emulator instead.
- **Every output's clock is one filter** (`snurra_heard_clock`,
  `snurra/output.h`): the median-nudged prediction below, taken out of
  the ALSA backend so the QAudioSink one has it too, its pulls being of
  any length. The loopback test measured the same 0.03-0.05 frames
  after the move.
- **The shared clock** (`src/clock.h`) is `steady_clock` in microseconds,
  one for every process on a machine and never stepped. Tile states carry
  positions in microseconds, so a taker can be in step to a frame. Every
  frame/microsecond conversion rounds, through `clock.h`; truncating ones
  lost up to a frame each, the same way, and put two decks two frames
  apart.

**Seeking is to the sample** (the holder, 2026-11-12: "since we are a DJ
program, our seeking api needs to be very precise"). A seek lands on the
very frame playing through would reach, for every codec; a handover's
taker hands on the giver's exact (frame, time) pair, never a moment
re-sampled and rounded on each side. A deck plays whole frames, so two
decks in step are within half a frame of each other and no closer --
closer would need the taker resampled by a fraction, which nothing yet
asks for.

**Bytes still arriving, built 2026-11-12** -- the library's centre
(sec 1). `snurra_bytes` (`src/source.h`) is what a consumer implements to
have snurra play from its transport: read at an offset without blocking
(how many are here, 0 for not yet, -1 past the end), `has` for a range,
`want` for where the reader goes next -- fuzznet's playhead -- and
`wait`. FFmpeg reads it through custom I/O on the deck's reader thread,
which may block: a missing byte blocks the reader, the deck has no
blocks, and the output plays silence with the position held, so the
callback still never waits. A seek or a close interrupts the wait. A
deck takes `bytes` in its `start_t`. fuzzypickles' contract, held to the
sample (`deck_test`, WAV, FLAC, MP3, over a transport whose ranges the
test sets, driven as an output drives it):

- where the bytes stop, it holds, silent, and on arrival goes on from the
  very next frame, sample for sample the file;
- a seek into what is not here waits at the target and asks for it, and
  lands on the target when the bytes come;
- a play before any bytes waits, and begins at frame 0;
- bytes all here seek exactly as the file does.

What building it found and fixed:

- **Every playing deck was anchored**, so a newly opened file skipped
  what passed while it opened -- its first 80 ms on ALSA -- and one still
  arriving would skip all it waited for. Only a handover's taker anchors
  now (`start_t::anchored`).
- **Seeks were in the right place with the wrong sound.** A lossy
  codec's frame overlaps the last, and MP3 borrows bits from earlier
  frames, so a decoder restarted at the target differs for a frame or
  two. A seek now decodes from a pre-roll -- four codec frames, or the
  codec's own (Opus 80 ms), and a resampler's history -- and drops it.
  `codec_test` requires every sample after a seek to equal played
  through: exact for WAV, FLAC, ALAC, MP3, AAC, Opus and Vorbis; MP2 and
  AC3 within two 16-bit steps, since their decoders dither from a state
  no seek can rebuild (eight times the pre-roll changed nothing).
  Without the pre-roll, Opus and an MP3 seek over bytes fail.
- **Matroska, WebM and FLV are placed by packet, not by time** (2026-12-20,
  `learn_packets`). They write times in whole milliseconds, YouTube's WebM
  writes its first as 0 where it is -7, and FFmpeg drops Opus's pre-skip
  only when played from opening, not after a seek to the front. So such a
  file played 7.5 ms early after any seek against played through, found on
  the holder's mixes as .webm beside the same sound repacked as .opus
  (30 files, 2026-12-19): the .opus was exact. Its packets are one length,
  so a time nearly right names its packet. Vorbis's are of two lengths and
  keep their times, +-0.5 ms. A grid kept from such a file is found again
  (`tempo_version`); one carried over to the .opus by hand is 6.5 ms late.
  **Each sound of a file by its own packets** (2027-01-01): the length was
  learnt at the opening, of the first sound, and a stem chosen after it was
  placed by its mix's -- FLAC's 4608 samples by AAC's 1024 -- so after
  every cue or jump a deck's stems were up to 2 ms from their mix, since
  stems came (2026-12-12). FLAC's length is read from its own header, as
  FFmpeg gives none for it in Matroska.
  **An MP4 made of what was an FLV or a Matroska** keeps their whole
  milliseconds in its finer times: 1024 samples said to be 1014 or 1058,
  and after a jump it was up to 18 samples out. Its index tells
  (`uneven_times()`), with nothing read.
- **Why other players trouble over .webm** is the ending: Android and many
  players take it for a film and leave it out of the music, though they
  decode the Opus in it; .opus (Ogg) is listed as music. Repacking with
  `ffmpeg -i x.webm -c copy x.opus` changes the container alone.
- **WAV over arriving bytes never started**: FFmpeg's WAV reader seeks
  past the audio for trailing chunks, and stream analysis reads five
  seconds to estimate what the header says. Bytes not all here open as a
  stream, unseekable, with a fifth of a second of analysis; a format that
  cannot (MP4 indexed at the end) opens seekable and waits, which is
  honest -- it cannot play before its index arrives.
- **A short forward seek is read through, not seeked**, so the reader
  now says where it waits whenever it waits.
- **A packet cut short by a wait given up comes back marked corrupt**;
  it is dropped rather than decoded into the stream.

**What it costs, and is not fixed:** an exact seek in an arriving MP3
without a TOC needs the bytes before the target -- FFmpeg's accurate MP3
seek reads forward from the last frame it knows, since a CBR stream's
byte positions are not exact -- so it asks from the edge of what is
here, and waits for all of it. A fast seek (estimate, then refine) would
trade exactness for time; not built, and the DJ requirement argues
against it as a default. The length of bytes not all here is the
duration's estimate, not the last packets'.

**-O2 faster than -Os, 2026-11-14: a code smell, and it was the code.**
The holder, on an -O2 exception made for the picture and the analysis:
"-O2 being faster than -Os is a code smell, please research this deeper
before deciding on an exception". The exception was taken back, and perf
on each, built both ways, found what -Os left undone -- each a habit of
code leaning on -O2, not a reason to change flags:
- **The picture's conversion** (`to_rgb`, a 4K frame shown 1280 wide,
  benchmarked alone): the `wide` and `interleaved` tests read each
  sample inside its loop, which -O2 hoists and -Os does not (a sixth of
  the time); a row-sum array written a sample, which -O2 vectorises; a
  float divide a pixel; `qRgb` left a call. With 8-bit planar loops that
  test nothing a sample, each 8-bit pixel summed straight from the
  film's rows, a reciprocal a column and the pixel packed in place: -Os
  24 ms a frame to 12 to 14 (-O2 15 to 9), under the 16.7 a picture at
  60 allows; images identical, hash for hash, at four widths and both
  branches. Earlier, under load and before the helpers were forced
  inline, the tile had shown 6 pictures a second at -Os against 44 at
  -O2.
- **The analysis** (`beats.cpp`): 44 % of its time in libgcc's
  `__mulsc3`, `std::complex`'s C99 multiply with its infinity and NaN
  handling, which -Os calls for every FFT product where -O2 inlines a
  fast path; and `std::abs` on a complex is `hypotf`. Written out in real
  arithmetic, with a square root for the magnitude: a minute 0.93 s to
  0.42-0.48 at -Os, the same as -O2; the holder's 48 Mixxx-analysed
  tracks 320 s to 149 s, every key, BPM and fit the same.
- **Key lock** (`snurra_stretch::step`, in the audio callback): the
  same lens found it -- 7.9 % of a core a deck at -Os, 2.8 % at -O2, 43 %
  of it in `at()`, left a call clamping its index for every sample of
  every offset of the WSOLA search. The window is all here once
  `have()` has run, so its channels are summed once into buffers made
  with the stretch, the same sums in the same order: 2.5 % at -Os (1.4
  at -O2), bit for bit the same output, and every key-lock figure in the
  suite unchanged.
- **Sanitizers over the day's new code** (the estate, the picture's
  bands, the stretch's buffers, the DASH lock; the whole suite under ASan
  and UBSan): no report from snurra's code; two from fuzznet's, both a
  qsort of a NULL array when a fresh node's catalogue is empty
  (`local/rpc.c` 2822, 2823) -- reported to it (inbox 20261114T0146Z).
- **The deck's callback as a whole** (a tone, EQ in with a band killed,
  varispeed at 1.03): 1.35 % of real time at -Os, 1.27 % at -O2 -- no
  smell there; nor in the waveform's peaks, a minute's file in 77 ms at
  -Os and 80 at -O2. So the lens stopped.
The player stays -Os throughout. What the forced inlining and the row
bands kept cost: 29 KB of code (538369 to 567498 bytes).

**A tile ticking on its deleted deck, 2026-12-10, found and closed.**
AddressSanitizer over the whole suite, run for the effects' new callback
code, stopped in the window that follows the decks: a tile dropped from
its window has its deck retired at once and is itself deleted from the
event loop, and where the engine's sweep came first its tick read the
freed deck. A menu or a dialog open holds such deletes back for as long
as it stays, so this was no matter of microseconds; a test that holds the
tile for half a second died of a division by a garbage rate in an
ordinary build. Closed where decks are deleted rather than at each place
that retires one: a tile keeps a token of its deck (`snurra_deck::keep`),
and the engine, which takes the deck out of the mix at its moment as
before, deletes it only once nobody keeps it. Tested in
`a_deck_outlives_the_tile_that_reads_it`; under ASan the whole suite is
clean (run as `make tests-build TEST_BUILD_DIR=<scratch> QMAKE="qmake6
CONFIG+=sanitizer CONFIG+=sanitize_address"`, then the binary it makes
with SNURRA_FUZZNETD set as `make test` sets it). Again 2026-12-13, after
four runs of GUI work: no report. Two tests failed under it, both of
the test's own timing: the video drawer one frame further behind once
(passes alone, 3 of 3), and slip's control every time -- the test set
its grid after a 1.5 s wait, and the tune's analysis, slower under
ASan, finished later with no beat and undid it, so the loop was a
jump's length. Only the analysis sets a tile's grid and every hand
edit needs one first, so no person can meet that race; the test now
keeps its grid in the cache before loading. ThreadSanitizer over the whole
suite the same day: 1,663 reports, none with snurra's own code at the
top of either access -- Qt's queued calls handing a captured vector
between threads, FFmpeg, libdbus's own lock order -- and three failures
of timing under its slowdown, one of them the beat loop's grid undone
as slip's was; the three tests that waited out the analysis that way
now keep their grids in the cache too.

**A double free playing DASH in a tile, 2026-11-14, found and closed.**
Once in a full suite, `an_hls_stream_plays_and_seeks(DASH)`'s tile aborted
with "double free or corruption"; under AddressSanitizer, 3 runs of 10.
FFmpeg's DASH demuxer calls libxml2's `xmlCleanupParser` after each
manifest, which frees process-wide state, and a tile's sound and picture
readers open one DASH URL at once: both cleaned up, one freed what the
other had. Every `avformat_open_input` now goes through
`snurra_avformat_open`, which lets one thread at a time open a URL or a
`.mpd` (a local file as before); under ASan, 0 in 20 since. QtTest's
crash handler then printed "Received signal 6" 2.4 million times until
the suite's 256 MB file cap ended it, so the test binary now gives every
class `-nocrashhandler` (and allows no core file): a crash ends the run
there. That rests on QtTest's documented option -- an abort sent from
outside was tried to show the difference and did not reach the handler
either way, so the loop itself was not reproduced.

**Built for size, 2026-11-13** (sec 1: tiny, held deliberately):
`-Os` with sections collected (`--gc-sections`). The `-Os` stood in
`QMAKE_CXXFLAGS`, where qmake's release `-O2` follows it and wins, so
it was never in force; in `QMAKE_CXXFLAGS_RELEASE` in its place, the
player's code went from 716906 bytes to 522752 (27 % less), and the
suite -- whose handover tests run the real player -- passes on it.

**Sanitizers, 2026-11-12:** the whole suite under ThreadSanitizer, and
under AddressSanitizer with UBSan, both built out of tree with qmake's
`CONFIG+=sanitizer CONFIG+=sanitize_thread` (or `sanitize_address
sanitize_undefined`), the snurra the tests start included: no report.
Each was shown live first by a deliberate race and a deliberate heap
overread, both reported. `test/main.cpp` sets
`QTEST_DISABLE_STACK_DUMP`: QtTest's crash handler re-faulted and
re-attached gdb 361 times in 281 s on a fixture's overflow.

**Sanitizers over 2026-11-20's new code** (the timeline and its source,
unfold and the conductor, the listeners, MIDI, the deck view on the wire):
its nineteen new tests run one by one under AddressSanitizer with UBSan,
built out of tree with qmake's `CONFIG+=sanitizer sanitize_address
sanitize_undefined`, the player the handover tests start included, leak
reports off (Qt's own at exit): all passed, no report. The runtime was
checked live in both binaries (linked, and answering `ASAN_OPTIONS=help=1`);
no deliberate fault was planted this time. The window's sockets came after
this run.

**Fuzzing, 2026-11-24, the first:** libFuzzer with ASan and UBSan over
the parsers of outside text -- `.srt` subtitles (they come beside
downloaded films), ASS dialogue, the wire's `decode`, playlists and cue
sheets -- each harness a few lines that link only the file it tests:

    clang++ -std=c++17 -g -O1 -fPIC -fsanitize=fuzzer,address,undefined \
        -Iinclude fuzz.cpp src/subtitles.cpp src/wire.cpp \
        $(pkg-config --cflags --libs Qt6Core Qt6Gui Qt6Network) -o run
    ./run -max_total_time=180 -rss_limit_mb=2048 -max_len=4096 corpus

(playlists and cue sheets link `src/source.cpp src/bytes_input.cpp` and
FFmpeg's four libraries, and write each input to a file first). Two
found, both in three minutes. **The wire:** a frame whose list counted
past its bytes made Qt's own `QList` reader reserve that count -- 140 GB
-- an out-of-memory under ASan that stopped the fuzzer there; in a plain
build the machine refuses the allocation and Qt passes it over, so no
user saw it. Lists now go through `snurra_read_list`, which refuses a
count past the bytes left (tile_state.h). **The `.srt` time:** twenty
digits of hours overflowed the sum in 64 bits, undefined behaviour; each
field is now six digits at most, past any film. Both are pinned by tests
in `subtitles_test`, but the plain build behaves the same with or
without either fix, so their sabotage was checked in the harness: the
fixes taken out, it reports the overflow and the out-of-memory again;
with them, nothing. Then over a million runs of the three text parsers
and 220,000 of playlists and cue sheets found nothing more.

**Sanitizers over 2026-11-21's new code** (the EQ's knobs and joining,
the library's scan number, the way to and from the decks, the window's
bar, panel, new lanes, ruler and one picture): the fourteen tests that
cover it run one by one under AddressSanitizer with UBSan, built out of
tree from a worktree at f43591b with the same qmake flags, the players
the handover tests start included, leaks off: all passed, no report.
The runtime was checked live in both binaries as before; no deliberate
fault planted.

**Sanitizers over 2026-11-22's new code** (a window following the decks
and the way back, the window staying after "Open in the decks",
mplayer's options, standard input's reader thread): the four tests that
cover it run one by one under AddressSanitizer with UBSan, built out of
tree as before, the players they start included, leaks off: all passed,
no report. Under ThreadSanitizer (a TSan player given by `SNURRA_BIN`)
the stdin and options tests passed and reported races -- every frame in
QtGui's and QtCore's pooled threads, none in snurra's code or the stdin
thread (a `std::thread`), and as many from
`started_with_nothing_it_plays_nothing` (2026-11-13), which plays
nothing: Qt itself, not built for TSan, not this code. The 2026-11-12
TSan run's "no report" predates whatever of Qt's pool those are.
cppcheck over the files changed since 2026-11-18: nothing real (the
`!self` above again; a `QPointer` checked in a later lambda).


**Sanitizers again, 2026-11-12, after the session's new threads** (the
stretch in the callback, the picture's, beats' and bytes' readers, the
facade): ThreadSanitizer found a use after free in the player at exit
(fixed 408996a) and, through its timing, a train's next tile sounding
early (fixed ff46f88). What it reports since all comes through
libraries not built with it -- Qt's own handover of a queued call or an
X11 event between its threads (the waveform's columns posted to the
main thread show as snurra's), and FFmpeg's frame threads and atomic
reference counts -- each read in full; a suppressions file was written
and dropped, since `race:` matches a library anywhere in a stack and so
would hide snurra's own races run through Qt. Under it the ALSA
handover test measured 1.0 frame against its 0.25 bar, the callback
several times slower; it passes without.

**AddressSanitizer with UBSan, 2026-11-13, after the library, tags,
beat cache, chapters, cue sheets and sorting:** no report over the whole
suite. One timing bar fails under it and not without: the first picture
after a 9 s skip into a 1080p long-GOP file (`video_test`) lagged the
sound 133-156 ms in four runs against its 150 ms bar, where the plain
build measures 6-50 ms in five -- the instrumented conversion of some
290 decoded frames, not a fault.

**Static analysis, 2026-11-18, the first run:** cppcheck (warning,
performance, portability) and clang-tidy (bugprone, clang-analyzer) over
`src/` and `app/estate.cpp` -- nothing real. The ones that look like it
and are not: a division by a sample rate of 0 (`source.cpp`, unreachable:
`swr_init` refuses that rate and `append` returns first), null `m_loop`
and `m_title` (always made in the constructor), a `!self` checked twice
(the second in a later callback), a frame size cast after a 16 MB cap.

**Codecs keep time, measured** (`codec_test`, the holder 2026-11-12:
every codec added gets tests of how it keeps time against other files,
so timing faults are found and fixed before anything depends on them). A
reference of chirps at known times is encoded by the `ffmpeg` program
into WAV, FLAC, ALAC, MP3, AAC, Opus, Vorbis, MP2 and AC3, at 48 and
44.1 kHz, decoded through `src/source.cpp`, and each chirp found by
correlation to a fraction of a frame. Every codec must seek to within a
quarter frame of played-through and report the length it plays; every
codec that carries its priming and padding must also play as written,
to a quarter frame and to the frame in length. A new codec is a new row
in `every_codec_keeps_time_data`. What the first run found, all fixed in
the source:

- **Priming dropped twice.** FFmpeg 7.1's decoder drops MP3's encoder
  delay and Opus's pre-skip from the first frame but leaves its pts on
  the dropped start; read, they played 956 and 312 frames early. A first
  frame at the first packet's pts, shorter than that packet, now counts
  the difference.
- **A resampler restarted off its grid.** After a seek a 44.1 kHz file
  sat up to half a frame off played-through, since only every 147th
  input sample lands on a whole 48 kHz frame; the restart now skips to
  the next grid point.
- **Vorbis at 48 kHz seeked 465 frames off** (the best-effort timestamp,
  as above).
- **Coarse raw timestamps.** Raw AC3 at 44.1 kHz counts 3134.69 ticks of
  1/90000 a frame as 3134, so a seek lagged 50 frames by the fifth
  second; a frame's index (pts / duration) is exact, and is used.
- **Lengths from the last packets**, not the stream's duration: Opus's
  counts its pre-skip, MP3's its padding, and AAC in MP4 played its
  final frame's 768 padding samples. Ogg shortens the last packet by its
  discard and names it too; MP3 does not shorten it; a last packet as
  long as its predecessor is taken to still hold its padding.
- **Raw MP2 and AC3 play late by their encoder's delay** (481 and 256
  frames from FFmpeg's encoders): the format carries no word of it, so
  every player hears it so, Mixxx included. Recorded, held constant (no
  drift), and seeks still agree with played-through to the sample.
  Correcting it would need a delay assumed per encoder.

**A handover is a crossfade over one stretch of that clock.** The taker
builds its tiles with their decks *held* silent and *anchored* to the
giver's sampled position, so each plays whatever frame belongs to each
moment; once all are in step (500 ms at most) it sends READY with the
earliest moment it can sound. The giver takes the later of that and its
own (latency + a period + 20 ms for the COMMIT to cross), fades out over
50 ms from then, sends COMMIT with the moment, takes the tiles out of its
window at once, and keeps their decks sounding until the fade has been
rendered; the process ends when the engine is idle. The taker fades in
over the same 50 ms. Straight-line fades, because the two play the same
samples in step and straight lines then sum to one. A taker whose giver
disconnects, or sends no COMMIT within 2 s, fades in on its own.

**The handover base, built 2026-11-11** (the holder: "a good base for the
window connection/disconnection to make them as seamless handovers as
possible so we avoid dropouts and performance spikes", with dummy
controls; each tile very compact but resizeable).

- **A process per tile**, listening on `<runtime>/snurra/<pid>.sock`
  (`$SNURRA_RUNTIME_DIR` overrides); peers are found by listing the
  directory. Messages are length-framed QDataStream (`src/wire.*`).
- **The handover overlaps by design:** OFFER (states, each position
  stamped with when it is heard) -> the taker builds the tiles, in step
  and silent, and answers READY -> the giver fades out and sends COMMIT
  with the moment -> the taker fades in over it, and the giver goes once
  its fade is heard. No READY within 2 s: ABORT, and the giver plays on
  -- a failed handover costs nothing.
- **Pulling a tile out** starts a new process with `--adopt`; it
  connects back and asks for the tile by token, and the group plays it
  until READY. 8 s for that, as a process has to start.
- **No spikes:** a tile's states travel, not its widgets; the taker
  inserts every tile and lays the grid out once with updates held; a
  drag asks every peer where its window is as it starts, so the answers
  are in by the release and nothing waits on a socket mid-gesture.
- **Snapping (X11):** a lone tile dragged by its title moves the window;
  let go within 24 px of another snurra's right edge it joins as the
  next in a train, of its bottom edge as a lane below. In a group, a
  tile dragged out of the window and let go is pulled out there.
- **Joining by drag and drop (Wayland), built 2026-11-12:** where a
  program can neither place its windows nor see the others', a tile's
  title starts a drag and drop (MIME `application/x-snurra-tile`: its
  socket and index). Dropped on another snurra, that window shows a strip
  on the nearer of its right and bottom edges while the drag is over it,
  and on the drop asks the giver for that one tile (`MERGE_INTO` with an
  index) -- the same handover as a snap. Dropped on nothing, a tile of a
  group is pulled out; a lone tile stays. The window's bare frame beside
  the tiles moves it (`startSystemMove`), everywhere. `SNURRA_DRAG=dnd`
  chooses this on X11, which is how it is tested:
  `a_tile_dragged_onto_another_window_joins_it` runs two snurras in a
  private Xvfb and drags with xdotool through XTEST -- joined on the
  right, pulled out onto nothing, joined below. A drop handler that
  ignores the drop fails it. Not shown: that a Wayland compositor
  carries it the same way; none is installed here.
- **A tile:** a title that is the handle, a handle for the controls,
  close; a waveform, with the playhead, where a click seeks; the
  controls, when out: play/pause, the deck's position, a level.
- **The waveform is the file's, built 2026-11-12** (`src/peaks.cpp`): the
  loudest sample of either channel in each of 1024 columns, read on a
  thread of its own from a source of its own -- never the deck's -- and
  filled in left to right as it comes; drawn a line a pixel, scaled to
  the loudest read so far, as Mixxx's visual gain does (a tone at an
  eighth of full scale was two pixels of flat line). Until then, and for
  a name with no audio, the stand-in bars from the name. `deck_test`
  checks the columns exactly (silent, half, quarter, silent read as
  0, 0, 0.5, 0.5, 0.25, 0.25, 0, 0) and that a tile closed mid-read stops
  at once; without the stop, it read all sixty seconds. Seen in Xvfb: a
  swelling tone draws its diamond. A host's bytes are read for it too,
  where the host allows a second read (embed.h).
  About 26 characters wide, 14 at least, frameless with a size grip.
  Opened at the pointer, clamped to the screen it is on (2026-11-12; it
  was not clamped, and by the corner opened half off the screen), shown
  in Xvfb: `a_tile_opens_at_the_pointer_clamped_to_the_screen`. An Xvfb
  with no window open reports the pointer where it started however it
  is moved, so the test opens one first.
- **mplayer's keys, 2026-11-12** (sec 1: snurra is to replace it): space
  or p plays and pauses, the arrows seek 10 s and a minute, page up and
  down ten minutes, 9 and 0 (/ and *) the level by mplayer's 3, m mutes
  and comes back, q and escape quit -- on the tile last touched, else the
  first with its controls out, else the first; one played from the keys
  has its controls pulled out first (sec 3c). Nothing in a tile takes
  focus, or space would press whatever button had it. Driven through
  XTEST in Xvfb (`mplayers_keys_drive_the_tile`): paused, each seek
  moves by exactly what its key says; a handler that ignores the keys
  fails it at the first.
- **FFmpeg's errors only, 2026-12-13**: the player sets FFmpeg's log
  level to errors, since its warnings went to the terminal a bare
  `snurra FILE` was typed in -- three "Could not update timestamps for
  skipped samples" for an opus DJ set -- saying nothing a listener can
  act on. The player's own: a host linking the library keeps its level.
- **mplayer's command line, 2026-11-13** (sec 1): one dash and a word,
  as the hands type them -- `-ss` (seconds, m:ss or h:mm:ss, a fraction
  on the last), `-fs`, `-sub a.srt,b.srt` (offered before the files
  beside the film), `-volume` (the level, per cent) and `-speed` (the
  tempo); `--ss` and the long forms work too. The start, the full
  screen and the subtitles are the first file's, a launch of several
  being a train started at its head; the level and the speed every
  file's. A start that is no time is refused (exit 2) rather than read
  as 0. Full screen asked for before the picture is found -- `-fs`, or
  f pressed while it opens -- is shown once it is. Tested: the three
  forms of `-ss` land exactly, paused, with the level and tempo
  (`mplayers_options_say_where_and_how_it_plays`), and an early full
  screen arrives with the picture; each fails with its line taken out.
  **Chapters** (`snurra_read_chapters`, 2026-11-13, for hydra's saved
  mixes): a local file's chapters -- a mix's tracklist in Matroska or
  MP4, "Artist - Title" -- are marked on the waveform from the bottom
  edge, the one playing is said after the file's name in the title, and
  mplayer's ! and @ step to the previous and next one's start (before
  the first, the track's start), through the group as any seek
  (`a_mixs_chapters_are_its_tracklist`). A URL's and a host's bytes are
  not opened a second time for them. **A cue sheet beside the file**
  (its name with .cue, as hydra writes one) is its chapters where it has
  none of its own: each track's INDEX 01 at 75 frames a second, INDEX 00
  passed over, titled "PERFORMER - TITLE" with the sheet's performer
  where a track has none; a sheet of several FILEs gives each its own,
  and of one FILE gives it whatever it names, the file renamed since
  (`a_cue_sheet_beside_a_file_is_its_tracklist`).
  **Playlists** (`snurra_playlist`): an `.m3u`, `.m3u8` or `.pls`, named
  as a file or given with `-playlist`, is the files it names in its
  place in the train; dropped, the same. Paths are taken from the
  playlist's folder; a playlist inside one is left out, so none loops;
  at most 1000 entries (assumed). The same file straight after
  itself is one entry: hydra writes a saved mix's .m3u as the mix once a
  track, each with VLC's start-time, which had played as the whole mix
  once a track; its tracks come from its chapters or its .cue. Tested by reading both kinds, a launch
  of both and a drop (`a_playlist_is_a_train_of_what_it_names`). `-loop N`
  plays the group N times in all, from the timeline's start each time it
  ends of itself -- `-loop 0` for ever, as mplayer's; a pause, or the
  playing tile closed, is not an end (`loop_plays_again_from_the_start`).
  It found a deck's end still reported after a seek asked and not yet
  rendered, so a play asked at the end was stopped by the tile's next
  tick; `ended()` now waits for the seek, as `last_rendered` does. Played
  at its end -- every lane past its last tile -- a group plays again from
  the start, as Winamp's play after the end does, where it played
  nothing. `-shuffle` (2026-11-20, as `mplayer -shuffle *.mp3` is
  typed) puts the train in a random order once, playlists' files among
  the rest; `-loop` plays that order again rather than a new one, which
  mplayer would shuffle afresh -- not yet asked for
  (`shuffle_plays_the_files_in_another_order`, eight names twice; with
  the shuffle out it fails).
- **mplayer's everyday options, 2026-11-22**: snurra refused any option
  it did not know, so `snurra -really-quiet x` said "Unknown option" and
  played nothing -- a habit or a script typing mplayer's options failed
  outright. Now `-nosound` (and `-mute`) start every tile
  muted, its level kept for M; `-novideo` keeps the picture closed;
  `-endpos` ends the player that long after `-ss`, as mplayer's does
  (the first file's, as `-ss` is); `-ontop` keeps the window above;
  `-geometry` takes `+x+y`, `x:y` or `WxH+x+y` (a minus from the right or
  bottom of the primary screen). `-quiet`, `-really-quiet`, `-nolirc`,
  `-noconsolecontrols`, `-nojoystick`, `-nomouseinput` and `-fixed-vo`
  are taken and do nothing: snurra has no console chatter, remote or
  joystick of mplayer's to quiet. Options with a value whose meaning
  here would be a guess -- `-vo`, `-ao`, `-af`, `-vf`, `-cache` -- are
  still refused, which says so rather than playing something else.
  `-aid`, `-alang` (a film's audio track) and `-identify` are refused
  too: not wanted (the holder, 2026-11-22, of `-aid` and `-alang`)
  (`mplayers_everyday_options_are_taken`: muted, placed at +50+60, and
  `-ss 1 -endpos 1` ending by itself after at least 0.8 s; with the mute
  or the end taken out it fails).
- **mplayer's "-", 2026-11-22**: `curl ... | snurra -` plays what
  arrives on standard input, as mplayer's does -- bytes still arriving,
  the library's own case (sec 1): a thread of the player reads the input
  into memory and keeps it, so a seek back finds it; the size is known
  when the pipe closes; one reader however many sources open "-" (the
  waveform's second read too). "-" always means the input, never a file
  of that name. In the player only (a resolver chained after the
  estate's, `snurra_estate_install(other)`), not the library: a host's
  standard input is not a media source. What it costs: the whole input
  is kept in memory, as a seek back needs; and only this process has
  this input, so such a tile handed to another window plays silence
  there. Analysis is never kept for it (the store takes files only), so
  one stream's beat is never given to the next. Tested in
  `standard_input_plays_as_mplayers_dash`: a 2 s WAV piped in two halves
  0.3 s apart is 96000 frames heard at its level; a stall read as the
  end, it is none.
- **mplayer's . , 2026-11-13**: paused, the picture's next frame -- the
  group moved to where it begins (from the frames decoded ahead, or one
  frame's length on where none is yet), a playing tile paused first;
  nothing for a track with no picture. The seek lands 1 ms into the
  frame, since a position rounded through frames of sound and back
  could otherwise show the one before. Tested against ffprobe's frame
  times in an x264 file with B-frames, five steps each exactly the next
  (`a_period_steps_one_frame_on_paused`); a step that returns where it
  was fails it.
- **mplayer's + and -, 2026-11-13**: the sound's delay against the
  picture by 0.1 s, as mplayer's -delay (positive: the sound later). The
  picture moves, not the sound: the sound is the clock, and in a mix the
  other tracks are in step with it. Subtitles go with the picture, and .
  steps the picture's frames. Tested paused: five + show the frame half a
  second after what is heard with the sound unmoved, five - bring it back
  (`plus_and_minus_move_the_picture_against_the_sound`); a picture that
  ignores the delay fails it.
- **mplayer's < and >, 2026-11-13**: the playlist's previous and next
  file, which here is the train's -- the lane's previous or next tile,
  from its start, the group with it (a seek of the group to where that
  tile begins). The one now is the lane's playing tile, else the one the
  keys are on; > past the last does nothing, < at the first goes to its
  start. Tested with a train of three
  (`less_and_greater_step_along_the_train`); a step that stays put fails
  it.
- **Full screen takes the player's keys, and mplayer's o, 2026-11-13.**
  The full-screen picture is a window of its own, and took only Escape:
  space, the arrows, f and every other key did nothing once a film
  filled the screen, which is where mplayer is mostly driven from. Every
  other key now goes to the player's window as if pressed there, on that
  tile. o holds the time over the picture, h:mm:ss / h:mm:ss at its top
  right, until pressed again. Tested in full screen: space pauses, o
  shows and clears the time, f comes back
  (`the_full_screen_picture_takes_the_players_keys`); without the
  forwarding, space fails it.
- **The pointer leaves the full-screen film, 2026-11-13**: after a second
  still, as mplayer's does (its default delay), back when moved. Tested
  with the full-screen keys; without it the blank pointer never comes.
- **A film keeps the screen awake, 2026-11-13**, as mplayer's heartbeat
  does: while a tile's picture plays where it can be seen (the drawer
  open, or full screen), each ten seconds the X server's idle time is
  reset (ForceScreenSaver, Reset). That is what the server's own saver
  and DPMS count from and what lockers read -- TDE's kdesktop, which the
  holder runs, and xautolock -- so it holds whatever the desktop, where
  a D-Bus inhibit (org.freedesktop.ScreenSaver) holds only on desktops
  serving one. libxcb is resolved at run time on Qt's own connection,
  so no consumer builds against it. Tested on Xvfb by the idle time a
  saver reads (libXss, resolved by the test too): 1850 ms twelve seconds
  into a film, 12694 ms with the reset taken out
  (`a_film_playing_keeps_the_screen_awake`). **On Wayland, 2026-11-20,
  through the portal**: where there is no X server, the tile holds the
  desktop portal's Inhibit (idle) while its film plays where it is seen,
  and closes it on a pause, a closed drawer or the tile's end -- one
  request, not one per tick; an answer arriving after it stopped being
  wanted is given straight back. Only where `DBUS_SESSION_BUS_ADDRESS`
  is set (asked with none, Qt autolaunches a dbus-daemon nothing reaps,
  qtkit's finding). QtDBus is linked on a Linux desktop (snurra.pri,
  snurra.mk), which QtGui already links there; not on Android. Tested on
  a dbus-daemon the test starts and ends, with a stand-in portal: asked
  once with idle's flag, closed on pause, asked again on play, closed
  when the tile goes (`a_film_holds_the_portals_inhibit_while_it_plays`);
  with the asking or the closing taken out it fails. The suite unsets
  the session bus for every other test, so a run offscreen on the
  holder's desktop never holds the real screen. Not yet tried on a real
  compositor (weston waits on the holder).
- **mplayer's wheel, 2026-11-13**: over the picture, in its drawer or
  full screen, a notch up is the small jump forward and down back -- the
  arrows' step (sec 4), where mplayer's is its 10 s. Whole notches,
  however a touchpad divides them. Over the waveform the wheel is left
  alone. Tested in full screen: half a notch does nothing, a whole one
  jumps.
- **The suite caps the files it writes at 256 MB, 2026-11-13**
  (RLIMIT_FSIZE, set in the test binary's main, so a run by hand has it
  too). A sabotaged run -- the URL interrupts taken out -- hung closing
  its window while printing, outlived `timeout 30`'s SIGTERM, and wrote
  4.3 GB into its log at about 23 MB/s, filling / for every session on
  the machine until another session reported it. Sabotage runs of a
  hang are now also run under `timeout -s KILL`.
- **URLs, as mplayer plays them, 2026-11-13**: a name with a scheme and
  "://" (http, https, rtsp ...) goes to FFmpeg as it is, for the sound
  and the picture; it is not read again for a waveform or a beat grid --
  a radio stream has no end to read to, and a file would be fetched
  twice more -- nor for subtitles' preroll. Its network waits are given
  up for a close or a seek (FFmpeg's interrupt callback), in the opening
  and every read; a file's reads keep no interrupt, as before. Tested
  with an HTTP server in the test that sends the file whole, without
  ranges, so FFmpeg reads it as a stream: the sound plays, the picture
  opens, the length is the film's (`a_url_plays_with_its_picture`); and
  a server that never answers lets the window close in 99 ms
  (`a_url_that_never_answers_lets_the_window_close`) -- without the
  interrupts it never closed. A live stream has no length: the tile
  shows its three-minute stand-in, but plays on past it to the stream's
  own end -- measured 2026-11-13 with a live Matroska over HTTP under a
  1 s stand-in, heard to its 3 s end -- since a deck ends only where its
  source does and a train skips a tile of no known length. **Shown as
  live, 2026-11-20**: a tile whose source opened with no length of its
  own (`snurra_tile::live`, from the deck's new `opened()`) shows its
  time as "1:23 live", as mplayer shows a radio's, its position slider
  disabled, and takes no seek -- before, it read "of 3:00" and a seek
  asked went to the stand-in's place (60 s on, measured) though the
  stream played on where it was. Tested with a live Matroska served
  unsized, as a radio is (`a_live_stream_counts_up_and_does_not_seek`);
  with `live()` false, or its seek guard out, it fails. Served with a
  Content-Length but no ranges, FFmpeg takes the stream for seekable and
  the sound fails to open -- a server that sizes a body and ignores
  ranges, not a radio; not chased.
- **A film's sound from a file of its own, 2026-11-20** (mplayer's
  `-audiofile`, mpv's `--audio-file=`): a site serves a film as a
  picture stream and a sound stream, and hydra hands players both --
  for snurra it muxed them first, since snurra stopped on the option
  (hydra's `player_launcher.cpp`). The tile state carries `sound`
  beside `source`, through handovers too; the deck, the waveform and
  the beats read the sound, the picture its source. Given to the first
  file of a launch, as `-ss` and `-sub` are. Tested by a 3 s film with a
  5 s sound file -- the picture shown, the length the sound's
  (`a_films_sound_can_come_from_a_file_of_its_own`) -- and by both
  spellings arriving in the first tile's state over the wire
  (`audiofile_gives_the_first_file_its_sound`); with the deck on the
  source again, or the option dropped, each fails.
- **A tracklist from a file, 2026-11-20** (mpv's `--chapters-file`):
  hydra writes a streamed set's tracklist in FFmpeg's metadata format
  for a player that reads one, and snurra reads it with the chapter
  reader it already had (FFmpeg opens that format as any other). The
  list itself, not the file's name, goes in the first tile's state
  (`chapters`) and through handovers -- hydra overwrites its one file
  with the next set. Tested by a file of two chapters arriving in the
  first tile's state over the wire and a tile given them showing them
  (`a_chapters_file_gives_the_first_file_its_tracklist`); each half
  taken out fails it. hydra passes it to mpv only today
  (`takes_chapters`); told in its inbox.
- **A file manager can open audio with it, 2026-11-12** (sec 3b's launch):
  `snurra.desktop` declares the audio types FFmpeg decodes here and runs
  `snurra %F`, so several files clicked open as a train; `make install`
  puts the player and the entry under PREFIX (/usr/local) and DESTDIR,
  and `make uninstall` removes those two files by name. The entry passes
  `desktop-file-validate`; installed into a scratch DESTDIR, the player
  ran from there, and uninstall left no file. **Its own icon,
  2026-11-20**: `snurra.svg`, a record spinning, installed into hicolor
  as `snurra`, named by the entry and taken by every window from the
  theme (`QIcon::fromTheme`, the generic `multimedia-audio-player` where
  it is not installed); the desktop file name is set too, which is where
  Wayland looks for a window's icon.
  **Renamed and made whole, 2026-11-25** (claude-guidelines' inbox
  messages 20261124T2059Z, T2111Z, T2112Z; its `desktop-entry` skill):
  the id is reverse-DNS, `se.vibes.snurra` -- the entry's file, the icon
  files, `Icon=` and `setDesktopFileName`; the program and
  `StartupWMClass` stay `snurra`. Both live in `packaging/`, with PNGs at
  16, 22, 32, 48, 64 and 128 rendered from the SVG by inkscape and
  committed (TDE takes a PNG before an SVG and draws SVG with its own,
  partial engine; the 16 still reads as a record with its label). `make
  install` puts the SVG and the six PNGs in hicolor, removes what an
  install under the old name wrote (`make uninstall` too), and, with no
  DESTDIR, refreshes the desktop database, the icon cache and TDE's
  sycoca where each is present. **The window icon is compiled in**
  (`packaging/icon.qrc`, in snurra.pro, the snurra.mk build's own rcc
  step, and found by fmake unasked): the fallback it replaces,
  `multimedia-audio-player`, is in neither hicolor nor TDE's crystalsvg,
  so a snurra not installed had no icon. snurra asks the theme for no
  other icon, so the icon-theme step qtkit now holds (`qtkit_follow_desktop`
  sets the theme the desktop names, qtkit b0c44cc, taken 2026-12-12 on
  netcfgd's note) changes only where that theme has `se.vibes.snurra`. Tested in `a_player_not_installed_has_its_icon` (a real
  window in Xvfb, no icon theme to find anything in, every size in
  `_NET_WM_ICON`; with the `.qrc` left out of snurra.pro, it fails);
  installed into a scratch DESTDIR, exactly the entry, the SVG and six
  PNGs; the entry passes `desktop-file-validate`.
- **A tile in a program of its own, in one call, 2026-11-12** (sec 1:
  BeerSSH's tile): `snurra_tile::embedded(engine, state, bytes, parent)`
  -- the consumer's engine, bytes from its transport -- gives a widget
  for its layout with no window or socket of snurra's; the tile owns its
  deck and retires it when it goes, through a guarded pointer, so an
  engine destroyed first is not called. `embed_test`: it plays, holds
  where a quarter of the bytes ends and goes on when the rest comes;
  closing it retires its deck (without the retire, that fails); an
  engine gone first leaves it safe to close -- shown not to crash, which
  without a sanitizer is weaker than shown safe. The tests now take the
  library through `snurra.pri`, as a consumer does, so the `.pri` is
  under test too. A tile's waveform needs a second read of the track:
  from a file it is read; from bytes, only when the consumer hands
  `embedded` a second snurra_bytes over the same track (`peak_bytes`,
  settled 2026-11-12 on fuzzypickles' ask, inbox 20261112T0430Z: its
  bytes are a local blob once fetched, and it showed stand-in bars where
  real peaks were cheap). Of its three shapes this one, because the
  other two -- peaks from the ranges `has()` says are here, or from the
  deck's own decoding -- read the deck's snurra_bytes from a second
  thread, which source.h promises a consumer never happens; a consumer
  whose transport pays per read (SFTP) hands none and keeps the
  stand-in. The peaks fill as far as the bytes are here and wait there
  (`a_waveform_from_bytes_fills_as_far_as_they_are_here`): they are now
  handed over as each read finishes a column, since the wait is inside
  the next read -- handed 64 columns at a time, or on a timer, nothing
  showed until the bytes went on.
- **A stable facade for hosts, asked by BeerSSH** (inbox 20261112T1444Z,
  built 2026-11-12 as proposed, `include/snurra/embed.h`, `src/embed.cpp`): `include/snurra/embed.h` alone -- `snurra_media` (name,
  path, shared bytes) and a pimpl'd `snurra_player` widget: `can_play`,
  `open`, `count`, `close_all`, signals `emptied` and `failed` -- with
  `SNURRA_EMBED_VERSION` raised per additive release, nothing ever
  removed or renamed. Version 2 (2026-11-13, BeerSSH's proposal, inbox
  20261113T0139Z): `snurra_media::subtitles`, local paths of subtitle
  files the host fetched from beside a remote file, offered first as a
  `.srt` beside a local file is -- BeerSSH plays remote files as bytes,
  so a film's `.srt` on the host was never seen; empty changes nothing,
  and a brace-initialised `snurra_media` of three still compiles. A
  `.srt` beside `path` is offered after the host's, bytes or not (BeerSSH,
  inbox 20261113T0834Z: a local film given as bytes and path showed none,
  the tile looking beside the bytes' name). Version 4 (2026-11-14,
  fuzzypickles' ask, inbox 20261114T1128Z: its Library would host
  `snurra_player` in place of a bare deck, and keep its own words --
  "playing 1:02", "waiting for the rest to arrive" -- beside it):
  `position_ms`, `length_ms` (-1 until known) and `state_of` by the
  tile's place among those open -- `playing`, `paused`, `waiting` (asked
  to play, its last period put out nothing: the bytes stop there),
  `ended`, `none` for no such tile -- and a signal `ended(name)` once a
  tile plays to its end, so a host lets the fetch-backed bytes go as a
  close would; the tile stays, paused at the end. Getters for a host's
  poll rather than a signal per change, as the host asked for a poll;
  `a_player_says_where_each_tile_is_and_that_it_ended`, failing with the
  waiting branch or the emit taken out. Version 10 (2026-12-27,
  fuzzypickles' ask, inbox 20261226: what it plays goes on with the app
  behind, under a MediaSession -- a notification's Pause, a headset's
  button, a ringing call, the sound taken by another app, the lock
  screen's bar): `set_playing(tile, bool)` and `seek_ms(tile, ms)` by
  the same index as `position_ms`, nothing for no such tile; a signal
  `playing_changed(tile, bool)` on every change of a tile's play state,
  whatever caused it -- its own button, a key, its controls pushed in,
  its end (just before `ended`), the host -- so the host keeps the
  session's state without a poll; and `snurra_media::compact`, a tile
  opened with its controls in and a play button in its title row,
  playing, which pushing the controls in does not stop (the tile's
  `set_play_in_bar`). Every change rather than only the person's,
  because a MediaSession's state has to follow the host's own calls too,
  and a signal a host must filter is cheaper than one it must
  supplement. Before 10 fuzzypickles called the tile itself --
  `findChild<snurra_tile *>`, `playing()`, `set_controls(false)` then
  `request_playing(true)`, `seek_by()` -- and those stay as they were,
  asserted in `a_player_holds_and_lets_go_a_tile`. The same raise
  claims `snurra_media`'s `from_us` and `to_us`, marked (10) since the
  library's mixes and read by `snurra_dj`; `snurra_player::open` does
  not read them yet. Two faults of the tile's seek came out under it,
  both fixed in `snurra_tile::seek`: it bounded the place by the length
  the tile learns at its next tick, so a seek the moment the deck had
  said its length went to 0; and a seek while playing to the end, or
  within the lead of it, was an anchored start with no frame to lock
  onto, whose clock ran on and never ended -- a jump of bars past a
  deck's end did the same. The facade's seek does nothing before the
  length is known. Tested offscreen with the null output:
  `a_player_holds_and_lets_go_a_tile`,
  `a_player_sends_a_tile_to_a_place`,
  `a_player_says_when_a_tile_plays_or_stops` and
  `a_compact_player_plays_with_a_button_of_its_own`, each failing with
  its own code taken out. **Hydra plays through
  snurra** (inbox 20261113T1442Z, a signal): listed beside mpv and
  mplayer when `snurra` is on PATH, called `snurra <url>` and nothing
  else -- the URL hydra's local proxy, which adds the CDN's Referer,
  cookies and User-Agent and answers ranges; an HLS or DASH stream is
  assembled first. **Measured 2026-11-14** (`an_hls_stream_plays_and_seeks`,
  a 6 s film cut by ffmpeg, served over HTTP): an HLS playlist plays
  through every segment, unbroken across the joins, and seeks exactly
  -- once fixed: the first AAC frame of a segment sought into has no
  timestamp, and placed anyway it played from the segment's start,
  2 s before a 4 s target; such a frame is dropped now and the next
  timed one placed (after a seek past the start, sixteen at most). A
  DASH manifest plays too, but FFmpeg 7.1's DASH demuxer loses some 70
  ms at a segment join: the ffmpeg program jumps at the same place and
  gives the same 285327 frames, while the audio's segments joined by
  hand are whole (288671). Upstream's; the test expects it and will say
  when it is mended. So hydra's assembling of DASH is still worth it. Seen playing such a URL at 12 s. Its saved mixes
  carry their tracklist as chapters in the file (Matroska for Opus, MP4
  for AAC, titles "Artist - Title"), a .cue beside it, or an .m3u with
  VLC's start- and stop-times, with title, artist, date, source and
  description tags -- snurra's to read or not. Its promises: the engine is inside (the process's
  one); bytes stall, never fail; a host's bytes may be read from any
  snurra thread at once (so the facade passes them as the peak bytes
  too); deleting the player at any moment retires its decks and keeps
  the bytes alive until no snurra thread can call them; several opens
  make a train inside the one widget. BeerSSH vendors snurra pinned,
  builds it only with `BSSH_MEDIA=1`, and switches to it by
  `__has_include("snurra/embed.h")`, so the header appearing is all it
  needs. Two things it needed underneath: a deck that stops reading on
  demand (`stop_reading`, joined) -- a retired deck's reader otherwise
  lives until the engine sweeps it, and with another player holding the
  engine it called the host's bytes 288 times in 300 ms after the
  destructor returned; and a deck that says it failed -- opened as the
  stand-in silence, or ending at its start without a frame (FFmpeg's MP3
  reader, hinted by a name, takes garbage and gives nothing) -- which a
  tile says once, from the event loop, since a source that fails at once
  fails inside the tile's constructor. Said, not stopped: the silence
  still behaves as a tile. Measured offscreen: bytes a quarter here play
  and hold; junk bytes say failed; deleted while a reader waits (the
  control: two threads calling 568 times in 300 ms), nothing calls the
  bytes after. **BeerSSH plays through it** (2026-11-12, beerssh
  `a696f52`, snurra pinned at `6fa8d4f`): a tile above its file list,
  an 8 s tone played to the end on the sound card under Xvfb against a
  loopback sshd; no API change asked. Why a whole widget rather than
  parts, in the holder's words relayed by beerssh (inbox 20261112T1612Z):
  "With a snurra-made widget, look and features can evolve" -- a host
  that places one widget takes each new look and feature without a
  change of its own.
  **The widgets offered, set by the holder 2026-11-13:** the single
  player (`snurra_player`) and a simple DJ player, "something that
  reminds of a simplified traktor"; on a phone the same, "everything is
  obviously a static screen", with the file browser above or below
  covering most of it -- "let's see if they diverge". **`snurra_dj`
  (embed.h 3), step 1:** decks A and B side by side, each a tile with
  its controls, jumps and sync to the other; an equal-power crossfader
  under them (cos and sin, -3 dB each in the middle, as a train's
  crossfade); under that the library, whose tune double-clicked loads
  onto the deck that is empty, else the one not playing, else the one
  the crossfader has quieter, and dragged loads onto the deck let go
  on; a tune let go over nothing opens no player here. `load(deck,
  media)` for a host that browses its own, `set_browser_visible`.
  One layout -- decks above, browser below -- for the desktop and the
  phone until they are seen to need two. An embedded tile's jump is now
  seamless too, as a window's group's (0.0 ms off its step, 26 ms short
  before). `snurra --dj [a b]` opens it, its names as a tile takes them
  (`snurra_source_of`, 2026-11-18: made absolute, `tone:220` was a file
  under the current folder and the deck said it could not play it; seen
  in Xvfb, both tones load now). **A film on a deck starts with its
  picture closed** (2026-11-18), its button on the title opening it: a
  tile opens the picture with its controls, and a deck's are open, so a
  film's picture in a window of 700 cut the deck's controls off at the
  EQ (`a_dj_decks_film_starts_with_its_picture_closed`; without the
  deck's `set_picture_closed_at_first` it fails). Seen in Xvfb -- and at 412 x 915, a
  phone's portrait, the one layout holds: each deck half the width, the
  browser most of the screen, the tempo slider the first control
  squeezed. **Every button has its room there** (2026-11-13), checked
  in `the_dj_player_loads_two_decks_and_crosses_them` at 412 x 915 with
  a beat, so the jumps carry their widest words: the key lock, key knob,
  key sync and sync got a row of their own when the key's three, beside
  the tempo, clipped "in key" to 28 of its 47; and the jumps, clipped
  since before (with a beat, "4 bars", 44 of the 53 they ask), have
  the buttons' row with play and cue only -- the envelope's toggle went
  to the position's row, whose slider gives way -- arrow and step
  close-set, the controls' sides 2 px. A first fix (805231b) measured
  the jumps before the beat's words had been laid out and passed short
  of them; a check run again after the next change caught it. The
  player's least width (252) shows none of this -- a tile asks only 14
  characters, so a crowded row is clipped, not widened -- which is why
  the check is each button's own. **The browser there** gave the name
  38 of its 370: under 20 letters' room for it, Folder is hidden (the
  search still finds by it) and Artist takes a quarter of what BPM and
  Key leave, the name 204; wide again, both come back.
  **Seen on Android** (2026-11-13, an x86_64 build on the `bssh_fold`
  AVD, read-only, 1768 x 2208 at 420 dpi): unfolded, about 673 dp,
  both decks loaded and every row whole -- the key row, the toggle by
  the position, the key found (11B for an A and E, and for a lone 440
  Hz) -- and the browser with Key. **Not on a fold's cover screen**:
  at 884 wide, about 336 dp (the Fold3's cover is near 344), each deck
  has some 150 dp, and "in key" is elided, the EQ's third dial cut off
  and its names run into the dials; by the offscreen measure the
  buttons' row with a beat wants some 170. Two decks side by side
  cannot hold every control with its words there: stacking them takes
  the screen from the browser, which the holder wants most of; shorter
  faces ("4" for "4 bars") undo the holder's rule that a jump says its
  step. Whose: the holder's -- asked, not decided. The console's
  `fold` did not change this AVD's display; `wm size 884x2208` did. **On a phone it is the app** (2026-11-13): started with no
  file on Android, snurra opens the DJ player full screen and asks for
  the phone's music (READ_MEDIA_AUDIO and _VIDEO, declared in
  `android/AndroidManifest.xml` -- qmake's ANDROID_PERMISSIONS was left
  out by this kit's deploy -- and READ_EXTERNAL_STORAGE up to Android
  12), then browses all of shared storage, where downloaded music lies.
  Seen on the API 36 emulator against the released kit's FFmpeg 9.0, the
  first time snurra played against 9.0: both prompts, the two tunes put
  in Download listed, loaded by double-tap onto A and B, A heard through
  AAudio. On the holder's Fold3 (Android 15) by wireless adb since
  0.11-005; the first try, over USB, failed with no reason given.
  **The media permissions do not reach every kind of file** (holder,
  2026-12-15: "so many file formats that cannot be played"). Android
  shows an app holding READ_MEDIA_AUDIO and _VIDEO only what its media
  store types as audio or video, by the name's extension: of thirty
  kinds put in `Music/` on the API 34 emulator, .xm, .mod, .s3m, .wv,
  .tta, .caf, .eac3 and .vob were typed `application/octet-stream`,
  media type 0, and so hidden. All files access (MANAGE_EXTERNAL_STORAGE)
  is the one grant that reaches them; Android gives it only on its own
  settings page, so snurra asks once, after the media permissions, and
  lists the browser again when it comes back with it
  (`app/storage_access.cpp`, Android's page and the grant by qtkit's
  `qtkit_android_page.h` since qtkit 8d2bed8, the page over snurra so
  that Back returns to it). Asked once and
  not at every start, as a file manager does: a no stays a no until
  the grant is given in Android's settings. Rejected: the storage access
  framework's folder picker, which hands back content URIs the browser,
  the library's scan and the waveforms' readers would each need a path
  of their own for. Google Play allows the grant to few kinds of app; a
  store build would have to argue for it or lose those kinds. **And the
  browser lists by name through Qt's type database**, which on Android is
  Qt's own copy: it has no WavPack, TTA, APE, E-AC-3, VOB or tracker
  module but MOD, and the desktop's shared-mime-info has no CAF, so
  `snurra_playable_by_name` adds those kinds by extension (test
  `kinds_no_type_database_knows_are_listed_where_ffmpeg_plays_them`;
  on the desktop the database knows most of them, so the emulator is
  the check that counts). Measured on the emulator with the grant: 27
  of the 30 kinds listed and opened with their decoder (ALAC, AAC, AC-3,
  E-AC-3, AIFF, AU, CAF, MKA, MP2, MP3, Vorbis, Opus, TTA, WAV, WMA,
  WavPack, FLAC, FLV, MKV, MP4, VOB, WebM ...), logged by `snurra.source`.
  **Tracker modules on Android come through libopenmpt** (holder,
  2026-12-15: "yes, add libopenmpt so modules play on the phone"). The
  kit's FFmpeg is built without it (the desktop's has it), so snurra's
  Makefile fetches libopenmpt 0.8.10's release tarball, pinned by the
  SHA-256 of its HTTPS download as no digest is published beside it,
  builds it with the NDK build it ships (about 1.7 MB a library), and
  the APK carries it; `module_source` in `src/source.cpp` renders a
  `.xm`, `.s3m`, `.it`, `.mod` or `.mptm` that FFmpeg could not open,
  read whole (64 MB at most), played once through, a seek rendered on
  from libopenmpt's row so it lands on the frame. `snurra.pri` builds
  it only where `SNURRA_OPENMPT_INCLUDE` is given, so a consumer's build
  is unchanged; the desktop goes on through FFmpeg's libopenmpt.
  Rejected: compiling libopenmpt's sources into libsnurra through qmake,
  which would hold them to snurra's flags (C++17) where its own NDK
  build sets its own (C++23 on this NDK). **The cue** (every tile, so a window's too): a CDJ's and
  Traktor's -- paused, the cue button sets it where the track stands;
  playing, it goes back there and stops; marked on the waveform by a
  triangle from the top, kept by a handover (`cue_us`). A deck's level
  slider is its channel fader. **The EQ** (every tile): three bands
  of an isolator, as Mixxx's and a DJ mixer's (2026-11-13; shelves
  before, which stop at -24 dB, so no band could be killed) -- the track
  split at 250 Hz and 4 kHz by Linkwitz-Riley 8 crossovers, whose bands
  add back to an allpass, the low band put through the upper split's
  allpass so the three add up flat; each band weighted, the weights
  gliding over 10 ms, and the dry track crossfaded to the isolator and
  back in the same 10 ms, so at 0 dB everywhere an untouched deck stays
  exact. Down 2 dB a step to -22 and below that the band killed
  (`SNURRA_EQ_KILL`), up to +6 by 0.5; carried by a handover. **Drawn
  as one line** (the holder, 2026-11-18: "a line where segments of it
  can be pulled up or down, and where it can be drawn from one side to
  the other"; `snurra_eq_line`, in place of the three dials it had --
  the key shift keeps its knob): low, mid and high its three segments left to right,
  each as high as the band is loud, 0 dB on a dashed middle, the kill at
  the bottom, three lines of text high, as wide as the controls. Held,
  the segment under the pointer or finger goes to its height; moved
  across while held, each band it reaches takes the height it was
  reached at, and a band a quick stroke jumped over the next one's --
  so one stroke draws the whole curve. A double-click puts a band back,
  the wheel steps one. Found by looking at it in Xvfb: the first fill
  ran from the last band to this one inclusive, so leaving the mid for
  the high took the mid along to the high's height; the test now draws
  band by band and fails with that fill. **By touch too**, on the API 36
  emulator (2026-11-18, `adb shell input swipe`, touch events and not a
  mouse): a swipe up the key knob turned it three semitones, the key
  read 9A to 6A, and one swipe from the low band's bottom to the high
  band's top drew a rising line of three steps -- Qt handing a finger on
  as the left button, which both rely on.
  Fourth order was tried first and was not a kill: a killed high band
  left 8 kHz, an octave from its split, at -27 dB. Measured on tones
  through a deck: cut to -24, 60 Hz -24.0, 8 kHz -23.7, 1 kHz -24.0,
  the far bands 0.0; killed, 60 Hz -98.9, 1 kHz -91.1, 8 kHz -53.4; in
  but at unity, 150 Hz to 4 kHz within 0.001 dB
  (`the_eq_cuts_its_band_and_leaves_the_rest`), which the low band's
  allpass taken out (-0.11 dB at 250 Hz) and one wrong Q (-1.9 dB at
  150 Hz) each fail. Not yet: the phone's layout tried on a phone.
  **More bands, 2026-11-21** (the holder: "splittable into 3/5/7/12?
  Maybe automatically by dragging that part"): the isolator splits at any
  of a grid of eleven crossovers -- octaves from 32 Hz to 8 kHz, then 12
  and 16 kHz (`eq.h`) -- so a layout is a set of bits and three, five,
  seven and twelve bands nest (250 Hz and 4 kHz; then 125 Hz and 8 kHz;
  then 64 Hz and 1 kHz; then all). Split from the bottom, the bands taken
  so far go through each new crossover's allpass before the next band
  joins them, so any layout adds back flat; with the two splits it is the
  three-band isolator it was, figure for figure. A state keeps the layout
  and a dB for each of the grid's twelve narrowest bands (a band of
  several holds one value in each), streamed in place of the three; a
  DJ's low, mid and high (a controller's, `set_eq(low, mid, high)`) move
  every band starting in that part. A new layout is heard once the old
  has faded to the dry track, 10 ms, and the new faded in. The sections
  run in double: in float, twelve bands at unity came out 0.024 dB down
  at 64 Hz, the poles of a 32 Hz section too near 1. Tested in
  `the_eq_splits_into_more_bands_and_is_heard_as_drawn`: twelve bands at
  unity within 0.01 dB from 40 Hz to 12 kHz; five bands' sub killed, 60
  Hz -51 dB and 400 Hz untouched; three bands' mid killed then five
  bands' sub alone, 1 kHz back from -91 dB; and seven bands set unevenly,
  each tone measured within 0.1 dB of the isolator's computed response
  (`snurra_isolator::response`, what the line will draw). Without the
  allpass between splits, 40 Hz comes out 3 dB down and it fails.
  What it costs: the isolator's loop alone, timed here, takes 1.0 % of
  one core for a stereo deck at 48 kHz at three bands and 5.2 % at
  twelve (108 sections a channel, in double) -- measured with the
  machine at a load of 16 of 24 cores, so roughly. Heard only while a
  band is off 0 dB; a phone's core being some times slower, twelve bands
  on four decks there is worth measuring before it is offered there.
  **The line shows the slopes, 2026-11-21:** it draws what the isolator
  does to each frequency, 20 Hz to 20 kHz in octaves, from the isolator's
  own sections (`response`, a point every two pixels) -- so the slopes
  between bands are the crossovers', a killed band a notch as wide as it
  sounds, and a narrow band set low dips less than its setting, as it is
  heard. dB to height as the steps were (0.5 dB up, 2 dB down to -22),
  the last step stretched to -60 where the kill sits; a faint line at
  each split; lo, mid and hi named only at three bands. The bands are
  found by frequency under the pointer, as a controller learned on the
  line takes its low, mid or high (`snurra_eq_hz_at`). A double-click on
  a split joins the two bands there, the lower's height taken; the
  context menu splits into 3, 5, 7 or 12 bands, each new band taking the
  height its middle had. Tested in
  `the_eq_line_draws_its_slopes_and_splits` from the pixels: five bands,
  the sub killed, the line at the bottom at 45 Hz, on the middle at 1
  kHz, partway at 125 Hz and still above the bottom at 105 Hz (drawn as
  steps, at the bottom there, it fails); a press sets the band under it
  alone; joined at 125 Hz, four bands; the menu, twelve.
  **Split by drawing, 2026-11-21** (the holder: "maybe automatically by
  dragging that part"): a stroke that stays in one band and reaches both
  sides of its middle crossover of the grid at heights two steps or more
  apart -- a slope drawn inside one band -- splits the band there, each
  half the height it was drawn at last; drawing on, a half splits again
  the same way, down to the grid's twelve. Pulled straight up or down, a
  band stays whole, and the two-step margin keeps a hand's wobble from
  splitting one. Bands are joined again by a double-click on their split,
  or by the menu. Tested in the same test: three bands, a stroke in the
  mid from 400 Hz flat to 2.5 kHz at +4 dB splits it at 1 kHz, each half
  as drawn; on from 1.2 kHz to 3.5 kHz at -8 dB it splits at 2 kHz; a
  band pulled straight up stays one (with the split held back, three
  bands stay and it fails).
  **Where the bands are**, 2026-11-21: past three, each split is
  labelled small with its frequency (64, 125 ... 1k, 4k) where there is
  room, and hovered, the line says the band under the pointer -- "125 Hz
  to 250 Hz: +6.0 dB", "below 125 Hz: killed" -- above its usual help;
  tested from the tooltip (with the line's own tooltip only, it fails).
  **By touch, 2026-11-21**, on the API 36 emulator (x86_64, the release
  kit's FFmpeg 9.0 headers given as `FFMPEG_HEADERS`): one rising swipe
  inside the mid band, `adb shell input swipe`, split it at 1 kHz and
  again at 2 kHz, each part as drawn -- a finger handed on as the left
  button, as the line's other strokes. Found on the way: deck A loaded
  beside an empty deck B had a quarter of the phone's width, its controls
  elided and the EQ cut off after its low band, the grid's columns never
  stretched alike; now they are, and `decks_share_a_phones_width`
  checks it at 412 wide (unstretched, A 114 against B 270, it fails).
  **The knobs move their part, the three stay, flat bands go, 2026-11-21**
  (the holder: "ones that are close to zero and near together are merged
  together, but the 3 original bands remain always, and the controller
  mapped to them raises/lowers all the bands in that 1/3 part of the
  scale, so it continues working even though there are more bands"): a
  state holds the drawn shape and, beside it, the three knobs -- low, mid,
  high, `snurra_eq::part` -- each moving every band in its part by its dB;
  what is heard is the two added, no higher than +6, killed where either
  is (`level`). So a kill on a controller and back finds the shape as
  drawn. Drawing a band sets what it is heard at, the shape taking what
  the knob leaves; where a part's bands all stand alike the knob takes
  the height and the shape goes flat, so at three bands the knobs and the
  line are one, as before. The splits at 250 Hz and 4 kHz are in every
  layout and are never joined (a double-click there does nothing).
  Let go of a stroke -- or after a double-click -- neighbours heard within
  2 dB of 0 and 1 dB of each other, or within a quarter dB of each other
  at any height, join, the joined band their mean (`merge_near`): drawing
  a part back flat takes its bands away, as drawing a slope adds them.
  Rejected: the knob adding its change to every band's value directly --
  a kill and back would clamp the shape away. Tested in the same test:
  a mid of three bands killed by its knob and back, the shape as it was,
  and up 2 dB, each band up 2; a band drawn to 0 beside one at 0 joins on
  release and not while held; the mid then one band, its knob the height;
  a double-click at 250 Hz leaves four bands. Broken one at a time -- the
  knob not added, no merging, the 250 Hz split joinable -- each fails.
  The handover carries the knobs (`handover_test`).
- **Measured** (`make test`, real processes over their sockets, offscreen,
  output null or capture): a merge is taken before it is let go and the
  moved tile's position carries on within 2 ms of the extrapolation; a
  tile pulled out plays on in a new process; a taker that never answers
  leaves the giver playing; only the first opens with controls and plays;
  and **from what each process rendered**, for a merge and for a pull-out,
  the two gains sum to 1 within 0.0003 at every frame from 200 ms before
  the fade to 200 ms after, the two are at most 1 frame apart where both
  sound, and each plays its frames without a skip or a repeat.
  Within 0.48 frames over ten runs, the bar 0.55, and continuity is
  checked on each capture's own frames (on a shared grid, two clocks
  half a frame apart round onto one frame twice -- that was an
  intermittent false failure, not a dropout). Sabotaged by hand
  2026-11-12, each failing its test: the giver cutting at the fade's
  start (sum 0), the taker not anchored (919 frames apart, and the
  position test), the giver's deck retired before its fade (sum 0). Earlier: stopping the giver at OFFER, never aborting, every launch
  taken as the first, pushed-in controls left playing.
- **A merge between two ALSA outputs, heard** (2026-11-12,
  `a_merge_between_two_alsa_outputs_is_heard_in_step`): both processes
  write to one dmix -- the shared default's shape -- on a free snd-aloop
  subdevice, defined in the test's own config through `ALSA_CONFIG_PATH`,
  and arecord takes the other end. The mix describes itself (from
  `snurra-test:wrapped-ramp`, the right channel is the gains summed, left
  over right the frame heard), so no clocks are lined up. 24 runs, the
  qmake build and the `.mk` one: the gains sum to 1.0000, the taker is
  on the giver's very frame every time, and nothing moves by more than
  0.05 of a frame through the fade. The bar is a quarter frame. Skipped where there is no loopback, arecord or free
  subdevice -- which the ml350 is since its kernel of 2026-12, so
  **`make test-loopback`** runs the other three tests that need one in a
  hull vm that loads snd-aloop into its own kernel (2026-12-30): a real
  ALSA card, and no sound. This one does not hold there: a frame moved,
  or the giver was late, by the program as it was too. What it took:
  - **Placing frames by `snd_pcm_delay` put the two 48 to 110 frames
    apart**: read at an arbitrary moment, it is up to a period stale.
    `snd_pcm_htimestamp` gives the queue with the monotonic time it was
    true, and brought it to 0-3 frames.
  - **One reading per side jitters by two or three frames**, and a
    handover takes one from each. The presentation time is now filtered
    as JACK's DLL does: each period predicted one period after the last;
    a reading two periods off (a start, an underrun) is taken whole.
  - **The nudge is an eighth of the median of the last fifteen errors**,
    not of the latest: on a loaded machine one reading in a few hundred
    is 1 to 5 ms off (`SNURRA_TRACE_TIMING=1` prints the worst taken),
    and an eighth of one moved the prediction 24 frames -- a handover
    sampling just after it left the taker 18 frames off, in 2 of 6 runs
    of one build. A median never sees a rare outlier.
  - **The instrument first, twice.** dmix mixes 32-bit samples at 24
    bits, so the plain ramp read to two frames and showed a 3-5 frame
    "transient" that was two truncations summed; the wrapped ramp
    (modulo 2^16) reads finer. And at full scale two crossfading clients
    sum past it and dmix clips, a period at a time: exactly 256-frame
    bursts reading as 1.15 frames, gains still 1.0000. The wrapped ramp
    plays at half scale now (1/64 of a frame through dmix);
    `SNURRA_KEEP_RECORDING=<file>` keeps a run's recording to look at.
  - Underruns are counted and said on stderr when the output stops.
  - **A killed player leaked the dmix's shared memory**: two segments and
    a semaphore set a run, 90 and 45 of them by the time it was noticed,
    since a dmix frees them only when its last client closes. snurra now
    ends its event loop on SIGTERM and SIGINT (`src/main.cpp`), so the
    engine closes its output; the test ends the taker so and counts what
    is new in its key range from `/proc/sysvipc/shm`, and fails on any.
    Counted by difference, not by the configured key: alsa-lib did not
    use that key as given, and a check for it passed over a leak until a
    SIGKILL sabotage showed it.
  Sabotaged: `snd_pcm_delay` again (2.66 frames, caught), the giver
  cutting at the fade (gains 0.0001). An 82-frame excursion inside one
  fade, seen once before the median filter and with no underrun, fits
  an outlier reading taken whole by the old filter; not seen since.
  Not yet heard on a speaker; `tone:440` through the loopback was a clean
  440.3 Hz.
- **`make hooks` fails when the install does** (2026-11-12, from
  claude-guidelines, inbox 20261112T0227Z): one continued shell line
  reported only the echo's status, so a missing hook printed
  "installed" and exited 0; `set -e` after the guard -- exit 2 missing,
  0 present, measured in a scratch repository.
- **The marker** (sec 3d): `the_marker_and_the_drop_agree_on_where_a_tile_lands`
  checks the shared answer -- beside a right edge, under a bottom edge,
  too far, not level, and the nearer of two edges. The marker window
  itself is not yet seen on a real X11 screen.
- **A jump while playing lands exactly its step on** (2026-11-13, the
  holder: "the jump 4 bars isn't transparent"): a seek while the group
  plays is switched a lead ahead -- the output's latency and 50 ms --
  with the old place playing on until then, but it took the place asked
  as of the moment asked, so every jump landed that lead short, off the
  beat: 60 ms here. The time is now carried to the switch
  (`start_group_at(time, moving)`); measured 0.0 ms off a 10 s step
  (`a_jump_while_playing_lands_exactly_its_step_on`).
- **The train plays as one, built 2026-11-12** (sec 3b, step 3): when a
  playing tile comes within 1.5 s of its length less the overlap, the
  next tile in its row is started at frame 0 on that exact moment
  (`snurra_deck::start_at`, the anchored start a handover's taker uses,
  aimed at a time to come) and the two cross over the overlap along a
  quarter circle -- equal power, since a train's two tracks are
  different signals and straight lines dip 3 dB, where a handover's
  identical ones cross straight. The controls follow what plays; a tile
  stopped before its next began takes the next back. **The overlap is
  5 s** ($SNURRA_TRAIN_OVERLAP_MS), never more than half either tile -- a
  DJ mix's crossfade, decided from the aims; a tile's own when
  envelopes come (step 5). Measured from a capture of two constant
  files, one per channel: the overlap exactly 48000 frames for 1 s, the
  summed power 1.0000 through it, each side whole outside it, and B all
  of itself; straight lines (power 0.31 off) and starting B at once (a
  third of it lost) each fail. **Beat-snapped, 2026-11-13 (step 6):**
  where both tracks have a beat grid, the overlap is the first's whole
  bars nearest 5 s, moved by less than a beat so the next one's first
  beat falls on a beat of the first -- a record brought in on the beat,
  at either's tempo, within half the shorter. One function
  (`snurra_train_overlap`) for the train as it plays and for every seek
  and lane time, so they agree. Tempos are not matched for it: sync is
  the DJ's (sec 4), and two tempos apart drift from in phase through the
  overlap. Tested on grids alone, four cases including tempos and a
  short next, to under a frame (`a_trains_overlap_brings_the_next_in_on_the_beat`);
  whole bars without the phase fail it. Not yet heard on real music.
- **Tiles along the timeline, 2026-11-18** (the holder: "the
  tracklengths probably need to be proportional for mixing (without going
  off screen)"): a window's grid columns are the spans between every
  tile's start and end on the group's timeline, each stretched by its
  time, and a tile with its drawers spans its own -- from where its lane
  starts it to where the next one comes in, its whole length if it is
  last. So every lane is on one scale, a lane begun later is drawn
  further right, and a train's join is drawn where the next track comes
  in, on the beat its overlap snapped to. A tile keeps ten letters'
  width, and the one with the controls theirs, so a 3:39 tune beside an
  hour's set (seen in Xvfb) is narrow, not gone. The window grows to the
  width at which the tile asking most for its time has its least -- never
  narrower than it was, never wider than the screen, and moved back onto
  it, since one opened at the pointer and grown ran off the right edge.
  Laid out again, once the event loop is back, when a length becomes
  known, a tempo moves, beats are found or a lane's begin is set -- not
  while a lane is being dragged, whose waveform is under the pointer
  (`tiles_are_as_wide_as_their_time_on_the_timeline`, failing with every
  column stretched alike). **A width the person set is kept** (the
  holder, 2026-11-18: "keep my width if I set it"): a resize to another
  width that is not one of the window's own -- the grip, a window manager
  -- marks it, and from then on neither the timeline's widening, a tile
  added nor one closed changes it; the tiles fill it at its scale. Left to
  itself, a window with a tile closed fits the timeline again: narrowed
  to the size hint, as before the tiles went along it, it was their least
  widths -- 146 px where 759 had fitted
  (`a_width_the_person_set_is_kept`, failing both ways).
- **Drawers, built 2026-11-12** (sec 3b): a tile has an upward drawer
  (empty until video) and a downward one, its controls; one height for
  every waveform. A window takes the drawers out of its tiles and gives
  each lane three grid rows -- upward drawers, tiles, downward drawers --
  and re-fits its height (never its width, which a person may have set)
  as a drawer opens or closes; a tile alone, embedded, keeps its drawers
  in itself. The look: `drawers` makes the window the shape of its tiles and
  open drawers; `square` paints the same layout opaque; `drawers` by
  default on Wayland and X11, `square` offscreen; `--layout` /
  $SNURRA_LAYOUT decides outright. Since 2026-11-13 (the holder: "we
  should not have a large square window around the players", on X11
  with no compositor, where the look had been square) the window is cut
  to each tile and open drawer, 2 px round them so the frame between
  tiles still moves it, and the corner grip (`reshape`, a window mask:
  X11's shape needs no compositor); seen through as well only where a
  compositor draws behind it (Wayland, or X11's `_NET_WM_CM_S0` owned).
  Seen in a bare Xvfb: A with its controls out beside B, and nothing in
  the corner under B. The shape also leaves the empty corners' clicks to
  what is behind. Under xcb it broke drops (the drag-and-drop handover
  test): it was cut before the layout had placed the tiles, and is now
  cut again after every layout and on show; the size grip had a row of
  its own under the tiles, cut away, where a drop by the bottom edge
  landed, and now sits over the bottom right corner; and a window that
  lost a tile kept its width, a cut-away stretch where drops missed, and
  now narrows to what is left.
  Measured offscreen (`a_drawer_adds_room_and_leaves_every_waveform_as_
  it_was`): A beside B, C below; A's controls out, all three waveforms
  keep their height, A's and B's tops stay level, the drawer sits flush
  under A at A's width, C and the window move down by the drawer's
  height exactly, and closing it restores every number; with the drawers
  left inside the tiles, B's waveform falls 24 px below A's and it fails.
  **Seen** (2026-11-12) by running the player itself in a private Xvfb
  and taking screenshots: square on a bare X server, and the drawers
  look under xfwm4's own compositor (Xvfb with `+extension Composite`;
  xfwm4 needs a session bus for its settings, and one started with
  dbus-run-session was orphaned when the run was killed, so the bus is
  started with its pid known and killed by name). The window is
  transparent around its tiles and their open drawers, the video sticks
  out upward and the controls down. The player says on start which look
  it chose. The screenshots found two faults, fixed in 4741389: a
  picture filling half its drawer, and the position slider squeezed to
  nothing.
- **Tempo and key lock, built 2026-11-12** (the holder: key lock next).
  Both ways of reading were replaced 2026-12-31, the cubic by a sinc and
  WSOLA by a phase vocoder: sec 3n, {#stretch-sound}. What follows is how
  they came to be, and what is measured of a deck holds for the new.
  A deck has a tempo -- track frames a frame out -- and key lock, both
  heard from the next period, since the stretch runs in the callback,
  not in the reader two seconds ahead (`snurra_stretch`, allocation-
  free once built). Without key lock, varispeed: Catmull-Rom between the
  track's frames, so the pitch moves with the tempo. With it, WSOLA,
  SoundTouch's method, which Mixxx uses for its cheaper key lock: 40 ms
  segments taken a tempo's step apart, each placed within 15 ms where
  its first 8 ms best match the last's end, crossfaded there. Neither
  library is installed here; this is snurra's own. At tempo 1 with no
  key lock a deck takes the plain path, so every exactness measured
  above stands. The tile: a tempo slider of +-16 % in tenths
  (the holder, 2026-11-13: 12 to 16, "8 % was never enough"; Mixxx
  offers 16), snapping to the middle when dragged within 0.5 % of it (a
  double-click resets it; key lock off, so pitch moves with the speed,
  by default) and a key button, carried by a handover. In a
  window a lane's timeline counts each tile at its tempo -- seeks, group
  starts and when a train's next begins. Measured: varispeed 1.05 on the
  ramp, every frame out 1.05 on from the last to the ramp's own
  resolution (0.004), and a change heard the next period; a 440 Hz tone
  at 1.2 is 528 Hz in varispeed and 440.01 Hz with key lock, the track
  at 1.2 and its level within 0.09 dB through every join -- without the
  search, 434 Hz and 1 dB dips; a lane at +10 % sought with its group
  to 10 s stands at 11 s of its track and goes on 1.10 times as fast.
  mplayer's speed keys drive it (2026-11-12): ] and [ by 10 %, each the
  other's inverse, } and { double and halve, backspace back to 1 --
  tested by key presses through X. **The key shift** (2026-11-13, a
  DJ's key knob, with the key now shown -- sec 3b, the library): a dial
  of semitones, an octave either way, 0 at the top and back on a
  double-click, carried by a handover. **Turned by holding it and moving
  up or down** (the holder, 2026-11-18: "a knob should be held L mouse
  button or touch and then up/down"), a step every half line of text,
  wherever the press began -- `snurra_knob`, a `QDial` drawn as before.
  It had been Qt's stock `QDial`, taken with the EQ (a59ddff) and this
  knob (484de7c) as the nearest thing to a mixer's: it follows the
  pointer's angle round its centre, so at two lines across a few pixels
  span the range, a press alone jumps it (to -7 from the left edge, the
  test's sabotage), and a finger has no gesture for it. The EQ, which
  had three, became a line the same day; on top of the tempo's pitch
  without key lock, alone with it. WSOLA at the tempo over the pitch
  heard keeps the pitch, then its frames are read by the same cubic at
  the pitch heard a frame, which raises it and gives the tempo back; at
  a pitch heard of 1 the two plain ways run as before, so an unshifted
  deck is exactly what it was. Measured on the 440 Hz tone: key lock at
  1.2, +7, 659.24 Hz (659.26 asked); no key lock at 1.1, -7, 323.03 Hz;
  key lock at 1, +12, 880.00 Hz; the track at its tempo and the level
  within 0.22 dB in each (`key_lock_keeps_the_pitch_as_the_tempo_moves`).
  The resampler stepping a frame at a time instead leaves the pitch at
  440 and fails it. The tile's key reads as heard, shift and all.
  **A beat loop** (2026-11-13, Traktor's loop, by the position: "loop"):
  the jump's step -- 4 bars with a beat -- from the beat at or before
  where it is heard, shown as a band on the waveform; again, it plays
  on. Each way back is asked of the deck for the moment the loop's end
  will be heard, the old place on until then (`start_at`), once a pass
  when that moment is within a seek's lead and a tick; asked late, it
  lands as far past the start as it was past the end, so the beat
  holds. A tile on its own only, as a DJ player's deck: in a window a
  seek is the group's and would move every lane, so the button is off
  there. Measured at 240 BPM (4 bars, 4 s) over 10 s: never past the
  end, twice round, 0.0 ms off an unbroken count round the loop
  (`a_beat_loop_plays_its_bars_again_seamlessly`); switched a lead
  early instead, it plays from before the start and fails -- the count
  alone still agreed, the phase being kept, so the test checks the
  bounds too.
  **Its sizes, and a loop by hand** (2026-12-11, the holder's "anything
  that is now standard on pioneer/denon/numark/serato"): 2 to the size
  beats, 1/32 to 32 (1/2 where the deck keeps no history, below), 16 at
  first (the jump's step, as before); halved and
  doubled -- a loop running keeps its start and its new end is caught
  at once if already past -- by the wheel on the button, its menu
  (right-click, or a finger held) and a controller's `loop_halve` and
  `loop_double`; a size's own pad, `beatloop_N_toggle` or `_activate`
  (`ch_N_loop_size_K`, K the power: on at that size, again off). Loop
  in marks the nearest beat, loop out loops from it a whole number of
  beats (`loop_in`, `loop_out`; out while looping with no in moves the
  end). The button says the size ("loop 8", "loop 1/2", "loop in" while
  an in waits; seconds with no beat), and keeps the accessible name
  "Loop" that learning finds it by. A jump while looping takes the loop
  along, as a CDJ's beat jump does; a seek by hand out of it plays on,
  caught again coming back into it. Past its end any other way -- a tick
  late -- it is brought back in, a glitch rather than a loop lost: a
  one-beat loop at 120 BPM (250 ms) got away 2 times in 3 at a load of 40
  (`SLIP_SIZE_PROBE=1` on `slip_plays_on_from_where_the_track_got_to`),
  and played on through the track with the loop said to be on.
  **Slip** (2026-12-11, the same request; a CDJ's and Serato's): on, a
  loop, a hand on the record (the jog or the lane's waveform) and a hot
  cue held each move what is heard while the track runs on beneath at
  the deck's tempo; when the last of them lets go it plays from where
  the track has got to, a seek's lead on so it lands with no gap. The
  track beneath is a frame and a moment, moved on before each change of
  tempo or play; a bend is not counted. A hot cue in slip plays while
  its pad is down and goes back on release -- a controller's note off,
  or the screen's pad pressed and let go; without slip a pad still acts
  on its click. The hand reaches the deck through the tile
  (`hold_by_hand`) so that slip knows the moment it took hold. Slip is
  in the loop's menu, its button underlined while on, and `slip_enabled`
  from a Mixxx mapping, with a light: a button of its own, by the loop
  or by key lock, made a phone's deck ask 428 px of the 412 two decks
  have upright (`a_phones_decks_fit_and_show_a_section_at_a_time`,
  `the_dj_player_loads_two_decks_and_crosses_them`). Tested in `slip_plays_on_from_where_the_track_got_to`: each of
  the three within 10 ms of an unbroken count, and, as the control, the
  same loop without slip let go plays on from inside it.
  **The rest of that request's list** (2026-12-11), each where a CDJ or
  a DJM has it and each kept only where chosen, so that a later default
  reaches the rest (working practice, *A config file records choices*):
  - **The jump's size**: 1 beat to 16 bars, 4 bars at first as before,
    a large one four times it; a right-click on either jump, or the
    loop's menu (held, a jump repeats), `beatjump_size_halve`
    and `_double`, and `beatjump_N_forward`/`_backward` for a pad of one
    size (`ch_N_jump_back_K`). With no beat a jump stays mplayer's 10 s
    or 60 s. Per deck and not kept, as a CDJ's.
  - **The tempo's range**: +-6, 10, 16 or 50 % (a CDJ's WIDE, within the
    deck's 0.25 to 4), +-16 % by default; a right-click on the slider or
    its percentage, a finger held on the percentage, every deck at once, kept as `decks/tempo_range`. A tempo past a
    narrower range stays, the slider at its end.
  - **The crossfader's curve**: constant (each side full to the middle,
    falling over the far half; the default since 2026-12-31, sec 3n),
    smooth (equal power, the default before) or sharp (full until the last tenth, a scratch's cut); a
    right-click on it or on a side's letter beside it, or a finger held
    on the letter (held on the fader, it moves), kept as
    `mixer/crossfader_curve`.
  Tested in `the_tempos_range_is_chosen_and_kept`,
  `the_crossfaders_curve_is_chosen_and_kept`, and the jump's in
  `a_beat_loop_plays_its_bars_again_seamlessly` and
  `a_mappings_mixer_and_transport_reach_the_decks`.
  **The channel's knob, a DJM's Sound Color FX** (2026-12-11): filter,
  the default and as before, or space (a room, the highs cut to the left
  and the lows to the right: the RMX scenes `reverb_down`, `reverb_up`),
  dub echo (`lpf_echo` left, `hpf_echo` right), noise (`noise_up`),
  crush (`crush_echo`), sweep (a gate left, a band pass right) or pitch
  (the key down left, up right; both 2026-12-25, sec 3k
  #fx-against-market), each as far as the knob is
  turned either way from the middle, nothing within 2 % of it. One
  choice for every deck, as a DJM's selector, on a right-click on any
  strip's knob, kept as `mixer/color_fx`, its name over the knob. It
  runs in a fourth effect unit of the deck's (`COLOUR_UNIT`), first,
  before the beat effects, as a DJM's sits; the filter is let go while
  another is chosen and given the knob back with the default. A
  controller's filter knob drives whichever it is. Not yet heard on a
  speaker; tested in `the_channel_knob_plays_the_colour_chosen`.
  **The line everywhere** {#eq-line-everywhere} (the holder, 2026-12-30:
  "The three knob EQ is only really optimal for hw boards. But our
  innovative splittable drawable EQ line is what stands out, we should try
  to have that one everywhere instead (configurable back to knobs) It is
  also what benefits from having the graphics bar display behind it[,] as
  it helps understand what audio content is on what horizontal freq").
  Until then the line was a tile's choice and the strips had knobs only.
  Now the EQ is the line on a tile, on every strip of the decks' mixer and
  on the master, each with its spectrum behind it on the same axis, the
  master's being of all that goes out (`snurra_engine::master_scope`, the
  ring a deck has, after the level and the limiter). On a strip it is four
  lines high for a hand's travel and five to seven wide as the view has
  room, the filter's knob
  and the kill switches under it; the EQ button still opens a wider one on
  the deck. The knobs are one choice away in the same menu, for all at
  once ("Knobs only", "Knobs and the line"), and the choice of spectrum is
  now beside it. **A controller is untouched**: its knobs move the thirds
  (`ch_N_eq_low` ...) whatever the screen shows, and learning one on the
  line binds low, mid or high by where it is held.
  **A spectrum behind the EQ** (2026-12-14, the holder: "I said wrong
  about the VU meter I meant a spectrum analyzer behind the EQ, it helps
  when adjusting the EQ"; a level meter built 2026-12-11 from "a VU-meter
  feature behind the EQ, configurable for performance or off" was the
  wrong reading, and is gone). Each strip draws, behind its HI to LOW
  knobs and faint enough to read them over, bars of 4 px: the loudest bin
  of an FFT of the deck's last 4096 frames in each bar's stretch of
  frequency, -66 to 0 dBFS. Frequency runs up the strip in thirds -- 20
  to 250 Hz behind LOW, 250 Hz to 4 kHz behind MID, 4 to 20 kHz behind HI,
  the crossovers' own split -- so each knob's band is the part of the
  picture behind it, and turning the knob moves that part. It reads the
  deck after the gain knob and the EQ and before the fader
  (`snurra_deck::scope`, a ring of 4096 frames the callback writes a word
  a frame while shown, the two sides summed), as a DJM's channel display
  does. Three ways, kept as `mixer/spectrum` only where chosen (a choice
  made of the meter, `mixer/vu_meter`, is taken until one is made, being
  a choice about the same cost): full, the default (its own 30 Hz tick, a
  bar falling 40 dB a second), light (the strip's 10 Hz refresh, shown as
  it is: for a slow machine) and off (none drawn, nothing kept by the
  deck). Chosen on a right-click or a finger held on the deck's letter or
  the EQ's names. Off a mixer -- a phone, a window's lane -- the same
  spectrum lies behind the tile's drawn EQ line on the line's own axis
  (`snurra_eq_fraction_of`, octaves evenly), bars rising, at the tile's 10
  Hz tick; on a mixer only the strip's is drawn. Tested in
  `a_strips_spectrum_behind_its_eq_shows_the_eq_and_can_be_off`: a tune
  of 100 Hz and 6 kHz shows both near their -12 dBFS and 1 kHz under -40,
  100 Hz below MID's knob and 6 kHz above it, LOW killed taking the 100
  Hz under -40 and leaving the 6 kHz, HI killed the other way round.
  **The filter on the EQ line** (2026-12-14, the holder: "Should we
  maybe show the LP/HP knob on the EQ-line when it is affected?"):
  yes -- while the channel's filter is turned, the tile's line draws its
  slope into the EQ's response, the deck's own section
  (`snurra_deck::filter_corner`, `make_filter`) taken at each point, and
  names where it cuts, "LP 770" or "HP 1.2k", at the top beside the
  corner; at the middle, nothing. Tested in the same test: a low pass at
  some 770 Hz bends the line's highs and leaves its lows (a pixel's
  shading at most), and back at none the line is as it was; with the
  line not told, the highs stay flat and it fails.
  **A finger held for these menus** (2026-12-11): a phone has no right
  button, and a finger held on a fader or a knob moves it and on a jump
  repeats it, so each menu is also on a label beside its control that a
  press does nothing else to -- the BPM, the tempo's percentage, the
  knob's name over it, the crossfader's side letters -- where
  `snurra_menu_on_hold` asks for it after 600 ms held still, as hot cues'
  pads already did. Tested in
  `a_finger_held_on_a_label_asks_for_its_menu`.
  **A filter in a tile's own panel** (2026-12-11, the handoff's next
  candidate): off a mixer -- a window's lane, the decks at a phone's
  width -- the tile's controls were the only ones and had no filter. Now
  a knob beside the EQ line is the channel's filter, or the colour
  chosen, both ways with `set_filter`; beside a mixer it is hidden, the
  strip's knob being the same one. Tested in
  `no_control_shows_twice_on_the_decks`.
  **The beat grid moved by hand** (2026-12-11, the handoff's last item of
  that list): a right-click on the BPM over a deck, or a controller's
  `beats_translate_curpos`, `_earlier`, `_later`, `beats_set_double` and
  `_halve`: a beat where it is heard now; the whole grid 10 ms earlier or
  later, Mixxx's step; twice or half the BPM, an analysis's commonest
  miss, about the beat nearest the playhead so the one under the hand
  stays put. The moved grid is written over the one found in the kept
  file (`snurra_cache_beats`), so a deck loading the tune later has it,
  until the file changes and is read again -- a moved grid and a found one
  are not told apart there: no re-reading of an unchanged file exists for
  either to lose to. A finger held on the BPM asks as a right-click
  does. Tested in
  `a_beat_loop_plays_its_bars_again_seamlessly` and
  `a_mappings_mixer_and_transport_reach_the_decks`.
  **Down to 1/32, kept by the deck itself** (2026-12-11, the holder's
  "So we can do the loop length knob effect?" -- a loop turned shorter
  as it plays, a roll's build-up). The tick's timed seeks held 1/2 beat
  at 120 BPM (250 ms) and not 1/4: a pass shorter than a tick and a
  seek's lead got away. So a DJ deck keeps a loop in its callback
  (`snurra_deck::set_loop`): heard reaching the end it goes back as far
  past the start, and the frames come from its history -- the 6 s a
  deck view's decks keep for a scratch, played through moments before,
  so nothing is read again; the stretch is begun again there. The turn
  is crossed rather than cut (2026-12-11, the holder's word: "make the
  loop turn a crossfade instead of a dip"): over the loop's last 128
  frames (2.7 ms, at most half the loop) the frames before its start
  come in from the history, so the turn lands where they lead on, at
  equal power as two places in a track are two signals. It was a dip of
  64 frames (1.3 ms) either side, down to silence at the turn; that is
  kept only where the history has nothing before the start -- a loop
  begun where a seek landed -- and after a turn that came at once, as
  halving a loop past its new end makes. The cut's 5 ms crossfade was
  not used for either: it takes one cut a period, and a 1/32 at 174
  BPM is 11 ms. `a_deck_keeps_a_loop_to_the_frame` reads each crossed
  frame's place and level from the ramp, and fails with the crossing
  off (no frames crossed) or the dip left in under it (a level of 0.97
  of the loop's). The tile hands the deck every loop up
  to three quarters of that history; longer ones keep the tick's way.
  Where the history does not hold the whole loop -- begun before the
  place a seek or a jump landed -- the deck plays on and says so
  (`loop_missed`), and the tile brings it back to the loop's very start
  once, after which the history holds it. The deck's reported place
  turns with the loop both ways: carried on past its end and, since a
  period is rendered ahead of being heard, carried back before its start
  -- read back unturned, a jump just after a turn landed before the
  moved loop and was taken for a seek out of it. Its length on a knob: a
  knob or encoder learned on the loop is `ch_N_loop_size`, beside the
  button (an encoder turned and pushed), an encoder's step halving or
  doubling it, a knob's place the size. Tested in
  `a_deck_keeps_a_loop_to_the_frame` (every frame heard the one after,
  or from the last the first; halved; let go; at +8 %; it fails with the
  turn taken out) and
  `a_loops_length_knob_turns_it_down_to_a_32nd_as_it_plays` (4 beats to
  1/32 and back, the deck keeping each, heard inside it; it fails with
  the turn taken out). **On a finger**: the touch pad's "Loop roll"
  program is the same knob for a phone, which has no wheel -- across it
  1/32 to 4 beats in eight steps, the deck's own loop, slip on while it
  rolls so that let go it plays on where the track has got to, slip as
  it was; held, it stays; the pad's loop draws the lengths again to the
  beat. Its "Looper" is the effect unit's roll, a sound over the deck,
  and stays beside it. **A deck's report of a timed seek's place** (closed 2026-11-14): asked
  and not yet taken, the target was reported held; taken, the old place
  until its moment -- so for some 100 ms before a jump or a loop's way
  back the time shown read the target, the old place, then the target.
  `position_at` now reports what is heard, the old place carried along
  until the moment, and `planned_at` where the deck is going, which the
  tile's jumps plan from, so a second jump still goes on from the first
  (`a_timed_seek_is_reported_where_it_is_heard`: before the moment no
  step back and never the target, after it 0.0 ms off; the held report
  read 74 wrong).
  **Key sync** beside the knob ("in key", Traktor's): the shift that
  puts this tile's key on the leader's Camelot number -- relative major
  and minor being one, as they mix -- the smallest way, the tempo's own
  pitch counted where key lock is off and the leader's shift counted
  too; the leader as for Sync, the first other tile playing with a key,
  or in the DJ player the other deck
  (`key_sync_moves_a_tile_into_the_leaders_key`, which the tempo's pitch
  left out fails).
  **Sync** (2026-11-12): a tile's button sets
  its tempo so its beat runs at the leader's -- the first other tile
  playing with a grid, at that tile's tempo; a double or half if nearer
  -- then bends its phase onto the leader's, the shorter way round, as a
  nudge kept in the lane's offset. Measured: 126 BPM synced to 120,
  tempo 0.95234, beats 0.57 ms apart once the bend is out; without the
  bend, 224 ms.
- **Jumps and nudge, built 2026-11-12** (the holder's steps): one pair
  of buttons in the controls, labelled with the track's step -- 4 bars
  where the beat detector found a grid (16 beats, so a jump keeps the
  place in the beat), else 10 s under ten minutes, else 5 % -- held,
  they repeat; with Ctrl they nudge. The keys keep mplayer's two levels
  at the track's step: left and right the small, down and up the large
  (16 bars, 60 s or 20 %); page up and down 10 minutes. A nudge moves
  one tile 10 ms against its lane's time and every other lane, and is
  kept as its offset (`offset_us`, carried by a handover), so the group
  transport keeps a lane lined up by ear. Found on the way: a jump read
  the position the deck last rendered, so a second jump inside one
  output period went from the old place; a deck now reports a seek it
  has been asked from the moment it is asked. Measured offscreen: steps
  and labels by length; a 120 BPM kick found at 119.999 and a jump of
  exactly 16 of its beats; a nudged lane 10 ms ahead, still so after a
  group seek. **A playing nudge is a bend** (2026-11-12): the track a
  tenth faster or slower until it has moved, worked off in the callback,
  exact in sum -- as a seek it left a silence the output's latency long
  at every press. Measured on the ramp: 10 ms gained over 0.5 s, no
  frame silent, no step over 1.1, 480.000 frames gained. With key lock
  on the bend goes through WSOLA, whose steps are a segment long, so its
  sum is near, not exact. A paused nudge is still a seek. **A jump while
  playing has no gap** (2026-11-12): the window starts every lane on one
  moment a little ahead, and a deck dropped what it played at once and
  waited in silence for that moment -- 100 ms of it in the test, about
  60 ms in the player, at every jump. A seek for a moment ahead, made
  while sounding, now plays the old place until then and switches on the
  frame nearest that moment, the new place's first block held till then.
  Measured on the ramp: no silent frame, one jump, onto the target, 7 us
  from its moment. **And a cut is crossed over** (2026-11-12): any seek
  seen while sounding -- a click on the waveform, a jump, a sync -- keeps
  what the old place had next in the block it was playing, up to 5 ms,
  and fades it out as the new place rises over exactly that length, so
  the two sum whole. The new place still starts on its frame; only its
  gain ramps. Measured on the ramp: the cut 7 us from its moment, a
  crossover of 160 frames (the block's rest), the summed gain whole to
  1e-4, halfway half of each; a fixed 5 ms rise against that shorter
  tail had dipped the sum to 0.67. A seek while paused, or a tile not
  yet sounding, keeps no tail; the stall rule -- no sound while not
  moving -- holds from 5 ms after a seek, as before it.
- **Subtitles, built 2026-11-13** (the holder: "yes, subtitles too,
  embedded and .srt"). `snurra_subtitles` (subtitles.h) is one track of
  cues -- start, end, lines of styled runs (italic, bold), or a picture
  placed in fractions of the video -- looked up by time. A `.srt` beside
  the file (`film.srt`, then `film.en.srt` and the like, in name order)
  is read whole by snurra's own reader rather than FFmpeg's: UTF-8 or
  UTF-16 by its mark, else Windows-1252, which FFmpeg's SubRip decoder
  refuses without iconv (not known to be in the Android kit's FFmpeg);
  CRLF, a missing number, a period for the comma, a missing hour and a
  position after the end time all read; `<i>` `<b>` kept, other tags
  dropped, `{\an8}` puts it at the top. Embedded streams are read by the
  picture's reader as it demuxes -- SubRip, ASS and MP4's text through
  FFmpeg's ASS text (overrides, drawings dropped), and bitmaps (PGS,
  DVD) as pictures; a Blu-ray cue with no end ends at the next, an
  empty one only ends the one before, a cue read again after a seek is
  not doubled. A seek lands on the key frame before its target, so the
  line on screen there began before anything read: after each seek a
  second reader of the file, every other stream discarded, reads the
  subtitle packets from 10 s before the target up to it -- or up to
  1 MB past where the picture's reader stands, bounded inside FFmpeg's
  read by its interrupt callback, since one read with the rest
  discarded runs on to the next subtitle however far. Files only: a
  host's bytes may not be there. Shown from the start
  where a `.srt` lies beside the file (put there to be shown) or a
  stream is marked default or forced; otherwise none until asked -- a
  film with twenty languages does not open on the first, as mpv
  chooses. mplayer's `v` shows or hides them (with none chosen, the
  first track), `j` takes the next track and after the last none, and
  a two-second notice says which; `z` and `x` show them 0.1 s earlier
  or later, for a file beside the picture that is out of step (per
  tile, not kept). Drawn white on a black outline,
  1/15 of the picture's height, wrapped to its width, near its bottom.
  Bitmap subtitles are tested with a PGS stream the test writes by
  hand, FFmpeg having no way to encode text into one: shown from 1 s
  where it was placed, white, gone at the empty set at 2 s. (ffmpeg
  starts each input at zero, so the stream opens with an empty set at
  0, or the box moves there.) DVD subtitles share the path untested.
  Measured (`subtitles_test`): the reader's
  cases, ASS text, cue lookup, open-ended and re-read cues, the files
  found beside a video; SubRip in Matroska, ASS in Matroska and
  mov_text in MP4 read as the picture passes, italic kept; in a window,
  the words heard on screen, `v` and `j`. Breaking the embedded read,
  the Windows-1252 table or the beside-first choice each fails its test.
- **The picture is as wide as its tile, settled by the holder
  2026-12-13** ("it looks great as it does right now"): opening a film
  at its own width was built and dropped. It is as tall as that width
  makes it, but no taller than the screen leaves room for beside the
  rest of the window: widened, a film window grew its top off the screen
  (seen in Xvfb), the picture now kept in shape with bands either side,
  and the window kept on the screen, top and left
  (`a_film_window_widened_stays_on_the_screen`; 902 high on an 800
  screen without). On a deck its button says "video", the window bar's
  word: a small up-triangle beside the pull's up-arrow read as a second
  of the same.
- **Video, built 2026-11-12** (sec 3b, the holder: audio, then video,
  in the drawer that opens upward). `snurra_video` decodes a file's
  picture on a thread of its own, six frames ahead, and gives the last
  frame whose time is not after the one asked -- times from the sound's
  start, the zero the deck counts from, so a container that starts the
  picture late or early is shown so; it seeks itself when asked behind
  what it has or more than a second past it, and decodes from the key
  frame to the time playing when each frame comes out, not the time
  asked when the seek began -- that was behind the sound by the time it
  got there, 200 to 300 ms after a 9 s skip into a 10 s group of
  pictures, and then every frame since came out as fast as it decoded:
  the jitter the holder saw at each skip (2026-11-13). Now the first
  picture after the skip is within two frames of the sound
  (`a_skip_shows_the_frame_heard_not_one_behind`). That made a reader
  on its way follow its target as the clock moves -- and so never seek
  again while on its way: a jump then, or a film started partway in, was
  decoded from where it had been, 7 s of 4K frames (the holder:
  "jumping takes a long time to load video"). A target past where the
  clock alone takes it by more than a second is a new seek
  (`a_far_target_while_on_the_way_is_a_new_seek`: 281 frames decoded,
  1362 without). And a seek lands on an indexed key frame, of which a
  file may have few, so the reader reads on to the target without
  decoding, keeping the packets from the last key frame on, and decodes
  from there. The 4K film's 7.4 s jump: 6.65 s to a picture before, about
  1 s now; the h264 set's under 0.3 s. The tile asks for the
  frame at its deck's heard position every 16 ms while the drawer (or
  the full-screen picture) shows. The drawer is the tile's width and the
  picture's shape tall; it opens with the controls, so on the first
  tile only, and the window grows up so the tiles stay still on screen;
  a full-screen button shows the picture full screen, Escape or a
  double-click brings it back. The button is YouTube's and most
  players' now (the holder, 2026-11-13): in the picture's bottom right
  corner while the pointer moves over it, gone two seconds after it
  stops or leaves; full screen the same button leaves, and goes with
  the pointer after a second still. <a id="video-on-the-card"></a>**Full
  screen, a film is drawn on the graphics card, since 2026-12-22**
  (snurra.pri, `SNURRA_GL`; video_gl.h): the holder asked for it to be
  measured against other players, not against snurra before. On the
  ml350's RTX 3060, the 4K VP9 film full screen at 3440x1440, in
  processors: snurra 0.47 2.81 and the X server 0.38 more; mpv as it comes
  (decoding on the processors, drawing on the card) 1.61; mpv over XVideo
  2.13 and the X server 0.74; mpv decoding on the card too 0.11. The
  decoder's planes now go to the card as they are, a shader turns them
  into colour, scales and turns them, and what is over the picture is
  painted onto it: snurra 1.82, decoding 1.11 of it (mpv's 1.06), the
  rest mostly the upload, 5.6 ms a frame. The drawer, covered full screen
  on the same screen, is given no frames then (its 264-wide picture cost
  9.5 ms a frame). 8-bit planar YUV and NV12 go as planes, and on desktop
  OpenGL (not ES 2) planar 9- to 16-bit and P010 too, as 16-bit textures;
  the rest are converted here and drawn from the picture. A 4K HEVC 10-bit
  film, decoded on the card into P010: 0.48 processors, 7.7 ms a frame the
  upload, against 1.03 and the X server 0.21 drawn by the processors. Not where OpenGL's
  renderer is a processor's -- llvmpipe in Xvfb: mpv there took 2.3
  processors and dropped 450 frames in 20 s, so the card is asked for
  only when it is one -- nor with `$SNURRA_VIDEO_GL=0`, nor on Android
  yet, for libswscale's reason. MPlayer (1.0) and ffplay (12) were no
  measure: MPlayer decoded on one thread and fell 11 s behind in 25.
  **And decoded on the card**, where FFmpeg has a device for it -- CUDA
  (NVIDIA's NVDEC), VAAPI, VDPAU, the first that opens, one for the whole
  program -- and the card takes the stream: each frame kept is copied
  back as NV12 (P010 for 10-bit) and given as planes, or converted. The
  4K film full screen: 0.32 processors, 4.3 ms a frame the upload, as
  mpv's own copy-back (nvdec-copy, 0.41) costs; in a window with the
  drawer, 0.35 against 1.39. A profile or size the card refuses (the
  tests' 64x48 VP9 and HEVC) is decoded on the processors by FFmpeg
  itself; `$SNURRA_HWDEC=0` says never. The picture handed to the card
  without the copy back (CUDA-GL interop, dmabuf) would save the last
  upload; not done, as the copy is now most of what is left and works
  with every device the same way. **The card's decoder has a budget**, 640 million
  pixels a second (three 4K films at 25; `$SNURRA_HWDEC_BUDGET`): four 4K
  films kept the RTX 3060's NVDEC at 90 to 99%, where it falls behind
  however free the processors are, so a film that would take it over is
  decoded on the processors. Four decks each playing a 4K film, their
  pictures open and the screen showing (`four_decks_films_keep_their_pace`,
  the holder's "mixing video from up to 4 channels onto 1 output"): 95%
  of the frames shown, steadily, at 2.7 processors; all four on the card
  gave 75 to 95%, as another program used the decoder too. **The screen is the decks' one
  picture**: every deck heard that has a film, up to four, each by how
  loud it is heard, the loudest first and one under a fiftieth of it
  left out -- a crossfade between two films is seen as it is heard
  (`the_screen_mixes_the_films_as_they_are_heard`). On the card each is a
  layer drawn over those before at its weight's share of all so far,
  which makes their mean; drawn by the processors, the same with the
  painter's opacity. Four 4K films so mixed left the GUI thread uploading
  four 12 MB frames each picture: 62% of the frames, all decks alike. **A frame decoded by CUDA now stays on the card**
  where every view of it draws there and no picture beside it is asked
  for: its planes' card addresses go to the view, which has the card copy
  them into textures CUDA may write (R8/RG8, R16/RG16 for P010), and
  nothing crosses to the processors' memory. libcuda is loaded when first
  asked, its few calls declared here, as CUDA's header is not installed;
  a copy gone wrong once copies every later frame back
  (`$SNURRA_CARD_COPY=0` from the start). The 4K VP9 film full screen:
  0.11 processors, mpv's own figure with its decoding on the card; asking
  the decoder for surfaces beyond its own made NVDEC refuse that film,
  so none are asked. The DJ window is made ready for the card as it is
  made (`snurra_video_gl_prepare`, a hidden card widget, since one added
  to a window on the screen left it black), and its decks' pictures are
  drawn there too. Measured while the holder played and worked on the
  machine (load 11 to 26), so the counts are rough: four 4K decks with
  their pictures open went from 57% of the frames at 2.8 processors to
  86% at 1.6; four small ones on the card 75 to 94% from run to run,
  whether the copy was on the card or not, whether swaps waited for the
  screen or not. To measure again on a quiet machine. Each of the three is a
  part a build may leave out (Kconfig, the holder 2026-12-22: "we have
  config options to remove what isn't needed"): `VIDEO_GL`, `VIDEO_HWDEC`
  and `SWSCALE`, each built and linked without it here, and `snurra.mk`
  gives them too, where it compiled `video_gl.cpp` with no OpenGL module. **On Android too** (the holder, 2026-12-22: "we
  implement this on phone too"): libswscale from Qt's kit where its
  headers are staged beside the others -- the kit ships none, and its
  FFmpeg is 9.0 (Lavf 63.1.101) where this machine's are 7.1, so it is
  built without for now, the films drawn from their planes on the card
  needing none; the card's drawing through OpenGL ES 2 (8-bit planes only, no
  CUDA); and MediaCodec, which FFmpeg gives as decoders of their own
  (`h264_mediacodec`, `hevc_mediacodec`, `vp9_mediacodec`, `av1_mediacodec`
  and the rest), tried first within the card's budget, Java's machine
  given to FFmpeg first, their frames copied back as NV12 or planar YUV;
  the processors' decoder where one will not open. On the emulator
  (bssh_api34, drawing with the ml350's card): a 1080p h264 film
  decoded by MediaCodec and its deck's picture drawn on the card, the
  colours right. The phone layout shows no picture of a deck; the
  desktop layout's video button does. The dancefloor's screen (sec 3h), a window of
  its own, is drawn the same way: the deck's frames as planes
  (`frame_now`), the moving picture and the words painted over them;
  the card's widget is made with the window, as one added to a window
  already shown stayed black. Neither goes on the card where windows
  fill the player's own (in-window mode), which would draw all of it
  through OpenGL. Which frames carry planes, and how wide a picture
  beside them, is decided in one place for the drawer, full screen and
  the screen (`want_planes`), so two views do not take turns.
  **Pictures are converted by libswscale
  where the build has it, since 2026-12-22** (snurra.pri, `SNURRA_SWSCALE`):
  the holder found full screen poor again, and on the ml350 a 4K VP9 film
  shown at 2560x1440 cost 61 ms of processor time a frame to convert here,
  15.7 by libswscale, smoothed as well; the whole player went from 3.7 to
  1.9 processors. Not on Android, where it would be every consumer's APK's
  too and the holder's to decide, nor where it is missing; the conversion
  below is kept for both. Before, pictures were converted to RGB here, not
  by libswscale, which this machine had no headers for and a tiny
  player need not link -- in whole numbers from tables made once a
  frame since 2026-11-13, when the holder found video "very poor": in
  doubles with a 64-bit divide a pixel, a 1080p 30 fps film showed 13
  to 18 frames a second, and now its 30, at a load average of 29
  (measured offscreen; the holder's "worse in the small window" was not
  seen there, and the picture is now opaque, so the drawer and window
  behind it are not painted again for each frame). A picture is
  made as wide as it is shown, in device pixels -- the picture fitted in
  the drawer or on the screen, never wider than the film -- where it was
  1280 wide always: small, it costs little, and full screen on a screen
  wider than 1280 it is sharp, not 720p stretched
  (`a_picture_is_made_as_wide_as_it_is_shown`). Fitted, not the view's
  width (the holder, 2026-11-13, full screen still poor on a 3440 x 1440
  screen): a 4K film was made 3440 wide where it fills 2560, 13 frames a
  second of 25 and 11.7 ms a paint scaling it down; made 2560 it keeps
  up, drawn one to one in 5.6 ms. Shown at half the film's width or
  less, each pixel is the mean of the samples it covers, luma and chroma
  (the holder: the small view "could do with some anti-aliasing");
  one-pixel stripes come out grey, not one stripe picked
  (`a_picture_made_small_is_averaged_not_picked`), and the 4K film keeps
  its 25 a second in a drawer 208 wide -- and at 1280 wide only once its
  divides went (three a pixel had held it to 16 a second). Colour is tested
  against ffmpeg's own RGB, BT.601 and BT.709, limited and full range,
  to 4 steps (`colours_are_ffmpegs_own`). It converts: 8-bit planar 4:2:0, 4:2:2 and 4:4:4 and
  NV12/NV21, and since 2026-11-12 their 10-bit kin (planar 10-bit,
  P010) that HEVC and AV1 releases are mostly in, BT.601/709/2020,
  limited or full range; and packed RGB in any byte order, a palette
  and grey. Anything else shows no picture yet. H.265 and AV1 at 10
  bits, QuickTime Animation and PNG in RGB, a paletted and a grey PNG
  and a GIF (FFmpeg decodes it to BGRA, not its palette) pass the frame
  timing test below; without its case, each of the new layouts fails.
  Pixels that are not square (a DVD's 720 wide, anamorphic releases)
  are shown at the shape meant, from the frame's sample aspect ratio
  (2026-11-13); a clip stored sideways with a display matrix -- phones
  record upright video so -- is turned by the nearest quarter, the way
  ffmpeg's own output turns it, which the test reads back as its
  reference; the drawer takes the shape shown.
  A film's sound tracks (its languages) are listed by language and
  title, FFmpeg's best playing first; mplayer's `#` takes the next, and
  the source opens its decoder on that stream at the deck's next seek,
  which the tile makes at once to where it is -- so the change crosses
  over as a seek does, and lands on the exact frame (2026-11-13).
  A picture without sound plays (3c54730), as long as its picture: the
  picture's reader says the length (its stream's, else the file's) and
  the deck's stand-in silence is told it, so a 3 s GIF is 3 s and ends
  with its last frame -- it had run three minutes. Measured (`video_test`): H.264
  with B-frames, the same with the picture 0.2 s late, MPEG-4 Part 2 and
  MJPEG in Matroska, VP9 with Opus in WebM, each frame grey at a level
  naming it: at 234 times forward, back and jumping, the frame shown is
  the one ffprobe's frame times say a screen shows then, by time and by
  picture, and never one from the future; counting from the picture's
  own start instead fails four of the five (Matroska's 3 ms, WebM's
  7 ms). In a window playing, 60 samples: 50 the frame heard, 10 one
  behind (the 16 ms), none ahead; shown 80 ms early, all 60 ahead and
  it fails. **From bytes too** (2026-11-12): the FFmpeg input over a
  host's bytes is one piece now (`snurra_bytes_input`), which the sound,
  the picture and the beats each open -- through the facade the host's
  bytes feed all of them, embed.h allowing reads from several threads,
  and the tile's going joins every reader. A picture from bytes is the
  file's: at 227 times the same frame, picture for picture. Found on the
  way, a livelock: a forward seek decodes from the key frame before its
  target, x264's key frames are 250 frames apart, and a reader behind by
  more than a second seeked again before arriving, from the key frame
  again; a seek on its way is no longer started over by a later target
  forward. That test also failed 4 times in its first 14 runs, twice
  after the fix, stalling 3 to 6 s; 42 runs since, alone, polled two ways
  and four at once under load, all passed. The cause is not established;
  the test now says, if it stalls, at what time and what each reader
  gave.
- **Envelopes, built 2026-11-12** (sec 3b, step 5): `snurra_deck::
  set_envelope` takes up to 64 points over the deck's frames, read by
  the callback under a seqlock as the fade is, and multiplies level,
  slew and fade; the tile keeps them in its state (`envelope`, carried by
  a handover), draws them over the waveform and edits them as sec 3b
  says. Measured (`an_envelope_is_heard_on_the_tracks_own_frames`): a
  ramp read back through a curve down to 0 at 1 s and up to 1 at 2 s,
  84864 frames, every gain on its line to 1.1e-07, and after a seek to
  0.5 s it goes on from that frame; laid on the frames played rather
  than the track's own, the same test is off by 1. The mouse (offscreen,
  `an_envelope_is_drawn_on_the_waveform`): off, a press seeks; on, a
  press makes a point a quarter across and up where it was pressed, a
  drag moves it to silence, and a drag out removes it.
- **On Android, built 2026-11-12** (sec 1: BeerSSH's tile, Android first).
  `make android` (tool/android.mk, copied from the shared fragment, with
  a build rule after bbq-predictor's) builds the player for a Qt kit's ABI;
  `VERSION` (0.1.0) gives the versionCode and `APP_ID` is se.vibes.snurra
  -- both chosen here, the holder's to change. FFmpeg is the kit's own: Qt
  ships 7.1 for its multimedia, libraries without headers, and the
  desktop's 7.1.5 headers serve (libavcodec 61.19.101 on both); only the
  four FFmpeg header directories are copied into the build tree, since the
  multiarch directory they sit in also holds glibc's. androiddeployqt's
  readobj cannot find them under Qt's `_<abi>` names and says so, but
  packs them as Qt Multimedia's dependencies. Measured on the emulator
  (Galaxy_Nexus_API_33, x86_64, API 33): `tone:440` opened an AAudio
  stream through QAudioSink, 48 kHz stereo float, shared; the audio
  server counted 99264 frames in 2.06 s of host time (48210 a second,
  the remainder adb's timing) and no underrun, and reports 131 ms of
  latency below Qt, which this output does not see. Not yet: heard on a
  phone; a tile per process does not apply there (one process per app),
  so the embedded tile is the shape BeerSSH will use.
- **AAudio, Android's default output, built 2026-11-12**
  (`src/output_aaudio.cpp`): the engine in AAudio's data callback, low
  latency asked, shared by default and `aaudio:exclusive` by choice
  (sec 3a); QAudioSink if it will not open, then null. Each callback's
  frames are placed by AAudioStream_getTimestamp -- the moment a known
  frame was presented, on CLOCK_MONOTONIC, clock.h's own clock -- through
  the shared filter; AAudio.h allows its getters in the callback, and
  nothing else is called there. It says on start what was GRANTED, which
  need not be what was asked. `--output <spec>` sets the output from the
  command line, since an app on Android has its arguments and no
  environment. On the emulator: AAudio, AAudio asked exclusive, and
  QAudioSink all pulled at the device's rate (47823-48279 frames a second
  of host time, no underrun); the emulator refuses exclusive ("EXCLUSIVE
  sharing mode not supported") and low latency, and snurra said so
  ("shared (exclusive asked) ... not low latency", bursts of 960, a
  buffer of 1920), its server reporting 128 ms against QAudioSink's 132.
  **Low latency is not shown**: that needs a phone. **A stream AAudio
  closes underneath is reopened** (2026-11-12): the error callback marks
  it dead, and a watcher thread of the output's own -- never an AAudio
  thread, as AAudio.h and Oboe have it -- closes it and opens another on
  whatever the route is, at the engine's rate or not at all (it tries
  again every half second), with the heard clock restarted; the decks
  never know. On the emulator no real disconnect can be made: killing
  the audio server, its legacy path restored the AudioTrack itself, no
  error raised (snurra's track active again, 0 underruns). So
  `--output aaudio:drop=<ms>` takes the error callback's own path that
  long after the start: stream s#1 closed, s#2 opened and started 9 ms
  later, snurra's track the only one active, 97152 frames counted in the
  next 2 s, 0 underruns. A route change on a phone (headphones pulled)
  is what remains to see. Seen once and not since: the first launch
  after a cold boot (an older install replaced) opened no audio at all
  -- no snurra line, no audio thread, Qt's main loop idle; three fresh
  installs, one without arguments, all opened AAudio. Unexplained.
- **The stack plays as one, built 2026-11-12** (sec 3b, step 4): a
  tile's button, waveform and the keys ask the window, which plays,
  pauses or seeks every lane at once (`snurra_node::start_group_at`):
  the time that tile's place names, found in each lane by the train's own
  overlaps, every lane started with `start_at` on one moment -- now plus
  the output's latency and 50 ms. `PLAY` and `SEEK` on the socket do what
  a tile's button and waveform do. Measured from a capture
  (`a_stack_plays_its_lanes_at_once_from_one_time`): two lanes of three
  and two seconds, paused, sought to 1 s from the lower and played, began
  on the same frame and played exactly 96000 and 48000 frames, at their
  level throughout; with each lane seeking and playing on its own instead
  (no shared moment) the test fails every run -- a period apart, or
  starting mid-slew. **Found on the way, a deck fault**: a pause and a
  seek within one period played the new position's first 5 ms -- the
  slew down to silence ran on over it -- and moved the deck 239 frames
  while paused, so two lanes held different frames. A seek seen paused,
  or a paused deck starved, now starts from silence
  (`a_seek_just_after_a_pause_is_heard_as_nothing` fails without it,
  loudest 0.99).

**Android's own sources say so to fmake** (fmake's inbox, 2026-12-12):
fmake's scan cannot evaluate `#ifdef Q_OS_ANDROID`, so a bare `fmake` on
Linux compiled `app/opened.cpp` and `src/output_aaudio.cpp` and failed
on them (exit 1 before fmake 820849f, said and not fatal since). Each
now opens with `//! @os android`, as qmake's `android {}` blocks build
them; a bare fmake in a fresh clone tries neither and exits 0.

## 5. Resuming work here (2026-11-12)

Built and tested: the handover base, tiles as waveforms with controls
only for the first (sec 3c), the drop marker (sec 3d), and audio with the
handover as a crossfade (sec 4). Not seen or heard on a real screen and
speaker yet -- every test runs offscreen; trying the drag, the snap, the
marker and a merge by ear is the first thing to do.

Published 2026-11-12 at `github.com/funklord/snurra` (public), pushed
over SSH as the other trees are. Settled since: audio first, then video
as a drawer (sec 3); beat analysis by Mixxx's method for now, licensing
once the program works (the holder, 2026-11-12). Open, the holder's: an
FFmpeg of snurra's own for Android (sec 3).

Next: BeerSSH and fuzzypickles can now vendor snurra and hand it their
bytes -- their sessions' to take up, signalled in their trees (inbox
20261112T0229Z); the drag and drop tried on a real Wayland compositor;
AAudio's low latency measured on a phone, and its reopen after a route
change heard there (sec 4); a handover between an ALSA output and a hw: one (two devices, two clocks
-- drift, not only latency, then matters).
