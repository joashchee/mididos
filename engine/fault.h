// What tiny386 does where it called abort(): the machine stops, not the app. A program can bring it there, by a fault that cannot be delivered (a real
// computer starts over then) or by something tiny386 leaves out. Named by parts/tiny386.patch in the files that need it.
#pragma once
_Noreturn void machine_fault(int code);             // the line, or tiny386's own number, below zero
#undef assert
#define assert(x) ((x) ? (void)0 : machine_fault(__LINE__))
