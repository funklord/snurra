# snurra -- the player, one tile per process (project.md sec 3b).
TEMPLATE = app
TARGET = snurra
QT += widgets network
CONFIG += c++17
QMAKE_CXXFLAGS += -ffunction-sections -fdata-sections
# Size, not speed (the aim: tiny). In the release flags, not beside them:
# qmake puts its -O2 after QMAKE_CXXFLAGS, and the last -O wins, so -Os
# there was never in force (2026-11-13).
QMAKE_CXXFLAGS_RELEASE -= -O2
QMAKE_CXXFLAGS_RELEASE += -Os
QMAKE_LFLAGS += -Wl,--gc-sections
include(snurra.pri)
include(app/fuzznet.pri)
# The workspace's shared Qt pieces: the theme (project.md sec 3b), qtkit
# as a submodule, fetched by the Makefile.
# After snurra.pri, which says QT += dbus where there is one, so qtkit
# asks the portal there too.
# This tree's submodule, or a consumer's one copy (QTKIT_DIR=...).
isEmpty(QTKIT_DIR): QTKIT_DIR = $$PWD/qtkit
include($$QTKIT_DIR/qtkit.pri)
SOURCES += src/main.cpp
# The window's icon, compiled in for a snurra not installed (main.cpp).
RESOURCES += packaging/icon.qrc
# The version, from VERSION, the one place it lives: what --version says.
# Written into a header, rewritten only when it moves, rather than given
# as a define: a define on the command line left main.o, and so the
# program, saying 0.1.0 after VERSION said 0.10 (2026-12-11; the
# makefile-hazards skill, *A version qmake was given*). Only main.cpp
# includes it, so only main.cpp is compiled again; and VERSION listed as
# read has qmake's own Makefile run qmake again when it moves.
INCLUDEPATH += $$OUT_PWD
SNURRA_VERSION_TEXT = $$cat($$PWD/VERSION, singleline)
SNURRA_VERSION_LINE = "$${LITERAL_HASH}define SNURRA_VERSION_TEXT \"$$SNURRA_VERSION_TEXT\""
SNURRA_VERSION_OLD = $$cat($$OUT_PWD/version_stamp.h, lines)
!equals(SNURRA_VERSION_OLD, $$SNURRA_VERSION_LINE): write_file($$OUT_PWD/version_stamp.h, SNURRA_VERSION_LINE)
QMAKE_INTERNAL_INCLUDED_FILES += $$PWD/VERSION

android {
	# Qt's own manifest template, changed in one place -- the package, the
	# APP_ID -- so a Qt upgrade can be diffed against the new template.
	ANDROID_PACKAGE_SOURCE_DIR = $$PWD/android
	# An updating build's is a copy with the updater in it (Makefile).
	!isEmpty(SNURRA_PACKAGE_SOURCE): ANDROID_PACKAGE_SOURCE_DIR = $$SNURRA_PACKAGE_SOURCE
	# The phone's music, for the DJ player's browser, asked for at start
	# (main.cpp); declared in android/AndroidManifest.xml.
	QT += core-private
	# From VERSION through the Makefile, which can do the arithmetic; the
	# fallbacks are for a qmake run that does not come through it.
	isEmpty(SNURRA_VERSION_CODE): SNURRA_VERSION_CODE = 1
	isEmpty(SNURRA_VERSION): SNURRA_VERSION = 0
	isEmpty(SNURRA_TARGET_API): SNURRA_TARGET_API = 36
	ANDROID_VERSION_CODE = $$SNURRA_VERSION_CODE
	ANDROID_VERSION_NAME = $$SNURRA_VERSION
	ANDROID_MIN_SDK_VERSION = 26
	ANDROID_TARGET_SDK_VERSION = $$SNURRA_TARGET_API
}
