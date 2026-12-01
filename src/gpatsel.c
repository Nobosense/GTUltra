//
// GTUltra pattern block selection (multi-channel, OpenMPT-style)
// See gpatsel.h for how this layers on top of the legacy single-channel mark.
//

#define GPATSEL_C

#include "goattrk2.h"

static unsigned char selClip[MAX_CHN][MAX_PATTROWS * 4];
static int selClipChannels = 0;
static int selClipRows = 0;
static int selClipValid = 0;

int patSelFreezeView = 0;

static void setInfo(const char *text)
{
	snprintf(infoTextBuffer, sizeof(infoTextBuffer), "%s", text);
	forceInfoLine++;
}

int patSelMaxChannels(void)
{
	if (editorInfo.maxSIDChannels == 3 || (editorInfo.maxSIDChannels == 9 && (editorInfo.esnum & 1)))
		return 3;
	return MAX_CHN;
}

// The legacy code stores marks either as a display channel (0-5) or as an
// actual channel (0-11 in 12-channel mode). Normalise to a display channel.
int patSelDisplayChannel(int chn)
{
	if (chn < 0)
		return chn;
	if (editorInfo.maxSIDChannels > 6)
		return chn % 6;
	return chn;
}

static int patternForChannel(GTOBJECT *gt, int displayChn)
{
	return gt->editorUndoInfo.editorInfo[getActualChannel(editorInfo.esnum, displayChn)].epnum;
}

static void markDirty(int pat)
{
	undoAreaSetCheckForChange(UNDO_AREA_PATTERN, pat, UNDO_AREA_DIRTY_CHECK);
}

int patSelIsMulti(void)
{
	return (editorInfo.epmarkchn != -1)
		&& (editorInfo.epmarkchnto != -1)
		&& (editorInfo.epmarkchnfrom == editorInfo.epmarkchn)
		&& (editorInfo.epmarkchnto != patSelDisplayChannel(editorInfo.epmarkchn));
}

void patSelDropMulti(void)
{
	editorInfo.epmarkchnto = -1;
	editorInfo.epmarkchnfrom = -1;
}

int patSelGetRange(PATSEL_RANGE *r)
{
	if (editorInfo.epmarkchn == -1)
		return 0;

	int a = patSelDisplayChannel(editorInfo.epmarkchn);
	int b = patSelIsMulti() ? editorInfo.epmarkchnto : a;

	r->ch0 = a < b ? a : b;
	r->ch1 = a < b ? b : a;
	r->row0 = editorInfo.epmarkstart < editorInfo.epmarkend ? editorInfo.epmarkstart : editorInfo.epmarkend;
	r->row1 = editorInfo.epmarkstart < editorInfo.epmarkend ? editorInfo.epmarkend : editorInfo.epmarkstart;

	int maxCh = patSelMaxChannels();
	if (r->ch1 >= maxCh)
		r->ch1 = maxCh - 1;
	if (r->ch0 > r->ch1)
		return 0;
	return 1;
}

int patSelContains(int chn, int row)
{
	PATSEL_RANGE r;
	if (!patSelGetRange(&r))
		return 0;
	int d = patSelDisplayChannel(chn);
	return (d >= r.ch0) && (d <= r.ch1) && (row >= r.row0) && (row <= r.row1);
}

void patSelSetBlock(GTOBJECT *gt, int anchorChn, int anchorRow, int chn, int row)
{
	(void)gt;
	if (anchorChn == chn && anchorRow == row)
	{
		editorInfo.epmarkchn = -1;
		patSelDropMulti();
		return;
	}

	editorInfo.epmarkchn = getActualChannel(editorInfo.esnum, anchorChn);
	editorInfo.epmarkstart = anchorRow;
	editorInfo.epmarkend = row;

	if (chn != anchorChn)
	{
		editorInfo.epmarkchnfrom = editorInfo.epmarkchn;
		editorInfo.epmarkchnto = chn;
	}
	else
		patSelDropMulti();
}

void patSelSelectAll(GTOBJECT *gt)
{
	int maxCh = patSelMaxChannels();
	int rows = 0;
	for (int d = 0; d < maxCh; d++)
	{
		int len = pattlen[patternForChannel(gt, d)];
		if (len > rows)
			rows = len;
	}
	if (rows < 1)
		return;

	editorInfo.epmarkchn = getActualChannel(editorInfo.esnum, 0);
	editorInfo.epmarkstart = 0;
	editorInfo.epmarkend = rows - 1;
	if (maxCh > 1)
	{
		editorInfo.epmarkchnfrom = editorInfo.epmarkchn;
		editorInfo.epmarkchnto = maxCh - 1;
	}
	else
		patSelDropMulti();
}

int patSelHasClipboard(void)
{
	return selClipValid;
}

void patSelInvalidateClipboard(void)
{
	selClipValid = 0;
}

static void clearRow(unsigned char *p)
{
	p[0] = REST;
	p[1] = 0;
	p[2] = 0;
	p[3] = 0;
}

int patSelCopy(GTOBJECT *gt, int cut)
{
	PATSEL_RANGE r;
	if (!patSelGetRange(&r))
		return 0;

	selClipChannels = r.ch1 - r.ch0 + 1;
	selClipRows = r.row1 - r.row0 + 1;
	if (selClipRows > MAX_PATTROWS)
		selClipRows = MAX_PATTROWS;

	for (int i = 0; i < selClipChannels; i++)
	{
		int pat = patternForChannel(gt, r.ch0 + i);
		for (int j = 0; j < selClipRows; j++)
		{
			int row = r.row0 + j;
			unsigned char *dst = &selClip[i][j * 4];
			if (row < pattlen[pat])
			{
				memcpy(dst, &pattern[pat][row * 4], 4);
				if (cut)
					clearRow(&pattern[pat][row * 4]);
			}
			else
				clearRow(dst);
		}
		if (cut)
			markDirty(pat);
	}
	selClipValid = 1;

	char text[64];
	snprintf(text, sizeof(text), "%s %d ch x %d rows", cut ? "Cut" : "Copied", selClipChannels, selClipRows);
	setInfo(text);
	return 1;
}

int patSelPaste(GTOBJECT *gt, int mix)
{
	if (!selClipValid)
		return 0;

	int maxCh = patSelMaxChannels();
	int maxPasted = 0;

	for (int i = 0; i < selClipChannels; i++)
	{
		int d = editorInfo.epchn + i;
		if (d >= maxCh)
			break;
		int pat = patternForChannel(gt, d);

		for (int j = 0; j < selClipRows; j++)
		{
			int row = editorInfo.eppos + j;
			if (row >= pattlen[pat])
				break;

			unsigned char *src = &selClip[i][j * 4];
			unsigned char *dst = &pattern[pat][row * 4];

			if (!mix)
				memcpy(dst, src, 4);
			else
			{
				if (dst[0] == REST)
					dst[0] = src[0];
				if (dst[1] == 0)
					dst[1] = src[1];
				if (dst[2] == 0 && dst[3] == 0)
				{
					dst[2] = src[2];
					dst[3] = src[3];
				}
			}
			if (j + 1 > maxPasted)
				maxPasted = j + 1;
		}
		markDirty(pat);
	}

	int curPat = patternForChannel(gt, editorInfo.epchn);
	editorInfo.eppos += maxPasted;
	if (editorInfo.eppos > pattlen[curPat])
		editorInfo.eppos = pattlen[curPat];

	if (mix)
		setInfo("Mix-pasted (empty cells only)");
	return 1;
}

int patSelTranspose(GTOBJECT *gt, int semitones)
{
	PATSEL_RANGE r;
	if (!patSelGetRange(&r))
		return 0;

	unsigned char seen[MAX_PATT];
	memset(seen, 0, sizeof(seen));

	for (int d = r.ch0; d <= r.ch1; d++)
	{
		int pat = patternForChannel(gt, d);
		if (seen[pat])
			continue;	// two channels sharing a pattern: transpose once
		seen[pat] = 1;

		for (int row = r.row0; row <= r.row1 && row < pattlen[pat]; row++)
		{
			int n = pattern[pat][row * 4];
			if (n < FIRSTNOTE || n > LASTNOTE)
				continue;
			n += semitones;
			if (n < FIRSTNOTE) n = FIRSTNOTE;
			if (n > LASTNOTE) n = LASTNOTE;
			pattern[pat][row * 4] = n;
		}
		markDirty(pat);
	}
	return 1;
}

int patSelClear(GTOBJECT *gt)
{
	PATSEL_RANGE r;
	if (!patSelGetRange(&r))
		return 0;

	for (int d = r.ch0; d <= r.ch1; d++)
	{
		int pat = patternForChannel(gt, d);
		for (int row = r.row0; row <= r.row1 && row < pattlen[pat]; row++)
			clearRow(&pattern[pat][row * 4]);
		markDirty(pat);
	}
	return 1;
}

static int lerp(int a, int b, int pos, int len)
{
	return a + (int)floor((double)(b - a) * pos / len + 0.5);
}

// Interpolate the column under the cursor between the first and last row of
// the selection, for every selected channel:
//   note column     -> notes (both ends must be notes)
//   command columns -> command data (both ends must use the same command)
int patSelInterpolate(GTOBJECT *gt)
{
	PATSEL_RANGE r;
	if (!patSelGetRange(&r))
	{
		setInfo("Interpolate: select rows first");
		return 0;
	}

	int doNotes = (editorInfo.epcolumn == 0);
	int doCmd = (editorInfo.epcolumn >= 3);
	if (!doNotes && !doCmd)
	{
		setInfo("Interpolate: put cursor on note or command column");
		return 0;
	}

	unsigned char seen[MAX_PATT];
	memset(seen, 0, sizeof(seen));
	int done = 0;

	for (int d = r.ch0; d <= r.ch1; d++)
	{
		int pat = patternForChannel(gt, d);
		if (seen[pat])
			continue;
		seen[pat] = 1;

		int r0 = r.row0;
		int r1 = r.row1;
		if (r1 >= pattlen[pat])
			r1 = pattlen[pat] - 1;
		if (r1 - r0 < 2)
			continue;

		unsigned char *first = &pattern[pat][r0 * 4];
		unsigned char *last = &pattern[pat][r1 * 4];

		if (doNotes)
		{
			if (first[0] < FIRSTNOTE || first[0] > LASTNOTE || last[0] < FIRSTNOTE || last[0] > LASTNOTE)
				continue;
			for (int row = r0 + 1; row < r1; row++)
				pattern[pat][row * 4] = lerp(first[0], last[0], row - r0, r1 - r0);
		}
		else
		{
			if (first[2] == CMD_DONOTHING || first[2] != last[2])
				continue;
			for (int row = r0 + 1; row < r1; row++)
			{
				pattern[pat][row * 4 + 2] = first[2];
				pattern[pat][row * 4 + 3] = lerp(first[3], last[3], row - r0, r1 - r0);
			}
		}
		markDirty(pat);
		done++;
	}

	if (done)
	{
		char text[64];
		snprintf(text, sizeof(text), "Interpolated %s on %d channel(s)", doNotes ? "notes" : "command data", done);
		setInfo(text);
	}
	else
		setInfo(doNotes ? "Interpolate: first and last row need notes"
			: "Interpolate: first and last row need the same command");
	return done;
}
