//
// GTUltra instrument editor model - see ginstrmodel.h
//

#define GINSTRMODEL_C

#include "goattrk2.h"

static const int attackMs[16] = { 2, 8, 16, 24, 38, 56, 68, 80, 100, 250, 500, 800, 1000, 3000, 5000, 8000 };
static const int decayMs[16] = { 6, 24, 48, 72, 114, 168, 204, 240, 300, 750, 1500, 2400, 3000, 9000, 15000, 24000 };

int ivGet(const INSTR *ins, const IVFIELD_DEF *f)
{
	const unsigned char *b = (const unsigned char *)ins + f->offset;
	int v = (*b >> f->shift) & f->mask;
	if (f->kind == IVF_BIT && f->invert)
		v ^= 1;
	return v;
}

void ivSet(INSTR *ins, const IVFIELD_DEF *f, int value)
{
	unsigned char *b = (unsigned char *)ins + f->offset;
	if (value < 0)
		value = 0;
	if (value > f->mask)
		value = f->mask;
	if (f->kind == IVF_BIT && f->invert)
		value ^= 1;
	*b = (*b & ~(f->mask << f->shift)) | (value << f->shift);
}

void ivToggle(INSTR *ins, const IVFIELD_DEF *f)
{
	ivSet(ins, f, !ivGet(ins, f));
}

int ivAttackMs(int nibble)
{
	return attackMs[nibble & 0xf];
}

int ivDecayReleaseMs(int nibble)
{
	return decayMs[nibble & 0xf];
}

void ivFormatMs(int ms, char *buf, size_t size)
{
	if (ms < 1000)
		snprintf(buf, size, "%dms", ms);
	else if (ms % 1000 == 0)
		snprintf(buf, size, "%ds", ms / 1000);
	else
		snprintf(buf, size, "%d.%ds", ms / 1000, (ms % 1000) / 100);
}

// Compressed time scale: short times still get visible width, long ones don't explode
static double timeWidth(int ms)
{
	return log(1.0 + ms / 4.0);
}

void ivEnvelope(unsigned char ad, unsigned char sr, int width, int maxLevel, unsigned char *level, int bounds[4])
{
	int a = ad >> 4, d = ad & 0xf, s = sr >> 4, r = sr & 0xf;
	double sus = s / 15.0;

	double wa = timeWidth(attackMs[a]);
	double wd = timeWidth(decayMs[d]);
	double wr = timeWidth(decayMs[r]);
	double longest = timeWidth(decayMs[15]);

	// Attack/decay/release share 75% of the width, scaled against the slowest
	// possible setting so the graph doesn't rescale wildly between values.
	double unit = (width * 0.75) / (longest * 3.0);
	int xa = (int)(wa * unit + 0.5);
	int xd = xa + (int)(wd * unit + 0.5);
	int xs = xd + width / 5;
	int xr = xs + (int)(wr * unit + 0.5);
	if (xa < 1) xa = 1;
	if (xd <= xa) xd = xa + 1;
	if (xs <= xd) xs = xd + 1;
	if (xr <= xs) xr = xs + 1;
	if (xr > width) xr = width;

	bounds[0] = xa;
	bounds[1] = xd;
	bounds[2] = xs;
	bounds[3] = xr;

	for (int x = 0; x < width; x++)
	{
		double v;
		if (x < xa)
			v = (double)(x + 1) / xa;	// attack is linear on the SID
		else if (x < xd)
		{
			double t = (double)(x - xa + 1) / (xd - xa);
			v = sus + (1.0 - sus) * exp(-4.0 * t) * (1.0 - t);	// exponential-ish, lands on sustain
		}
		else if (x < xs)
			v = sus;
		else if (x < xr)
		{
			double t = (double)(x - xs + 1) / (xr - xs);
			v = sus * exp(-4.0 * t) * (1.0 - t);
		}
		else
			v = 0;
		int l = (int)(v * maxLevel + 0.5);
		if (l < 0) l = 0;
		if (l > maxLevel) l = maxLevel;
		level[x] = (unsigned char)l;
	}
}
