# snurra

A media player is rarely small. mplayer was close -- a command line and
a window -- and the players that replaced it grew into suites. snurra is
meant to be what mplayer was for the desktop, with a graphical face and
a DJ's mixing: play a file, its picture and subtitles in a drawer above it; play
several, side by side as one mix or stacked to sound at once, each with
its level, its drawn volume curve, its tempo -- with key lock -- and
jumps of whole bars where it has a beat; and stay out of the way. Each
file is a small tile that opens where it was clicked; tiles snap
together into one window, and pull apart again, without a gap in the
sound.

![Two tunes played as a train in one snurra window: their waveforms side
by side under a ruler of bars, the crossfade between them drawn as a
curve, and the transport, level, tempo, key and EQ below](doc/screenshot/player.png)

![The DJ player: two decks with their tempo, key and waveforms, a mixer
strip of gain, a drawn EQ and a filter between them, a crossfader, and the music
browser listing each tune's BPM, key and catchiness](doc/screenshot/dj.png)

The DJ player's decks can be laid out as snurra lays them out, as
Traktor's or Serato DJ's, with the mixer at the side, compact for a
small screen, for a phone, or however you draw them in Qt Designer: the built-in
layouts are plain `.ui` files in `layout/`, each part of the view an
empty widget named after it. Each deck and the master has a DJ mixer's
effects and a remix unit's scenes, rolls, releases and drum pads, on all
of the sound or its lows, mids or highs alone. Auto DJ plays the
listed tunes by itself, mixing each into the next; a deck set to
**continuous** goes on into the next track of a mix, or the next file, and
from a folder into the one after it, with no gap and no silence between them.
A file dropped on a deck that plays is switched to on the beat, in its tempo.
**sync** plays a deck in time with the other -- a right-click chooses the
tempo or the beat alone, or that it holds until pressed again, whatever the
other's tempo does -- and **tone** brings its bass, middle and treble to
the other's balance. **PHONES** lets you hear a deck in headphones before the
room does: on a second output, or with a splitter cable on one side of the only
one a phone has, the mix on the other. Space pauses all of it and plays it again. Behind each channel's
EQ a spectrum shows what the EQ is doing. One button records all it sends
out as you play it, another sends it to an Icecast server for others to hear;
a set laid out in a window is saved as a file that
opens as it was, or rendered to a file
faster than it plays.

Followers play along with the deck you hear most, in its tempo and its
chords -- read from the track's own stems where it has them: a **bass**,
**drums**, a **synth pad**, a **guitar** and an **organ**, in a rack you
add to, as many of each as you like, each playing a line of its own. You
set what each should do rather than its notes: how closely it follows
the chords, how busy it is, whether it sits on the beat or between, how
much of a pattern it keeps, whether it plays over the track or answers
where it is quiet. The drums also play a bar you write, step by step or by
striking their pads in time. Each has its instruments or styles to start from: an
808 or a slap bass, a boom bap kit, disco's muted guitar scratch, house's
organ stabs. And a **voice**: write some words, and it says or sings them in
time and to the chords, as a robot, a vocoder, a giant, a whisper, a man, a
woman, a child or a choir. Their levels pull out on long faders beside the mixer's, and
"dynamics" makes one as loud as the music is: quiet in a break, back with
the drop. FILL has all of them play one fill together into the next bar,
when you press it or every so many bars. They know what part of the track
comes next: in full in a chorus or a drop, held back in a verse, thin in a
breakdown, with a fill into each, until you let PARTS up. Each shows what it
hears and what it is about to play, three bars ahead, and keeps time with a
band as well as with a machine.

INPUT takes sound in: a microphone, a line input, a phone's own
microphone, or whatever the other programs on the computer play. It is
listened to without being heard, unless you press HEAR: its beat and key
are found, it can be rated, the followers play along with it, and SYNC
DECKS keeps every deck that plays on its beat. A tune of your own that you
have scanned is named as it comes in, and how far into it, through a room's
noise or at a DJ's tempo; nothing is asked of anybody, and the night's are
kept as a playlist, "Heard" and the date, with their times. Heard, it has its
level, EQ, echo and a talkover that takes the music down while you speak.

The browser fills in tempo and key at a glance for what you are looking
at, and "Scan" hears a whole list in full -- beats, key, cues, how catchy
it is and the year it sounds like -- which can be written out as
rekordbox's XML for other programs. A DJ set without a tracklist can be
listened through for the tunes you have scanned (a right-click, "Find my
tunes in it"): those found become its tracklist, and it opens into them.
A tune moved or renamed keeps its cues, marks and places in playlists.
"From a list of songs" (under Playlists) reads what Shazam exports, a
playlist from elsewhere or a text of "Artist - Title" lines, shows which
of them you have, by name, and makes a playlist of those. The line being sung is shown over the
decks, from a lyrics file beside the track or made by Whisper, where it is
installed, as the track is loaded. The Lyrics button fetches them from
LRCLIB.net instead, which is told the artist and the title; nothing is
asked of it until you press. Once a track has its stems its lyrics are
checked against the singing: moved into time where they are off, and not
shown where they are another song's.

A track that comes onto a deck has its cues found and named by how it is
made -- verse, chorus and bridge in a song, drop and breakdown in a club
track, its own pattern of parts in anything else -- until you change one,
and then they are yours. RATE gives what goes out a number as you play, by the same measure
the browser gives each tune.

With [Demucs](https://github.com/adefossez/demucs) installed, a track is
separated into drums, bass, vocals and the rest, each on or off on a
deck. With [Whisper](https://github.com/openai/whisper) as well, snurra
writes its lyrics down, every word timed, as an LRC file, and SCREEN
opens a window for the dancefloor's projector: the film of the deck
heard most, or a picture moving with its sound, and over it the line
being sung. The browser lists each tune's tempo, key and how catchy it
measures -- by what a listening study found makes a song's hook
recognised, and by whether its bass, middle or treble is out of balance --
and a deck jumps to the hook. A muddy, boomy or harsh tune's EQ can be set
to mend it, once or for each tune as it is loaded (the EQ's menu).

It is also a library. Programs that need to play something -- a terminal
showing a file on an SSH host, a file-sharing tool playing what is still
arriving -- link snurra rather than handing the file to another program.
A program includes one header, `snurra/embed.h`, which only ever grows,
and hands snurra its bytes. Its player reads from a byte source that
may not be complete yet: where the bytes stop it holds, silent, and
goes on from the very next sample when they come; a seek into what has not arrived waits there and tells
the transport what to fetch first. That is the part every network-fed
player gets wrong.

And it keeps time to the sample, because mixing is the point: a seek
lands on the frame playing straight through would reach, whatever the
codec; two windows snapped together hand their sound across in a
crossfade with no gap and no doubling; and tiles side by side play as
one mix, each starting on the exact frame the last one's overlap
begins.

How it differs from its neighbours:

- **mplayer, mpv, ffplay** play a file or a URL; snurra plays from a
  source the embedding program supplies, read at an offset, so a file on
  an SSH connection or a peer-to-peer swarm plays without a server or a
  temporary copy.
- **VLC** embeds, but brings its whole stack; snurra is a Qt Widgets
  library sized for embedding in small programs, Android included.
- **Mixxx** is a DJ program of fixed decks in one big window; snurra's
  decks are the tiles themselves, as many as are open, each a file you
  can see, with the same tools -- tempo, key lock, beat-sized jumps,
  levels -- and the player stays small when you only want to listen.
- **Mixing** -- more than one stream and their levels -- is part of the
  player, not a separate DAW.

`project.md` holds the plan and the state.

## Building

Needs Qt 6 (Widgets, Network), FFmpeg's libraries and, on Linux, ALSA --
on Debian `qt6-base-dev libavformat-dev libavcodec-dev libswresample-dev
libasound2-dev libxcb1-dev`. With TagLib (`libtag-dev`) what snurra knows
of a tune can be kept in the tune's own tags.

    make            # the player, in build/
    fmake

    make test       # every suite: timing, codecs, the deck, video, beats (some need ffmpeg)

    make install    # under /usr/local, or PREFIX
    make deb        # a Debian package, in build/deb

    make screenshots  # the pictures above, from the current build
    make style      # the style gate

Parts can be left out (`Kconfig` lists them): a file saying
`# CONFIG_SNURRA_FOLLOWERS is not set`, given as `SNURRA_CONFIG`, builds
without the followers -- `make SNURRA_CONFIG=mine.config BUILD_DIR=build-mine`,
or set before `include(snurra.pri)` or `include snurra.mk` in a program
that takes snurra in. `make check-parts` builds and tests each part left
out in turn.

## Copyright

Copyright (C) 2026 Nabeel Sowan <nabeel@vibes.se>
