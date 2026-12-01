//
// Unit tests for src/ginstrmodel.c (instrument editor field model + envelope).
// Build + run: `make unit-test` from the repository root.
//

#include "goattrk2.h"

static int failures = 0;
static int checks = 0;

#define CHECK(cond) do { checks++; if (!(cond)) { failures++; \
	printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); } } while (0)
#define CHECK_EQ(a, b) do { long _a = (long)(a), _b = (long)(b); checks++; if (_a != _b) { failures++; \
	printf("FAIL %s:%d: %s == %s (%ld != %ld)\n", __FILE__, __LINE__, #a, #b, _a, _b); } } while (0)

static const IVFIELD_DEF attack = { IVF_NIBBLE, offsetof(INSTR, ad), 4, 0xf, 0 };
static const IVFIELD_DEF decay = { IVF_NIBBLE, offsetof(INSTR, ad), 0, 0xf, 0 };
static const IVFIELD_DEF sustain = { IVF_NIBBLE, offsetof(INSTR, sr), 4, 0xf, 0 };
static const IVFIELD_DEF ticks = { IVF_BITS, offsetof(INSTR, gatetimer), 0, 0x3f, 0 };
static const IVFIELD_DEF hardRestart = { IVF_BIT, offsetof(INSTR, gatetimer), 7, 1, 1 };
static const IVFIELD_DEF gateOff = { IVF_BIT, offsetof(INSTR, gatetimer), 6, 1, 1 };
static const IVFIELD_DEF noise = { IVF_BIT, offsetof(INSTR, firstwave), 7, 1, 0 };
static const IVFIELD_DEF wavePtr = { IVF_BYTE, offsetof(INSTR, ptr) + WTBL, 0, 0xff, 0 };
static const IVFIELD_DEF pan = { IVF_BYTE, offsetof(INSTR, pan), 0, 0xff, 0 };

static void test_layout_matches_classic_editor(void)
{
	// The view sets editorInfo.eipos = field offset, so the INSTR byte order must
	// match the classic panel's eipos numbering (0=AD ... 9=pan).
	CHECK_EQ(offsetof(INSTR, ad), 0);
	CHECK_EQ(offsetof(INSTR, sr), 1);
	CHECK_EQ(offsetof(INSTR, ptr) + WTBL, 2);
	CHECK_EQ(offsetof(INSTR, ptr) + STBL, 5);
	CHECK_EQ(offsetof(INSTR, vibdelay), 6);
	CHECK_EQ(offsetof(INSTR, gatetimer), 7);
	CHECK_EQ(offsetof(INSTR, firstwave), 8);
	CHECK_EQ(offsetof(INSTR, pan), 9);
}

static void test_nibbles(void)
{
	INSTR ins;
	memset(&ins, 0, sizeof(ins));
	ins.ad = 0x4A;

	CHECK_EQ(ivGet(&ins, &attack), 4);
	CHECK_EQ(ivGet(&ins, &decay), 0xA);

	ivSet(&ins, &attack, 0xC);
	CHECK_EQ(ins.ad, 0xCA);	// decay kept
	ivSet(&ins, &decay, 3);
	CHECK_EQ(ins.ad, 0xC3);	// attack kept

	ivSet(&ins, &attack, 99);	// clamped
	CHECK_EQ(ins.ad, 0xF3);
	ivSet(&ins, &decay, -5);
	CHECK_EQ(ins.ad, 0xF0);

	ivSet(&ins, &sustain, 7);
	CHECK_EQ(ins.sr, 0x70);
	CHECK_EQ(ins.ad, 0xF0);	// other bytes untouched
}

static void test_gate_timer_bits(void)
{
	INSTR ins;
	memset(&ins, 0, sizeof(ins));
	ins.gatetimer = 0x02;

	// bits clear = hard restart and gate-off enabled (shown "on")
	CHECK_EQ(ivGet(&ins, &hardRestart), 1);
	CHECK_EQ(ivGet(&ins, &gateOff), 1);

	ivToggle(&ins, &hardRestart);
	CHECK_EQ(ins.gatetimer, 0x82);
	CHECK_EQ(ivGet(&ins, &hardRestart), 0);

	ivToggle(&ins, &gateOff);
	CHECK_EQ(ins.gatetimer, 0xC2);

	ivSet(&ins, &ticks, 0x3f);
	CHECK_EQ(ins.gatetimer, 0xFF);	// flags kept
	ivSet(&ins, &ticks, 0x50);	// clamped to 6 bits
	CHECK_EQ(ins.gatetimer & 0x3f, 0x3f);
	ivSet(&ins, &ticks, 1);
	CHECK_EQ(ins.gatetimer, 0xC1);

	ivToggle(&ins, &hardRestart);
	ivToggle(&ins, &gateOff);
	CHECK_EQ(ins.gatetimer, 0x01);
}

static void test_wave_bits_and_bytes(void)
{
	INSTR ins;
	memset(&ins, 0, sizeof(ins));
	ins.firstwave = 0x09;
	ivToggle(&ins, &noise);
	CHECK_EQ(ins.firstwave, 0x89);
	ivToggle(&ins, &noise);
	CHECK_EQ(ins.firstwave, 0x09);

	ivSet(&ins, &wavePtr, 0x1B);
	CHECK_EQ(ins.ptr[WTBL], 0x1B);
	CHECK_EQ(ins.ptr[PTBL], 0);
	ivSet(&ins, &wavePtr, 300);
	CHECK_EQ(ins.ptr[WTBL], 0xFF);
	ivSet(&ins, &pan, 0x77);
	CHECK_EQ(ins.pan, 0x77);
}

static void test_timings(void)
{
	char buf[16];
	CHECK_EQ(ivAttackMs(0), 2);
	CHECK_EQ(ivAttackMs(0xF), 8000);
	CHECK_EQ(ivDecayReleaseMs(0), 6);
	CHECK_EQ(ivDecayReleaseMs(0xF), 24000);
	for (int i = 1; i < 16; i++)
	{
		CHECK(ivAttackMs(i) > ivAttackMs(i - 1));
		CHECK(ivDecayReleaseMs(i) > ivDecayReleaseMs(i - 1));
	}
	ivFormatMs(38, buf, sizeof(buf));
	CHECK(!strcmp(buf, "38ms"));
	ivFormatMs(1500, buf, sizeof(buf));
	CHECK(!strcmp(buf, "1.5s"));
	ivFormatMs(24000, buf, sizeof(buf));
	CHECK(!strcmp(buf, "24s"));
}

static void test_envelope_shape(void)
{
	enum { W = 318, H = 100 };
	unsigned char level[W];
	int b[4];

	// A/D CC, S/R AF: slow rise, decay to sustain A, slow release
	ivEnvelope(0xCC, 0xAF, W, H, level, b);
	CHECK(b[0] > 0 && b[0] < b[1] && b[1] < b[2] && b[2] < b[3] && b[3] <= W);
	for (int x = 1; x < b[0]; x++)
		CHECK(level[x] >= level[x - 1]);	// attack rises
	CHECK_EQ(level[b[0] - 1], H);	// reaches full volume
	CHECK_EQ(level[(b[1] + b[2]) / 2], (int)(10 / 15.0 * H + 0.5));	// sustain level
	for (int x = b[2] + 1; x < b[3]; x++)
		CHECK(level[x] <= level[x - 1]);	// release falls
	CHECK_EQ(level[W - 1], 0);

	// sustain 0: silent after decay
	ivEnvelope(0x09, 0x00, W, H, level, b);
	CHECK_EQ(level[(b[1] + b[2]) / 2], 0);

	// a slower setting is drawn wider
	int fast[4], slow[4];
	ivEnvelope(0x00, 0xF0, W, H, level, fast);
	ivEnvelope(0xF0, 0xF0, W, H, level, slow);
	CHECK(slow[0] > fast[0]);

	// slowest everything still fits the width
	ivEnvelope(0xFF, 0xFF, W, H, level, b);
	CHECK(b[3] <= W);
}

int main(void)
{
	test_layout_matches_classic_editor();
	test_nibbles();
	test_gate_timer_bits();
	test_wave_bits_and_bytes();
	test_timings();
	test_envelope_shape();

	printf("test_instrmodel: %d checks, %d failures\n", checks, failures);
	return failures ? 1 : 0;
}
