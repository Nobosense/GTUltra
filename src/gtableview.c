//
// GTUltra visual wave / pulse / filter table pages - see gtableview.h
//

#define GTABLEVIEW_C

#include "goattrk2.h"

#define TITLE_Y 3
#define GRAPH_Y 4
#define GRAPH_ROWS 9
#define GRAPH_X 4			// graph starts this many cells right of rx (labels on the left)
#define GRAPH_COLS 36
#define GRAPH_PW (GRAPH_COLS * 8)
#define GRAPH_PH (GRAPH_ROWS * 14)
#define PX_PER_FRAME 2
#define FRAMES (GRAPH_PW / PX_PER_FRAME)
#define AXIS_Y 13
#define HEAD_Y 14
#define LIST_Y 15
#define LIST_ROWS 15
#define HELP_Y 30
#define HINT_Y 31
#define PTR_X 36			// start pointer hex, relative to rx
#define L_X 4
#define R_X 7
#define DESC_X 11

static unsigned char pix[GRAPH_PW * GRAPH_PH];
static unsigned char shown[GRAPH_PW * GRAPH_PH];
static TM_WAVEFRAME waveFrames[FRAMES];
static TM_MODFRAME modFrames[FRAMES];
static int listTop[MAX_TABLES];
static int visible = 0;

static struct
{
	int active;
	int table;
	int pos;	// 1-based table position, 0 = start pointer
	int side;	// 0 = left byte, 1 = right byte, 2 = start pointer
	int orig, ox, oy;
} drag;

static INSTR *current(void)
{
	if (editorInfo.einum <= 0 || editorInfo.einum >= MAX_INSTR)
		return NULL;
	return &instr[editorInfo.einum];
}

static int colLabel(void) { return getColor(CINFO_FOREGROUND, CGENERAL_BACKGROUND); }
static int colTitle(void) { return getColor(CTITLES_FOREGROUND, CGENERAL_BACKGROUND); }
static int colValue(int hot) { return getColor(hot ? CORDER_INST_TABLE_EDITING : CORDER_INST_FOREGROUND, CORDER_INST_BACKGROUND); }

static void put(int x, int y, int c)
{
	if (x >= 0 && x < GRAPH_PW && y >= 0 && y < GRAPH_PH)
		pix[y * GRAPH_PW + x] = c;
}

static void fillRect(int x, int y, int w, int h, int c)
{
	for (int yy = y; yy < y + h; yy++)
		for (int xx = x; xx < x + w; xx++)
			put(xx, yy, c);
}

// frame shown under the mouse, -1 if the mouse is not over the graph
static int hoverFrame(int rx)
{
	if (mousey < GRAPH_Y || mousey >= GRAPH_Y + GRAPH_ROWS)
		return -1;
	int cx = mousex - (rx + GRAPH_X);
	if (cx < 0 || cx >= GRAPH_COLS)
		return -1;
	return (cx * 8 + 4) / PX_PER_FRAME;
}

static int simulate(int table, int start)
{
	if (table == WTBL)
		return tmSimWave(ltable[WTBL], rtable[WTBL], start, FRAMES, waveFrames);
	if (table == PTBL)
		return tmSimPulse(ltable[PTBL], rtable[PTBL], start, FRAMES, modFrames);
	return tmSimFilter(ltable[FTBL], rtable[FTBL], start, FRAMES, modFrames);
}

static int stepAt(int table, int frame)
{
	if (frame < 0 || frame >= FRAMES)
		return 0;
	return table == WTBL ? waveFrames[frame].step : modFrames[frame].step;
}

static void renderWave(void)
{
	static const int bits[4] = { 0x80, 0x40, 0x20, 0x10 };
	static const int colors[4] = { CCOLOR_RED, CSELECT_TO_COPY_BACKGROUND, CTRANSPORT_ENABLED, CGENERAL_HIGHLIGHT };
	int pitchTop = 5 * 14, pitchH = 4 * 14;
	int mid = pitchTop + pitchH / 2;
	int mode = 0, note = 0, prevY = -1;

	for (int x = 0; x < GRAPH_PW; x += 4)
		put(x, mid, CTABLE_UNUSED_FOREGROUND);	// 0 semitone guide

	for (int f = 0; f < FRAMES; f++)
	{
		TM_WAVEFRAME *w = &waveFrames[f];
		int x = f * PX_PER_FRAME;

		if (f && w->step != waveFrames[f - 1].step && w->step)
			fillRect(x, 0, 1, 2, CUNUSED_MUTED_FOREGROUND);	// step change tick

		if (w->wave != TM_UNSET)
		{
			for (int b = 0; b < 4; b++)
				if (w->wave & bits[b])
					fillRect(x, b * 14 + 3, PX_PER_FRAME, 9, colors[b]);
			if (w->wave & 0x01)
				fillRect(x, 4 * 14 + 2, PX_PER_FRAME, 4, CTITLES_FOREGROUND);	// gate
			if (w->wave & 0x0e)
				fillRect(x, 4 * 14 + 8, PX_PER_FRAME, 4, CCOLOR_EXCLAMATION);	// test/ring/sync
		}
		if (w->command >= 0)
			fillRect(x, pitchTop, PX_PER_FRAME, 3, CCOLOR_EXCLAMATION);

		if (w->noteMode)
		{
			mode = w->noteMode;
			note = w->note;
		}
		if (mode)
		{
			int y;
			if (mode == 1)
			{
				int n = note < -24 ? -24 : note > 24 ? 24 : note;
				y = mid - n * (pitchH / 2 - 2) / 24;
			}
			else
				y = pitchTop + pitchH - 2 - note * (pitchH - 4) / 95;
			int c = mode == 1 ? CTITLES_FOREGROUND : CCOLOR_EXCLAMATION;
			if (prevY >= 0 && prevY != y)
				for (int yy = (prevY < y ? prevY : y); yy <= (prevY < y ? y : prevY); yy++)
					put(x, yy, c);
			fillRect(x, y, PX_PER_FRAME, 2, c);
			prevY = y;
		}
	}
}

static void renderMod(int table)
{
	int maxValue = table == PTBL ? 0xfff : 0xff;
	int top = 6, bottom = GRAPH_PH - 2;
	int prevY = -1;

	for (int x = 0; x < GRAPH_PW; x += 4)
		put(x, bottom - (bottom - top) / 2, CTABLE_UNUSED_FOREGROUND);	// 50% guide

	for (int f = 0; f < FRAMES; f++)
	{
		TM_MODFRAME *m = &modFrames[f];
		int x = f * PX_PER_FRAME;

		if (f && m->step != modFrames[f - 1].step && m->step)
			fillRect(x, 0, 1, 2, CUNUSED_MUTED_FOREGROUND);

		if (table == FTBL && m->type != TM_UNSET)
		{
			if (m->type & 0x10) fillRect(x, 2, PX_PER_FRAME, 1, CTRANSPORT_ENABLED);		// LP
			if (m->type & 0x20) fillRect(x, 3, PX_PER_FRAME, 1, CSELECT_TO_COPY_BACKGROUND);	// BP
			if (m->type & 0x40) fillRect(x, 4, PX_PER_FRAME, 1, CCOLOR_RED);			// HP
		}

		if (m->value == TM_UNSET)
		{
			prevY = -1;
			continue;
		}
		int y = bottom - m->value * (bottom - top) / maxValue;
		fillRect(x, y + 1, PX_PER_FRAME, bottom - y, CSELECT_TO_COPY_BACKGROUND);
		if (prevY >= 0 && prevY != y)
			for (int yy = (prevY < y ? prevY : y); yy <= (prevY < y ? y : prevY); yy++)
				put(x, yy, CTITLES_FOREGROUND);
		fillRect(x, y, PX_PER_FRAME, 1, CTITLES_FOREGROUND);
		prevY = y;
	}
}

static void hoverInfo(int table, int frame, char *buf, size_t size)
{
	char b[48];
	if (table == WTBL)
	{
		TM_WAVEFRAME *w = &waveFrames[frame];
		int mode = 0, note = 0;
		for (int f = 0; f <= frame; f++)
			if (waveFrames[f].noteMode) { mode = waveFrames[f].noteMode; note = waveFrames[f].note; }
		if (w->wave == TM_UNSET)
			snprintf(b, sizeof(b), "wave unchanged");
		else
			tmDescribe(WTBL, w->wave < 0x10 ? 0xe0 | w->wave : w->wave, 0x80, b, sizeof(b));
		char n[16] = "";
		if (mode == 1) snprintf(n, sizeof(n), " %+d", note);
		if (mode == 2) tmNoteName(note, n, sizeof(n));
		snprintf(buf, size, "frame %d: %s%s%s", frame, b, mode == 2 ? " =" : "", n);
	}
	else
	{
		TM_MODFRAME *m = &modFrames[frame];
		if (m->value == TM_UNSET)
			snprintf(buf, size, "frame %d: not set yet", frame);
		else if (table == PTBL)
			snprintf(buf, size, "frame %d: width %03X (%d%%)", frame, m->value, m->value * 100 / 0xfff);
		else
		{
			int t = m->type == TM_UNSET ? 0 : m->type;
			snprintf(buf, size, "frame %d: cutoff %02X %s%s%s", frame, m->value,
				(t & 0x10) ? "LP" : "", (t & 0x20) ? "BP" : "", (t & 0x40) ? "HP" : "");
		}
	}
}

void tableViewHide(void)
{
	visible = 0;
	drag.active = 0;
}

void tableViewDraw(int table, int rx)
{
	char buf[64];
	INSTR *ins = current();
	int start = ins ? ins->ptr[table] : 0;

	if (!visible)
	{
		visible = 1;
		memset(shown, 0xff, sizeof(shown));	// force the first upload
	}

	// title + start pointer
	if (ins)
		snprintf(buf, sizeof(buf), "INSTR %02X %-16.16s     ", editorInfo.einum, ins->name);
	else
		snprintf(buf, sizeof(buf), "%-30s", "No instrument selected");
	printtext(rx, TITLE_Y, colTitle(), buf);
	printtext(rx + PTR_X - 6, TITLE_Y, colLabel(), "START ");
	int ptrHot = (drag.active && drag.side == 2) || (mousey == TITLE_Y && mousex >= rx + PTR_X && mousex <= rx + PTR_X + 1);
	snprintf(buf, sizeof(buf), "%02X", start);
	printtext(rx + PTR_X, TITLE_Y, colValue(ptrHot), ins ? buf : "--");
	printtext(rx + PTR_X + 2, TITLE_Y, colLabel(), "  ");

	// graph labels (text shows through the transparent overlay pixels)
	fillArea(rx, GRAPH_Y, GRAPH_X + GRAPH_COLS, GRAPH_ROWS, getColor(CTITLES_FOREGROUND, CGENERAL_BACKGROUND), 32);
	if (table == WTBL)
	{
		static const char *lanes[GRAPH_ROWS] = { "NOI", "PUL", "SAW", "TRI", "G/T", "", "PCH", "", "" };
		for (int i = 0; i < GRAPH_ROWS; i++)
			printtext(rx, GRAPH_Y + i, colLabel(), lanes[i]);
	}
	else
	{
		printtext(rx, GRAPH_Y, colLabel(), table == PTBL ? "FFF" : " FF");
		printtext(rx, GRAPH_Y + GRAPH_ROWS / 2, colLabel(), table == PTBL ? "800" : " 80");
		printtext(rx, GRAPH_Y + GRAPH_ROWS - 1, colLabel(), table == PTBL ? "000" : " 00");
	}

	// simulate + render
	memset(pix, 0, sizeof(pix));
	int running = start ? simulate(table, start) : 0;
	if (start)
	{
		if (table == WTBL)
			renderWave();
		else
			renderMod(table);
	}
	int hf = hoverFrame(rx);
	if (hf >= 0)
		for (int y = 0; y < GRAPH_PH; y += 2)
			put(hf * PX_PER_FRAME, y, CTRANSPORT_ENABLED);

	int changed = memcmp(pix, shown, sizeof(pix)) != 0;
	if (changed)
		memcpy(shown, pix, sizeof(pix));
	overlaySet(rx + GRAPH_X, GRAPH_Y, GRAPH_COLS, GRAPH_ROWS, shown);
	if (changed)
		overlayChanged();

	// time axis
	memset(buf, ' ', 40);
	buf[40] = 0;
	for (int c = 0; c < GRAPH_COLS; c += 9)
	{
		char t[8];
		int n = snprintf(t, sizeof(t), "%d", c * 8 / PX_PER_FRAME);
		memcpy(buf + GRAPH_X + c, t, n);
	}
	if (start && running < FRAMES)
		snprintf(buf + 28, 12, "ends %3df", running);
	else
		memcpy(buf + 31, "frames", 6);
	printtext(rx, AXIS_Y, colLabel(), buf);

	// step list
	int pos[MAX_TABLELEN];
	int n = start ? tmProgram(ltable[table], start, pos, MAX_TABLELEN) : 0;
	if (listTop[table] > n - LIST_ROWS) listTop[table] = n - LIST_ROWS;
	if (listTop[table] < 0) listTop[table] = 0;
	int hoverStep = stepAt(table, hf);

	printtext(rx, HEAD_Y, colTitle(), "POS  L  R  STEP                         ");
	for (int i = 0; i < LIST_ROWS; i++)
	{
		int y = LIST_Y + i;
		int k = listTop[table] + i;
		if (k >= n)
		{
			if (k == 0)
				printtext(rx, y, colLabel(), start ? "                                        " : "No table: drag START or use F8 tables   ");
			else
				printtext(rx, y, colLabel(), "                                        ");
			continue;
		}
		int p = pos[k];
		unsigned char lv = ltable[table][p - 1], rv = rtable[table][p - 1];
		int rowHot = (mousey == y && mousex >= rx && mousex < rx + 40) || (p == hoverStep);
		int isCursor = editorInfo.editmode == EDIT_TABLES && editorInfo.etnum == table && editorInfo.etpos == p - 1;
		int base = isCursor ? getColor(CTABLE_SELECTED_INSTRUMENT_FOREGROUND, CTABLE_SELECTED_INSTRUMENT_BACKGROUND)
			: rowHot ? getColor(CORDER_INST_TABLE_EDITING, CGENERAL_BACKGROUND) : colLabel();

		snprintf(buf, sizeof(buf), "%02X ", p);
		printtext(rx, y, base, buf);
		int lHot = (drag.active && drag.side == 0 && drag.pos == p) || (mousey == y && mousex >= rx + L_X && mousex <= rx + L_X + 1);
		int rHot = (drag.active && drag.side == 1 && drag.pos == p) || (mousey == y && mousex >= rx + R_X && mousex <= rx + R_X + 1);
		snprintf(buf, sizeof(buf), "%02X", lv);
		printtext(rx + L_X, y, colValue(lHot), buf);
		printtext(rx + L_X + 2, y, base, " ");
		snprintf(buf, sizeof(buf), "%02X", rv);
		printtext(rx + R_X, y, colValue(rHot), buf);
		char d[48];
		tmDescribe(table, lv, rv, d, sizeof(d));
		snprintf(buf, sizeof(buf), "  %-27.27s", d);
		printtext(rx + R_X + 2, y, base, buf);
		printtext(rx + 3, y, base, " ");
	}

	// help
	const char *help;
	char info[64];
	if (hf >= 0 && start)
	{
		hoverInfo(table, hf, info, sizeof(info));
		help = info;
	}
	else if (mousey == TITLE_Y && mousex >= rx + PTR_X)
		help = "Table start for this instrument";
	else if (table == WTBL)
		help = "L: wave/delay/cmd  R: note (+rel, =abs)";
	else if (table == PTBL)
		help = "L: 8X-FX set width / 01-7F ticks  R: spd";
	else
		help = "L: 80-F0 type / 00 cutoff / ticks R: val";
	snprintf(buf, sizeof(buf), "%-40.40s", help);
	printtext(rx, HELP_Y, getColor(CTRANSPORT_ENABLED, CGENERAL_BACKGROUND), buf);
	printtext(rx, HINT_Y, colLabel(), "Drag/wheel L,R: change  Click: edit row ");
}

static void focusClassicTable(int table, int p, int side)
{
	settableview(table, p - 1);
	editorInfo.etcolumn = side ? 2 : 0;
	editorInfo.editmode = EDIT_TABLES;
}

// which list position / byte is under the mouse
static int hitList(int table, int rx, int *p, int *side)
{
	INSTR *ins = current();
	int start = ins ? ins->ptr[table] : 0;
	int pos[MAX_TABLELEN];
	int n = start ? tmProgram(ltable[table], start, pos, MAX_TABLELEN) : 0;
	int k = listTop[table] + (mousey - LIST_Y);
	if (mousey < LIST_Y || mousey >= LIST_Y + LIST_ROWS || k >= n || mousex < rx || mousex >= rx + 40)
		return 0;
	*p = pos[k];
	*side = -1;
	if (mousex >= rx + L_X && mousex <= rx + L_X + 1) *side = 0;
	if (mousex >= rx + R_X && mousex <= rx + R_X + 1) *side = 1;
	return 1;
}

static void setByte(int table, int p, int side, int value)
{
	if (value < 0) value = 0;
	if (value > 0xff) value = 0xff;
	if (side == 0)
		ltable[table][p - 1] = value;
	else
		rtable[table][p - 1] = value;
}

static void setStart(int table, int value)
{
	INSTR *ins = current();
	if (!ins) return;
	if (value < 0) value = 0;
	if (value > MAX_TABLELEN) value = MAX_TABLELEN;
	ins->ptr[table] = value;
	editorInfo.editmode = EDIT_INSTRUMENT;
	editorInfo.eipos = 2 + table;
	setTableBackgroundColours(editorInfo.einum);
}

int tableViewPress(int table, int rx)
{
	INSTR *ins = current();
	int p, side;
	if (!ins)
		return 1;

	if (mousey == TITLE_Y && mousex >= rx + PTR_X && mousex <= rx + PTR_X + 1)
	{
		drag.active = 1;
		drag.table = table;
		drag.side = 2;
		drag.pos = 0;
		drag.orig = ins->ptr[table];
		drag.ox = mousex;
		drag.oy = mousey;
		editorInfo.editmode = EDIT_INSTRUMENT;
		editorInfo.eipos = 2 + table;
		return 1;
	}

	if (hitList(table, rx, &p, &side))
	{
		focusClassicTable(table, p, side > 0);
		if (side >= 0)
		{
			drag.active = 1;
			drag.table = table;
			drag.side = side;
			drag.pos = p;
			drag.orig = side ? rtable[table][p - 1] : ltable[table][p - 1];
			drag.ox = mousex;
			drag.oy = mousey;
		}
		return 1;
	}

	int hf = hoverFrame(rx);
	if (hf >= 0 && ins->ptr[table])
	{
		simulate(table, ins->ptr[table]);
		int s = stepAt(table, hf);
		if (s)
			focusClassicTable(table, s, 0);	// click the graph: jump to the step playing at that frame
		return 1;
	}
	return 1;
}

int tableViewDrag(int table)
{
	(void)table;
	if (!drag.active)
		return 0;
	int v = drag.orig + (mousex - drag.ox) + (drag.oy - mousey) * 16;
	if (drag.side == 2)
		setStart(drag.table, v);
	else
	{
		setByte(drag.table, drag.pos, drag.side, v);
		editorInfo.editmode = EDIT_TABLES;
	}
	return 1;
}

int tableViewDragging(void)
{
	return drag.active;
}

void tableViewRelease(void)
{
	drag.active = 0;
}

void tableViewWheel(int table, int rx, int wheel)
{
	INSTR *ins = current();
	int p, side;
	int step = shiftpressed ? 16 : 1;
	int delta = wheel > 0 ? step : -step;
	if (!ins)
		return;

	if (mousey == TITLE_Y && mousex >= rx + PTR_X && mousex <= rx + PTR_X + 1)
	{
		setStart(table, ins->ptr[table] + delta);
		return;
	}
	if (hitList(table, rx, &p, &side) && side >= 0)
	{
		unsigned char *b = side ? &rtable[table][p - 1] : &ltable[table][p - 1];
		focusClassicTable(table, p, side);
		setByte(table, p, side, *b + delta);
		return;
	}
	if (mousey >= LIST_Y && mousey < LIST_Y + LIST_ROWS)
		listTop[table] -= wheel * 3;
}
