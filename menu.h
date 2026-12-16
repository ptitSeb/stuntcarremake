#ifndef	_MENU_H
#define	_MENU_H

#include "dxstdafx.h"

// The game's menus. Each page is a list of rows with a bar on one of them. Which page is open follows
// from GameMode and bPaused, except that the main menu, the track menu and the settings are all
// TRACK_MENU, so for those the page is kept here.

typedef enum
	{
	MENU_NONE = 0,		// driving
	MENU_MAIN,
	MENU_TRACKS,
	MENU_SETTINGS,
	MENU_PREVIEW,
	MENU_PAUSED,
	MENU_GAME_OVER
	} MenuPageType;

typedef enum
	{
	MENU_UP = 0,
	MENU_DOWN,
	MENU_LEFT,
	MENU_RIGHT,
	MENU_CHOOSE,
	MENU_BACK
	} MenuActionType;

#define	MAX_MENU_TEXT	(80)

extern MenuPageType GetMenuPage (void);
extern void OpenMenuPage (MenuPageType page);	// MENU_MAIN, MENU_TRACKS or MENU_SETTINGS
extern long GetMenuRows (void);		// number of rows on the page
extern long GetMenuBar (void);		// the row the bar is on
extern void GetMenuText (long row, WCHAR *text);	// text has room for MAX_MENU_TEXT
extern bool GetMenuValue (long row, WCHAR *text);	// for a second column, false if the row has none

// Returns false if no page is open, so that the key or button is for driving
extern bool MenuAction (MenuActionType action);

// For the keyboard. Each press counts once, however long the key is held: a held key neither goes
// through two pages nor carries on from driving. MenuKeyDown returns true until the key is released
// if the press was for a menu.
extern bool MenuKeyDown (UINT key, MenuActionType action);
extern void MenuKeyUp (UINT key);
extern void MenuKeysReleased (void);

#endif	/* _MENU_H */
