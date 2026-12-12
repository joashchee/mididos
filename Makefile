# The Linux host and the core. A cross build (Pockette's Buildroot package) passes CXX, CC, STRIP, PKG_CONFIG, CPUFLAGS and CORE_SRC.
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

HOST_CFLAGS := -O2 -std=gnu11 -Wall -Wextra -Wno-unused-parameter $(CPUFLAGS) -I$(CORE_SRC)/libretro-common/include \
	-DMIDIDOS_VERSION='"$(VERSION)"' -DMIDIDOS_CORE_PIN='"$(DBP_VERSION) at $(shell echo $(DBP_COMMIT) | cut -c1-10)"' $(shell $(PKG_CONFIG) --cflags sdl2)
HOST_LIBS   := $(shell $(PKG_CONFIG) --libs sdl2) -ldl -pthread
ifeq ($(ALSA),1)
HOST_CFLAGS += -DMIDIDOS_ALSA $(shell $(PKG_CONFIG) --cflags alsa)
HOST_LIBS   += $(shell $(PKG_CONFIG) --libs alsa)
endif

.PHONY: all host core install clean
all: host core $(OUT)/LICENCES.txt
host: $(OUT)/mididos
core: $(OUT)/dosbox_pure_libretro.so

HOST_HEADERS := host/linux/pad.h host/linux/keyboard.h host/linux/keymap.h host/linux/osk.h

$(OUT)/mididos: $(OUT)/mididos.o $(OUT)/pad.o $(OUT)/report.o $(OUT)/midi.o $(OUT)/perf.o
	$(CXX) $(CPUFLAGS) $(CFLAGS) -o $@ $^ $(LDFLAGS) $(HOST_LIBS)

$(OUT)/mididos.o: host/linux/mididos.c host/linux/pad.h host/linux/report.h host/linux/midi.h host/linux/perf.h VERSION core/PIN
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
	$(CXX) -std=c++17 -O2 -Wall -Wextra -Wno-unused-parameter $(CPUFLAGS) $(CFLAGS) -I$(OUT) -I$(CORE_SRC)/libretro-common/include \
		$(shell $(PKG_CONFIG) --cflags sdl2) -c -o $@ $<

# DOSBox's 8x8 font, for what is drawn over the picture, taken from the core's source
$(OUT)/font8x8.h: core/PIN
	mkdir -p $(OUT)
	sed -n '/^Bit8u int10_font_08\[256 \* 8\] = {/,/^};/p' $(CORE_SRC)/src/ints/int10_memory.cpp | \
		sed 's/^Bit8u /static const unsigned char /' > $@.new
	grep -q int10_font_08 $@.new && mv $@.new $@

$(OUT)/dosbox_pure_libretro.so: core/prepare.sh core/keyb2joypad-empty.cpp core/program-hook.patch core/lfn.cpp core/lfn.patch core/rep-cycles.patch core/rep-count.patch core/first-exit.patch core/midi-in.patch core/mac-jit.patch core/cells.cpp core/cells.patch core/cells-font.sh core/font/*.bdf core/PIN
	mkdir -p $(OUT)
	sh core/prepare.sh $(CORE_SRC)
	# the core's Makefile adds to CFLAGS and LDFLAGS, so a caller's are kept out of it
	env -u CFLAGS -u LDFLAGS $(MAKE) -C $(CORE_SRC) CXX="$(CXX)" STRIP="$(STRIP)" MAKE_CPUFLAGS="$(CPUFLAGS) -DPAGESIZE=4096" ISMAC= platform= OUTNAME=dosbox_pure_libretro.so
	cp $(CORE_SRC)/dosbox_pure_libretro.so $@

# the licences and notices every distributed copy carries
$(OUT)/LICENCES.txt: scripts/licences.sh NOTICE LICENSE VERSION core/PIN | core
	sh scripts/licences.sh $(CORE_SRC) > $@.new && mv $@.new $@

install: all
	install -D -m 644 $(OUT)/LICENCES.txt $(DESTDIR)/usr/share/doc/mididos/LICENCES.txt
	install -D -m 755 $(OUT)/mididos $(DESTDIR)/usr/bin/mididos
	install -D -m 755 $(OUT)/dosbox_pure_libretro.so $(DESTDIR)/usr/lib/mididos/dosbox_pure_libretro.so

clean:
	rm -rf $(OUT)
