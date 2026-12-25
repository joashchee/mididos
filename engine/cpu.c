// tiny386's processor with what it leaves out and some programs need: the trap flag, by which a program is interrupted after each instruction.
// Copy protections of the time decode themselves with it. This file is built in place of fast/fast.c, which it takes in whole.
#ifdef CPU_PLAIN                         // the interpreter alone, which knows its place at every step: for finding faults
#include "i386.c"
#else
#include "fast/fast.c"
#endif

bool cpu_trapping(CPUI386 *cpu) { return cpu->flags & TF; }
// One instruction by the interpreter alone (the fast path takes several at a time), and then the debug interrupt when the trap flag was set before it.
void cpu_trap_step(CPUI386 *cpu) {
	bool on = cpu->flags & TF;
	u8 b = 0;
	if (((cpu->flags & IF) && cpu->intr) || cpu->halt) { cpui386_step(cpu, 1); return; }
	cpu_load8(cpu, SEG_CS, cpu->next_ip, &b);
	bool done = cpu_exec1(cpu, 1);
	cpu->ifetch.paddr = 0;
#ifdef FAST_PD
	pd_ep++;                                        // it may have written code
#endif
	if (!done) {
		int n = cpu->excno;
		cpu->next_ip = cpu->ip;
		call_isr(cpu, n, n == EX_DF || (n >= EX_TS && n <= EX_PF), 1);
		return;
	}
	if (!on || b == 0xCD || b == 0xCC || b == 0xCE) return;         // a software interrupt clears the flag itself
	cpu->ip = cpu->next_ip;
	call_isr(cpu, 1, false, 1);
}
