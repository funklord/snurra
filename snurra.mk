# snurra for a hand-written Makefile -- the counterpart of snurra.pri.
#
#     SNURRA_DIR = path/to/snurra
#     include $(SNURRA_DIR)/snurra.mk
#
# and then compile $(SNURRA_SRCS), the moc output of $(SNURRA_MOC_HDRS) --
# moc run with $(SNURRA_DEFINES) too, since a part's classes stand behind
# its CONFIG_SNURRA_ define and moc passes over what it does not see --
# and the rcc output of $(SNURRA_QRC) (`rcc --name snurra_layout`: the
# decks' built-in layouts, layout.h; empty without the decks view) with -I$(SNURRA_INCLUDE), $(SNURRA_DEFINES), C++17, Qt Widgets and
# Network, and `pkg-config --cflags --libs $(SNURRA_PKGS)`. Set
# SNURRA_QT_AUDIO=1 before the include for the QAudioSink output, which
# brings Qt Multimedia (Qt6Multimedia among the packages).
#
# The lists are derived from the tree rather than written out, so a file
# snurra adds reaches every consumer without an edit there: the sources are
# every src/*.cpp but the player's main.cpp, and the headers moc must see
# are the ones that declare Q_OBJECT. `make check-mk` in this tree builds
# the player from these lists alone and runs the handover tests against
# it, which is what keeps them honest.

SNURRA_DIR ?= snurra

SNURRA_INCLUDE  := $(SNURRA_DIR)/include
# Not main.cpp (the player's, not the library's), nor output_qt.cpp (opt-in,
# below), nor output_aaudio.cpp and capture_aaudio.cpp (Android's, which
# builds through qmake).
SNURRA_SRCS     := $(filter-out $(SNURRA_DIR)/src/main.cpp $(SNURRA_DIR)/src/output_qt.cpp $(SNURRA_DIR)/src/output_aaudio.cpp $(SNURRA_DIR)/src/capture_aaudio.cpp,$(wildcard $(SNURRA_DIR)/src/*.cpp))
SNURRA_HDRS     := $(wildcard $(SNURRA_INCLUDE)/snurra/*.h)
SNURRA_QRC      := $(SNURRA_DIR)/layout/layout.qrc
SNURRA_QRC_DEPS := $(wildcard $(SNURRA_DIR)/layout/*.ui)
SNURRA_PKGS     := libavformat libavcodec libswresample libavutil alsa xcb Qt6DBus
SNURRA_DEFINES  := -DSNURRA_ALSA=1 -DSNURRA_XCB=1 -DSNURRA_DBUS=1
# The store (store.h): SQLite through Qt, where Qt has it; else nothing kept.
ifneq ($(shell pkg-config --exists Qt6Sql && echo yes),)
SNURRA_PKGS     += Qt6Sql
SNURRA_DEFINES  += -DSNURRA_STORE=1
endif
# What is known of a tune written in its own tags (notes.h).
ifneq ($(shell pkg-config --exists taglib && echo yes),)
SNURRA_PKGS     += taglib
SNURRA_DEFINES  += -DSNURRA_TAGLIB=1
endif
ifeq ($(SNURRA_QT_AUDIO),1)
SNURRA_SRCS     += $(SNURRA_DIR)/src/output_qt.cpp
SNURRA_PKGS     += Qt6Multimedia
SNURRA_DEFINES  += -DSNURRA_QT_AUDIO=1
endif

# /dev/null so that grep, given no headers, reads nothing rather than stdin.
SNURRA_MOC_HDRS := $(shell grep -l '\bQ_OBJECT\b' $(SNURRA_HDRS) /dev/null)

# The parts built (Kconfig; snurra.pri reads them the same way): every one,
# unless SNURRA_CONFIG, set before the include, names a configuration
# saying `CONFIG_SNURRA_X=n` or `# CONFIG_SNURRA_X is not set`. A part out
# leaves its files out of the lists above; one in is -DCONFIG_SNURRA_X=1.
# Each part's files are named here as in snurra.pri: a part added to
# Kconfig is added to both.
SNURRA_PARTS := FOLLOWERS DJ FX STEMS EQ_LINE LYRICS LRCLIB KNOWN VIDEO_GL VIDEO_HWDEC SWSCALE BROADCAST
SNURRA_PART_FILES_FOLLOWERS := bass_follower drum_follower chord_follower guitar_follower organ_follower follower arrange fill bass_panel drum_panel chord_panel guitar_panel organ_panel follower_panel follower_view follower_rack follower_drawer
SNURRA_PART_FILES_DJ        := dj deck_head layout touch_pad tone rating traktor_s4
SNURRA_PART_FILES_FX        := fx drum_sounds fx_panel sound_fx sound_fx_panel
SNURRA_PART_FILES_STEMS     := separate stem_sum stems_cache stems_upkeep
SNURRA_PART_FILES_EQ_LINE   := spectrum
SNURRA_PART_FILES_LYRICS    := lyrics_maker lyric_strip screen
SNURRA_PART_FILES_LRCLIB    := lrclib
SNURRA_PART_FILES_KNOWN     := known_tunes
SNURRA_PART_FILES_VIDEO_GL  := video_gl
SNURRA_PART_FILES_BROADCAST := broadcast broadcast_button
ifneq ($(SNURRA_CONFIG),)
ifeq ($(wildcard $(SNURRA_CONFIG)),)
$(error snurra: no configuration at $(SNURRA_CONFIG))
endif
SNURRA_NAMED := $(shell sed -n 's/^.*CONFIG_SNURRA_\([A-Z0-9_]*\).*$$/\1/p' $(SNURRA_CONFIG))
ifneq ($(filter-out $(SNURRA_PARTS),$(SNURRA_NAMED)),)
$(error snurra: $(SNURRA_CONFIG) names CONFIG_SNURRA_$(firstword $(filter-out $(SNURRA_PARTS),$(SNURRA_NAMED))), which is no part of snurra (Kconfig))
endif
SNURRA_OFF := $(shell sed -n -e 's/^CONFIG_SNURRA_\([A-Z0-9_]*\)=n$$/\1/p' -e 's/^\# CONFIG_SNURRA_\([A-Z0-9_]*\) is not set$$/\1/p' $(SNURRA_CONFIG))
endif
SNURRA_IN       := $(filter-out $(SNURRA_OFF),$(SNURRA_PARTS))
# What a part needs (Kconfig's `depends on`): refused without it.
ifneq ($(filter DJ,$(SNURRA_IN)),)
ifeq ($(filter FX,$(SNURRA_IN)),)
$(error snurra: CONFIG_SNURRA_DJ needs CONFIG_SNURRA_FX (Kconfig))
endif
endif
# A part added later, which a consumer's configuration does not name, is
# out where what it needs is out, as Kconfig's `depends on` makes it.
ifneq ($(filter-out $(SNURRA_IN),DJ STEMS),)
SNURRA_OFF      += LYRICS
SNURRA_IN       := $(filter-out LYRICS,$(SNURRA_IN))
endif
ifeq ($(filter LYRICS,$(SNURRA_IN)),)
SNURRA_OFF      += LRCLIB
SNURRA_IN       := $(filter-out LRCLIB,$(SNURRA_IN))
endif
ifeq ($(filter DJ,$(SNURRA_IN)),)
SNURRA_OFF      += KNOWN
SNURRA_IN       := $(filter-out KNOWN,$(SNURRA_IN))
SNURRA_OFF      += BROADCAST
SNURRA_IN       := $(filter-out BROADCAST,$(SNURRA_IN))
endif
# Drawing on the graphics card needs Qt's OpenGL widgets, and is left out
# where Qt has none; libswscale is linked where the system has it.
ifneq ($(filter VIDEO_GL,$(SNURRA_IN)),)
ifneq ($(shell pkg-config --exists Qt6OpenGLWidgets && echo yes),)
SNURRA_PKGS     += Qt6OpenGL Qt6OpenGLWidgets
SNURRA_DEFINES  += -DSNURRA_GL=1
else
SNURRA_OFF      += VIDEO_GL
SNURRA_IN       := $(filter-out VIDEO_GL,$(SNURRA_IN))
endif
endif
ifneq ($(filter SWSCALE,$(SNURRA_IN)),)
ifneq ($(shell pkg-config --exists libswscale && echo yes),)
SNURRA_PKGS     += libswscale
SNURRA_DEFINES  += -DSNURRA_SWSCALE=1
endif
endif
SNURRA_DEFINES  += $(foreach p,$(SNURRA_IN),-DCONFIG_SNURRA_$(p)=1)
SNURRA_LEFT_OUT := $(foreach p,$(SNURRA_OFF),$(SNURRA_PART_FILES_$(p)))
SNURRA_SRCS     := $(filter-out $(SNURRA_LEFT_OUT:%=$(SNURRA_DIR)/src/%.cpp),$(SNURRA_SRCS))
SNURRA_MOC_HDRS := $(filter-out $(SNURRA_LEFT_OUT:%=$(SNURRA_INCLUDE)/snurra/%.h),$(SNURRA_MOC_HDRS))
# The layouts are the decks view's: without it, nothing for rcc.
ifeq ($(filter DJ,$(SNURRA_IN)),)
SNURRA_QRC      :=
SNURRA_QRC_DEPS :=
endif
