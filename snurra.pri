# snurra for a qmake consumer: include(path/to/snurra/snurra.pri) and the
# player's library -- engine, decks, sources, outputs, the tile -- is
# compiled into the application, moc included (project.md sec 2).
#
# Compiled in rather than linked, as softkeys is: a consumer builds it with
# its own flags and its own Qt anyway, and qmake runs moc on the headers
# listed here without a second project to keep in step. Headers are
# included as "snurra/deck.h", so none of snurra's names (wire.h, clock.h)
# can be taken for a consumer's own.
#
# A consumer that plays from its own transport implements snurra_bytes
# (snurra/source.h) and hands a deck its bytes.

SNURRA_ROOT = $$PWD

# The parts built (Kconfig, the holder 2026-12-14: "all features should
# be gated by CONFIG_ options like HAL9001"). Every one is in unless the
# configuration named by SNURRA_CONFIG -- set before this include --
# says otherwise, in Kconfig's .config form: `CONFIG_SNURRA_X=n` or
# `# CONFIG_SNURRA_X is not set`; a line naming a part there is not is
# refused, so a misspelt one is not quietly ignored. Each part in is
# CONFIG_SNURRA_X=1 to the code and its files to the build; one out
# compiles none of them, and a part that needs another refuses to be in
# without it. Read here, so a consumer needs nothing but qmake.
SNURRA_PARTS = FOLLOWERS DJ FX STEMS EQ_LINE LYRICS LRCLIB KNOWN VIDEO_GL VIDEO_HWDEC SWSCALE BROADCAST
SNURRA_CONFIG_LINES =
!isEmpty(SNURRA_CONFIG) {
    !exists($$SNURRA_CONFIG): error("snurra: no configuration at $$SNURRA_CONFIG")
    SNURRA_CONFIG_LINES = $$cat($$SNURRA_CONFIG, lines)
    QMAKE_INTERNAL_INCLUDED_FILES += $$SNURRA_CONFIG
}
for (line, SNURRA_CONFIG_LINES) {
    contains(line, ".*CONFIG_SNURRA_.*") {
        named = $$replace(line, "^.*CONFIG_SNURRA_([A-Z0-9_]+).*$", "\\1")
        !contains(SNURRA_PARTS, $$named): error("snurra: $$SNURRA_CONFIG names CONFIG_SNURRA_$$named, which is no part of snurra (Kconfig)")
    }
}
SNURRA_IN =
for (part, SNURRA_PARTS) {
    !contains(SNURRA_CONFIG_LINES, "CONFIG_SNURRA_$${part}=n"):!contains(SNURRA_CONFIG_LINES, "$${LITERAL_HASH} CONFIG_SNURRA_$${part} is not set") {
        SNURRA_IN += $$part
        DEFINES += CONFIG_SNURRA_$${part}=1
    }
}

QT += widgets network
# The store (store.h): SQLite through Qt, where Qt has it; else nothing kept.
qtHaveModule(sql) {
    QT += sql
    DEFINES += SNURRA_STORE=1
}
CONFIG += c++17 link_pkgconfig
INCLUDEPATH += $$SNURRA_ROOT/include

# Decoding: FFmpeg's libraries (project.md sec 3, 3a). On Android, the
# ones Qt's kit ships for its own multimedia -- FFmpeg 7.1, without
# headers -- compiled against 7.1's headers from SNURRA_FFMPEG_INCLUDE,
# which snurra's Makefile stages for its own Android build.
android {
    isEmpty(SNURRA_FFMPEG_INCLUDE): error("snurra: set SNURRA_FFMPEG_INCLUDE to FFmpeg 7.1's headers")
    INCLUDEPATH += $$SNURRA_FFMPEG_INCLUDE
    LIBS += -L$$[QT_INSTALL_LIBS] -lavformat -lavcodec -lswresample -lavutil
    # libswscale, which the kit ships too (CONFIG_SNURRA_SWSCALE), where its
    # headers were staged beside the others.
    contains(SNURRA_IN, SWSCALE):exists($$SNURRA_FFMPEG_INCLUDE/libswscale/swscale.h) {
        LIBS += -lswscale
        DEFINES += SNURRA_SWSCALE=1
    }
    # Output: AAudio, Android's own (API 26, the floor here).
    SOURCES += $$SNURRA_ROOT/src/output_aaudio.cpp $$SNURRA_ROOT/src/capture_aaudio.cpp
    LIBS += -laaudio
    DEFINES += SNURRA_AAUDIO=1
    # Tracker modules, through libopenmpt, which the kit's FFmpeg lacks:
    # where the host builds it (snurra's Makefile does), and not otherwise.
    !isEmpty(SNURRA_OPENMPT_INCLUDE) {
        isEmpty(SNURRA_OPENMPT_LIB): error("snurra: SNURRA_OPENMPT_INCLUDE without SNURRA_OPENMPT_LIB")
        DEFINES += SNURRA_OPENMPT=1
        INCLUDEPATH += $$SNURRA_OPENMPT_INCLUDE
        LIBS += $$SNURRA_OPENMPT_LIB
        ANDROID_EXTRA_LIBS += $$SNURRA_OPENMPT_LIB
    }
} else {
    PKGCONFIG += libavformat libavcodec libswresample libavutil
    # Pictures converted and scaled by libswscale, where the system has it:
    # about half the processor time of snurra's own conversion for a 4K
    # film shown at 2560 on the ml350 (16 against 58 ms a frame, measured
    # 2026-12-22), and smoothed. Where it is missing snurra's own
    # conversion is kept.
    # CONFIG_SNURRA_SWSCALE (Kconfig) leaves it out.
    contains(SNURRA_IN, SWSCALE):packagesExist(libswscale) {
        PKGCONFIG += libswscale
        DEFINES += SNURRA_SWSCALE=1
    }
    # What is known of a tune written in its own tags (notes.h): TagLib,
    # where the system has it (Debian's libtag-dev); else never offered.
    packagesExist(taglib) {
        PKGCONFIG += taglib
        DEFINES += SNURRA_TAGLIB=1
    }
}
# A film drawn on the graphics card (video_gl.h, CONFIG_SNURRA_VIDEO_GL),
# where Qt has OpenGL widgets: its planes uploaded, the colour, the
# scaling and the decks' mix a shader's.
contains(SNURRA_IN, VIDEO_GL):qtHaveModule(openglwidgets) {
    QT += openglwidgets
    DEFINES += SNURRA_GL=1
    SOURCES += $$SNURRA_ROOT/src/video_gl.cpp
    HEADERS += $$SNURRA_ROOT/include/snurra/video_gl.h
}

SOURCES += \
    $$SNURRA_ROOT/src/beats.cpp \
    $$SNURRA_ROOT/src/beat_map.cpp \
    $$SNURRA_ROOT/src/ear.cpp \
    $$SNURRA_ROOT/src/sections.cpp \
    $$SNURRA_ROOT/src/structure.cpp \
    $$SNURRA_ROOT/src/bytes_input.cpp \
    $$SNURRA_ROOT/src/deck.cpp \
    $$SNURRA_ROOT/src/embed.cpp \
    $$SNURRA_ROOT/src/engine.cpp \
    $$SNURRA_ROOT/src/capture.cpp \
    $$SNURRA_ROOT/src/live_input.cpp \
    $$SNURRA_ROOT/src/headroom.cpp \
    $$SNURRA_ROOT/src/meter.cpp \
    $$SNURRA_ROOT/src/discogs.cpp \
    $$SNURRA_ROOT/src/genre.cpp \
    $$SNURRA_ROOT/src/balance.cpp \
    $$SNURRA_ROOT/src/key_net.cpp \
    $$SNURRA_ROOT/src/energy.cpp \
    $$SNURRA_ROOT/src/headroom_dialog.cpp \
    $$SNURRA_ROOT/src/fingerprint.cpp \
    $$SNURRA_ROOT/src/names.cpp \
    $$SNURRA_ROOT/src/library.cpp \
    $$SNURRA_ROOT/src/marker.cpp \
    $$SNURRA_ROOT/src/marks.cpp \
    $$SNURRA_ROOT/src/node.cpp \
    $$SNURRA_ROOT/src/output.cpp \
    $$SNURRA_ROOT/src/peaks.cpp \
    $$SNURRA_ROOT/src/render.cpp \
    $$SNURRA_ROOT/src/set_file.cpp \
    $$SNURRA_ROOT/src/ride.cpp \
    $$SNURRA_ROOT/src/deck_waves.cpp \
    $$SNURRA_ROOT/src/wave_style.cpp \
    $$SNURRA_ROOT/src/mixer.cpp \
    $$SNURRA_ROOT/src/eq_knobs.cpp \
    $$SNURRA_ROOT/src/controls.cpp \
    $$SNURRA_ROOT/src/source.cpp \
    $$SNURRA_ROOT/src/name_order.cpp \
    $$SNURRA_ROOT/src/song_match.cpp \
    $$SNURRA_ROOT/src/song_list.cpp \
    $$SNURRA_ROOT/src/sound_ends.cpp \
    $$SNURRA_ROOT/src/store.cpp \
    $$SNURRA_ROOT/src/moved.cpp \
    $$SNURRA_ROOT/src/beside.cpp \
    $$SNURRA_ROOT/src/notes.cpp \
    $$SNURRA_ROOT/src/sexpr.cpp \
    $$SNURRA_ROOT/src/stretch.cpp \
    $$SNURRA_ROOT/src/subtitles.cpp \
    $$SNURRA_ROOT/src/lyrics.cpp \
    $$SNURRA_ROOT/src/lyric_fit.cpp \
    $$SNURRA_ROOT/src/lyric_hits.cpp \
    $$SNURRA_ROOT/src/hot_cues.cpp \
    $$SNURRA_ROOT/src/in_window.cpp \
    $$SNURRA_ROOT/src/scan.cpp \
    $$SNURRA_ROOT/src/scan_export.cpp \
    $$SNURRA_ROOT/src/scan_steps.cpp \
    $$SNURRA_ROOT/src/scan_badges.cpp \
    $$SNURRA_ROOT/src/scanner.cpp \
    $$SNURRA_ROOT/src/app_state.cpp \
    $$SNURRA_ROOT/src/motion.cpp \
    $$SNURRA_ROOT/src/year.cpp \
    $$SNURRA_ROOT/src/strikes.cpp \
    $$SNURRA_ROOT/src/midi.cpp \
    $$SNURRA_ROOT/src/key_map.cpp \
    $$SNURRA_ROOT/src/palette.cpp \
    $$SNURRA_ROOT/src/timeline.cpp \
    $$SNURRA_ROOT/src/flac_file.cpp \
    $$SNURRA_ROOT/src/recording.cpp \
    $$SNURRA_ROOT/src/record_button.cpp \
    $$SNURRA_ROOT/src/file_dialog.cpp \
    $$SNURRA_ROOT/src/timeline_source.cpp \
    $$SNURRA_ROOT/src/tile.cpp \
    $$SNURRA_ROOT/src/video.cpp \
    $$SNURRA_ROOT/src/wire.cpp


# The decks view (snurra_dj): its decks, heads, layouts, touch pad.
contains(SNURRA_IN, DJ) {
    SOURCES += \
        $$SNURRA_ROOT/src/dj.cpp \
        $$SNURRA_ROOT/src/deck_head.cpp \
        $$SNURRA_ROOT/src/headphones_dialog.cpp \
        $$SNURRA_ROOT/src/layout.cpp \
        $$SNURRA_ROOT/src/input_panel.cpp \
        $$SNURRA_ROOT/src/rating.cpp \
        $$SNURRA_ROOT/src/tone.cpp \
        $$SNURRA_ROOT/src/touch_pad.cpp \
        $$SNURRA_ROOT/src/traktor_s4.cpp
    HEADERS += \
        $$SNURRA_ROOT/include/snurra/traktor_s4.h \
        $$SNURRA_ROOT/include/snurra/deck_head.h \
        $$SNURRA_ROOT/include/snurra/headphones_dialog.h \
        $$SNURRA_ROOT/include/snurra/layout.h \
        $$SNURRA_ROOT/include/snurra/input_panel.h \
        $$SNURRA_ROOT/include/snurra/rating.h \
        $$SNURRA_ROOT/include/snurra/tone.h \
        $$SNURRA_ROOT/include/snurra/touch_pad.h
    RESOURCES += $$SNURRA_ROOT/layout/layout.qrc
}

# What a part needs (Kconfig's `depends on`): refused without it.
contains(SNURRA_IN, DJ):!contains(SNURRA_IN, FX): error("snurra: CONFIG_SNURRA_DJ needs CONFIG_SNURRA_FX (Kconfig)")
# A part added later, which a consumer's configuration does not name, is
# out where what it needs is out, as Kconfig's `depends on` makes it --
# not an error in a build that was fine before it came (BeerSSH: DJ and
# STEMS off, LYRICS unnamed).
contains(SNURRA_IN, LYRICS):!contains(SNURRA_IN, DJ)|!contains(SNURRA_IN, STEMS) {
    SNURRA_IN -= LYRICS
    DEFINES -= CONFIG_SNURRA_LYRICS=1
}
contains(SNURRA_IN, LRCLIB):!contains(SNURRA_IN, LYRICS) {
    SNURRA_IN -= LRCLIB
    DEFINES -= CONFIG_SNURRA_LRCLIB=1
}
contains(SNURRA_IN, KNOWN):!contains(SNURRA_IN, DJ) {
    SNURRA_IN -= KNOWN
    DEFINES -= CONFIG_SNURRA_KNOWN=1
}
contains(SNURRA_IN, BROADCAST):!contains(SNURRA_IN, DJ) {
    SNURRA_IN -= BROADCAST
    DEFINES -= CONFIG_SNURRA_BROADCAST=1
}
# The main output sent to an Icecast server.
contains(SNURRA_IN, BROADCAST) {
    SOURCES += $$SNURRA_ROOT/src/broadcast.cpp $$SNURRA_ROOT/src/broadcast_button.cpp
    HEADERS += $$SNURRA_ROOT/include/snurra/broadcast.h $$SNURRA_ROOT/include/snurra/broadcast_button.h
}
# The person's own tunes known by ear.
contains(SNURRA_IN, KNOWN) {
    SOURCES += $$SNURRA_ROOT/src/known_tunes.cpp
    HEADERS += $$SNURRA_ROOT/include/snurra/known_tunes.h
}

# The effects (sec 3f): the decks' and the master's units, their panel,
# the drum pads' sounds, the sound effects played by hand.
contains(SNURRA_IN, FX) {
    SOURCES += \
        $$SNURRA_ROOT/src/fx.cpp \
        $$SNURRA_ROOT/src/drum_sounds.cpp \
        $$SNURRA_ROOT/src/fx_panel.cpp \
        $$SNURRA_ROOT/src/sound_fx.cpp \
        $$SNURRA_ROOT/src/sound_fx_panel.cpp
    HEADERS += \
        $$SNURRA_ROOT/include/snurra/drum_sounds.h \
        $$SNURRA_ROOT/include/snurra/fx_panel.h \
        $$SNURRA_ROOT/include/snurra/sound_fx.h \
        $$SNURRA_ROOT/include/snurra/sound_fx_panel.h
}

# Stems (sec 3e): a track's drums, bass, other and vocals, made by Demucs
# or read from a stem file, each heard or not on a deck.
contains(SNURRA_IN, STEMS) {
    SOURCES += $$SNURRA_ROOT/src/separate.cpp $$SNURRA_ROOT/src/stem_sum.cpp $$SNURRA_ROOT/src/stems_cache.cpp $$SNURRA_ROOT/src/stems_upkeep.cpp
    HEADERS += $$SNURRA_ROOT/include/snurra/separate.h $$SNURRA_ROOT/include/snurra/stem_sum.h $$SNURRA_ROOT/include/snurra/stems_cache.h $$SNURRA_ROOT/include/snurra/stems_upkeep.h
}

# Lyrics (sec 3h): made by Whisper from the vocal stem; the dancefloor's screen.
contains(SNURRA_IN, LYRICS) {
    SOURCES += $$SNURRA_ROOT/src/lyric_strip.cpp $$SNURRA_ROOT/src/lyrics_maker.cpp $$SNURRA_ROOT/src/screen.cpp
    HEADERS += $$SNURRA_ROOT/include/snurra/lyric_strip.h $$SNURRA_ROOT/include/snurra/lyrics_maker.h $$SNURRA_ROOT/include/snurra/screen.h
}

# Lyrics fetched from LRCLIB.net at a press: the one part that asks a
# server of somebody else's, for a host that allows none to leave out.
contains(SNURRA_IN, LRCLIB) {
    SOURCES += $$SNURRA_ROOT/src/lrclib.cpp
    HEADERS += $$SNURRA_ROOT/include/snurra/lrclib.h
}

# The drawn EQ and the spectrum behind the EQ (sec 3f): without them a
# tile's EQ is its knobs (eq_knobs.h). The line itself is a header.
contains(SNURRA_IN, EQ_LINE) {
    SOURCES += $$SNURRA_ROOT/src/spectrum.cpp
    HEADERS += $$SNURRA_ROOT/include/snurra/spectrum.h
}

# The followers (sec 3g): a bass, drums and chords played with the track heard most.
contains(SNURRA_IN, FOLLOWERS) {
    SOURCES += \
        $$SNURRA_ROOT/src/bass_follower.cpp \
        $$SNURRA_ROOT/src/drum_follower.cpp \
        $$SNURRA_ROOT/src/chord_follower.cpp \
        $$SNURRA_ROOT/src/guitar_follower.cpp \
        $$SNURRA_ROOT/src/organ_follower.cpp \
        $$SNURRA_ROOT/src/speech.cpp \
        $$SNURRA_ROOT/src/voice_synth.cpp \
        $$SNURRA_ROOT/src/voice_follower.cpp \
        $$SNURRA_ROOT/src/voice_person.cpp \
        $$SNURRA_ROOT/src/voice_panel.cpp \
        $$SNURRA_ROOT/src/follower.cpp \
        $$SNURRA_ROOT/src/arrange.cpp \
        $$SNURRA_ROOT/src/fill.cpp \
        $$SNURRA_ROOT/src/bass_panel.cpp \
        $$SNURRA_ROOT/src/drum_panel.cpp \
        $$SNURRA_ROOT/src/drum_steps.cpp \
        $$SNURRA_ROOT/src/chord_panel.cpp \
        $$SNURRA_ROOT/src/guitar_panel.cpp \
        $$SNURRA_ROOT/src/organ_panel.cpp \
        $$SNURRA_ROOT/src/follower_panel.cpp \
        $$SNURRA_ROOT/src/follower_view.cpp \
        $$SNURRA_ROOT/src/follower_rack.cpp \
        $$SNURRA_ROOT/src/follower_drawer.cpp \
        $$SNURRA_ROOT/src/follower_overview.cpp
    HEADERS += \
        $$SNURRA_ROOT/include/snurra/bass_follower.h \
        $$SNURRA_ROOT/include/snurra/drum_follower.h \
        $$SNURRA_ROOT/include/snurra/drum_steps.h \
        $$SNURRA_ROOT/include/snurra/chord_follower.h \
        $$SNURRA_ROOT/include/snurra/guitar_follower.h \
        $$SNURRA_ROOT/include/snurra/organ_follower.h \
        $$SNURRA_ROOT/include/snurra/speech.h \
        $$SNURRA_ROOT/include/snurra/voice_synth.h \
        $$SNURRA_ROOT/include/snurra/voice_follower.h \
        $$SNURRA_ROOT/include/snurra/voice_person.h \
        $$SNURRA_ROOT/include/snurra/voice_panel.h \
        $$SNURRA_ROOT/include/snurra/follower.h \
        $$SNURRA_ROOT/include/snurra/bass_panel.h \
        $$SNURRA_ROOT/include/snurra/drum_panel.h \
        $$SNURRA_ROOT/include/snurra/chord_panel.h \
        $$SNURRA_ROOT/include/snurra/guitar_panel.h \
        $$SNURRA_ROOT/include/snurra/organ_panel.h \
        $$SNURRA_ROOT/include/snurra/follower_panel.h \
        $$SNURRA_ROOT/include/snurra/follower_view.h \
        $$SNURRA_ROOT/include/snurra/follower_rack.h \
        $$SNURRA_ROOT/include/snurra/follower_drawer.h \
        $$SNURRA_ROOT/include/snurra/follower_overview.h
}

HEADERS += \
    $$SNURRA_ROOT/include/snurra/scanner.h \
    $$SNURRA_ROOT/include/snurra/scan_badges.h \
    $$SNURRA_ROOT/include/snurra/app_state.h \
    $$SNURRA_ROOT/include/snurra/motion.h \
    $$SNURRA_ROOT/include/snurra/beats.h \
    $$SNURRA_ROOT/include/snurra/sections.h \
    $$SNURRA_ROOT/include/snurra/bytes_input.h \
    $$SNURRA_ROOT/include/snurra/clock.h \
    $$SNURRA_ROOT/include/snurra/deck.h \
    $$SNURRA_ROOT/include/snurra/eq.h \
    $$SNURRA_ROOT/include/snurra/eq_line.h \
    $$SNURRA_ROOT/include/snurra/fingerprint.h \
    $$SNURRA_ROOT/include/snurra/names.h \
    $$SNURRA_ROOT/include/snurra/embed.h \
    $$SNURRA_ROOT/include/snurra/engine.h \
    $$SNURRA_ROOT/include/snurra/capture.h \
    $$SNURRA_ROOT/include/snurra/live_input.h \
    $$SNURRA_ROOT/include/snurra/headroom.h \
    $$SNURRA_ROOT/include/snurra/meter.h \
    $$SNURRA_ROOT/include/snurra/discogs.h \
    $$SNURRA_ROOT/include/snurra/genre.h \
    $$SNURRA_ROOT/include/snurra/balance.h \
    $$SNURRA_ROOT/include/snurra/key_net.h \
    $$SNURRA_ROOT/include/snurra/energy.h \
    $$SNURRA_ROOT/include/snurra/headroom_dialog.h \
    $$SNURRA_ROOT/include/snurra/library.h \
    $$SNURRA_ROOT/include/snurra/marker.h \
    $$SNURRA_ROOT/include/snurra/marks.h \
    $$SNURRA_ROOT/include/snurra/node.h \
    $$SNURRA_ROOT/include/snurra/output.h \
    $$SNURRA_ROOT/include/snurra/own_sound.h \
    $$SNURRA_ROOT/include/snurra/peaks.h \
    $$SNURRA_ROOT/include/snurra/render.h \
    $$SNURRA_ROOT/include/snurra/ride.h \
    $$SNURRA_ROOT/include/snurra/deck_waves.h \
    $$SNURRA_ROOT/include/snurra/wave_style.h \
    $$SNURRA_ROOT/include/snurra/fx.h \
    $$SNURRA_ROOT/include/snurra/mixer.h \
    $$SNURRA_ROOT/include/snurra/eq_knobs.h \
    $$SNURRA_ROOT/include/snurra/controls.h \
    $$SNURRA_ROOT/include/snurra/source.h \
    $$SNURRA_ROOT/include/snurra/name_order.h \
    $$SNURRA_ROOT/include/snurra/song_match.h \
    $$SNURRA_ROOT/include/snurra/song_list.h \
    $$SNURRA_ROOT/include/snurra/sound_ends.h \
    $$SNURRA_ROOT/include/snurra/spsc.h \
    $$SNURRA_ROOT/include/snurra/stretch.h \
    $$SNURRA_ROOT/include/snurra/subtitles.h \
    $$SNURRA_ROOT/include/snurra/lyrics.h \
    $$SNURRA_ROOT/include/snurra/midi.h \
    $$SNURRA_ROOT/include/snurra/key_map.h \
    $$SNURRA_ROOT/include/snurra/palette.h \
    $$SNURRA_ROOT/include/snurra/flac_file.h \
    $$SNURRA_ROOT/include/snurra/recording.h \
    $$SNURRA_ROOT/include/snurra/record_button.h \
    $$SNURRA_ROOT/include/snurra/file_dialog.h \
    $$SNURRA_ROOT/include/snurra/timeline.h \
    $$SNURRA_ROOT/include/snurra/tile.h \
    $$SNURRA_ROOT/include/snurra/tile_state.h \
    $$SNURRA_ROOT/include/snurra/video.h \
    $$SNURRA_ROOT/include/snurra/wire.h

# Outputs: ALSA on Linux, AAudio on Android (above); QAudioSink wherever
# Qt Multimedia is. Leaving it out on Android saves nothing: the kit's
# FFmpeg links Qt's FFmpeg stub, which links Qt Multimedia, which brings
# Qt Quick, QML and PDF -- 27 MB of an 80 MB APK, measured 2026-11-12
# (project.md sec 3).
linux:!android {
    # The portal's idle inhibit, where there is no X server to reset (a
    # film on Wayland, tile.cpp). QtGui already links Qt DBus on a Linux
    # desktop, so this adds no library there.
    qtHaveModule(dbus) {
        QT += dbus
        DEFINES += SNURRA_DBUS=1
    }
    SOURCES += $$SNURRA_ROOT/src/output_alsa.cpp $$SNURRA_ROOT/src/capture_alsa.cpp $$SNURRA_ROOT/src/capture_system.cpp
    PKGCONFIG += alsa
    DEFINES += SNURRA_ALSA=1
    # Whether an X11 window may be other than a rectangle: a compositor's
    # selection, asked of the X server (the normal look, project.md 3b).
    PKGCONFIG += xcb
    DEFINES += SNURRA_XCB=1
}
qtHaveModule(multimedia) {
    QT += multimedia
    SOURCES += $$SNURRA_ROOT/src/output_qt.cpp
    DEFINES += SNURRA_QT_AUDIO=1
}
