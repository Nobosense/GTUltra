//
// GTUltra visual instrument editor - see ginstrview.h
//

#define GINSTRVIEW_C

#include "goattrk2.h"

int instrViewEnabled = 0;

#define RX 19			// right-hand column of the view
#define LIST_Y 3		// first instrument list row
#define LIST_ROWS (IV_Y + IV_H - LIST_Y)
#define GRAPH_Y 10
#define GRAPH_ROWS 8
#define GRAPH_COLS 40
#define GRAPH_PW (GRAPH_COLS * 8)
#define GRAPH_PH (GRAPH_ROWS * 14)
#define BUTTON_X (PANEL_INSTR_X + 38)
#define BUTTON_Y PANEL_INSTR_Y

enum { UI_BAR, UI_HEX, UI_TOGGLE };

typedef struct
{
	int style;
	IVFIELD_DEF f;
	int x, y, w;		// clickable cells
	const char *label;	// toggles: button text
	const char *help;
	int table;		// WTBL..STBL for right-click "go to table", -1 otherwise
} IVITEM;

#define OFS(field) ((int)offsetof(INSTR, field))
#define PTR(t) ((int)offsetof(INSTR, ptr) + (t))

static const IVITEM items[] =
{
	{ UI_BAR, { IVF_NIBBLE, OFS(ad), 4, 0xf, 0 }, RX + 9, 5, 16, "ATTACK", "Attack: time to reach full volume", -1 },
	{ UI_BAR, { IVF_NIBBLE, OFS(ad), 0, 0xf, 0 }, RX + 9, 6, 16, "DECAY", "Decay: time to fall to sustain level", -1 },
	{ UI_BAR, { IVF_NIBBLE, OFS(sr), 4, 0xf, 0 }, RX + 9, 7, 16, "SUSTAIN", "Sustain: level held until key-off", -1 },
	{ UI_BAR, { IVF_NIBBLE, OFS(sr), 0, 0xf, 0 }, RX + 9, 8, 16, "RELEASE", "Release: fade-out time after key-off", -1 },

	{ UI_TOGGLE, { IVF_BIT, OFS(firstwave), 7, 1, 0 }, RX + 0, 21, 3, "NOI", "Noise waveform on the first frame", -1 },
	{ UI_TOGGLE, { IVF_BIT, OFS(firstwave), 6, 1, 0 }, RX + 4, 21, 3, "PUL", "Pulse waveform on the first frame", -1 },
	{ UI_TOGGLE, { IVF_BIT, OFS(firstwave), 5, 1, 0 }, RX + 8, 21, 3, "SAW", "Sawtooth waveform on the first frame", -1 },
	{ UI_TOGGLE, { IVF_BIT, OFS(firstwave), 4, 1, 0 }, RX + 12, 21, 3, "TRI", "Triangle waveform on the first frame", -1 },
	{ UI_TOGGLE, { IVF_BIT, OFS(firstwave), 3, 1, 0 }, RX + 16, 21, 3, "TST", "Test bit: reset oscillator (HR uses 09)", -1 },
	{ UI_TOGGLE, { IVF_BIT, OFS(firstwave), 2, 1, 0 }, RX + 20, 21, 3, "RNG", "Ring modulation with previous voice", -1 },
	{ UI_TOGGLE, { IVF_BIT, OFS(firstwave), 1, 1, 0 }, RX + 24, 21, 3, "SYN", "Hard sync with the previous voice", -1 },
	{ UI_TOGGLE, { IVF_BIT, OFS(firstwave), 0, 1, 0 }, RX + 28, 21, 3, "GAT", "Gate bit on the first frame", -1 },
	{ UI_HEX, { IVF_BYTE, OFS(firstwave), 0, 0xff, 0 }, RX + 34, 21, 2, NULL, "Raw value. 00/FE/FF keep wave (see top)", -1 },

	{ UI_HEX, { IVF_BITS, OFS(gatetimer), 0, 0x3f, 0 }, RX + 6, 24, 2, NULL, "Ticks before note for HR/gate-off <tempo", -1 },
	{ UI_TOGGLE, { IVF_BIT, OFS(gatetimer), 7, 1, 1 }, RX + 10, 24, 12, "HARD RESTART", "Hard restart before note (bit $80 off)", -1 },
	{ UI_TOGGLE, { IVF_BIT, OFS(gatetimer), 6, 1, 1 }, RX + 24, 24, 8, "GATE OFF", "Gate-off before note. Off+wave 00=legato", -1 },
	{ UI_HEX, { IVF_BYTE, OFS(gatetimer), 0, 0xff, 0 }, RX + 34, 24, 2, NULL, "HR/Gate timer raw value", -1 },

	{ UI_HEX, { IVF_BYTE, PTR(WTBL), 0, 0xff, 0 }, RX + 5, 27, 2, NULL, "Wavetable start. Right-click: open it", WTBL },
	{ UI_HEX, { IVF_BYTE, PTR(PTBL), 0, 0xff, 0 }, RX + 15, 27, 2, NULL, "Pulsetable start. Right-click: open it", PTBL },
	{ UI_HEX, { IVF_BYTE, PTR(FTBL), 0, 0xff, 0 }, RX + 26, 27, 2, NULL, "Filtertable start. Right-click: open it", FTBL },
	{ UI_HEX, { IVF_BYTE, PTR(STBL), 0, 0xff, 0 }, RX + 10, 28, 2, NULL, "Vibrato speedtable index. RMB: go to it", STBL },
	{ UI_HEX, { IVF_BYTE, OFS(vibdelay), 0, 0xff, 0 }, RX + 20, 28, 2, NULL, "Vibrato delay in ticks (00 = off)", -1 },
	{ UI_HEX, { IVF_BYTE, OFS(pan), 0, 0xff, 0 }, RX + 29, 28, 2, NULL, "Stereo pan", -1 },
};
#define NUM_ITEMS ((int)(sizeof(items) / sizeof(items[0])))

static struct
{
	int active;
	int item;
	int origValue;
	int origX, origY;
} drag;

static int pendingWheel = 0;

// Tabs: page 0 = instrument, 1..3 = wave / pulse / filter table (table index = page - 1)
#define TAB_Y 2
static int page = 0;
static int drawnPage = -1;
static const struct { int x, w; const char *text; } tabs[4] =
{
	{ RX + 0, 7, " INSTR " }, { RX + 8, 6, " WAVE " }, { RX + 15, 7, " PULSE " }, { RX + 23, 8, " FILTER " },
};

static void drawTabs(void)
{
	for (int t = 0; t < 4; t++)
	{
		int hot = mousey == TAB_Y && mousex >= tabs[t].x && mousex < tabs[t].x + tabs[t].w;
		int c = t == page ? getColor(TOPBAR_FOREGROUND, TOPBAR_BACKGROUND)
			: getColor(hot ? CORDER_INST_TABLE_EDITING : CINFO_FOREGROUND, CPATTERN_BACKGROUND2);
		printtext(tabs[t].x, TAB_Y, c, tabs[t].text);
	}
}

static int tabAt(int x, int y)
{
	for (int t = 0; t < 4; t++)
		if (y == TAB_Y && x >= tabs[t].x && x < tabs[t].x + tabs[t].w)
			return t;
	return -1;
}
static int listTop = 1;
static int lastEinum = -1;
static int wasShown = 0;

static unsigned char graph[GRAPH_PW * GRAPH_PH];
static int graphAdsr = -1;

int instrViewIsShown(void)
{
	return instrViewEnabled && (editorInfo.editmode == EDIT_INSTRUMENT || editorInfo.editmode == EDIT_TABLES);
}

void instrViewToggle(void)
{
	instrViewEnabled = !instrViewEnabled;
	if (instrViewEnabled && editorInfo.editmode != EDIT_TABLES)
		editorInfo.editmode = EDIT_INSTRUMENT;
	sprintf(infoTextBuffer, instrViewEnabled ? "Instrument editor view ON (CTRL+SHIFT+F7)" : "Instrument editor view OFF");
	forceInfoLine++;
}

int instrViewDragging(void)
{
	return drag.active || tableViewDragging();
}

static int inView(int x, int y)
{
	return x >= IV_X && x < IV_X + IV_W && y >= IV_Y && y < IV_Y + IV_H;
}

static int itemAt(int x, int y)
{
	for (int i = 0; i < NUM_ITEMS; i++)
	{
		if (y == items[i].y && x >= items[i].x && x < items[i].x + items[i].w)
			return i;
	}
	return -1;
}

static INSTR *current(void)
{
	if (editorInfo.einum <= 0 || editorInfo.einum >= MAX_INSTR)
		return NULL;
	return &instr[editorInfo.einum];
}

// ---------------------------------------------------------------- drawing

static int colLabel(void) { return getColor(CINFO_FOREGROUND, CGENERAL_BACKGROUND); }
static int colTitle(void) { return getColor(CTITLES_FOREGROUND, CGENERAL_BACKGROUND); }
static int colValue(int hot) { return getColor(hot ? CORDER_INST_TABLE_EDITING : CORDER_INST_FOREGROUND, CORDER_INST_BACKGROUND); }

static void putPixel(int x, int y, int c)
{
	if (x >= 0 && x < GRAPH_PW && y >= 0 && y < GRAPH_PH)
		graph[y * GRAPH_PW + x] = c;
}

static void renderGraph(const INSTR *ins)
{
	unsigned char level[GRAPH_PW];
	int bounds[4];
	int top = 4, bottom = GRAPH_PH - 3;
	int maxLevel = bottom - top;

	memset(graph, 0, sizeof(graph));
	ivEnvelope(ins->ad, ins->sr, GRAPH_PW - 2, maxLevel, level, bounds);

	// frame + 25/50/75% guides
	for (int x = 0; x < GRAPH_PW; x++)
	{
		putPixel(x, bottom + 1, CTABLE_UNUSED_FOREGROUND);
		for (int q = 1; q < 4; q++)
			if ((x & 3) == 0)
				putPixel(x, top + maxLevel * q / 4, CTABLE_UNUSED_FOREGROUND);
	}
	// phase separators
	for (int b = 0; b < 4; b++)
		for (int y = top; y <= bottom; y += 3)
			putPixel(bounds[b] + 1, y, CUNUSED_MUTED_FOREGROUND);

	// filled envelope with a bright outline
	int prevY = bottom;
	for (int x = 0; x < GRAPH_PW - 2; x++)
	{
		int y = bottom - level[x];
		for (int yy = y + 1; yy <= bottom; yy++)
			putPixel(x + 1, yy, CSELECT_TO_COPY_BACKGROUND);
		int y0 = y < prevY ? y : prevY;
		int y1 = y < prevY ? prevY : y;
		for (int yy = y0; yy <= y1; yy++)
		{
			putPixel(x + 1, yy, CTITLES_FOREGROUND);
			putPixel(x + 1, yy - 1, CTITLES_FOREGROUND);
		}
		prevY = y;
	}

	// phase letters under the graph (row GRAPH_Y + GRAPH_ROWS)
	char labels[GRAPH_COLS + 1];
	memset(labels, ' ', GRAPH_COLS);
	labels[GRAPH_COLS] = 0;
	const char names[4] = { 'A', 'D', 'S', 'R' };
	int start = 0;
	for (int b = 0; b < 4; b++)
	{
		int cx = ((start + bounds[b]) / 2) / 8;
		if (cx >= 0 && cx < GRAPH_COLS && labels[cx] == ' ')
			labels[cx] = names[b];
		start = bounds[b];
	}
	printtext(RX, GRAPH_Y + GRAPH_ROWS, colLabel(), labels);
}

static void drawItem(const IVITEM *it, const INSTR *ins, int hot)
{
	char buf[64];
	int v = ins ? ivGet(ins, &it->f) : 0;

	switch (it->style)
	{
	case UI_BAR:
		printtext(RX, it->y, colLabel(), it->label);
		for (int i = 0; i < 16; i++)
		{
			int c;
			const char *glyph = " ";
			if (ins && i == v)
				c = getColor(CTITLES_FOREGROUND, hot ? CORDER_INST_TABLE_EDITING : CTITLES_FOREGROUND);	// knob
			else if (ins && i < v)
				c = getColor(CSELECT_TO_COPY_FOREGROUND, CSELECT_TO_COPY_BACKGROUND);
			else
			{
				c = getColor(CUNUSED_MUTED_FOREGROUND, CGENERAL_BACKGROUND);	// empty track
				glyph = (i & 3) == 3 ? ":" : ".";
			}
			printtext(it->x + i, it->y, c, glyph);
		}
		if (ins)
		{
			if (it->f.offset == OFS(sr) && it->f.shift == 4)
				snprintf(buf, sizeof(buf), "%X %3d%%  ", v, v * 100 / 15);
			else
			{
				char t[16];
				ivFormatMs(it->f.offset == OFS(ad) && it->f.shift == 4 ? ivAttackMs(v) : ivDecayReleaseMs(v), t, sizeof(t));
				snprintf(buf, sizeof(buf), "%X %-6s", v, t);
			}
		}
		else
			snprintf(buf, sizeof(buf), "%-9s", "");
		printtext(it->x + 17, it->y, colValue(hot), buf);
		break;

	case UI_HEX:
		snprintf(buf, sizeof(buf), "%02X", v);
		printtext(it->x, it->y, colValue(hot), ins ? buf : "--");
		break;

	case UI_TOGGLE:
		printtext(it->x, it->y, (ins && v) ? getColor(CSELECT_TO_COPY_FOREGROUND, CSELECT_TO_COPY_BACKGROUND)
			: getColor(hot ? CORDER_INST_TABLE_EDITING : CUNUSED_MUTED_FOREGROUND, CPATTERN_BACKGROUND2), it->label);
		break;
	}
}

static void drawList(void)
{
	char buf[32];
	if (editorInfo.einum != lastEinum)	// keep the selected instrument visible when changed elsewhere
	{
		lastEinum = editorInfo.einum;
		if (editorInfo.einum >= 1 && editorInfo.einum < listTop)
			listTop = editorInfo.einum;
		if (editorInfo.einum >= listTop + LIST_ROWS)
			listTop = editorInfo.einum - LIST_ROWS + 1;
	}
	if (listTop > MAX_INSTR - LIST_ROWS) listTop = MAX_INSTR - LIST_ROWS;
	if (listTop < 1) listTop = 1;

	printtext(IV_X, LIST_Y - 1, colTitle(), "INSTRUMENTS      ");
	for (int r = 0; r < LIST_ROWS; r++)
	{
		int n = listTop + r;
		int c;
		if (n >= MAX_INSTR)
		{
			printtext(IV_X, LIST_Y + r, colLabel(), "                 ");
			continue;
		}
		snprintf(buf, sizeof(buf), "%02X %-14.14s", n, instr[n].name);
		if (n == editorInfo.einum)
			c = getColor(CTABLE_SELECTED_INSTRUMENT_FOREGROUND, CTABLE_SELECTED_INSTRUMENT_BACKGROUND);
		else if (mousey == LIST_Y + r && mousex >= IV_X && mousex < IV_X + 17)
			c = getColor(CORDER_INST_TABLE_EDITING, CGENERAL_BACKGROUND);
		else if (instr[n].name[0] || instr[n].ad || instr[n].sr || instr[n].ptr[WTBL])
			c = colValue(0);
		else
			c = getColor(CUNUSED_MUTED_FOREGROUND, CGENERAL_BACKGROUND);
		printtext(IV_X, LIST_Y + r, c, buf);
	}
	for (int y = LIST_Y - 1; y < IV_Y + IV_H; y++)
		printbyte(IV_X + 17, y, getColor(CGENERAL_HIGHLIGHT, CGENERAL_BACKGROUND), 0x1f5);
}

static void drawButton(void)
{
	int hot = (mousey == BUTTON_Y && mousex >= BUTTON_X && mousex <= BUTTON_X + 1);
	printtext(BUTTON_X, BUTTON_Y, getColor(hot ? CORDER_INST_TABLE_EDITING : CTRANSPORT_ENABLED, CGENERAL_BACKGROUND),
		instrViewEnabled ? "<<" : ">>");
}

void instrViewHide(void)
{
	if (wasShown)
	{
		wasShown = 0;
		drag.active = 0;
		drawnPage = -1;
		tableViewHide();
		overlaySet(0, 0, 0, 0, NULL);
		fillArea(IV_X, IV_Y, IV_W, IV_H, getColor(CTITLES_FOREGROUND, CGENERAL_BACKGROUND), 32);
	}
}

void instrViewDraw(GTOBJECT *gt)
{
	char buf[80];
	INSTR *ins = current();
	(void)gt;

	if (!wasShown)
	{
		wasShown = 1;
		graphAdsr = -1;
		fillArea(IV_X, IV_Y, IV_W, IV_H, getColor(CTITLES_FOREGROUND, CGENERAL_BACKGROUND), 32);
	}

	// header bar
	snprintf(buf, sizeof(buf), " INSTRUMENT EDITOR%*s", IV_W - 18, "CTRL+SHIFT+F7 / << : patterns ");
	printtext(IV_X, IV_Y, getColor(TOPBAR_FOREGROUND, TOPBAR_BACKGROUND), buf);

	drawList();
	drawTabs();

	if (page != drawnPage)	// clear the right-hand page when switching tabs
	{
		drawnPage = page;
		graphAdsr = -1;
		tableViewHide();
		fillArea(RX, TAB_Y + 1, IV_X + IV_W - RX, IV_Y + IV_H - TAB_Y - 1, getColor(CTITLES_FOREGROUND, CGENERAL_BACKGROUND), 32);
	}
	if (page)
	{
		tableViewDraw(page - 1, RX);
		return;
	}

	if (ins)
		snprintf(buf, sizeof(buf), "INSTR %02X  %-16s  used:%-4d", editorInfo.einum, ins->name, instrumentCount[editorInfo.einum]);
	else
		snprintf(buf, sizeof(buf), "%-40s", "No instrument selected - pick one left");
	printtext(RX, 3, colTitle(), buf);

	int hot = drag.active ? drag.item : itemAt(mousex, mousey);
	for (int i = 0; i < NUM_ITEMS; i++)
		drawItem(&items[i], ins, i == hot);

	// envelope graph (pixel overlay)
	fillArea(RX, GRAPH_Y, GRAPH_COLS, GRAPH_ROWS, getColor(CTITLES_FOREGROUND, CGENERAL_BACKGROUND), 32);
	overlaySet(RX, GRAPH_Y, GRAPH_COLS, GRAPH_ROWS, graph);
	if (ins)
	{
		int adsr = (ins->ad << 8) | ins->sr;
		if (adsr != graphAdsr)
		{
			graphAdsr = adsr;
			renderGraph(ins);
			overlayChanged();
		}
	}
	else if (graphAdsr != -2)
	{
		graphAdsr = -2;
		memset(graph, 0, sizeof(graph));
		overlayChanged();
	}

	printtext(RX, 20, colTitle(), "1ST FRAME WAVE");
	printtext(RX + 33, 21, colLabel(), "$");
	if (ins && (ins->firstwave == 0x00 || ins->firstwave >= 0xfe))
		printtext(RX + 15, 20, colLabel(), ins->firstwave == 0 ? "keep wave+gate   " : ins->firstwave == 0xfe ? "keep wave,gate off" : "keep wave,gate on ");
	else
		printtext(RX + 15, 20, colLabel(), "                  ");

	printtext(RX, 23, colTitle(), "HR / GATE TIMER");
	printtext(RX, 24, colLabel(), "TICKS");
	printtext(RX + 33, 24, colLabel(), "$");

	printtext(RX, 26, colTitle(), "TABLES & VIBRATO");
	printtext(RX, 27, colLabel(), "WAVE");
	printtext(RX + 9, 27, colLabel(), "PULSE");
	printtext(RX + 19, 27, colLabel(), "FILTER");
	printtext(RX, 28, colLabel(), "VIB.PARAM");
	printtext(RX + 14, 28, colLabel(), "DELAY");
	printtext(RX + 25, 28, colLabel(), "PAN");

	const char *help = "Hover a control for help";
	if (hot >= 0)
		help = items[hot].help;
	snprintf(buf, sizeof(buf), "%-40.40s", help);
	printtext(RX, 30, getColor(CTRANSPORT_ENABLED, CGENERAL_BACKGROUND), buf);
	printtext(RX, 31, colLabel(), "Drag/wheel: change  Click bar: set value");
}

// ---------------------------------------------------------------- input

static void afterEdit(const IVITEM *it, int before)
{
	INSTR *ins = current();
	editorInfo.editmode = EDIT_INSTRUMENT;
	editorInfo.eipos = it->f.offset;	// classic panel cursor follows (field order matches INSTR)
	editorInfo.eicolumn = 0;
	if (it->table >= 0 && ins && ivGet(ins, &it->f) != before)
		setTableBackgroundColours(editorInfo.einum);
}

static void applyWheel(int wheel)
{
	INSTR *ins = current();

	if (mousex >= IV_X && mousex < IV_X + 17 && mousey >= LIST_Y)
	{
		listTop -= wheel * 3;
		lastEinum = editorInfo.einum;	// don't snap back to the selection
		return;
	}
	if (page && mousex >= RX)
	{
		tableViewWheel(page - 1, RX, wheel);
		return;
	}

	int i = itemAt(mousex, mousey);
	if (i < 0 || !ins || items[i].style == UI_TOGGLE)
		return;
	int step = (items[i].style == UI_HEX && shiftpressed) ? 16 : 1;
	int before = ivGet(ins, &items[i].f);
	ivSet(ins, &items[i].f, before + (wheel > 0 ? step : -step));
	afterEdit(&items[i], before);
}

int instrViewTakeWheel(int wheel)
{
	if (!instrViewIsShown() || !inView(mousex, mousey))
		return 0;
	pendingWheel += wheel;
	return 1;
}

int instrViewMouse(GTOBJECT *gt)
{
	(void)gt;

	// << / >> button on the classic instrument panel
	if (mouseb && !prevmouseb && mousey == BUTTON_Y && mousex >= BUTTON_X && mousex <= BUTTON_X + 1)
	{
		instrViewToggle();
		return 1;
	}

	if (!instrViewIsShown())
	{
		drag.active = 0;
		pendingWheel = 0;
		return 0;
	}

	if (pendingWheel)
	{
		int w = pendingWheel;
		pendingWheel = 0;
		applyWheel(w);
		return 1;
	}

	int inside = inView(mousex, mousey);
	INSTR *ins = current();

	if (!mouseb)
	{
		if (tableViewDragging())
		{
			tableViewRelease();
			return 1;
		}
		if (drag.active)
		{
			drag.active = 0;	// release: docommand records one undo step for the whole drag
			return 1;
		}
		return 0;
	}

	if (tableViewDragging())
		return tableViewDrag(page - 1);

	if (drag.active)
	{
		const IVITEM *it = &items[drag.item];
		if (ins)
		{
			if (it->style == UI_BAR)
				ivSet(ins, &it->f, mousex - it->x);
			else
				ivSet(ins, &it->f, drag.origValue + (mousex - drag.origX) + (drag.origY - mousey) * 16);
			afterEdit(it, drag.origValue);
		}
		return 1;
	}

	if (prevmouseb)
		return inside;	// held, but the press didn't start a drag here

	if (!inside)
		return 0;

	// new press
	int t = tabAt(mousex, mousey);
	if (t >= 0)
	{
		page = t;
		return 1;
	}
	if (mousex >= IV_X && mousex < IV_X + 17 && mousey >= LIST_Y)
	{
		int n = listTop + (mousey - LIST_Y);
		if (n >= 1 && n < MAX_INSTR)
			gotoinstr(n);
		return 1;
	}

	if (page && mousex >= RX)
		return tableViewPress(page - 1, RX);

	int i = itemAt(mousex, mousey);
	if (i < 0 || !ins)
		return 1;

	const IVITEM *it = &items[i];
	int before = ivGet(ins, &it->f);

	if (mouseb & MOUSEB_RIGHT)
	{
		if (it->table >= 0)
		{
			// Reuse the classic "ENTER on a table pointer" behaviour
			editorInfo.editmode = EDIT_INSTRUMENT;
			editorInfo.eipos = 2 + it->table;
			rawkey = KEY_ENTER;
			key = 0;
			if (it->table != STBL)
				page = it->table + 1;	// show the matching visual table page
		}
		return 1;
	}

	switch (it->style)
	{
	case UI_TOGGLE:
		ivToggle(ins, &it->f);
		afterEdit(it, before);
		break;

	case UI_BAR:
		ivSet(ins, &it->f, mousex - it->x);
		afterEdit(it, before);
		// fall through: keep following the mouse while held
	case UI_HEX:
		drag.active = 1;
		drag.item = i;
		drag.origValue = before;
		drag.origX = mousex;
		drag.origY = mousey;
		editorInfo.editmode = EDIT_INSTRUMENT;
		break;
	}
	return 1;
}

// Called from printstatus() in place of the pattern display decision.
// Returns 1 when the instrument view occupies the pattern area.
int instrViewUpdate(GTOBJECT *gt)
{
	drawButton();
	if (instrViewIsShown())
	{
		instrViewDraw(gt);
		return 1;
	}
	instrViewHide();
	return 0;
}
