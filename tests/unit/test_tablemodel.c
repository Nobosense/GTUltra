//
// Unit tests for src/gtablemodel.c (wave/pulse/filter table simulation + decoding).
// Examples are taken from the table documentation in
// "readme - OriginalGT2 Documentation.txt" (section 3.4).
// Build + run: `make unit-test` from the repository root.
//

#include "goattrk2.h"

static int failures = 0;
static int checks = 0;

#define CHECK(cond) do { checks++; if (!(cond)) { failures++; \
	printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); } } while (0)
#define CHECK_EQ(a, b) do { long _a = (long)(a), _b = (long)(b); checks++; if (_a != _b) { failures++; \
	printf("FAIL %s:%d: %s == %s (%ld != %ld)\n", __FILE__, __LINE__, #a, #b, _a, _b); } } while (0)
#define CHECK_STR(a, b) do { checks++; if (strcmp((a), (b))) { failures++; \
	printf("FAIL %s:%d: \"%s\" != \"%s\"\n", __FILE__, __LINE__, (a), (b)); } } while (0)

static unsigned char l[MAX_TABLELEN], r[MAX_TABLELEN];

// load steps starting at 1-based position `at`
static void loadSteps(int at, const unsigned char (*steps)[2], int count)
{
	memset(l, 0, sizeof(l));
	memset(r, 0, sizeof(r));
	for (int i = 0; i < count; i++)
	{
		l[at - 1 + i] = steps[i][0];
		r[at - 1 + i] = steps[i][1];
	}
}

static void test_wave_flute(void)
{
	// 01: 41 00 / 02: 11 00 / 03: FF 00 - pulse on the first tick, triangle after
	static const unsigned char t[][2] = { { 0x41, 0x00 }, { 0x11, 0x00 }, { 0xff, 0x00 } };
	TM_WAVEFRAME f[6];
	loadSteps(1, t, 3);
	int run = tmSimWave(l, r, 1, 6, f);
	CHECK_EQ(f[0].wave, 0x41);
	CHECK_EQ(f[0].noteMode, 1);
	CHECK_EQ(f[0].note, 0);
	CHECK_EQ(f[1].wave, 0x11);
	CHECK_EQ(f[2].wave, 0x11);	// stopped: waveform stays
	CHECK_EQ(f[2].step, 0);
	CHECK_EQ(run, 2);
}

static void test_wave_delayed_arpeggio(void)
{
	// 01: 21 00 / 02: 02 03 / 03: 02 07 / 04: 02 00 / 05: FF 02
	// minor chord, each step 3 ticks, looping
	static const unsigned char t[][2] = { { 0x21, 0x00 }, { 0x02, 0x03 }, { 0x02, 0x07 }, { 0x02, 0x00 }, { 0xff, 0x02 } };
	TM_WAVEFRAME f[16];
	loadSteps(1, t, 5);
	CHECK_EQ(tmSimWave(l, r, 1, 16, f), 16);	// loops forever
	CHECK_EQ(f[0].wave, 0x21);
	CHECK_EQ(f[0].note, 0);
	// frames 1,2 hold, frame 3 applies +3
	CHECK_EQ(f[1].noteMode, 0);
	CHECK_EQ(f[2].noteMode, 0);
	CHECK_EQ(f[3].noteMode, 1);
	CHECK_EQ(f[3].note, 3);
	CHECK_EQ(f[6].note, 7);
	CHECK_EQ(f[9].note, 0);
	CHECK_EQ(f[12].note, 3);	// looped back to step 2
	CHECK_EQ(f[12].step, 2);
}

static void test_wave_absolute_and_negative_notes(void)
{
	// snaredrum: 81 D0 / 41 AA / ... and a negative relative note
	static const unsigned char t[][2] = { { 0x81, 0xD0 }, { 0x41, 0x74 }, { 0x80, 0x80 }, { 0xE1, 0x00 }, { 0xF6, 0x2A }, { 0xff, 0x00 } };
	TM_WAVEFRAME f[8];
	loadSteps(1, t, 6);
	tmSimWave(l, r, 1, 8, f);
	CHECK_EQ(f[0].noteMode, 2);
	CHECK_EQ(f[0].note, 0x50);	// D0 & 7F
	CHECK_EQ(f[1].note, -12);	// 74 = -12
	CHECK_EQ(f[2].noteMode, 0);	// 80 = keep pitch
	CHECK_EQ(f[2].wave, 0x80);
	CHECK_EQ(f[3].wave, 0x01);	// E1: silent, gate on
	CHECK_EQ(f[4].command, 6);	// F6 2A: set SR
	CHECK_EQ(f[4].noteMode, 0);	// commands don't change pitch
	CHECK_EQ(f[5].step, 0);
}

static void test_pulse_loop(void)
{
	// 01: 80 10 / 02: 20 40 / 03: 40 E0 / 04: 40 20 / 05: FF 03
	static const unsigned char t[][2] = { { 0x80, 0x10 }, { 0x20, 0x40 }, { 0x40, 0xE0 }, { 0x40, 0x20 }, { 0xff, 0x03 } };
	TM_MODFRAME f[300];
	loadSteps(1, t, 5);
	CHECK_EQ(tmSimPulse(l, r, 1, 300, f), 300);
	CHECK_EQ(f[0].value, 0x010);
	CHECK_EQ(f[1].value, 0x050);	// first modulation tick
	CHECK_EQ(f[32].value, 0x010 + 32 * 0x40);	// after 32 ticks up
	CHECK_EQ(f[33].value, 0x810 - 0x20);	// first down tick
	CHECK_EQ(f[96].value, 0x810 - 64 * 0x20);
	CHECK_EQ(f[160].value, 0x010 + 64 * 0x20);	// up again
	CHECK_EQ(f[161].step, 3);	// jumped back to step 3
	CHECK_EQ(f[161].value, f[160].value - 0x20);
}

static void test_pulse_wraps_at_12_bits(void)
{
	static const unsigned char t[][2] = { { 0x8F, 0xF0 }, { 0x02, 0x10 }, { 0xff, 0x00 } };
	TM_MODFRAME f[5];
	loadSteps(1, t, 3);
	tmSimPulse(l, r, 1, 5, f);
	CHECK_EQ(f[0].value, 0xFF0);
	CHECK_EQ(f[1].value, 0x000);	// FF0 + 10 wraps
	CHECK_EQ(f[2].value, 0x010);
	CHECK_EQ(f[3].step, 0);
}

static void test_pulse_time_00_is_256_ticks(void)
{
	// player.s decrements the step time after modulating, so 00 wraps to 256 ticks
	static const unsigned char t[][2] = { { 0x88, 0x00 }, { 0x00, 0x01 }, { 0xff, 0x00 } };
	TM_MODFRAME f[300];
	char b[48];
	loadSteps(1, t, 3);
	tmSimPulse(l, r, 1, 300, f);
	CHECK_EQ(f[1].value, 0x801);
	CHECK_EQ(f[256].value, 0x800 + 256);
	CHECK_EQ(f[256].step, 2);
	CHECK_EQ(f[257].step, 0);
	tmDescribe(PTBL, 0x00, 0x23, b, sizeof(b));
	CHECK_STR(b, "256 ticks speed +35 (C64)");
}

static void test_filter_sweep(void)
{
	// 01: A0 87 / 02: 00 00 / 03: 7F 01 / 04: 7F 01 / 05: 7F FF / 06: 7F FF / 07: FF 03
	static const unsigned char t[][2] = { { 0xA0, 0x87 }, { 0x00, 0x00 }, { 0x7F, 0x01 }, { 0x7F, 0x01 },
		{ 0x7F, 0xFF }, { 0x7F, 0xFF }, { 0xff, 0x03 } };
	TM_MODFRAME f[600];
	loadSteps(1, t, 7);
	CHECK_EQ(tmSimFilter(l, r, 1, 600, f), 600);
	CHECK_EQ(f[0].type, 0x20);	// bandpass
	CHECK_EQ(f[0].ctrl, 0x87);
	CHECK_EQ(f[0].value, 0x00);	// cutoff set on the same frame
	CHECK_EQ(f[1].value, 0x01);
	CHECK_EQ(f[254].value, 0xFE);	// 254 up ticks
	CHECK_EQ(f[255].value, 0xFD);	// then down
	CHECK_EQ(f[508].value, 0x00);	// back to start
	CHECK_EQ(f[509].value, 0x01);	// and looping up again
}

static void test_filter_type_change(void)
{
	// 01: C0 F2 / 02: 00 F0 / 03: 90 F2 / 04: 00 50 / 05: FF 00
	static const unsigned char t[][2] = { { 0xC0, 0xF2 }, { 0x00, 0xF0 }, { 0x90, 0xF2 }, { 0x00, 0x50 }, { 0xff, 0x00 } };
	TM_MODFRAME f[4];
	loadSteps(1, t, 5);
	tmSimFilter(l, r, 1, 4, f);
	CHECK_EQ(f[0].type, 0x40);
	CHECK_EQ(f[0].value, 0xF0);
	CHECK_EQ(f[1].type, 0x10);
	CHECK_EQ(f[1].value, 0x50);
	CHECK_EQ(f[2].step, 0);
	CHECK_EQ(f[2].value, 0x50);	// stays after stop
}

static void test_program_and_offsets(void)
{
	static const unsigned char t[][2] = { { 0x21, 0x00 }, { 0xff, 0x00 }, { 0x41, 0x00 }, { 0x11, 0x00 }, { 0xff, 0x03 } };
	int pos[10];
	loadSteps(1, t, 5);
	CHECK_EQ(tmProgram(l, 3, pos, 10), 3);
	CHECK_EQ(pos[0], 3);
	CHECK_EQ(pos[2], 5);
	CHECK_EQ(tmProgram(l, 1, pos, 10), 2);
	CHECK_EQ(tmProgram(l, 0, pos, 10), 0);	// pointer 00 = no table

	TM_MODFRAME m[3];
	CHECK_EQ(tmSimPulse(l, r, 0, 3, m), 0);
	CHECK_EQ(m[2].value, TM_UNSET);
}

static void test_descriptions(void)
{
	char b[64];
	tmDescribe(WTBL, 0x41, 0x00, b, sizeof(b)); CHECK_STR(b, "PUL GAT  +0");
	tmDescribe(WTBL, 0x81, 0xDF, b, sizeof(b)); CHECK_STR(b, "NOI GAT  =B-7");
	tmDescribe(WTBL, 0x02, 0x74, b, sizeof(b)); CHECK_STR(b, "delay 2  -12");
	tmDescribe(WTBL, 0x00, 0x80, b, sizeof(b)); CHECK_STR(b, "same wave");
	tmDescribe(WTBL, 0xF6, 0x2A, b, sizeof(b)); CHECK_STR(b, "cmd 6: set SR 2A");
	tmDescribe(WTBL, 0xFF, 0x02, b, sizeof(b)); CHECK_STR(b, "jump to 02");
	tmDescribe(WTBL, 0xFF, 0x00, b, sizeof(b)); CHECK_STR(b, "stop");
	tmDescribe(PTBL, 0x88, 0x00, b, sizeof(b)); CHECK_STR(b, "set width 800 (50%)");
	tmDescribe(PTBL, 0x40, 0xE0, b, sizeof(b)); CHECK_STR(b, " 64 ticks  speed -32");
	tmDescribe(FTBL, 0x90, 0xF1, b, sizeof(b)); CHECK_STR(b, "LP res F chn 1");
	tmDescribe(FTBL, 0x80, 0x00, b, sizeof(b)); CHECK_STR(b, "no pass res 0 chn 0");
	tmDescribe(FTBL, 0x00, 0x40, b, sizeof(b)); CHECK_STR(b, "cutoff 40");
	tmNoteName(0, b, sizeof(b)); CHECK_STR(b, "C-0");
	tmNoteName(95, b, sizeof(b)); CHECK_STR(b, "B-7");
}

int main(void)
{
	test_wave_flute();
	test_wave_delayed_arpeggio();
	test_wave_absolute_and_negative_notes();
	test_pulse_loop();
	test_pulse_wraps_at_12_bits();
	test_pulse_time_00_is_256_ticks();
	test_filter_sweep();
	test_filter_type_change();
	test_program_and_offsets();
	test_descriptions();

	printf("test_tablemodel: %d checks, %d failures\n", checks, failures);
	return failures ? 1 : 0;
}
