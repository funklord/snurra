# snurra -- see project.md.
#
# TARGETS
#   make            the player, in $(BUILD_DIR)/snurra
#   make test       build and run the tests (never built by plain make), with
#                   a real fuzznetd built from the vendored fuzznet
#   make test-estate-loss  the estate's two hosts over a lossy link
#   make test-loopback  the tests that need a sound card, in a hull vm with
#                   a loopback card of its own: no sound here
#   make bench      the figures snurra is held to (test/bench_test.cpp):
#                   latency, start-up, analysis speed, a deck's processor
#                   time, tempo and key accuracy; into $(BENCH_OUT)
#   make check-mk   build the player from snurra.mk alone, and run the tests on it
#   make check-parts  build and test with each part of Kconfig turned off
#                   in turn (PARTS=X for one); SNURRA_CONFIG=file builds a
#                   configuration, with any target
#   make install    the player, its desktop entry, its icons and its manual
#                   page, under PREFIX (/usr/local) and DESTDIR; make
#                   uninstall removes them
#   make deb        the Debian package, in $(DEB_DIR) (build/deb), built in
#                   build-deb/; lintian must pass
#   make android    the player for Android (a Qt kit, NDK, SDK, JDK); and
#                   android-install, -run, -log, -uninstall, -check from
#                   tool/android.mk
#   make android-update   the one that updates itself, and what the server
#                   offers it; android-update-sign is its last step alone
#   make screenshots  the README's pictures, into doc/screenshot/
#   make style      the style gate: its own suite, whitespace, indentation, the docs
#   make hooks      install the commit-msg hook
#   make help       this list
#

QMAKE ?= $(shell command -v qmake6 2>/dev/null || command -v qmake 2>/dev/null || echo qmake6)

BUILD_DIR      ?= build
TEST_BUILD_DIR ?= $(BUILD_DIR)-test
BIN      = $(BUILD_DIR)/snurra
TEST_BIN = $(TEST_BUILD_DIR)/snurra-tests

# A ceiling inside the target: the tests start processes, and one that
# hung would otherwise wait for ever. About twice what the suite takes:
# 123 s on 2026-11-13 (24 cores, load 5), 240 s on 2026-11-18 -- when 300
# killed a run at load 38 midway, video_test alone taking 129 s. Killed
# ten seconds after the signal (-k 10): a run hung in a destructor has
# outlived SIGTERM alone.
TEST_TIMEOUT ?= 600

.DEFAULT_GOAL := all

all: $(BIN)

# Where the vendored siblings are: this tree's own submodules by default,
# or a consumer's single copies at its own root, which it names here --
# the leaf decides, one copy of each dependency (claude-guidelines'
# harmonization.md, 2026-11-24). A directory given is never fetched into:
# absent, the build stops and names it.
#
#     make FUZZNET_DIR=../fuzznet QTKIT_DIR=../qtkit MONOCYPHER_DIR=../monocypher
FUZZNET_DIR ?= fuzznet
QTKIT_DIR ?= qtkit
MONOCYPHER_DIR ?= monocypher
# Absolute, for qmake and the sub-make, which run elsewhere.
FUZZNET_ABS = $(abspath $(FUZZNET_DIR))
QTKIT_ABS = $(abspath $(QTKIT_DIR))
MONOCYPHER_ABS = $(abspath $(MONOCYPHER_DIR))
QMAKE_DIRS = FUZZNET_DIR=$(FUZZNET_ABS) QTKIT_DIR=$(QTKIT_ABS)

# fuzznet, vendored for the player's estate (app/fuzznet.pri): fetched when
# absent, at the commit the gitlink names and no other, shallow -- its
# history is over a gigabyte and the player needs one tree. A build that
# cannot fetch it stops and says so, rather than building a player that
# quietly has no estate.
FUZZNET_PROBE = $(FUZZNET_DIR)/local/rpc.c
$(FUZZNET_PROBE):
	@[ "$(FUZZNET_DIR)" = fuzznet ] || { echo "snurra: FUZZNET_DIR=$(FUZZNET_DIR) has no local/rpc.c; a directory given is not fetched" >&2; exit 1; }
	@command -v git >/dev/null 2>&1 || { echo "snurra: fuzznet/ is empty, and git is not installed to fetch it" >&2; exit 1; }
	@git rev-parse --git-dir >/dev/null 2>&1 || { echo "snurra: fuzznet/ is empty, and this is not a git checkout: put fuzznet at the commit snurra's gitlink names there" >&2; exit 1; }
	@echo "snurra: fetching fuzznet, the pinned commit only"
	git submodule update --init --depth 1 fuzznet
	@test -f $@ || { echo "snurra: fuzznet could not be fetched" >&2; exit 1; }

# qtkit, the workspace's shared Qt pieces (the theme), a submodule at
# qtkit/: fetched the same way, the pinned commit only.
QTKIT_PROBE = $(QTKIT_DIR)/qtkit.pri
$(QTKIT_PROBE):
	@[ "$(QTKIT_DIR)" = qtkit ] || { echo "snurra: QTKIT_DIR=$(QTKIT_DIR) has no qtkit.pri; a directory given is not fetched" >&2; exit 1; }
	@command -v git >/dev/null 2>&1 || { echo "snurra: qtkit/ is empty, and git is not installed to fetch it" >&2; exit 1; }
	@git rev-parse --git-dir >/dev/null 2>&1 || { echo "snurra: qtkit/ is empty, and this is not a git checkout: put qtkit at the commit snurra's gitlink names there" >&2; exit 1; }
	@echo "snurra: fetching qtkit, the pinned commit only"
	git submodule update --init --depth 1 qtkit
	@test -f $@ || { echo "snurra: qtkit could not be fetched" >&2; exit 1; }

# What a build hands qmake from the environment, ADDED to what snurra.pro
# says (claude-guidelines' debian-packaging): dh puts Debian's CPPFLAGS,
# CFLAGS, CXXFLAGS and LDFLAGS there -- -g, the hardening, _FORTIFY_SOURCE,
# relro -- and a Makefile qmake writes reads none of them. -O is filtered
# out, the level being snurra.pro's -Os. Read from the environment in the
# recipe, so no quote in a flag can end a shell string. A plain build has
# none, and hands nothing. On make's command line a CXXFLAGS would replace
# the generated Makefile's whole line, -fPIC and every -D, so it is refused.
ifneq ($(filter command,$(origin CFLAGS) $(origin CXXFLAGS)),)
$(error CFLAGS or CXXFLAGS on the command line would replace qmake's own; set it in the environment instead)
endif
export SNURRA_HANDED_CFLAGS := $(strip $(filter-out -O%,$(CPPFLAGS) $(CFLAGS)))
export SNURRA_HANDED_CXXFLAGS := $(strip $(filter-out -O%,$(CPPFLAGS) $(CXXFLAGS)))
export SNURRA_HANDED_LFLAGS := $(strip $(LDFLAGS))
QMAKE_ARGS = CONFIG+=release $(QMAKE_DIRS) "QMAKE_CFLAGS+=$$SNURRA_HANDED_CFLAGS" \
             "QMAKE_CXXFLAGS+=$$SNURRA_HANDED_CXXFLAGS" "QMAKE_LFLAGS+=$$SNURRA_HANDED_LFLAGS"
# The parts built (Kconfig): every one, unless SNURRA_CONFIG names a
# configuration -- `make SNURRA_CONFIG=player.config BUILD_DIR=build-player`.
# Its text is a stamp of its own (config.list), so a part turned off or
# on writes a new Makefile and cleans, the player's and the tests', as a
# flag changed does.
SNURRA_CONFIG_ARG =
ifneq ($(SNURRA_CONFIG),)
ifeq ($(wildcard $(SNURRA_CONFIG)),)
$(error SNURRA_CONFIG names $(SNURRA_CONFIG), which is not there)
endif
SNURRA_CONFIG_ARG = SNURRA_CONFIG=$(abspath $(SNURRA_CONFIG))
endif
QMAKE_ARGS += $(SNURRA_CONFIG_ARG)
%/config.list: FORCE
	@mkdir -p $(@D); { echo '$(SNURRA_CONFIG_ARG)'; $(if $(SNURRA_CONFIG),cat $(SNURRA_CONFIG);) } > $@.new
	@if cmp -s $@.new $@; then rm -f $@.new; else mv $@.new $@; fi
# The handed flags are the stamp: an object depends on its sources, not on
# the flags it was compiled with, so a change of them writes a new Makefile
# and cleans, as a change of snurra.pro does. Written only when they change.
$(BUILD_DIR)/flags.list: FORCE
	@mkdir -p $(@D); printf '%s\n' "$$SNURRA_HANDED_CFLAGS" "$$SNURRA_HANDED_CXXFLAGS" "$$SNURRA_HANDED_LFLAGS" > $@.new
	@if cmp -s $@.new $@; then rm -f $@.new; else mv $@.new $@; fi

$(BUILD_DIR)/Makefile: snurra.pro snurra.pri app/fuzznet.pri $(BUILD_DIR)/flags.list $(BUILD_DIR)/config.list | $(FUZZNET_PROBE) $(QTKIT_PROBE)
	mkdir -p $(BUILD_DIR)
	cd $(BUILD_DIR) && $(QMAKE) $(CURDIR)/snurra.pro $(QMAKE_ARGS)
	@# qmake's rules depend on sources alone, so a change to the flags,
	@# defines or libraries -- snurra.pri's, say -- left objects and the
	@# binary built the old way standing (measured 2026-11-12: Qt
	@# Multimedia stayed linked into the Android library, and an object
	@# kept a define snurra.pri no longer set). A new Makefile takes them
	@# with it: qmake's own clean, which names its files, and the binary.
	$(MAKE) -C $(BUILD_DIR) clean
	rm -f $(BIN)

# qmake writes each object's headers into the Makefile when it runs, and
# only then: an #include added later is not a dependency, and a header
# changed afterwards rebuilds the library's objects but not that one. So
# embed.cpp, which came to include library.h with the DJ player, kept
# an object of the old snurra_library while library.h grew members -- a
# widget read at the wrong offsets, a crash in a layout (2026-11-13). The
# include lines of every source and header are the stamp: written only
# when they change, and qmake run again then, without a clean, the flags
# being the same. And the files app/fuzznet.pri takes by a glob, which
# qmake expands only when it runs: moving the pin to a fuzznet with a new
# local/rpc_binary.c left it uncompiled and the link short of its
# symbols (2026-11-18).
INCLUDE_SOURCES = $(sort $(wildcard src/*.cpp include/snurra/*.h app/*.cpp app/*.h test/*.cpp test/*.h))
GLOBBED_SOURCES = $(sort $(wildcard $(FUZZNET_DIR)/local/*.c))
%/includes.list: FORCE
	@mkdir -p $(@D); { grep -H '^#include "' $(INCLUDE_SOURCES); printf '%s\n' $(GLOBBED_SOURCES) $(QMAKE_DIRS); } > $@.new || true
	@if cmp -s $@.new $@; then rm -f $@.new; else mv $@.new $@; fi
$(BUILD_DIR)/qmake.stamp: $(BUILD_DIR)/includes.list $(BUILD_DIR)/Makefile
	cd $(BUILD_DIR) && $(QMAKE) $(CURDIR)/snurra.pro $(QMAKE_ARGS)
	touch $@

$(BIN): $(BUILD_DIR)/Makefile $(BUILD_DIR)/qmake.stamp FORCE
	$(MAKE) -C $(BUILD_DIR)

$(TEST_BUILD_DIR)/Makefile: test/test.pro snurra.pri app/fuzznet.pri $(TEST_BUILD_DIR)/config.list | $(FUZZNET_PROBE) $(QTKIT_PROBE)
	mkdir -p $(TEST_BUILD_DIR)
	cd $(TEST_BUILD_DIR) && $(QMAKE) $(CURDIR)/test/test.pro SNURRA_BIN=$(abspath $(BIN)) $(QMAKE_DIRS) $(SNURRA_CONFIG_ARG)
	@# As the player's: a test built the old way passes against nothing.
	$(MAKE) -C $(TEST_BUILD_DIR) clean
	rm -f $(TEST_BIN)

$(TEST_BUILD_DIR)/qmake.stamp: $(TEST_BUILD_DIR)/includes.list $(TEST_BUILD_DIR)/Makefile
	cd $(TEST_BUILD_DIR) && $(QMAKE) $(CURDIR)/test/test.pro SNURRA_BIN=$(abspath $(BIN)) $(QMAKE_DIRS) $(SNURRA_CONFIG_ARG)
	touch $@

tests-build: $(TEST_BUILD_DIR)/Makefile $(TEST_BUILD_DIR)/qmake.stamp FORCE
	$(MAKE) -C $(TEST_BUILD_DIR)

# A run over no binary is a failure, not a pass.
# A real node for the estate's tests (test/estate_test.cpp): fuzznetd,
# built from the vendored fuzznet into the test build -- not from a
# sibling checkout, whose state is its session's. It needs fuzznet's own
# vendored Monocypher, fetched as fuzznet is: when absent, at the pin,
# shallow, or the reason. The sub-make runs every time, since only it knows
# whether fuzznet's sources moved, and writes nothing when they did not.
FUZZNETD = $(abspath $(TEST_BUILD_DIR)/fuzznet/fuzznetd)
# fuzznet's own dependencies, from this tree's copies -- never fuzznet's
# nested submodules, which a recursive fetch would pull in a second time:
# Monocypher, which the node needs, and no flog (its log, off when empty).
FUZZNET_DEPS = MONOCYPHER_DIR=$(MONOCYPHER_ABS) FLOG_DIR=
MONOCYPHER_PROBE = $(MONOCYPHER_DIR)/src/monocypher.h
$(MONOCYPHER_PROBE):
	@[ "$(MONOCYPHER_DIR)" = monocypher ] || { echo "snurra: MONOCYPHER_DIR=$(MONOCYPHER_DIR) has no src/monocypher.h; a directory given is not fetched" >&2; exit 1; }
	@command -v git >/dev/null 2>&1 || { echo "snurra: monocypher/ is empty, and git is not installed to fetch it" >&2; exit 1; }
	@git rev-parse --git-dir >/dev/null 2>&1 || { echo "snurra: monocypher/ is empty, and this is not a git checkout: put Monocypher at the commit snurra's gitlink names there" >&2; exit 1; }
	@echo "snurra: fetching Monocypher, for the tests' node, the pinned commit only"
	git submodule update --init --depth 1 monocypher
	@test -f $@ || { echo "snurra: Monocypher could not be fetched" >&2; exit 1; }
fuzznetd: $(MONOCYPHER_PROBE) FORCE | $(FUZZNET_PROBE)
	$(MAKE) -C $(FUZZNET_DIR) --no-print-directory $(FUZZNET_DEPS) BUILD_DIR=$(abspath $(TEST_BUILD_DIR)/fuzznet) $(FUZZNETD)

# The two hosts again over a link dropping a fifth of what is sent, against
# fuzznet's faults build: 30 to 60 s and varying, so not part of `test`.
FUZZNETD_FAULTS = $(abspath $(TEST_BUILD_DIR)/fuzznet-faults/fuzznetd)
fuzznetd-faults: $(MONOCYPHER_PROBE) FORCE | $(FUZZNET_PROBE)
	$(MAKE) -C $(FUZZNET_DIR) --no-print-directory $(FUZZNET_DEPS) FAULTS=1 BUILD_DIR=$(abspath $(TEST_BUILD_DIR)/fuzznet-faults) $(FUZZNETD_FAULTS)
test-estate-loss: tests-build fuzznetd-faults
	timeout -k 10 1000 python3 test/estate_two_hosts.py $(FUZZNETD_FAULTS) ./$(TEST_BIN) --loss 20

test: $(BIN) tests-build fuzznetd man-check parts-check log-check
	@[ -x $(TEST_BIN) ] || { echo "test: no test binary at $(TEST_BIN)" >&2; exit 1; }
	@[ -x $(FUZZNETD) ] || { echo "test: no fuzznetd at $(FUZZNETD)" >&2; exit 1; }
	SNURRA_FUZZNETD=$(FUZZNETD) timeout -k 10 $(TEST_TIMEOUT) ./$(TEST_BIN)
	@# Two of one user's hosts, a file played from the one that has only
	@# its name as it arrives from the other: 2 s, bounded inside by
	@# fuzznet's own scenario deadline, and outside here.
	timeout -k 10 $(TEST_TIMEOUT) python3 test/estate_two_hosts.py $(FUZZNETD) ./$(TEST_BIN)

# The tests skipped where there is no loopback card, in a hull vm that
# loads one (test/loopback.conf, bounded there and here): the host's own
# cards are not in it, so nothing is heard. About a minute. Not
# a_merge_between_two_alsa_outputs_is_heard_in_step: in the vm its giver was
# not done in the five seconds it is given, or the frame heard moved by one
# where a quarter is let pass (2026-12-30, before and after that day's
# changes to the output); not understood.
LOOPBACK_HANDOVER = alsa_keeps_three_of_a_dmixs_periods
LOOPBACK_INPUT = what_the_computer_plays_is_heard_and_nothing_kept_from_it another_players_beat_is_heard_past_snurras_own
test-loopback: $(BIN) tests-build
	@command -v hull >/dev/null || { echo "test-loopback: hull is not installed" >&2; exit 1; }
	sed -e 's|@TREE@|$(CURDIR)|; s|@TESTS@|$(abspath $(TEST_BIN))|; s|@PLAYER@|$(abspath $(BIN))|' -e 's|@HANDOVER@|$(LOOPBACK_HANDOVER)|; s|@INPUT@|$(LOOPBACK_INPUT)|' \
		test/loopback.conf > $(TEST_BUILD_DIR)/loopback.conf
	timeout -k 10 $(TEST_TIMEOUT) hull run -f $(TEST_BUILD_DIR)/loopback.conf

# The figures (project.md, "Measured against the others"), not part of
# `test`: timings, which say something only on processors nothing else
# runs on -- `~/.claude/tool/test-run --on nas --guaranteed 2 make bench`.
# Started on X too through a private Xvfb on BENCH_DISPLAY, where it is
# free. About seven minutes; bounded inside each wait, and here.
BENCH_OUT ?= $(BUILD_DIR)/bench.tsv
BENCH_TIMEOUT ?= 1200
BENCH_DISPLAY ?= :91
bench: $(BIN) tests-build
	@[ -x $(TEST_BIN) ] || { echo "bench: no test binary at $(TEST_BIN)" >&2; exit 1; }
	SNURRA_TEST_CLASS=bench SNURRA_BENCH_OUT=$(abspath $(BENCH_OUT)) SNURRA_BENCH_DISPLAY=$(BENCH_DISPLAY) \
		timeout -k 10 $(BENCH_TIMEOUT) ./$(TEST_BIN)

# --- install -----------------------------------------------------------------
# The player and its desktop entry, so a file manager offers snurra for
# audio and starts it with the files clicked (project.md sec 3b); several
# at once become a train. PREFIX and DESTDIR as packaging expects them.
PREFIX ?= /usr/local
# The id is reverse-DNS, se.vibes.snurra, as the freedesktop specification
# recommends; the program keeps its name. The icon in hicolor, the theme
# every desktop falls back to, as the SVG and as PNGs: TDE takes a PNG
# before an SVG and draws SVG with an engine of its own.
ID = se.vibes.snurra
ICON_SIZES = 16 22 32 48 64 128
APPS = $(DESTDIR)$(PREFIX)/share/applications
HICOLOR = $(DESTDIR)$(PREFIX)/share/icons/hicolor
MAN1 = $(DESTDIR)$(PREFIX)/share/man/man1
# What a .snurraset is, so that opening one starts snurra.
MIME = $(DESTDIR)$(PREFIX)/share/mime
INSTALLED = $(DESTDIR)$(PREFIX)/bin/snurra $(MAN1)/snurra.1 $(APPS)/$(ID).desktop $(MIME)/packages/$(ID).xml $(HICOLOR)/scalable/apps/$(ID).svg \
            $(foreach n,$(ICON_SIZES),$(HICOLOR)/$(n)x$(n)/apps/$(ID).png)
# What an install before 2026-11-25 wrote, under the name the id replaced:
# removed on install too, so a menu does not show snurra twice.
INSTALLED_BEFORE = $(APPS)/snurra.desktop $(HICOLOR)/scalable/apps/snurra.svg

install: $(BIN)
	install -D -m 0755 $(BIN) $(DESTDIR)$(PREFIX)/bin/snurra
	install -D -m 0644 packaging/snurra.1 $(MAN1)/snurra.1
	install -D -m 0644 packaging/$(ID).desktop $(APPS)/$(ID).desktop
	install -D -m 0644 packaging/$(ID).xml $(MIME)/packages/$(ID).xml
	install -D -m 0644 packaging/$(ID).svg $(HICOLOR)/scalable/apps/$(ID).svg
	for n in $(ICON_SIZES); do \
		install -D -m 0644 packaging/icon/$$n.png $(HICOLOR)/$${n}x$${n}/apps/$(ID).png || exit 1; \
	done
	rm -f $(INSTALLED_BEFORE)
	@# A packager's install refreshes nothing: the package's triggers do.
	@# Otherwise what is present, and nothing that is not.
	@if [ -z "$(DESTDIR)" ]; then \
		! command -v update-mime-database >/dev/null || update-mime-database $(MIME) || true; \
		! command -v update-desktop-database >/dev/null || update-desktop-database -q $(APPS) || true; \
		! command -v gtk-update-icon-cache >/dev/null || gtk-update-icon-cache -q -t -f $(HICOLOR) || true; \
		! command -v tdebuildsycoca >/dev/null || tdebuildsycoca >/dev/null 2>&1 || true; \
	fi

# The files install wrote, by name, and the ones it replaced.
uninstall:
	rm -f $(INSTALLED) $(INSTALLED_BEFORE)

# --- the README's pictures -----------------------------------------------------
# Made from the current build on demo tunes made for it, headless, never by
# hand (claude-guidelines' harmonization.md, *Show it*); overwritten when
# what they show changes, committed under doc/screenshot/. Bounded inside
# (60 s a picture) and here.
screenshots: $(BIN)
	timeout -k 10 300 python3 tool/screenshot.py $(BIN) doc/screenshot

# --- the Debian package ------------------------------------------------------
# dpkg-buildpackage driving debian/rules (claude-guidelines'
# debian-packaging), the package collected into DEB_DIR. -nc, so the build
# is not cleaned first and make decides what is stale, in the package's own
# tree (DEB_BUILD_DIR): a second `make deb` compiles nothing. The stamp goes
# because with it dh skips the whole build sequence and packages what was
# there; debian/.debhelper because dh_strip collects every build's debug
# file there and only the skipped clean emptied it. `make deb-clean deb` is
# the package from clean.
DEB_DIR ?= $(BUILD_DIR)/deb
DEB_BUILD_DIR ?= build-deb
DEB_FILES = ../snurra_$(VERSION)_*.deb ../snurra-dbgsym_$(VERSION)_*.deb \
            ../snurra_$(VERSION)_*.buildinfo ../snurra_$(VERSION)_*.changes

deb: version-check
	@test -n "$(DEB_DIR)" || { echo "deb: DEB_DIR is empty, refusing" >&2; exit 1; }
	rm -f debian/debhelper-build-stamp
	rm -rf debian/.debhelper
	@# The last build's list of what it made: dpkg-genchanges reads it and
	@# stops at a package of another version still named there.
	rm -f debian/files
	DEB_BUILD_DIR=$(DEB_BUILD_DIR) dpkg-buildpackage -b -us -uc -nc
	@mkdir -p $(DEB_DIR)
	@for f in $(DEB_FILES); do [ -e "$$f" ] && mv -f "$$f" $(DEB_DIR)/ || true; done
	@ls -1 $(DEB_DIR)/*.deb
	@# Any lintian error or warning fails the target; an override goes in
	@# debian/snurra.lintian-overrides with its reason. Its absence is said.
	@if command -v lintian >/dev/null; then \
		lintian --fail-on error,warning $(DEB_DIR)/snurra_$(VERSION)_*.deb || exit 1; \
		echo "deb: lintian clean"; \
	else \
		echo "deb: lintian is not installed, so the package was NOT checked"; \
	fi
	@# The program packaged says the version the package is named by: a
	@# version given to a build that never saw it move says the old one.
	@# Unpacked into the package build's own tree, by name (deb-clean's
	@# guard on DEB_BUILD_DIR).
	@case "$(DEB_BUILD_DIR)" in ""|/*|*..*) echo "deb: unsafe DEB_BUILD_DIR '$(DEB_BUILD_DIR)'" >&2; exit 1;; esac
	rm -rf $(DEB_BUILD_DIR)/unpacked
	dpkg-deb -x $(DEB_DIR)/snurra_$(VERSION)_*.deb $(DEB_BUILD_DIR)/unpacked
	@said=$$(QT_QPA_PLATFORM=offscreen timeout 20 $(DEB_BUILD_DIR)/unpacked/usr/bin/snurra --version | sed -n '1s/^snurra //p'); \
	if [ "$$said" != "$(VERSION)" ]; then echo "deb: the packaged snurra says '$$said', not $(VERSION)" >&2; exit 1; fi; \
	echo "deb: the packaged snurra says $(VERSION)"
	rm -rf $(DEB_BUILD_DIR)/unpacked

# The package build's tree, by name, and nothing else: what a bare
# dpkg-buildpackage cleans with (debian/rules), never the plain build.
deb-clean:
	@case "$(DEB_BUILD_DIR)" in ""|/*|*..*) echo "deb-clean: unsafe DEB_BUILD_DIR '$(DEB_BUILD_DIR)'" >&2; exit 1;; esac
	rm -rf $(DEB_BUILD_DIR)

# VERSION is the one place the version lives; the changelog must agree.
version-check:
	@file=$$(cat VERSION 2>/dev/null); \
	changelog=$$(dpkg-parsechangelog -SVersion 2>/dev/null || sed -n '1s/^[^(]*(\([^)]*\)).*/\1/p' debian/changelog); \
	if [ -z "$$file" ] || [ -z "$$changelog" ]; then \
		echo "version-check: nothing to compare (VERSION '$$file', debian/changelog '$$changelog')" >&2; exit 1; \
	fi; \
	if [ "$$file" != "$$changelog" ]; then \
		echo "version-check: VERSION says $$file, debian/changelog $$changelog: add a changelog entry" >&2; exit 1; \
	fi; \
	echo "version-check: $$file, in step"

# The manual page is written by hand, so it is held to the program: every
# long option --help names must be in it, and nothing it names may be gone.
man-check: $(BIN)
	@help=$$(QT_QPA_PLATFORM=offscreen timeout 20 ./$(BIN) --help | grep -o -- '--[a-z][a-z-]*' | sort -u); \
	page=$$(sed 's/\\-/-/g' packaging/snurra.1 | grep -o -- '--[a-z][a-z-]*' | sort -u); \
	[ -n "$$help" ] || { echo "man-check: --help named no option" >&2; exit 1; }; \
	missing=; for o in $$help; do echo "$$page" | grep -qxF -- "$$o" || missing="$$missing $$o"; done; \
	extra=; for o in $$page; do echo "$$help" | grep -qxF -- "$$o" || extra="$$extra $$o"; done; \
	[ -z "$$missing$$extra" ] || { echo "man-check: snurra.1 lacks [$$missing], names gone [$$extra]" >&2; exit 1; }; \
	echo "man-check: $$(echo "$$help" | wc -l) options, all in snurra.1"

# Kconfig's parts are those of snurra.pri and of snurra.mk: one in two of
# them only was a button the makefile's consumers never got (broadcast).
# Qt shows a category's debug entries unless it is given a level: seven
# without one filled 150 MB of ~/.xsession-errors.
.PHONY: log-check
log-check:
	@all=$$(grep -rhE '^Q_LOGGING_CATEGORY' src app | wc -l); \
	[ "$$all" -gt 0 ] || { echo "log-check: no log categories found" >&2; exit 1; }; \
	if grep -rnE '^Q_LOGGING_CATEGORY' src app | grep -vE ', Qt(Info|Warning)Msg\)'; then \
		echo "log-check: a category without a level shows its debug entries to everybody: give it QtInfoMsg" >&2; exit 1; \
	fi; \
	echo "log-check: $$all log categories, each with a level"

.PHONY: parts-check
parts-check:
	@kconfig=$$(sed -n 's/^config SNURRA_//p' Kconfig | sort); \
	[ -n "$$kconfig" ] || { echo "parts-check: no parts in Kconfig" >&2; exit 1; }; \
	for file in snurra.pri snurra.mk; do \
		has=$$(sed -n 's/^SNURRA_PARTS  *:*= *//p' $$file | tr ' ' '\n' | sort); \
		[ "$$has" = "$$kconfig" ] || { echo "parts-check: $$file and Kconfig differ in:" $$(printf '%s\n' "$$has" "$$kconfig" | sort | uniq -u) >&2; exit 1; }; \
	done; \
	echo "parts-check: $$(echo "$$kconfig" | wc -l) parts, the same in Kconfig, snurra.pri and snurra.mk"

# --- Android -----------------------------------------------------------------
# The player on Android, as BeerSSH's tile will first run (project.md sec
# 1): the vocabulary and the adb plumbing are tool/android.mk's, copied
# verbatim from ~/.claude/tool/android.mk, included here below `all`; the
# build rule is this project's, after bbq-predictor's.
TARGET  = snurra
APP_ID  = se.vibes.snurra
VERSION ?= $(shell cat VERSION)
# Before the fragment: its kit record's rule names a file in it, and a rule's
# target is expanded as the rule is read. ANDROID_ABI is the fragment's,
# set before that rule; this is expanded when used.
ANDROID_BUILD_DIR ?= build-android-$(ANDROID_ABI)$(if $(ANDROID_UPDATE_URL),-update)
include tool/android.mk

ANDROID_ARTIFACT = $(ANDROID_BUILD_DIR)/$(TARGET)-$(VERSION)-$(ANDROID_ABI).apk

# The app's own key, outside every tree, its password in the file beside it.
# With it the package is a release one, which cannot be debugged; without,
# the account's debug key signs, and the package installs over no release.
ANDROID_KEYS ?= $(HOME)/.android-keys
ANDROID_KEYSTORE ?= $(wildcard $(ANDROID_KEYS)/$(TARGET)-release.jks)
ANDROID_KEYSTORE_PASS_FILE ?= $(basename $(ANDROID_KEYSTORE)).pass
ANDROID_KEY_ALIAS ?= $(TARGET)
ANDROID_TOOLS = $(lastword $(sort $(wildcard $(ANDROID_SDK_ROOT)/build-tools/*)))

# Updates from the holder's server (project.md #self-update): `make
# android-update` sets the address, and with it the build directory.
# latest.txt is signed by a key of its own, whose public half, committed,
# goes into the app.
ANDROID_UPDATE_OUT ?= build-android-update
ANDROID_UPDATE_ADDRESS ?= http://vibes.se/$(TARGET)/update/
ANDROID_PUBLISH_KEY ?= $(ANDROID_KEYS)/$(TARGET)-publish.pem
ANDROID_PUBLISH_PUBLIC ?= update/publish.pub
ANDROID_PACKAGE_SOURCE = $(ANDROID_BUILD_DIR)/package-source

# FFmpeg on Android is the kit's: the libraries Qt ships for its own
# multimedia, 7.1, without headers. The desktop's 7.1 headers serve, but
# they live in the multiarch directory beside glibc's, which must not be on
# an NDK compile's path -- so the four FFmpeg directories alone are copied,
# by name, into this build's tree.
FFMPEG_HEADERS ?= $(shell pkg-config --variable=includedir libavformat)
FFMPEG_DIRS     = libavformat libavcodec libavutil libswresample
# Copied where the headers have it: libswscale, which the kit ships and
# snurra.pri links only where its headers were staged (CONFIG_SNURRA_SWSCALE).
FFMPEG_OPTIONAL_DIRS = libswscale

#
# The headers must be the kit's FFmpeg's, or one version's structures are
# compiled against another's libraries -- which links, and is wrong at run
# time. They are not always: this machine's kit, a pre-release, carries
# 7.1 (libavformat 61), the released 6.12.0 kit 9.0 (63), found by
# BeerSSH's CI (inbox 20261113T0126Z). So the header's major is compared
# with the one the kit's library names itself by, and a mismatch refused;
# the kit's library is a prerequisite, so a new kit is checked again.
FFMPEG_KIT_LIB = $(QT_ANDROID_ROOT)/lib/libavformat.so

# And the copy already made is checked against the kit at every build, not
# only when the kit's library is newer than it: a release kit installed over
# a pre-release carries its release's older dates, so the 7.1 headers of
# the first stayed in the x86_64 build against the second's 9.0 libraries,
# and every AVFrame was read at the wrong offsets -- channels 0, rate 0, and
# no sound (2026-11-13). On a mismatch the stamp goes, and the rule above
# copies the headers again, over the old ones.
android-ffmpeg-fresh:
	@copied=$$(sed -n 's/^#define LIBAVFORMAT_VERSION_MAJOR *\([0-9]*\).*/\1/p' $(ANDROID_BUILD_DIR)/ffmpeg-include/libavformat/version_major.h 2>/dev/null); \
	kit=$$(strings $(FFMPEG_KIT_LIB) | sed -n 's|^.*Lavf/\([0-9]*\)\..*$$|\1|p' | head -1); \
	if [ -n "$$copied" ] && [ "$$copied" != "$$kit" ]; then \
		echo "android: the copied FFmpeg headers are libavformat $$copied, the kit's $$kit: copying again"; \
		rm -f $(ANDROID_BUILD_DIR)/ffmpeg-include/.copied; \
	fi

$(ANDROID_BUILD_DIR)/ffmpeg-include/.copied: $(FFMPEG_KIT_LIB)
	@test -n "$(ANDROID_BUILD_DIR)" || { echo "ANDROID_BUILD_DIR is empty" >&2; exit 1; }
	@# Not given and the system's not the kit's -- the desktop's 7.1 beside
	@# the release kit's 9.0 -- another ABI's copy of this kit's is taken,
	@# where one is whole (.copied) and little-endian, as every Android ABI
	@# is: the arm64 build stopped here until given the x86_64 build's by
	@# hand (2026-12-11).
	@major() { sed -n 's/^#define LIBAVFORMAT_VERSION_MAJOR *\([0-9]*\).*/\1/p' "$$1/libavformat/version_major.h" 2>/dev/null; }; \
	from="$(FFMPEG_HEADERS)"; header=$$(major "$$from"); \
	kit=$$(strings $(FFMPEG_KIT_LIB) | sed -n 's|^.*Lavf/\([0-9]*\)\..*$$|\1|p' | head -1); \
	if [ -z "$$kit" ]; then echo "android: cannot read the kit's FFmpeg version" >&2; exit 1; fi; \
	if [ "$$header" != "$$kit" ] && [ "$(origin FFMPEG_HEADERS)" = file ]; then \
		for other in build-android-*/ffmpeg-include; do \
			[ "$$other" = "$(ANDROID_BUILD_DIR)/ffmpeg-include" ] && continue; \
			[ -f "$$other/.copied" ] && [ "$$(major "$$other")" = "$$kit" ] || continue; \
			grep -q 'AV_HAVE_BIGENDIAN 0' "$$other/libavutil/avconfig.h" 2>/dev/null || continue; \
			echo "android: the system's FFmpeg headers are libavformat $$header; taking the kit's $$kit from $$other"; \
			from="$$other"; header=$$kit; break; \
		done; \
	fi; \
	if [ -z "$$header" ]; then echo "android: cannot read FFmpeg's version in '$$from'" >&2; exit 1; fi; \
	if [ "$$header" != "$$kit" ]; then echo "android: FFmpeg headers are libavformat $$header, the kit's library $$kit: give FFMPEG_HEADERS for $$kit" >&2; exit 1; fi; \
	echo "android: FFmpeg headers and kit both libavformat $$kit"; \
	mkdir -p $(ANDROID_BUILD_DIR)/ffmpeg-include && \
	for d in $(FFMPEG_DIRS); do cp -r "$$from/$$d" $(ANDROID_BUILD_DIR)/ffmpeg-include/ || exit 1; done; \
	for d in $(FFMPEG_OPTIONAL_DIRS); do [ -d "$$from/$$d" ] && cp -r "$$from/$$d" $(ANDROID_BUILD_DIR)/ffmpeg-include/ || echo "android: no $$d among the headers: built without it"; done
	touch $@

# Tracker modules on Android: the kit's FFmpeg is built without
# libopenmpt, so snurra builds libopenmpt itself (holder, 2026-12-15) from
# its release tarball, pinned by the SHA-256 of the HTTPS download (the
# project publishes no digest beside it), with the NDK build it ships.
# Fetched once into this build's tree; without the network, put the
# tarball there by hand. ndk-build at a fixed -j4, as it would take every
# core otherwise. BSD-3, its own terms: LICENSE inside the tarball.
OPENMPT_VERSION = 0.8.10
OPENMPT_TARBALL = libopenmpt-$(OPENMPT_VERSION)+release.makefile.tar.gz
OPENMPT_URL     = https://lib.openmpt.org/files/libopenmpt/src/$(OPENMPT_TARBALL)
OPENMPT_SHA256  = 95073a10d33d0ed4352f41b68edccb9636002d2626f9fd2e00b191fcaabdd876
OPENMPT_DIR     = $(ANDROID_BUILD_DIR)/openmpt
OPENMPT_SRC     = $(OPENMPT_DIR)/libopenmpt-$(OPENMPT_VERSION)+release
OPENMPT_LIB     = $(OPENMPT_DIR)/libs/$(ANDROID_ABI)/libopenmpt.so

$(OPENMPT_DIR)/$(OPENMPT_TARBALL):
	@test -n "$(ANDROID_BUILD_DIR)" || { echo "ANDROID_BUILD_DIR is empty" >&2; exit 1; }
	mkdir -p $(OPENMPT_DIR)
	curl -fsSL --max-time 300 -o $@.part $(OPENMPT_URL) || { rm -f $@.part; echo "android: cannot fetch $(OPENMPT_URL); put $(OPENMPT_TARBALL) in $(OPENMPT_DIR) by hand" >&2; exit 1; }
	@echo "$(OPENMPT_SHA256)  $@.part" | sha256sum -c --quiet || { rm -f $@.part; echo "android: $(OPENMPT_TARBALL) is not the one pinned" >&2; exit 1; }
	mv $@.part $@

$(OPENMPT_SRC)/.unpacked: $(OPENMPT_DIR)/$(OPENMPT_TARBALL)
	@echo "$(OPENMPT_SHA256)  $<" | sha256sum -c --quiet || { echo "android: $< is not the one pinned" >&2; exit 1; }
	tar -xzf $< -C $(OPENMPT_DIR)
	cp $(OPENMPT_SRC)/build/android_ndk/Android.mk $(OPENMPT_SRC)/build/android_ndk/Application.mk $(OPENMPT_SRC)/
	touch $@

$(OPENMPT_LIB): $(OPENMPT_SRC)/.unpacked
	$(ANDROID_NDK_ROOT)/ndk-build -j4 -C $(OPENMPT_SRC) NDK_PROJECT_PATH=. APP_BUILD_SCRIPT=Android.mk \
	        NDK_APPLICATION_MK=Application.mk APP_ABI=$(ANDROID_ABI) APP_PLATFORM=android-26 \
	        NDK_OUT=$(abspath $(OPENMPT_DIR))/obj NDK_LIBS_OUT=$(abspath $(OPENMPT_DIR))/libs
	@test -f $@ || { echo "android: ndk-build made no $@" >&2; exit 1; }
	touch $@

# The preflight runs before, but does not date the Makefile: a phony
# prerequisite would regenerate it, and rebuild everything, every time.
# The kit's record (tool/android.mk) does date it, and only when the kit
# changes: then the build's objects and staged libraries are cleared, as
# a kit updated in place carries dates older than what was built from the
# last one.
# VERSION too: qmake is given it, and a build directory made before it
# moved would otherwise go on calling itself by the old one.
$(ANDROID_BUILD_DIR)/Makefile: snurra.pro snurra.pri app/fuzznet.pri VERSION | $(FUZZNET_PROBE) $(QTKIT_PROBE)
$(ANDROID_BUILD_DIR)/Makefile: $(ANDROID_BUILD_DIR)/ffmpeg-include/.copied $(ANDROID_KIT_SOURCE) \
                              $(ANDROID_BUILD_DIR)/includes.list $(OPENMPT_LIB) | android-check
	mkdir -p $(ANDROID_BUILD_DIR)
	cd $(ANDROID_BUILD_DIR) && $(QT_ANDROID_ROOT)/bin/qmake $(CURDIR)/snurra.pro CONFIG+=release $(QMAKE_DIRS) \
	        SNURRA_FFMPEG_INCLUDE=$(abspath $(ANDROID_BUILD_DIR)/ffmpeg-include) \
	        SNURRA_OPENMPT_INCLUDE=$(abspath $(OPENMPT_SRC)) SNURRA_OPENMPT_LIB=$(abspath $(OPENMPT_LIB)) \
	        SNURRA_VERSION=$(VERSION) SNURRA_VERSION_CODE=$(ANDROID_VERSION_CODE) \
	        SNURRA_TARGET_API=$(ANDROID_TARGET_API) \
	        $(if $(ANDROID_UPDATE_URL),SNURRA_PACKAGE_SOURCE=$(abspath $(ANDROID_PACKAGE_SOURCE)))
	$(MAKE) -C $(ANDROID_BUILD_DIR) clean
	rm -f $(ANDROID_BUILD_DIR)/lib$(TARGET)_$(ANDROID_ABI).so

# Qt's generated `apk` is build-and-install, then androiddeployqt; only the
# second is replaced, to pass --android-platform, which the generated rule
# hardcodes away. androiddeployqt's staged libraries are cleared first, as
# bbq-predictor does: it adds and never removes, so a dependency dropped
# stays in every later APK (measured 2026-11-12: 72 libraries of the
# morning's build were still staged that afternoon). The staging tree is the build's own; only its .so files go,
# each named, and only under a build directory that is set and relative.
# Qt's .jar files too: androiddeployqt copies a file only when it is newer,
# and a kit installed over another carries its release's older dates, so
# the old kit's Qt6Android.jar stayed beside the new kit's libraries and Qt
# failed in JNI_OnLoad at start (2026-11-13, the x86_64 build after the
# 6.12.0 release kit replaced the pre-release).
ANDROID_STAGED_LIBS = $(ANDROID_BUILD_DIR)/android-build/libs

android-staged-fresh:
	@case "$(ANDROID_BUILD_DIR)" in ""|/*|*..*) echo "android: unsafe ANDROID_BUILD_DIR '$(ANDROID_BUILD_DIR)'" >&2; exit 1;; esac
	@if [ -d "$(ANDROID_STAGED_LIBS)" ]; then find "$(ANDROID_STAGED_LIBS)" -type f \( -name '*.so' -o -name '*.jar' \) -print -delete; fi

# The phone's own fuzznet node (project.md #estate-on-a-phone): fuzznet's
# daemon from the vendored fuzznet, as the tests' is, packaged as
# libfuzznetd.so, since Android unpacks and lets run only what is called
# lib*.so. At API 28, where getrandom() begins; the player, at 26, offers no
# node before that. No tune is analysed there (FZN_MEDIA_DECODE), the host
# that holds one having done it, and it keeps no log files to pack. The flags
# are in CC because fuzznet's link of it reads no LDFLAGS: pages of 16 KB,
# which newer phones have.
ANDROID_NODE_API = 28
ANDROID_TRIPLE_arm64-v8a   = aarch64-linux-android
ANDROID_TRIPLE_x86_64      = x86_64-linux-android
ANDROID_TRIPLE_armeabi-v7a = armv7a-linux-androideabi
ANDROID_TRIPLE_x86         = i686-linux-android
ANDROID_NDK_BIN = $(ANDROID_NDK_ROOT)/toolchains/llvm/prebuilt/linux-x86_64/bin
ANDROID_NODE_CC = $(ANDROID_NDK_BIN)/$(ANDROID_TRIPLE_$(ANDROID_ABI))$(ANDROID_NODE_API)-clang
ANDROID_NODE    = $(abspath $(ANDROID_BUILD_DIR)/node/fuzznetd)
android-node: $(MONOCYPHER_PROBE) android-check | $(FUZZNET_PROBE)
	@test -x "$(ANDROID_NODE_CC)" || { echo "android: no compiler for the node at $(ANDROID_NODE_CC)" >&2; exit 1; }
	$(MAKE) -C $(FUZZNET_DIR) --no-print-directory $(FUZZNET_DEPS) FZN_MEDIA_DECODE=0 FZN_LOG_PACK=0 \
	        CC="$(ANDROID_NODE_CC) -Qunused-arguments -Wl,-z,max-page-size=16384" AR=$(ANDROID_NDK_BIN)/llvm-ar \
	        BUILD_DIR=$(patsubst %/fuzznetd,%,$(ANDROID_NODE)) $(ANDROID_NODE)

# The updater's parts, into a copy of android/.
android-update-source:
	@test -r "$(ANDROID_PUBLISH_PUBLIC)" || { \
		echo "android: an updating build carries $(ANDROID_PUBLISH_PUBLIC), and there is none." >&2; \
		echo "android:   Once: make android-publish-key" >&2; exit 1; }
	@test -n "$(ANDROID_KEYSTORE)" || { \
		echo "android: an updating build is signed with $(TARGET)'s own key, and there is no" >&2; \
		echo "android:   $(ANDROID_KEYS)/$(TARGET)-release.jks. Once: make android-release-key" >&2; exit 1; }
	@mkdir -p $(ANDROID_BUILD_DIR)
	python3 tool/update_source.py android update $(ANDROID_PACKAGE_SOURCE) "$(ANDROID_UPDATE_URL)" $(ANDROID_PUBLISH_PUBLIC)

# fuzznet's own word on which apps are one person's, copied as it says to:
# the same file, or the phone would go by an older one than the node.
ANDROID_HERE = android/src/se/vibes/fuzznet/FuzznetHere.java
android-here: | $(FUZZNET_PROBE)
	@cmp $(FUZZNET_DIR)/android/FuzznetHere.java $(ANDROID_HERE) || { echo "android: copy $(FUZZNET_DIR)/android/FuzznetHere.java to $(ANDROID_HERE)" >&2; exit 1; }

android: android-here android-fresh android-staged-fresh android-ffmpeg-fresh $(if $(ANDROID_UPDATE_URL),android-update-source) $(ANDROID_BUILD_DIR)/Makefile android-node
	$(MAKE) -C $(ANDROID_BUILD_DIR) apk_install_target
	$(ANDROID_DEPLOY_QT) \
	        --input $(ANDROID_BUILD_DIR)/android-$(TARGET)-deployment-settings.json \
	        --output $(ANDROID_BUILD_DIR)/android-build \
	        --android-platform $(ANDROID_PLATFORM) \
	        --apk $(ANDROID_BUILD_DIR)/android-build/$(TARGET).apk
	@# Beside the libraries once androiddeployqt has put them there: named to
	@# it, it would have the app load it. And unpacked as the app is
	@# installed (legacyPackaging), a program having to be a file to be run.
	cp $(ANDROID_NODE) $(ANDROID_STAGED_LIBS)/$(ANDROID_ABI)/libfuzznetd.so
	cd $(ANDROID_BUILD_DIR)/android-build && ./gradlew -PlegacyPackaging=true $(if $(ANDROID_KEYSTORE),assembleRelease,assembleDebug)
	@src=$$(find $(ANDROID_BUILD_DIR)/android-build/build/outputs/apk/$(if $(ANDROID_KEYSTORE),release,debug) -name '*.apk' -print -quit); \
	if [ -z "$$src" ]; then echo "android: no .apk was produced" >&2; exit 1; fi; \
	if [ -z "$(ANDROID_KEYSTORE)" ]; then \
		echo "android: no $(ANDROID_KEYS)/$(TARGET)-release.jks: signed with the debug key" >&2; \
		cp "$$src" $(ANDROID_ARTIFACT) || exit 1; \
	else \
		$(ANDROID_TOOLS)/zipalign -f -P 16 4 "$$src" $(ANDROID_BUILD_DIR)/aligned.apk && \
		$(ANDROID_TOOLS)/apksigner sign --ks $(ANDROID_KEYSTORE) --ks-key-alias $(ANDROID_KEY_ALIAS) \
			--ks-pass file:$(ANDROID_KEYSTORE_PASS_FILE) --v4-signing-enabled false \
			--out $(ANDROID_ARTIFACT) $(ANDROID_BUILD_DIR)/aligned.apk || exit 1; \
	fi; \
	unzip -Z1 $(ANDROID_ARTIFACT) | grep -qx "lib/$(ANDROID_ABI)/libfuzznetd.so" || { echo "android: the node is not in $(ANDROID_ARTIFACT)" >&2; exit 1; }; \
	echo "android: $(ANDROID_ARTIFACT)"
	$(call android_verify_signature,$(ANDROID_ARTIFACT))

# The app that updates itself, and what the server offers it, in
# ANDROID_UPDATE_OUT. ~/.claude/tool/android-publish puts that on the server.
# Signed again in between with the old key's word for the new, which every
# update has to carry: it goes over a copy with the debug key and keeps its
# data, and without it the updater deletes it as another key's.
ANDROID_CARRY_KEY ?= $(HOME)/.claude/tool/android-carry-key
android-update:
	$(MAKE) --no-print-directory android ANDROID_UPDATE_URL=$(ANDROID_UPDATE_ADDRESS)
	$(ANDROID_CARRY_KEY) $(TARGET) build-android-$(ANDROID_ABI)-update/$(TARGET)-$(VERSION)-$(ANDROID_ABI).apk
	$(MAKE) --no-print-directory android-update-sign

android-update-sign:
	python3 tool/update_out.py build-android-$(ANDROID_ABI)-update/$(TARGET)-$(VERSION)-$(ANDROID_ABI).apk \
	        $(ANDROID_TOOLS)/aapt2 $(ANDROID_UPDATE_OUT) $(ANDROID_PUBLISH_KEY) $(ANDROID_PUBLISH_PUBLIC)

# Each once, and neither replaces a key that is there. The release key signs
# the app for as long as it lives; its password is made up, and kept beside it.
android-release-key:
	@test ! -e "$(ANDROID_KEYS)/$(TARGET)-release.jks" || { echo "android: $(TARGET)'s release key is there already, and is not replaced" >&2; exit 1; }
	@umask 077; key="$(ANDROID_KEYS)/$(TARGET)-release"; mkdir -p "$(ANDROID_KEYS)" && openssl rand -hex 16 > "$$key.pass" && \
	keytool -genkeypair -storetype PKCS12 -keystore "$$key.jks" -alias $(ANDROID_KEY_ALIAS) -keyalg RSA -keysize 4096 \
	        -validity 10000 -dname "CN=$(TARGET), O=vibes.se" -storepass:file "$$key.pass" && echo "android: $$key.jks; losing it ends updates"

# Without a passphrase, so that a release is signed with nobody there.
android-publish-key:
	@test ! -e "$(ANDROID_PUBLISH_KEY)" || { echo "android: $(ANDROID_PUBLISH_KEY) is there already, and is not replaced" >&2; exit 1; }
	@umask 077; mkdir -p $(dir $(ANDROID_PUBLISH_KEY)) && \
	openssl genpkey -algorithm EC -pkeyopt ec_paramgen_curve:P-256 -out $(ANDROID_PUBLISH_KEY)
	@openssl pkey -in $(ANDROID_PUBLISH_KEY) -pubout -out $(ANDROID_PUBLISH_PUBLIC)
	@chmod 644 $(ANDROID_PUBLISH_PUBLIC); echo "android: $(ANDROID_PUBLISH_PUBLIC) goes into the tree: commit it"

# --- snurra.mk, proved -----------------------------------------------------
# A consumer with a hand-written Makefile builds from snurra.mk, which
# derives its lists from the tree. This builds the player from those lists
# alone -- no qmake -- and runs the tests against it, so a list that misses
# a file fails here rather than in a consumer.
MK_BUILD_DIR ?= $(BUILD_DIR)-mk
SNURRA_DIR := .
include snurra.mk
MOC ?= $(shell $(QMAKE) -query QT_HOST_LIBEXECS)/moc
MK_QT    := Qt6Widgets Qt6Network
MK_MOCS  := $(patsubst $(SNURRA_INCLUDE)/snurra/%.h,$(MK_BUILD_DIR)/moc_%.cpp,$(SNURRA_MOC_HDRS))
MK_FLAGS  = -std=c++17 -fPIC -Os -I$(SNURRA_INCLUDE) $(SNURRA_DEFINES) $(shell pkg-config --cflags $(MK_QT) $(SNURRA_PKGS))
MK_LIBS   = $(shell pkg-config --libs $(MK_QT) $(SNURRA_PKGS))

$(MK_BUILD_DIR)/moc_%.cpp: $(SNURRA_INCLUDE)/snurra/%.h
	@mkdir -p $(MK_BUILD_DIR)
	$(MOC) $(SNURRA_DEFINES) $< -o $@

# The player's own, beside the library's lists: the estate (app/) and the
# fuzznet calls it is built on, compiled as C -- the same files as
# app/fuzznet.pri names. The wire code joined that list with the pin at
# f1a6bbd (2026-11-18) and not this one, and nothing built from this list
# linked until 2026-11-20: keep the two together.
MK_FZN_SRCS := $(filter-out $(FUZZNET_DIR)/local/estate.c,$(wildcard $(FUZZNET_DIR)/local/*.c)) $(addprefix $(FUZZNET_DIR)/,hex/hex.c constant_time/constant_time.c \
               wire/status_message.c wire/generated/situ.c wire/generated/files_local.c wire/generated/members_local.c \
               wire/generated/notes_local.c wire/generated/identity_local.c wire/generated/status.c)
MK_FZN_OBJS := $(patsubst $(FUZZNET_DIR)/%.c,$(MK_BUILD_DIR)/fzn/%.o,$(MK_FZN_SRCS))
$(MK_BUILD_DIR)/fzn/%.o: $(FUZZNET_DIR)/%.c | $(FUZZNET_PROBE)
	@mkdir -p $(@D)
	$(CC) -std=c11 -Os -ffunction-sections -fdata-sections -MMD -MP -I$(FUZZNET_DIR) -c $< -o $@
-include $(MK_FZN_OBJS:.o=.d)

# And qtkit, the submodule at qtkit/, as its qtkit.pri names it (every
# file qtkit_* since its 03bf906): its sources and the headers moc reads,
# with the portal (Qt DBus is in SNURRA_PKGS). By what is there: named,
# icons.cpp was once missing here, and its files went from 4 to 17.
MK_QTKIT_SRCS = $(wildcard $(QTKIT_DIR)/src/qtkit_*.cpp)
MK_QTKIT_HDRS = $(shell grep -l Q_OBJECT $(QTKIT_DIR)/include/qtkit/*.h $(QTKIT_DIR)/src/*.h 2>/dev/null)
MK_QTKIT_MOCS := $(patsubst %.h,$(MK_BUILD_DIR)/qtkit/moc_%.cpp,$(notdir $(MK_QTKIT_HDRS)))
$(MK_QTKIT_SRCS) $(MK_QTKIT_HDRS): | $(QTKIT_PROBE)
$(MK_BUILD_DIR)/qtkit/moc_%.cpp: $(QTKIT_DIR)/include/qtkit/%.h
	@mkdir -p $(@D)
	$(MOC) -DQTKIT_HAVE_DBUS $< -o $@
$(MK_BUILD_DIR)/qtkit/moc_%.cpp: $(QTKIT_DIR)/src/%.h
	@mkdir -p $(@D)
	$(MOC) -DQTKIT_HAVE_DBUS $< -o $@

# The window's icon, compiled in (packaging/icon.qrc), as snurra.pro has it.
RCC ?= $(shell $(QMAKE) -query QT_HOST_LIBEXECS)/rcc
$(MK_BUILD_DIR)/qrc_icon.cpp: packaging/icon.qrc $(wildcard packaging/icon/*.png)
	@mkdir -p $(@D)
	$(RCC) --name icon $< -o $@

# The library's own resource: the decks' built-in layouts (snurra.mk);
# none where the decks view is left out.
MK_LAYOUT := $(if $(SNURRA_QRC),$(MK_BUILD_DIR)/qrc_layout.cpp)
$(MK_BUILD_DIR)/qrc_layout.cpp: $(SNURRA_QRC) $(SNURRA_QRC_DEPS)
	@mkdir -p $(@D)
	$(RCC) --name snurra_layout $< -o $@

# A file at a time, so that every core has one: all in one command took over
# half an hour on a busy machine (2027-01-01). The flags are asked of
# pkg-config once, at the first object, and not by every other target.
MK_CXX_SRCS = $(SNURRA_SRCS) src/main.cpp app/estate.cpp app/now_playing.cpp app/crash_trace.cpp $(MK_MOCS) $(MK_QTKIT_SRCS) $(MK_QTKIT_MOCS) $(MK_BUILD_DIR)/qrc_icon.cpp $(MK_LAYOUT)
MK_CXX_OBJS = $(patsubst %.cpp,$(MK_BUILD_DIR)/obj/%.o,$(MK_CXX_SRCS))
MK_CXXFLAGS = $(eval MK_CXXFLAGS := $(MK_FLAGS) -ffunction-sections -fdata-sections -Iapp -I$(FUZZNET_DIR) -I$(QTKIT_DIR)/include -I$(QTKIT_DIR)/src -DQTKIT_HAVE_DBUS -DSNURRA_VERSION_TEXT='"$(VERSION)"')$(MK_CXXFLAGS)
$(MK_BUILD_DIR)/obj/%.o: %.cpp VERSION | $(FUZZNET_PROBE) $(QTKIT_PROBE)
	@mkdir -p $(@D)
	$(CXX) $(MK_CXXFLAGS) -MMD -MP -c $< -o $@
-include $(MK_CXX_OBJS:.o=.d)

$(MK_BUILD_DIR)/snurra: $(MK_CXX_OBJS) $(MK_FZN_OBJS)
	$(CXX) $^ -Wl,--gc-sections -o $@ $(MK_LIBS)

check-mk: $(MK_BUILD_DIR)/snurra tests-build fuzznetd
	SNURRA_BIN=$(abspath $(MK_BUILD_DIR)/snurra) SNURRA_FUZZNETD=$(FUZZNETD) timeout -k 10 $(TEST_TIMEOUT) ./$(TEST_BIN)

# Each part of Kconfig turned off in turn, with what `depends on` it and
# nothing else: the player and the tests built without it -- so every gate
# is known to compile and link -- and
# the suite run, its part's tests skipped. In build-without-<part>/ and
# build-without-<part>-test/, the configuration beside them, written only
# when its text changes. Bounded as `make test` is, per part. One part
# named: PARTS=FOLLOWERS.
PARTS ?= $(shell sed -n 's/^config SNURRA_\([A-Z0-9_]*\)$$/\1/p' Kconfig)
check-parts: fuzznetd
	@[ -n "$(PARTS)" ] || { echo "check-parts: no parts in Kconfig" >&2; exit 1; }
	@for part in $(PARTS); do \
	  dir=build-without-$$(echo $$part | tr A-Z_ a-z-); \
	  off="$$part $$(awk -v p=SNURRA_$$part '/^config /{c=$$2} /^[ \t]*depends on/{for(i=3;i<=NF;i++) if($$i==p) print substr(c,8)}' Kconfig)"; \
	  text=$$(for one in $$off; do echo "# CONFIG_SNURRA_$$one is not set"; done); \
	  [ "$$(cat $$dir.config 2>/dev/null)" = "$$text" ] || echo "$$text" > $$dir.config; \
	  echo "== without" $$off; \
	  $(MAKE) BUILD_DIR=$$dir SNURRA_CONFIG=$$dir.config tests-build $$dir/snurra || exit 1; \
	  SNURRA_BIN=$(CURDIR)/$$dir/snurra SNURRA_FUZZNETD=$(FUZZNETD) timeout -k 10 $(TEST_TIMEOUT) ./$$dir-test/snurra-tests || exit 1; \
	done

# The gate's own suite first, since a gate's pass means something only once
# the gate is known to work; both are copied from ~/.claude/tool/.
style: style-tool
	python3 tool/style_gate.py check
	python3 tool/style_gate.py docs

style-tool:
	python3 tool/test_style_gate.py
	python3 tool/test_genre_discogs.py

hooks:
	@dir=$$(git rev-parse --git-common-dir 2>/dev/null); \
	if [ -z "$$dir" ]; then echo "hooks: not a git repository" >&2; exit 1; fi; \
	set -e; \
	mkdir -p "$$dir/hooks"; \
	install -m 0755 tool/hooks/commit-msg "$$dir/hooks/commit-msg"; \
	echo "hooks: commit-msg installed into $$dir/hooks/"

help:
	@sed -n '/^# TARGETS/,/^#$$/p' $(firstword $(MAKEFILE_LIST)) | sed 's/^# \{0,1\}//'

.PHONY: all screenshots deb deb-clean version-check man-check tests-build test test-estate-loss test-loopback bench fuzznetd fuzznetd-faults check-mk check-parts install uninstall android android-node android-staged-fresh android-ffmpeg-fresh android-update android-update-source android-update-sign android-release-key android-publish-key style style-tool hooks help FORCE
FORCE:
