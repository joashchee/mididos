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
HOST_LIBS   := $(shell $(PKG_CONFIG) --libs sdl2) -ldl
ifeq ($(ALSA),1)
HOST_CFLAGS += -DMIDIDOS_ALSA $(shell $(PKG_CONFIG) --cflags alsa)
HOST_LIBS   += $(shell $(PKG_CONFIG) --libs alsa)
endif

.PHONY: all host core install clean
all: host core
host: $(OUT)/mididos
core: $(OUT)/dosbox_pure_libretro.so

$(OUT)/mididos: host/linux/mididos.c VERSION core/PIN
	mkdir -p $(OUT)
	$(CC) $(HOST_CFLAGS) $(CFLAGS) -o $@ $< $(LDFLAGS) $(HOST_LIBS)

$(OUT)/dosbox_pure_libretro.so: core/prepare.sh core/keyb2joypad-empty.cpp core/PIN
	mkdir -p $(OUT)
	sh core/prepare.sh $(CORE_SRC)
	# the core's Makefile adds to CFLAGS and LDFLAGS, so a caller's are kept out of it
	env -u CFLAGS -u LDFLAGS $(MAKE) -C $(CORE_SRC) CXX="$(CXX)" STRIP="$(STRIP)" MAKE_CPUFLAGS="$(CPUFLAGS) -DPAGESIZE=4096" ISMAC= platform= OUTNAME=dosbox_pure_libretro.so
	cp $(CORE_SRC)/dosbox_pure_libretro.so $@

install: all
	install -D -m 755 $(OUT)/mididos $(DESTDIR)/usr/bin/mididos
	install -D -m 755 $(OUT)/dosbox_pure_libretro.so $(DESTDIR)/usr/lib/mididos/dosbox_pure_libretro.so

clean:
	rm -rf $(OUT)
