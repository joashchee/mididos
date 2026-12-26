# The engine and its headless runner, for this computer. The iPhone and iPad app builds the same files (app/project.yml).
# Xcode's own compiler where it is there: the command line tools' clang 16 does not finish fast.c with FAST_PD
X = $(or $(DEVELOPER_DIR),/Applications/Xcode.app/Contents/Developer)
ifneq ($(wildcard $X/Toolchains),)
SDK = -isysroot $X/Platforms/MacOSX.platform/Developer/SDKs/MacOSX.sdk
CC = $X/Toolchains/XcodeDefault.xctoolchain/usr/bin/clang $(SDK)
CXX = $X/Toolchains/XcodeDefault.xctoolchain/usr/bin/clang++ $(SDK)
endif
B = build/host
T = build/parts/tiny386
Y = build/parts/ymfm/src
WARN = -Wall -Wextra -Wno-unused-parameter -Wno-sign-compare -Wno-empty-body
PART = -O2 -w -I$T -I$T/fast -DI386_ENABLE_FPU -DI386_ENABLE_MMX -DUSE_FAST -DFAST_PD
REST = -include unistd.h -Dusleep=machine_rest
PARTS = fpu i8042 i8254 i8257 i8259 misc pci pcspk sb16 vga vgafont
OBJ = $(PARTS:%=$B/t/%.o) $B/ymfm_opl.o $B/ymfm_adpcm.o $B/ymfm_pcm.o $B/fm.o $B/machine.o $B/gus.o $B/midi.o $B/message.o $B/mpu.o $B/bench.o $B/cpu.o $B/ems.o $B/speaker.o $B/record.o $B/unpack.o $B/libmidi.a $B/bios.o $B/dos.o
all: $B/run
$B/run: $(OBJ) $B/run.o
	$(CXX) $^ -lpthread -lm -o $@
$B/cpu.o: engine/cpu.c $(wildcard $T/fast/*.h) $T/i386.c Makefile
	@mkdir -p $(@D)
	$(CC) $(PART) $(REST) -c $< -o $@
$B/t/%.o: $T/%.c Makefile
	@mkdir -p $(@D)
	$(CC) $(PART) -c $< -o $@
$B/ymfm_%.o: $Y/ymfm_%.cpp
	@mkdir -p $(@D)
	$(CXX) -std=c++17 -O2 -w -I$Y -c $< -o $@
$B/dos.o: engine/shell.h engine/lfn.h engine/fcb.h engine/cp437.h
$B/bench.o: engine/bench.h engine/bench_com.h engine/parts_com.h
$B/%.o: engine/%.c engine/inside.h engine/machine.h engine/fm.h engine/gus.h engine/midi.h engine/message.h engine/mpu.h engine/speaker.h engine/steady.h engine/record.h engine/unpack.h
	@mkdir -p $(@D)
	$(CC) -O2 $(WARN) -Iengine -I$T -c $< -o $@
$B/libmidi.a: synth/src/lib.rs synth/Cargo.toml $(shell find vendor/neumetik-midi/src -name '*.rs')
	@mkdir -p $(@D)
	sh scripts/build-synth.sh $$(uname -m | sed s/arm64/aarch64/)-apple-darwin $@
$B/fm.o: engine/fm.cpp engine/fm.h engine/steady.h
	@mkdir -p $(@D)
	$(CXX) -std=c++17 -O2 -Wall -Iengine -I$Y -c $< -o $@
$B/run.o: host/run.c engine/machine.h
	@mkdir -p $(@D)
	$(CC) -O2 $(WARN) -Iengine -c $< -o $@
$B/again: $(OBJ) tests/again_test.c
	$(CC) -O2 $(WARN) -Iengine -c tests/again_test.c -o $B/again.o
	$(CXX) $(OBJ) $B/again.o -lpthread -lm -o $@
$B/speaker_test: tests/speaker_test.c $B/speaker.o
	$(CC) -O2 $(WARN) -Iengine $^ -lm -o $@
$B/midi_time_test: tests/midi_time_test.c $B/midi.o
	$(CC) -O2 $(WARN) -Iengine $^ -lpthread -lm -o $@
$B/fm_time_test: tests/fm_time_test.cpp $B/fm.o $B/ymfm_opl.o $B/ymfm_adpcm.o $B/ymfm_pcm.o
	$(CXX) -std=c++17 -O2 -Wall -Iengine $^ -lpthread -o $@
SANITIZE = address,undefined
$B/unpack_test: tests/unpack_test.c engine/unpack.c engine/unpack.h engine/cp437.h
	$(CC) -O1 -g $(WARN) -fsanitize=$(SANITIZE) -fno-sanitize-recover=all -Iengine tests/unpack_test.c engine/unpack.c -o $@
$B/sst386: tests/sst386.c engine/cpu.c $B/t/fpu.o $(wildcard $T/fast/*.h) $T/i386.c
	$(CC) $(PART) $(REST) tests/sst386.c $B/t/fpu.o -lz -lm -o $@
$B/sanitizer: Makefile                          # does a program with the address sanitizer start here at all?
	@mkdir -p $(@D)
	echo 'int main(void) { return 0; }' | $(CC) -fsanitize=address -x c - -o $@
.PHONY: all
