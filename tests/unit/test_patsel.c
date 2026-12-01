//
// Unit tests for src/gpatsel.c (multi-channel pattern block selection).
//
// gpatsel.c only depends on a few editor globals, so they are stubbed here and
// the module is linked on its own (no SDL window, no audio, no player).
// Build + run: `make unit-test` from the repository root.
//

#include "goattrk2.h"

// ---- stubs for the editor globals / functions gpatsel.c uses ----------------
EDITOR_INFO editorInfo;
unsigned char pattern[MAX_PATT][MAX_PATTROWS * 4 + 4];
int pattlen[MAX_PATT];
char infoTextBuffer[256];
int forceInfoLine;

static int dirty[MAX_PATT];

void undoAreaSetCheckForChange(int areaType, int areaIndex, int onOff)
{
	if (areaType == UNDO_AREA_PATTERN && onOff == UNDO_AREA_DIRTY_CHECK)
		dirty[areaIndex]++;
}

// Same mapping as gplay.c
int getActualChannel(int currentSong, int channel)
{
	if (editorInfo.maxSIDChannels > 6)
		return (channel % 6) + 6 * (currentSong & 1);
	return channel;
}

// ---- tiny assertion helpers --------------------------------------------------
static int failures = 0;
static int checks = 0;

#define CHECK(cond) do { checks++; if (!(cond)) { failures++; \
	printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); } } while (0)
#define CHECK_EQ(a, b) do { long _a = (long)(a), _b = (long)(b); checks++; if (_a != _b) { failures++; \
	printf("FAIL %s:%d: %s == %s (%ld != %ld)\n", __FILE__, __LINE__, #a, #b, _a, _b); } } while (0)

static GTOBJECT gt;

#define NOTE(n) (FIRSTNOTE + (n))

static unsigned char *cell(int pat, int row)
{
	return &pattern[pat][row * 4];
}

static void setCell(int pat, int row, int note, int ins, int cmd, int data)
{
	unsigned char *p = cell(pat, row);
	p[0] = note; p[1] = ins; p[2] = cmd; p[3] = data;
}

// 6 channels, channel c plays pattern 10+c, 16 rows each, all empty
static void reset(void)
{
	memset(&editorInfo, 0, sizeof(editorInfo));
	memset(pattern, 0, sizeof(pattern));
	memset(pattlen, 0, sizeof(pattlen));
	memset(&gt, 0, sizeof(gt));
	memset(dirty, 0, sizeof(dirty));

	editorInfo.maxSIDChannels = 6;
	editorInfo.epmarkchn = -1;
	editorInfo.epmarkchnfrom = -1;
	editorInfo.epmarkchnto = -1;

	for (int c = 0; c < MAX_PLAY_CH; c++)
		gt.editorUndoInfo.editorInfo[c].epnum = 10 + c;
	for (int p = 0; p < MAX_PATT; p++)
	{
		pattlen[p] = 16;
		for (int r = 0; r < 16; r++)
			setCell(p, r, REST, 0, 0, 0);
		pattern[p][16 * 4] = ENDPATT;
	}
	patSelInvalidateClipboard();
}

static void test_selection_model(void)
{
	PATSEL_RANGE r;
	reset();

	CHECK(!patSelGetRange(&r));
	CHECK(!patSelIsMulti());

	// drag from (ch3,row8) up-left to (ch1,row2): range is normalised
	patSelSetBlock(&gt, 3, 8, 1, 2);
	CHECK(patSelIsMulti());
	CHECK(patSelGetRange(&r));
	CHECK_EQ(r.ch0, 1); CHECK_EQ(r.ch1, 3);
	CHECK_EQ(r.row0, 2); CHECK_EQ(r.row1, 8);
	CHECK(patSelContains(2, 5));
	CHECK(!patSelContains(4, 5));
	CHECK(!patSelContains(2, 9));

	// a click without movement clears the selection
	patSelSetBlock(&gt, 2, 4, 2, 4);
	CHECK(!patSelGetRange(&r));

	// same-channel drag is an ordinary single-channel mark
	patSelSetBlock(&gt, 2, 1, 2, 5);
	CHECK(!patSelIsMulti());
	CHECK(patSelGetRange(&r));
	CHECK_EQ(r.ch0, 2); CHECK_EQ(r.ch1, 2);

	// legacy code moving the mark to another channel drops the block
	patSelSetBlock(&gt, 0, 0, 3, 3);
	CHECK(patSelIsMulti());
	editorInfo.epmarkchn = 4;
	CHECK(!patSelIsMulti());
	CHECK(patSelContains(4, 1));
	CHECK(!patSelContains(0, 1));

	// legacy code clearing the mark clears everything
	patSelSetBlock(&gt, 0, 0, 3, 3);
	editorInfo.epmarkchn = -1;
	CHECK(!patSelGetRange(&r));
}

static void test_three_channel_song_clamps_range(void)
{
	PATSEL_RANGE r;
	reset();
	editorInfo.maxSIDChannels = 3;
	CHECK_EQ(patSelMaxChannels(), 3);
	patSelSetBlock(&gt, 0, 0, 5, 3);
	CHECK(patSelGetRange(&r));
	CHECK_EQ(r.ch1, 2);
}

static void test_twelve_channel_mode_uses_display_channels(void)
{
	reset();
	editorInfo.maxSIDChannels = 12;
	editorInfo.esnum = 1;	// odd subtune -> actual channels 6-11
	patSelSetBlock(&gt, 1, 0, 2, 3);
	CHECK_EQ(editorInfo.epmarkchn, 7);	// stored as actual channel like the legacy code
	CHECK(patSelIsMulti());
	CHECK(patSelContains(7, 2));	// display code passes actual channel numbers
	CHECK(patSelContains(8, 2));
	CHECK(!patSelContains(9, 2));

	setCell(17, 0, NOTE(12), 1, 0, 0);	// display ch1 -> actual 7 -> pattern 17
	CHECK(patSelTranspose(&gt, 1));
	CHECK_EQ(cell(17, 0)[0], NOTE(13));
}

static void test_copy_paste_block(void)
{
	reset();
	setCell(10, 2, NOTE(24), 1, 0, 0);
	setCell(11, 3, REST, 0, CMD_SETAD, 0x44);
	setCell(12, 4, NOTE(30), 2, CMD_SETWAVE, 0x41);

	patSelSetBlock(&gt, 0, 2, 2, 4);
	CHECK(patSelCopy(&gt, 0));
	CHECK(patSelHasClipboard());

	editorInfo.epchn = 3;
	editorInfo.eppos = 10;
	CHECK(patSelPaste(&gt, 0));

	CHECK_EQ(cell(13, 10)[0], NOTE(24));
	CHECK_EQ(cell(13, 10)[1], 1);
	CHECK_EQ(cell(14, 11)[2], CMD_SETAD);
	CHECK_EQ(cell(14, 11)[3], 0x44);
	CHECK_EQ(cell(15, 12)[0], NOTE(30));
	CHECK_EQ(cell(15, 12)[3], 0x41);
	CHECK_EQ(editorInfo.eppos, 13);	// cursor advances past the pasted rows
	CHECK(dirty[13] && dirty[14] && dirty[15]);
	CHECK(!dirty[10]);	// copy alone touches nothing

	// source is untouched by copy
	CHECK_EQ(cell(10, 2)[0], NOTE(24));
}

static void test_paste_is_clipped_to_pattern_and_channels(void)
{
	reset();
	pattlen[15] = 4;
	pattern[15][4 * 4] = ENDPATT;
	for (int c = 10; c <= 12; c++)
		for (int r = 0; r < 6; r++)
			setCell(c, r, NOTE(r), 1, 0, 0);

	patSelSetBlock(&gt, 0, 0, 2, 5);
	patSelCopy(&gt, 0);
	editorInfo.epchn = 4;	// only ch4 and ch5 exist to the right
	editorInfo.eppos = 1;
	patSelPaste(&gt, 0);

	CHECK_EQ(cell(14, 1)[0], NOTE(0));
	CHECK_EQ(cell(14, 6)[0], NOTE(5));
	CHECK_EQ(cell(15, 3)[0], NOTE(2));
	CHECK_EQ(pattern[15][4 * 4], ENDPATT);	// never writes over the end marker
	CHECK_EQ(cell(16, 1)[0], REST);	// no 7th channel in a 6-channel song
}

static void test_cut_and_clear(void)
{
	reset();
	setCell(10, 1, NOTE(5), 3, CMD_SETSR, 0xF0);
	setCell(11, 1, NOTE(6), 3, 0, 0);

	patSelSetBlock(&gt, 0, 0, 1, 2);
	CHECK(patSelCopy(&gt, 1));
	CHECK_EQ(cell(10, 1)[0], REST);
	CHECK_EQ(cell(10, 1)[1], 0);
	CHECK_EQ(cell(10, 1)[2], 0);
	CHECK_EQ(cell(11, 1)[0], REST);
	CHECK(dirty[10] && dirty[11]);

	editorInfo.epchn = 0;
	editorInfo.eppos = 0;
	patSelPaste(&gt, 0);
	CHECK_EQ(cell(10, 1)[0], NOTE(5));
	CHECK_EQ(cell(10, 1)[3], 0xF0);

	CHECK(patSelClear(&gt));
	CHECK_EQ(cell(10, 1)[0], REST);
	CHECK_EQ(cell(11, 1)[0], REST);
}

static void test_mix_paste_only_fills_empty_fields(void)
{
	reset();
	setCell(10, 0, NOTE(1), 2, CMD_SETAD, 0x11);
	patSelSetBlock(&gt, 0, 0, 1, 0);
	patSelCopy(&gt, 0);

	setCell(12, 0, NOTE(9), 0, CMD_SETWAVE, 0x21);	// note + command present, no instrument
	editorInfo.epchn = 2;
	editorInfo.eppos = 0;
	patSelPaste(&gt, 1);

	CHECK_EQ(cell(12, 0)[0], NOTE(9));	// kept
	CHECK_EQ(cell(12, 0)[1], 2);		// filled
	CHECK_EQ(cell(12, 0)[2], CMD_SETWAVE);	// kept
	CHECK_EQ(cell(12, 0)[3], 0x21);
}

static void test_transpose(void)
{
	reset();
	setCell(10, 0, FIRSTNOTE, 1, 0, 0);
	setCell(10, 1, LASTNOTE, 1, 0, 0);
	setCell(10, 2, KEYOFF, 0, 0, 0);
	setCell(11, 0, NOTE(40), 1, 0, 0);

	patSelSetBlock(&gt, 0, 0, 1, 2);
	patSelTranspose(&gt, 12);
	CHECK_EQ(cell(10, 0)[0], FIRSTNOTE + 12);
	CHECK_EQ(cell(10, 1)[0], LASTNOTE);	// clamped
	CHECK_EQ(cell(10, 2)[0], KEYOFF);	// non-notes untouched
	CHECK_EQ(cell(11, 0)[0], NOTE(52));

	patSelTranspose(&gt, -100);
	CHECK_EQ(cell(10, 0)[0], FIRSTNOTE);	// clamped

	// two channels playing the same pattern are transposed once, not twice
	reset();
	gt.editorUndoInfo.editorInfo[1].epnum = 10;
	setCell(10, 0, NOTE(10), 1, 0, 0);
	patSelSetBlock(&gt, 0, 0, 1, 0);
	patSelTranspose(&gt, 1);
	CHECK_EQ(cell(10, 0)[0], NOTE(11));
}

static void test_interpolate(void)
{
	reset();
	setCell(10, 0, NOTE(0), 1, 0, 0);
	setCell(10, 4, NOTE(8), 1, 0, 0);
	setCell(11, 0, REST, 0, CMD_SETFILTERCUTOFF, 0xF8);
	setCell(11, 4, REST, 0, CMD_SETFILTERCUTOFF, 0x0A);

	patSelSetBlock(&gt, 0, 0, 1, 4);
	editorInfo.epcolumn = 0;	// note column
	CHECK_EQ(patSelInterpolate(&gt), 1);	// ch1 has no end notes, skipped
	CHECK_EQ(cell(10, 1)[0], NOTE(2));
	CHECK_EQ(cell(10, 2)[0], NOTE(4));
	CHECK_EQ(cell(10, 3)[0], NOTE(6));
	CHECK_EQ(cell(11, 2)[2], 0);	// untouched

	editorInfo.epcolumn = 4;	// command data column
	CHECK_EQ(patSelInterpolate(&gt), 1);	// ch0 has no command, skipped
	CHECK_EQ(cell(11, 1)[2], CMD_SETFILTERCUTOFF);
	CHECK_EQ(cell(11, 1)[3], 0xBD);
	CHECK_EQ(cell(11, 2)[3], 0x81);
	CHECK_EQ(cell(11, 3)[3], 0x46);
	CHECK_EQ(cell(11, 4)[3], 0x0A);

	// different commands at the ends: nothing happens
	reset();
	setCell(10, 0, REST, 0, CMD_SETAD, 0x00);
	setCell(10, 4, REST, 0, CMD_SETSR, 0xFF);
	patSelSetBlock(&gt, 0, 0, 1, 4);
	editorInfo.epcolumn = 3;
	CHECK_EQ(patSelInterpolate(&gt), 0);
	CHECK_EQ(cell(10, 2)[2], 0);

	// instrument column is not interpolated
	editorInfo.epcolumn = 1;
	CHECK_EQ(patSelInterpolate(&gt), 0);
}

static void test_select_all(void)
{
	PATSEL_RANGE r;
	reset();
	pattlen[13] = 32;
	patSelSelectAll(&gt);
	CHECK(patSelIsMulti());
	CHECK(patSelGetRange(&r));
	CHECK_EQ(r.ch0, 0); CHECK_EQ(r.ch1, 5);
	CHECK_EQ(r.row0, 0); CHECK_EQ(r.row1, 31);
}

int main(void)
{
	test_selection_model();
	test_three_channel_song_clamps_range();
	test_twelve_channel_mode_uses_display_channels();
	test_copy_paste_block();
	test_paste_is_clipped_to_pattern_and_channels();
	test_cut_and_clear();
	test_mix_paste_only_fills_empty_fields();
	test_transpose();
	test_interpolate();
	test_select_all();

	printf("test_patsel: %d checks, %d failures\n", checks, failures);
	return failures ? 1 : 0;
}
