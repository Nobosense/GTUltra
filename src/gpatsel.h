#ifndef GPATSEL_H
#define GPATSEL_H

//
// GTUltra pattern block selection (multi-channel, OpenMPT-style)
//
// The legacy single-channel mark (editorInfo.epmarkchn / epmarkstart / epmarkend)
// is still the source of truth for the row range and the anchor channel, so all
// existing single-channel features (loop playback, invert, effect copy...) keep
// working unchanged. A block that spans several channels adds:
//
//   editorInfo.epmarkchnfrom : value of epmarkchn when the block was created
//   editorInfo.epmarkchnto   : display channel (0-5) of the far edge, -1 = none
//
// The block is only valid while epmarkchn still equals epmarkchnfrom, so any
// legacy code that moves or clears the mark automatically drops the block.
//
// Only editor-side data is touched: pattern bytes are written with the same
// values the legacy editor uses, so song files, the player and .sid/.prg
// export are unaffected.
//

typedef struct
{
	int ch0, ch1;	// display channels, inclusive (ch0 <= ch1)
	int row0, row1;	// rows, inclusive (row0 <= row1)
} PATSEL_RANGE;

// Set while a mouse drag-selection is in progress: the pattern view is not
// re-centred on the cursor, so rows don't scroll away under the mouse.
extern int patSelFreezeView;

int patSelMaxChannels(void);
int patSelDisplayChannel(int chn);
int patSelGetRange(PATSEL_RANGE *r);
int patSelIsMulti(void);
int patSelContains(int chn, int row);
void patSelDropMulti(void);
void patSelSetBlock(GTOBJECT *gt, int anchorChn, int anchorRow, int chn, int row);
void patSelSelectAll(GTOBJECT *gt);

int patSelCopy(GTOBJECT *gt, int cut);
int patSelPaste(GTOBJECT *gt, int mix);
int patSelHasClipboard(void);
void patSelInvalidateClipboard(void);
int patSelTranspose(GTOBJECT *gt, int semitones);
int patSelClear(GTOBJECT *gt);
int patSelInterpolate(GTOBJECT *gt);

#endif
