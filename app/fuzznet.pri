# fuzznet's typed client calls (fuzznet's local/rpc.h), for the player
# alone: the estate's catalogue in the library (project.md sec 3b). The
# library itself -- snurra.pri, snurra.mk, what other projects link --
# knows nothing of fuzznet (sec 1), so this is included by snurra.pro and
# the tests, never by snurra.pri.
#
# fuzznet is vendored at the commit the gitlink names (a submodule, shallow),
# fetched by the Makefile before qmake runs. The calls, the format beneath
# them and its changes are fuzznet's; snurra speaks no verb itself.
# Measured 2026-11-14: these sources, sections collected, are some 20 KB.
# This tree's submodule, or a consumer's one copy at its root, given on
# qmake's command line (FUZZNET_DIR=...; the Makefile passes it).
isEmpty(FUZZNET_DIR): FUZZNET_DIR = $$PWD/../fuzznet
INCLUDEPATH += $$FUZZNET_DIR $$PWD
# Paths written absolute. Written relative to the build directory, qmake
# looked the headers up for the dependencies against the project's own
# directory, so -I../fuzznet found the sibling checkout at ../../fuzznet:
# estate.o depended on another tree's headers and none of the vendored
# copy's, and the build stopped when the sibling renamed a file
# (2026-11-18).
QMAKE_PROJECT_DEPTH = 0
SOURCES += $$files($$FUZZNET_DIR/local/*.c) \
           $$FUZZNET_DIR/hex/hex.c \
           $$FUZZNET_DIR/constant_time/constant_time.c \
           $$FUZZNET_DIR/wire/status_message.c \
           $$FUZZNET_DIR/wire/generated/situ.c \
           $$FUZZNET_DIR/wire/generated/files_local.c \
           $$FUZZNET_DIR/wire/generated/members_local.c \
           $$FUZZNET_DIR/wire/generated/notes_local.c \
           $$FUZZNET_DIR/wire/generated/identity_local.c \
           $$FUZZNET_DIR/wire/generated/status.c
SOURCES += $$PWD/estate.cpp $$PWD/now_playing.cpp $$PWD/crash_trace.cpp $$PWD/step_back.cpp
HEADERS += $$PWD/estate.h $$PWD/now_playing.h $$PWD/crash_trace.h $$PWD/step_back.h
# The estate as a tree's rows, which no call here asks for and whose object
# would be this directory's estate.o.
SOURCES -= $$FUZZNET_DIR/local/estate.c
# A node of its own, and the page to join it to the others (project.md
# #estate-on-a-phone): the phone's, and the tests', which run it here.
android|contains(TARGET, snurra-tests) {
	SOURCES += $$PWD/estate_node.cpp $$PWD/estate_page.cpp
	HEADERS += $$PWD/estate_node.h $$PWD/estate_page.h
}
android {
	SOURCES += $$PWD/opened.cpp $$PWD/storage_access.cpp $$PWD/listening.cpp $$PWD/hang_watch.cpp
	HEADERS += $$PWD/opened.h $$PWD/storage_access.h $$PWD/listening.h $$PWD/hang_watch.h
}
# Sections collected, and not only for size: rpc.c's calls for cards,
# stickers and locations reach fuzznet modules this closure leaves out, so
# a link that kept every function would not link (the tests, 2026-11-14).
QMAKE_LFLAGS += -Wl,--gc-sections
QMAKE_CXXFLAGS += -ffunction-sections -fdata-sections
# Hidden, so a shared library -- the player on a phone -- does not export
# them: an exported function is a root the collection keeps, and rpc.c's
# unused calls then needed modules left out (the Android link, 2026-11-14,
# undefined fzn_sticker_spec_parse and more since dcf0374).
QMAKE_CFLAGS += -std=c11 -ffunction-sections -fdata-sections -fvisibility=hidden
QMAKE_CFLAGS_RELEASE -= -O2
QMAKE_CFLAGS_RELEASE += -Os
