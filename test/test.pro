# The tests. The library comes in through snurra.pri, as a consumer takes it,
# so the .pri is under test too; the handover tests also start the built
# player and talk to it.
TEMPLATE = app
TARGET = snurra-tests
QT += testlib
CONFIG += c++17 testcase no_testcase_installs
# At -Os, as the player ships (snurra.pro): a suite built at qmake's -O2
# has never run the code people run -- beerssh's rewrap fault passed 860
# tests at -O2. In the release flags, where qmake's -O2 is.
QMAKE_CXXFLAGS_RELEASE -= -O2
QMAKE_CXXFLAGS_RELEASE += -Os
include(../snurra.pri)
include(../app/fuzznet.pri)
# qtkit's sheets, as the program has them: without it the library opens
# windows (in_window.cpp). Its SOURCES are added to, below (qtkit.pri).
isEmpty(QTKIT_DIR): QTKIT_DIR = $$PWD/../qtkit
include($$QTKIT_DIR/qtkit.pri)
SOURCES += main.cpp handover_test.cpp codec_test.cpp deck_test.cpp embed_test_1.cpp embed_test_2.cpp embed_test_3.cpp embed_test_4.cpp embed_test_5.cpp embed_test_6.cpp embed_test_7.cpp embed_test_8.cpp video_test.cpp beats_test.cpp subtitles_test.cpp scan_test.cpp estate_test.cpp headroom_test.cpp input_test.cpp onward_test.cpp bench_test.cpp
HEADERS += embed_test.h test_bytes.h follower_bars.h made_music.h
# A part's own tests only where it is built (Kconfig, snurra.pri).
contains(SNURRA_IN, FOLLOWERS): SOURCES += bass_test.cpp drum_test.cpp chord_test.cpp voice_test.cpp pattern_test.cpp
contains(SNURRA_IN, KNOWN): SOURCES += known_test.cpp
contains(SNURRA_IN, BROADCAST): SOURCES += broadcast_test.cpp
contains(SNURRA_IN, FX): SOURCES += sound_fx_test.cpp
isEmpty(SNURRA_BIN): SNURRA_BIN = $$OUT_PWD/../build/snurra
DEFINES += SNURRA_BIN=\\\"$$SNURRA_BIN\\\"
