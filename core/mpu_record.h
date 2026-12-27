// mididos: recording in the MPU-401's intelligent mode, included by the core's src/hardware/mpu401.cpp. SPDX-License-Identifier: GPL-2.0-or-later
// Written from Roland's MPU-401 Technical Reference Manual (sections 3 to 6). What arrives at MIDI IN goes to the program with the time since the message
// before it, in ticks of the MPU-401's clock; the time 240 has a message of its own (F8h), and the end of a recording has a mark (FCh).
// Not done: following MIDI clock or tape (81h, 82h), starting by a MIDI Start from outside (91h), the metronome's sound, and notes struck twice.
// The status byte is always given, never left out as "running status": the manual lets a program expect either.
#ifndef MIDIDOS_MPU_RECORD_H
#define MIDIDOS_MPU_RECORD_H
#include <string.h>

struct MididosMpuRecord {
	typedef unsigned char u8;
	enum State { OFF, STANDBY, ON };

	// whole messages, each with its length before it, that wait for room: a request of the MPU-401 must never come between the bytes of one
	struct Fifo {
		u8 b[4096]; unsigned head, used;
		void clear() { head=used=0; }
		void put(const u8* m, unsigned n) {
			if (used+n+1>sizeof(b)) return; // a program that does not read for seconds loses whole messages
			add((u8)n); for (unsigned i=0;i<n;i++) add(m[i]);
		}
		unsigned next() const { return used ? b[head] : 0; } // the length of the first message
		unsigned get(u8* m) { unsigned n=take(); for (unsigned i=0;i<n;i++) m[i]=take(); return n; } // at most 8
	private:
		void add(u8 v) { b[(head+used++)%sizeof(b)]=v; }
		u8 take() { u8 v=b[head]; head=(head+1)%sizeof(b); used--; return v; }
	} host, thru; // to the program, and to MIDI OUT

	State state;
	bool running;                       // a MIDI Start or Continue has been given, and no Stop
	unsigned since;                     // ticks since the last thing recorded
	bool data_in_stop, with_timing, bender, mode_to_host, common_to_host, realtime_to_host, excl_to_host, measure_end;
	enum { THRU_UNSAID, THRU_ON, THRU_OFF } thru_said; bool thru_off_all;
	unsigned metro, beats, measure;     // MIDI clocks a beat of the metronome, beats a measure, ticks since the measure began
	u8 status, data[2]; unsigned have;  // the message that is arriving
	bool sysex;
	u8 program[16];                     // program changes that came while nothing was recorded; FFh: none
	u8 notes[16][16];                   // the notes the program has been told are on, a bit each

	void reset() {
		host.clear(); thru.clear();
		state=OFF; running=false; since=0;
		data_in_stop=with_timing=mode_to_host=common_to_host=realtime_to_host=excl_to_host=measure_end=thru_off_all=false;
		bender=false; thru_said=THRU_UNSAID;
		metro=12; beats=8; measure=0;
		status=0; have=0; sysex=false;
		memset(program,0xff,sizeof(program)); memset(notes,0,sizeof(notes));
	}
	bool on() const { return state==ON; }

	void command(u8 c) {
		switch (c) {
			case 0x33: thru_off_all=true; return;
			case 0x34: with_timing=true; return;
			case 0x35: mode_to_host=true; return;
			case 0x38: common_to_host=true; return;
			case 0x39: realtime_to_host=true; return;
			case 0x86: bender=false; return;
			case 0x87: bender=true; return;
			case 0x88: thru_said=THRU_OFF; return;
			case 0x89: thru_said=THRU_ON; return;
			case 0x8a: data_in_stop=false; return;
			case 0x8b: data_in_stop=true; return;
			case 0x8c: measure_end=false; return;
			case 0x8d: measure_end=true; return;
			case 0x96: excl_to_host=false; sysex=false; return;
			case 0x97: excl_to_host=true; sysex=false; return;
			case 0xb9: memset(program,0xff,sizeof(program)); return;
		}
		if (c>0x2f) return;
		if ((c&3)==1) running=false;
		else if (c&3) running=true;
		if ((c&3)==2) measure=0;
		if ((c&0x30)==0x10 && state!=OFF) {
			const u8 end[2]={(u8)(state==ON ? since : 0),0xfc};
			host.put(end,2);
			state=OFF; since=0;
			memset(program,0xff,sizeof(program)); memset(notes,0,sizeof(notes));
		}
		if ((c&0x30)==0x20 && state==OFF) { state=STANDBY; if (running) begin(); }
		else if (state==STANDBY && (c&3)>=2) begin();
	}

	unsigned take_since() { unsigned t=since; since=0; return t; } // ABh

	void tick(unsigned timebase) { // one tick of the clock
		if (state==ON && ++since>=240) { const u8 full=0xf8; since=0; host.put(&full,1); }
		if (running && ++measure*24>=metro*beats*timebase) {
			measure=0;
			if (state==ON && measure_end && metro && beats) { const u8 m[2]={(u8)since,0xf9}; host.put(m,2); since=0; }
		}
	}

	void receive(u8 d, unsigned channels) { // a byte from MIDI IN; channels: a bit for each that the program accepts
		if (d>=0xf8) {
			if (realtime_to_host && d>=0xfa && d<=0xfc) { const u8 m[2]={0xff,d}; host.put(m,2); }
			return;
		}
		if (d&0x80) {
			if (sysex && d==0xf7 && excl_to_host) host.put(&d,1);
			sysex=false; have=0; status=d;
			if (d==0xf0) { sysex=true; status=0; if (excl_to_host) { const u8 m[2]={0xff,0xf0}; host.put(m,2); } }
			else if (d==0xf6) { status=0; if (common_to_host) { const u8 m[2]={0xff,0xf6}; host.put(m,2); } }
			else if (d>0xf0 && d!=0xf2 && d!=0xf3) status=0;
			return;
		}
		if (sysex) { if (excl_to_host) host.put(&d,1); return; }
		if (!status) return;
		data[have++]=d;
		if (have<((status&0xe0)==0xc0 || status==0xf3 ? 1u : 2u)) return;
		if (status>=0xf0) {
			const u8 m[4]={0xff,status,data[0],data[1]};
			if (common_to_host) host.put(m,2+have);
			status=0;
		} else voice(status,data[0],have==2 ? data[1] : 0,1+have,channels);
		have=0;
	}

private:
	void begin() {
		state=ON; since=0; memset(notes,0,sizeof(notes));
		for (u8 c=0;c<16;c++) if (program[c]!=0xff) { const u8 m[3]={0,(u8)(0xc0|c),program[c]}; host.put(m,3); }
		memset(program,0xff,sizeof(program));
	}
	void give(u8 s, u8 a, u8 b, unsigned n) {
		u8 m[4]; unsigned k=0;
		if (state==ON) { m[k++]=(u8)since; since=0; }
		else if (!data_in_stop) return;
		else if (with_timing) m[k++]=0;
		m[k++]=s; m[k++]=a; if (n==3) m[k++]=b;
		host.put(m,k);
	}
	void voice(u8 s, u8 a, u8 b, unsigned n, unsigned channels) {
		const u8 c=s&15, kind=s&0xf0; const bool accepted=(channels>>c&1)!=0;
		// A program that has not said whether it wants MIDI THRU gets it only once it records or listens: a player leaves the keyboard alone
		const bool through=thru_said==THRU_ON || (thru_said==THRU_OFF ? !accepted && !thru_off_all : state!=OFF || data_in_stop);
		if (through) { const u8 m[3]={s,a,b}; thru.put(m,n); }
		if (!accepted) return;
		if (kind==0xc0 && state!=ON) program[c]=a;
		if (!bender && (kind==0xa0 || kind==0xd0 || kind==0xe0 || (kind==0xb0 && a<64))) return;
		if (kind==0xb0 && a==123) { // all notes off: the notes that are on are turned off one by one
			for (u8 k=0;k<128;k++) if (notes[c][k>>3]>>(k&7)&1) give(0x90|c,k,0,3);
			memset(notes[c],0,sizeof(notes[c]));
			return;
		}
		if (kind==0xb0 && a>=120 && !mode_to_host) return;
		if (state!=ON && !data_in_stop) return;
		if (kind==0x90 && b) notes[c][a>>3]|=1<<(a&7);
		else if (kind==0x80 || kind==0x90) notes[c][a>>3]&=~(1<<(a&7));
		give(s,a,b,n);
	}
};
#endif
