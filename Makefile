# The Linux host and the core. A cross build (Pockette's Buildroot package) passes CXX, CC, STRIP, PKG_CONFIG, CPUFLAGS and CORE_SRC,
# and for the built-in synthesizer SYNTH=1, CARGO and RUST_TARGET (aarch64-unknown-linux-gnu); SYNTH=1 also fetches its bank,
# FluidR3_GM.sf2 (148 MB, soundfont/PIN), which make install puts in /usr/share/mididos.
#   make CORE_SRC=build/dosbox-pure          (scripts/fetch-core.sh unpacks it there)
#   make install DESTDIR=/somewhere
include core/PIN
VERSION    := $(shell cat VERSION)
CORE_SRC   ?= build/dosbox-pure
OUT        ?= build/linux
CC         ?= cc
CXX        ?= c++
STRIP      ?= strip
PKG_CONFIG ?= pkg-config
# the R36S's four Cortex-A35 cores; never -march=native or -mcpu=native (an illegal instruction on the unit)
CPUFLAGS   ?= -mcpu=cortex-a35
ALSA       ?= 1
# the built-in General MIDI synthesizer (host/synth, Rust): SYNTH=1 builds it, with CARGO for RUST_TARGET (empty: this machine)
SYNTH      ?= 0
CARGO      ?= cargo
RUST_TARGET ?=
RUSTFLAGS_CPU ?= -C target-cpu=cortex-a35

# the core the host is made for: DOSBox Pure, or with ENGINE=1 the MIDIDOS engine (branch ios, host/libretro), which it looks for beside itself
ENGINE     ?= 0
ifeq ($(ENGINE),1)
CORE_NAME  := -DMIDIDOS_ENGINE_BUILD -DMIDIDOS_CORE_NAME='"the MIDIDOS engine"'
else
CORE_NAME  := -DMIDIDOS_CORE_NAME='"DOSBox Pure $(DBP_VERSION) at $(shell echo $(DBP_COMMIT) | cut -c1-10)"'
endif

HOST_CFLAGS := -O2 -std=gnu11 -Wall -Wextra -Wno-unused-parameter $(CPUFLAGS) -Ivendor/libretro \
	-DMIDIDOS_VERSION='"$(VERSION)"' $(CORE_NAME) $(shell $(PKG_CONFIG) --cflags sdl2)
HOST_LIBS   := $(shell $(PKG_CONFIG) --libs sdl2) -ldl -pthread
SYNTH_LIB  := $(OUT)/synth/$(if $(RUST_TARGET),$(RUST_TARGET)/)release/libmididos_synth.a
BANK       := $(OUT)/FluidR3_GM.sf2
ifeq ($(SYNTH),1)
HOST_CFLAGS += -DMIDIDOS_SYNTH
HOST_LIBS   := $(SYNTH_LIB) $(HOST_LIBS) -lm
endif
ifeq ($(ALSA),1)
HOST_CFLAGS += -DMIDIDOS_ALSA $(shell $(PKG_CONFIG) --cflags alsa)
HOST_LIBS   += $(shell $(PKG_CONFIG) --libs alsa)
endif

.PHONY: all host core install clean level
all: host core $(OUT)/LICENCES.txt $(if $(filter 1,$(SYNTH)),$(BANK))
host: $(OUT)/mididos
core: $(OUT)/dosbox_pure_libretro.so

HOST_HEADERS := host/linux/pad.h host/linux/keyboard.h host/linux/keymap.h host/linux/osk.h host/linux/toast.h

$(OUT)/mididos: $(OUT)/mididos.o $(OUT)/pad.o $(OUT)/report.o $(OUT)/midi.o $(OUT)/perf.o $(OUT)/synth.o $(if $(filter 1,$(SYNTH)),$(SYNTH_LIB))
	$(CXX) $(CPUFLAGS) $(CFLAGS) -o $@ $(filter %.o,$^) $(LDFLAGS) $(HOST_LIBS)

# the synthesizer's level and load test (host/synth/examples/level.rs), to copy to a unit with a MIDI file and the bank:
#   mididos-level SONG.MID [BANK.sf2|none]
level: $(OUT)/mididos-level
$(OUT)/mididos-level: host/synth/examples/level.rs host/synth/Cargo.toml host/synth/Cargo.lock vendor/neumetik-midi/Cargo.toml
	CARGO_TARGET_DIR=$(abspath $(OUT)/synth) RUSTFLAGS="$(RUSTFLAGS_CPU)" $(CARGO) build --release --offline --locked \
		--manifest-path host/synth/Cargo.toml --example level $(if $(RUST_TARGET),--target $(RUST_TARGET))
	cp $(OUT)/synth/$(if $(RUST_TARGET),$(RUST_TARGET)/)release/examples/level $@

# objects that change with SYNTH are made again when it does
$(OUT)/.synth-$(SYNTH):
	mkdir -p $(OUT)
	rm -f $(OUT)/.synth-*
	touch $@

$(OUT)/synth.o: host/linux/synth.c host/linux/synth.h host/linux/limiter.h $(OUT)/.synth-$(SYNTH)
	mkdir -p $(OUT)
	$(CC) $(HOST_CFLAGS) -pthread $(CFLAGS) -c -o $@ $<

# Neumetik MIDI and its C calls, offline: they need nothing from the network
$(SYNTH_LIB): host/synth/Cargo.toml host/synth/Cargo.lock host/synth/lib.rs vendor/neumetik-midi/Cargo.toml $(shell find vendor/neumetik-midi/src -name '*.rs' 2>/dev/null)
	CARGO_TARGET_DIR=$(abspath $(OUT)/synth) RUSTFLAGS="$(RUSTFLAGS_CPU)" $(CARGO) build --release --offline --locked \
		--manifest-path host/synth/Cargo.toml $(if $(RUST_TARGET),--target $(RUST_TARGET))

$(OUT)/mididos.o: host/linux/mididos.c host/linux/pad.h host/linux/report.h host/linux/midi.h host/linux/perf.h host/linux/synth.h $(OUT)/.synth-$(SYNTH) VERSION core/PIN
	mkdir -p $(OUT)
	$(CC) $(HOST_CFLAGS) $(CFLAGS) -c -o $@ $<

$(OUT)/report.o: host/linux/report.c host/linux/report.h
	mkdir -p $(OUT)
	$(CC) $(HOST_CFLAGS) $(CFLAGS) -c -o $@ $<

$(OUT)/perf.o: host/linux/perf.c host/linux/perf.h host/linux/midi.h
	mkdir -p $(OUT)
	$(CC) $(HOST_CFLAGS) $(CFLAGS) -c -o $@ $<

$(OUT)/midi.o: host/linux/midi.c host/linux/midi.h
	mkdir -p $(OUT)
	$(CC) $(HOST_CFLAGS) -pthread $(CFLAGS) -c -o $@ $<

$(OUT)/pad.o: host/linux/pad.cpp $(HOST_HEADERS) $(OUT)/font8x8.h
	$(CXX) -std=c++17 -O2 -Wall -Wextra -Wno-unused-parameter $(CPUFLAGS) $(CFLAGS) -I$(OUT) -Ivendor/libretro \
		$(shell $(PKG_CONFIG) --cflags sdl2) -c -o $@ $<

# the letters drawn over the picture: ANSIapps Mono Small, code page 437, 8 bytes a character (host/linux/font)
$(OUT)/font8x8.h: host/linux/font/ANSICP437.F08
	mkdir -p $(OUT)
	{ echo '// Made from host/linux/font/ANSICP437.F08 (ANSIapps Mono Small, MIT). Do not edit.'; echo 'static const unsigned char small_font[256 * 8] = {'; \
		od -An -v -tu1 $< | sed 's/[0-9][0-9]*/&,/g'; echo '};'; } > $@.new
	[ $$(grep -o , $@.new | wc -l) = 2049 ] && mv $@.new $@

# everything of ours that goes into the core. A tree that has an older version of a patch must be unpacked anew: scripts/fetch-core.sh does it
CORE_OURS := core/PIN $(wildcard core/*.sh core/*.patch core/*.cpp core/*.h core/font/*.bdf)
$(OUT)/dosbox_pure_libretro.so: $(CORE_OURS)
	mkdir -p $(OUT)
	sh core/prepare.sh $(CORE_SRC)
	# the core's Makefile adds to CFLAGS and LDFLAGS, so a caller's are kept out of it
	env -u CFLAGS -u LDFLAGS $(MAKE) -C $(CORE_SRC) CXX="$(CXX)" STRIP="$(STRIP)" MAKE_CPUFLAGS="$(CPUFLAGS) -DPAGESIZE=4096" ISMAC= platform= OUTNAME=dosbox_pure_libretro.so
	cp $(CORE_SRC)/dosbox_pure_libretro.so $@

# the synthesizer's bank, fetched at the pinned hash (soundfont/PIN), beside the core where MIDIDOS looks first
$(BANK): soundfont/PIN scripts/fetch-soundfont.sh
	mkdir -p $(OUT)
	sh scripts/fetch-soundfont.sh >/dev/null
	cp build/soundfont/FluidR3_GM.sf2 $@

# the licences and notices every distributed copy carries
$(OUT)/LICENCES.txt: scripts/licences.sh NOTICE LICENSE VERSION core/PIN vendor/neumetik-midi/LICENSE | core
	sh scripts/licences.sh $(CORE_SRC) > $@.new && mv $@.new $@

install: all
	install -D -m 644 $(OUT)/LICENCES.txt $(DESTDIR)/usr/share/doc/mididos/LICENCES.txt
	install -D -m 755 $(OUT)/mididos $(DESTDIR)/usr/bin/mididos
	install -D -m 755 $(OUT)/dosbox_pure_libretro.so $(DESTDIR)/usr/lib/mididos/dosbox_pure_libretro.so
	$(if $(filter 1,$(SYNTH)),install -D -m 644 $(BANK) $(DESTDIR)/usr/share/mididos/FluidR3_GM.sf2)

clean:
	rm -rf $(OUT)
