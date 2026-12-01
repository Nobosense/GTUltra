//
// GTUltra wave/pulse/filter table model - see gtablemodel.h
//

#define GTABLEMODEL_C

#include "goattrk2.h"

#define L(p) (l[(p) - 1])
#define R(p) (r[(p) - 1])

static int validPos(int p)
{
	return p >= 1 && p <= MAX_TABLELEN;
}

int tmSimWave(const unsigned char *l, const unsigned char *r, int start, int frames, TM_WAVEFRAME *out)
{
	int ptr = validPos(start) ? start : 0;
	int wave = TM_UNSET;
	int wavetime = 0;
	int running = 0;

	for (int f = 0; f < frames; f++)
	{
		TM_WAVEFRAME *o = &out[f];
		o->noteMode = 0;
		o->note = 0;
		o->command = -1;
		o->step = ptr;

		if (ptr)
		{
			running = f + 1;
			unsigned char w = L(ptr);
			unsigned char n = R(ptr);
			int advance = 1;

			if (w > WAVELASTDELAY)
			{
				if (w < WAVESILENT)
					wave = w;
				else if (w <= WAVELASTSILENT)
					wave = w & 0xf;
				else if (w <= WAVELASTCMD)
					o->command = w & 0xf;
			}
			else if (wavetime != w)
			{
				wavetime++;	// delay step: hold this frame
				advance = 0;
			}

			if (advance)
			{
				wavetime = 0;
				ptr++;
				if (!validPos(ptr))
					ptr = 0;
				else if (L(ptr) == 0xff)
					ptr = validPos(R(ptr)) ? R(ptr) : 0;

				if (o->command < 0 && n != 0x80)
				{
					if (n < 0x80)
					{
						o->noteMode = 1;
						o->note = (n >= 0x60) ? n - 0x80 : n;	// 60-7F wrap to negative offsets
					}
					else
					{
						o->noteMode = 2;
						o->note = n & 0x7f;
					}
				}
			}
		}
		o->wave = wave;
	}
	return running;
}

int tmSimPulse(const unsigned char *l, const unsigned char *r, int start, int frames, TM_MODFRAME *out)
{
	int ptr = validPos(start) ? start : 0;
	int pulse = TM_UNSET;
	int pulsetime = 0;
	int running = 0;

	for (int f = 0; f < frames; f++)
	{
		if (ptr && L(ptr) == 0xff)
			ptr = validPos(R(ptr)) ? R(ptr) : 0;

		out[f].step = ptr;
		if (ptr)
		{
			running = f + 1;
			if (!pulsetime)
			{
				if (L(ptr) >= 0x80)
				{
					pulse = ((L(ptr) & 0xf) << 8) | R(ptr);
					ptr++;
					if (!validPos(ptr)) ptr = 0;
				}
				else
					pulsetime = L(ptr) ? L(ptr) : 256;	// player.s: time 00 wraps to 256 ticks
			}
			if (pulsetime && ptr)
			{
				unsigned char speed = R(ptr);
				if (pulse == TM_UNSET)
					pulse = 0;
				pulse += speed;
				if (speed >= 0x80)
					pulse -= 0x100;
				pulse &= 0xfff;
				pulsetime--;
				if (!pulsetime)
				{
					ptr++;
					if (!validPos(ptr)) ptr = 0;
				}
			}
		}
		out[f].value = pulse;
		out[f].type = TM_UNSET;
		out[f].ctrl = TM_UNSET;
	}
	return running;
}

int tmSimFilter(const unsigned char *l, const unsigned char *r, int start, int frames, TM_MODFRAME *out)
{
	int ptr = validPos(start) ? start : 0;
	int cutoff = TM_UNSET, type = TM_UNSET, ctrl = TM_UNSET;
	int time = 0;
	int running = 0;

	for (int f = 0; f < frames; f++)
	{
		if (ptr && L(ptr) == 0xff)
			ptr = validPos(R(ptr)) ? R(ptr) : 0;

		out[f].step = ptr;
		if (ptr)
		{
			running = f + 1;
			if (!time)
			{
				if (L(ptr) >= 0x80)
				{
					type = L(ptr) & 0x70;
					ctrl = R(ptr);
					ptr++;
					if (validPos(ptr) && L(ptr) == 0x00)	// set cutoff on the same frame
					{
						cutoff = R(ptr);
						ptr++;
					}
					if (!validPos(ptr)) ptr = 0;
				}
				else if (L(ptr))
					time = L(ptr);
				else
				{
					cutoff = R(ptr);
					ptr++;
					if (!validPos(ptr)) ptr = 0;
				}
			}
			if (time && ptr)
			{
				if (cutoff == TM_UNSET)
					cutoff = 0;
				cutoff = (cutoff + R(ptr)) & 0xff;
				time--;
				if (!time)
				{
					ptr++;
					if (!validPos(ptr)) ptr = 0;
				}
			}
		}
		out[f].value = cutoff;
		out[f].type = type;
		out[f].ctrl = ctrl;
	}
	return running;
}

int tmProgram(const unsigned char *l, int start, int *pos, int maxSteps)
{
	int n = 0;
	for (int p = start; validPos(p) && n < maxSteps; p++)
	{
		pos[n++] = p;
		if (L(p) == 0xff)
			break;
	}
	return n;
}

void tmNoteName(int note, char *buf, size_t size)
{
	static const char *names[12] = { "C-", "C#", "D-", "D#", "E-", "F-", "F#", "G-", "G#", "A-", "A#", "B-" };
	if (note < 0) note = 0;
	snprintf(buf, size, "%s%d", names[note % 12], note / 12);
}

static void waveNames(unsigned char w, char *buf, size_t size)
{
	snprintf(buf, size, "%s%s%s%s%s%s%s%s",
		(w & 0x80) ? "NOI " : "", (w & 0x40) ? "PUL " : "", (w & 0x20) ? "SAW " : "", (w & 0x10) ? "TRI " : "",
		(w & 0x08) ? "TST " : "", (w & 0x04) ? "RNG " : "", (w & 0x02) ? "SYN " : "", (w & 0x01) ? "GAT" : "");
	size_t len = strlen(buf);
	if (len && buf[len - 1] == ' ')
		buf[len - 1] = 0;
	if (!buf[0])
		snprintf(buf, size, "(no bits)");
}

static const char *cmdNames[16] = { "gtu-special", "porta up", "porta down", "toneporta", "vibrato",
	"set AD", "set SR", "set wave", "(illegal 8)", "pulse ptr", "filter ptr", "filter ctrl", "cutoff",
	"master vol", "(illegal E)", "" };

void tmDescribe(int table, unsigned char l, unsigned char r, char *buf, size_t size)
{
	char a[32], b[16];

	if (l == 0xff)
	{
		if (r)
			snprintf(buf, size, "jump to %02X", r);
		else
			snprintf(buf, size, "stop");
		return;
	}

	switch (table)
	{
	case WTBL:
		if (l >= WAVECMD)
		{
			snprintf(buf, size, "cmd %X: %s %02X", l & 0xf, cmdNames[l & 0xf], r);
			return;
		}
		if (l == 0)
			snprintf(a, sizeof(a), "same wave");
		else if (l <= WAVELASTDELAY)
			snprintf(a, sizeof(a), "delay %d", l);
		else if (l >= WAVESILENT)
		{
			waveNames(l & 0xf, b, sizeof(b));
			snprintf(a, sizeof(a), "silent %s", b);
		}
		else
			waveNames(l, a, sizeof(a));

		if (r == 0x80)
			snprintf(buf, size, "%s", a);
		else if (r < 0x80)
		{
			int n = (r >= 0x60) ? r - 0x80 : r;
			snprintf(buf, size, "%s  %+d", a, n);
		}
		else
		{
			tmNoteName(r & 0x7f, b, sizeof(b));
			snprintf(buf, size, "%s  =%s", a, b);
		}
		return;

	case PTBL:
		if (l >= 0x80)
			snprintf(buf, size, "set width %X%02X (%d%%)", l & 0xf, r, (((l & 0xf) << 8) | r) * 100 / 0xfff);
		else if (l)
			snprintf(buf, size, "%3d ticks  speed %+d", l, (signed char)r);
		else
			snprintf(buf, size, "256 ticks speed %+d (C64)", (signed char)r);
		return;

	case FTBL:
		if (l >= 0x80)
		{
			int t = l & 0x70;
			snprintf(a, sizeof(a), "%s%s%s", (t & 0x10) ? "LP" : "", (t & 0x20) ? "BP" : "", (t & 0x40) ? "HP" : "");
			snprintf(buf, size, "%s res %X chn %X", t ? a : "no pass", r >> 4, r & 0xf);
		}
		else if (l)
			snprintf(buf, size, "%3d ticks  speed %+d", l, (signed char)r);
		else
			snprintf(buf, size, "cutoff %02X", r);
		return;
	}
	snprintf(buf, size, "%02X %02X", l, r);
}
