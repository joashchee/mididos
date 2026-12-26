// The machine under the DOS programs: tiny386's processor and devices, with our own BIOS (bios.c) and DOS (dos.c).
#pragma once
#include <stdbool.h>
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif

typedef struct Machine Machine;

typedef struct {
    const char *drive_c, *drive_d;     // host folders; drive_d may be NULL
    const char *const *env;            // "NAME=value" strings, NULL at the end; may be NULL
    int memory_mb;                     // 0: 32
    double mips;                       // the most million instructions a second; 0: no limit
    bool no_vesa;                      // a plain VGA: no VESA calls and no ports of a larger card
    bool synth;                        // the built-in MIDI synthesizer
    const char *bank;                  // its SoundFont; NULL: its own instruments
    int voices;                        // the most it plays at once; 0: as many as it has
    void (*midi_out)(void *user, const uint8_t *bytes, int count);     // one whole message; on machine_run's thread
    void (*sound_in)(void *user, bool on);     // a program begins to record, or left off five seconds ago; on machine_run's thread. Then machine_sound_in
    bool midi_out_off;                 // begin with the synthesizer alone (machine_midi_to)
    void (*text)(void *user, const char *line);   // what a developer may want to read
    void *user;
} MachineSetup;

enum { MACHINE_W = 800, MACHINE_H = 600, MACHINE_RATE = 44100 };

// since the start, for a report
typedef struct { long long instructions, halted_us, waited_us; long waits, interrupts, traps, paced; } MachineCounts;

Machine *machine_new(const MachineSetup *setup);
bool machine_start(Machine *m, const char *program, const char *arguments);   // a DOS path, as C:\GAME\GAME.EXE; both in UTF-8
bool machine_letters(const char *text);             // DOS has all its letters (code page 437)
bool machine_run(Machine *m);                       // a short slice; false when the program has ended
bool machine_crashed(const Machine *m);             // it ended by a fault no computer could go on from
bool machine_divided(const Machine *m);             // it ended by dividing by zero, or by a result too large, and had no answer to that
int  machine_exit_code(const Machine *m);
MachineCounts machine_counts(Machine *m);           // the same thread as machine_run
void machine_audio(Machine *m, int16_t *stereo, int frames);    // any one thread; adds up to 512 frames a call
void machine_sound_in(Machine *m, const int16_t *mono, int frames, int rate);     // what the microphone hears, at its own rate; any one thread
bool machine_picture_changed(Machine *m);            // since the last machine_picture; the same thread as machine_run
const uint32_t *machine_picture(Machine *m, int *w, int *h);    // rows are MACHINE_W pixels apart; 0x00RRGGBB
bool machine_picture_to(Machine *m, void *bgra, int row_bytes, int *w, int *h);     // opaque BGRA; false: it needs 720 by 480
// each file and folder of a host folder with the 8.3 name DOS has for it
void machine_names(const char *folder, void (*each)(void *user, const char *host, const char *dos), void *user);
void machine_key(Machine *m, int scancode, bool down);          // set 1; 0xE0xx for the grey keys
void machine_mouse(Machine *m, int x, int y, int buttons);      // 0..65535 across the picture
// where MIDI goes from now on; what sounds there and is left is silenced. The same thread as machine_run.
void machine_midi_to(Machine *m, bool synth, bool out);
void machine_midi_in(Machine *m, const uint8_t *bytes, int count);
void machine_one(Machine *m);                           // one instruction, for the same
void machine_where(Machine *m, char *text, int size);   // the place in the program and its bytes, for finding faults
void machine_free(Machine *m);

#ifdef __cplusplus
}
#endif
