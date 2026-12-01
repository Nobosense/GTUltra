#ifndef GTABLEMODEL_H
#define GTABLEMODEL_H

//
// GTUltra wave/pulse/filter table model: pure helpers (no SDL / screen access)
// used by the visual table pages of the instrument editor and by unit tests.
//
// The simulations follow the per-frame table execution in gplay.c so the
// previews show what the player does. They only read the tables.
//

#include <stddef.h>

#define TM_UNSET -1

typedef struct
{
	int wave;	// SID waveform register value this frame (TM_UNSET until the table sets one)
	int noteMode;	// 0 = unchanged, 1 = relative, 2 = absolute (applies from this frame on)
	int note;	// relative semitones, or absolute note index (0 = C-0)
	int command;	// wavetable command executed this frame (0-14), -1 = none
	int step;	// 1-based table position that produced this frame, 0 = stopped
} TM_WAVEFRAME;

typedef struct
{
	int value;	// pulse width 0-FFF, or filter cutoff 0-FF (TM_UNSET until set)
	int type;	// filter only: passband bits $10 LP, $20 BP, $40 HP (TM_UNSET until set)
	int ctrl;	// filter only: resonance/channel byte (TM_UNSET until set)
	int step;	// 1-based table position active this frame, 0 = stopped
} TM_MODFRAME;

// Simulate `frames` frames starting at 1-based position `start`. Return the number
// of frames for which the table was still running (== frames if it never stops).
// Where the exported 6502 player (src/player.s) differs from the editor's C
// emulation, the 6502 behaviour is shown: a pulse step time of 00 runs 256 ticks.
int tmSimWave(const unsigned char *l, const unsigned char *r, int start, int frames, TM_WAVEFRAME *out);
int tmSimPulse(const unsigned char *l, const unsigned char *r, int start, int frames, TM_MODFRAME *out);
int tmSimFilter(const unsigned char *l, const unsigned char *r, int start, int frames, TM_MODFRAME *out);

// Positions belonging to the program that starts at `start` (sequential until the
// first FF jump, inclusive). Returns the count written to pos[] (1-based positions).
int tmProgram(const unsigned char *l, int start, int *pos, int maxSteps);

// Human readable description of one table step (table = WTBL, PTBL or FTBL).
void tmDescribe(int table, unsigned char l, unsigned char r, char *buf, size_t size);
void tmNoteName(int note, char *buf, size_t size);	// 0 -> "C-0"

#endif
