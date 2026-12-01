#ifndef GINSTRVIEW_H
#define GINSTRVIEW_H

//
// GTUltra visual instrument editor (OpenMPT-style "instrument tab").
//
// Toggled with CTRL+SHIFT+F7 or the >> button on the instrument panel. While
// enabled it replaces the pattern display whenever the instrument or table
// editor is active. It is a mouse-friendly view on the same instrument bytes
// the classic panel edits (keyboard editing on the right-hand panel is
// unchanged), so song data and .sid export are not affected.
//

#define IV_X 0		// screen area (character cells) shared with the pattern display
#define IV_Y 1
#define IV_W 59
#define IV_H 31

extern int instrViewEnabled;

int instrViewIsShown(void);
void instrViewToggle(void);
void instrViewDraw(GTOBJECT *gt);
void instrViewHide(void);
int instrViewMouse(GTOBJECT *gt);	// returns 1 if the mouse event was used
int instrViewTakeWheel(int wheel);	// returns 1 if the wheel event belongs to the view
int instrViewDragging(void);
int instrViewUpdate(GTOBJECT *gt);	// from printstatus(): 1 = view drawn instead of patterns

#endif
