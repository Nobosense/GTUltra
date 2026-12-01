#ifndef GINSTRMODEL_H
#define GINSTRMODEL_H

//
// GTUltra instrument editor model: pure helpers (no SDL / screen access) used by
// the visual instrument editor (ginstrview.c) and the unit tests.
//
// Every edit reads and writes the same INSTR bytes the classic hex editor uses,
// so song files, the player and .sid/.prg export are unaffected.
//

#include <stddef.h>

enum
{
	IVF_NIBBLE,		// 4-bit value inside a byte (ADSR)
	IVF_BYTE,		// whole byte (table pointers, vibrato, pan)
	IVF_BITS,		// masked bit-range inside a byte (gate timer ticks)
	IVF_BIT,		// single bit toggle
};

typedef struct
{
	int kind;
	int offset;		// byte offset inside INSTR (offsetof)
	int shift;		// lowest bit of the value
	int mask;		// value mask after shifting (0xf, 0xff, 0x3f, 1)
	int invert;		// IVF_BIT only: toggle reads "on" when the bit is clear
} IVFIELD_DEF;

int ivGet(const INSTR *ins, const IVFIELD_DEF *f);
void ivSet(INSTR *ins, const IVFIELD_DEF *f, int value);	// clamps to 0..mask, keeps the other bits
void ivToggle(INSTR *ins, const IVFIELD_DEF *f);

// SID envelope timings (6581/8580 datasheet), nibble 0-F
int ivAttackMs(int nibble);
int ivDecayReleaseMs(int nibble);
void ivFormatMs(int ms, char *buf, size_t size);	// "2ms", "750ms", "1.5s", "24s"

// Envelope shape for drawing. Fills level[x] (0..maxLevel) for x in 0..width-1 and
// bounds[0..3] = x where attack, decay, sustain and release end. Time is drawn on a
// compressed (logarithmic) scale so both 2ms and 24s envelopes stay readable;
// sustain is shown with a fixed width since its length depends on the note.
void ivEnvelope(unsigned char ad, unsigned char sr, int width, int maxLevel, unsigned char *level, int bounds[4]);

#endif
