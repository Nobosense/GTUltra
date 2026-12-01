#ifndef GTABLEVIEW_H
#define GTABLEVIEW_H

//
// GTUltra visual wave / pulse / filter table pages (tabs of the instrument
// editor view, see ginstrview.c). Shows the current instrument's table program
// as a simulated timeline plus a decoded, editable step list. Edits change the
// same ltable/rtable bytes as the classic table editor.
//

void tableViewDraw(int table, int rx);		// table = WTBL, PTBL or FTBL; rx = left column
void tableViewHide(void);
int tableViewPress(int table, int rx);		// new mouse press inside the page: 1 if used
int tableViewDrag(int table);			// mouse held: 1 while dragging a value
int tableViewDragging(void);
void tableViewRelease(void);
void tableViewWheel(int table, int rx, int wheel);

#endif
