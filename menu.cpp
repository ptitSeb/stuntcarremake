/*	============ */
/*	Include files */
/*	============ */
#include "dxstdafx.h"

#include "StuntCarRacer.h"
#include "Track.h"
#include "menu.h"

extern GameModeType GameMode;
extern bool bPaused, bSuperLeague;
extern long TrackID;

typedef struct
	{
	const WCHAR *text;
	void (*choose)(void);
	} MENU_ROW;

static const MENU_ROW PreviewRows[] = {
	{L"Start race", StartRace},
	{L"Back", ShowTrackMenu}
};

static const MENU_ROW PausedRows[] = {
	{L"Continue", ContinueRace},
	{L"Turn the car round", TurnCarRound},
	{L"Start again", RestartRace},
	{L"Choose a track", ShowTrackMenu}
};

static const MENU_ROW GameOverRows[] = {
	{L"Race again", RestartRace},
	{L"Choose a track", ShowTrackMenu}
};

#define	NUM_ROWS(rows)	((long)(sizeof(rows) / sizeof(rows[0])))

// Rows of the track menu
#define	LEAGUE_ROW		(0)
#define	FIRST_TRACK_ROW	(1)
#define	QUIT_ROW		(FIRST_TRACK_ROW + NUM_TRACKS)
#ifdef __EMSCRIPTEN__
#define	NUM_TRACK_MENU_ROWS	(QUIT_ROW)			// a web page can't be quit
#else
#define	NUM_TRACK_MENU_ROWS	(QUIT_ROW + 1)
#endif

static long bar = 0;

/*	======================================================================================= */
/*	Function:		GetMenuPage																*/
/*																							*/
/*	Description:	Which page is open. Called for every picture, also while driving, so	*/
/*					that it sees every page open and puts the bar in its first place		*/
/*	======================================================================================= */

MenuPageType GetMenuPage (void)
	{
	static MenuPageType previousPage = MENU_NONE;
	static long previousTrackID = NO_TRACK;
	MenuPageType page = MENU_NONE;

	switch (GameMode)
		{
		case TRACK_MENU:		page = MENU_TRACKS; break;
		case TRACK_PREVIEW:		page = MENU_PREVIEW; break;
		case GAME_IN_PROGRESS:	page = bPaused ? MENU_PAUSED : MENU_NONE; break;
		case GAME_OVER:			page = MENU_GAME_OVER; break;
		}

	// The track menu opens at the track, and the number keys move the bar too
	if (page != previousPage)
		bar = 0;
	if ((page == MENU_TRACKS) && ((page != previousPage) || (TrackID != previousTrackID)))
		bar = (TrackID == NO_TRACK) ? LEAGUE_ROW : FIRST_TRACK_ROW + TrackID;

	previousPage = page;
	previousTrackID = TrackID;
	return page;
	}

static const MENU_ROW *GetPageRows (long *number)
	{
	switch (GetMenuPage())
		{
		case MENU_PREVIEW:		*number = NUM_ROWS(PreviewRows);	return PreviewRows;
		case MENU_PAUSED:		*number = NUM_ROWS(PausedRows);		return PausedRows;
		case MENU_GAME_OVER:	*number = NUM_ROWS(GameOverRows);	return GameOverRows;
		case MENU_TRACKS:		*number = NUM_TRACK_MENU_ROWS;		return NULL;
		default:				*number = 0;						return NULL;
		}
	}

/*	======================================================================================= */
/*	Function:		GetMenuBar, GetMenuRows, GetMenuText									*/
/*																							*/
/*	Description:	What to draw															*/
/*	======================================================================================= */

long GetMenuBar (void)
	{
	GetMenuPage();
	return bar;
	}

long GetMenuRows (void)
	{
	long number;
	GetPageRows(&number);
	return number;
	}

void GetMenuText (long row, WCHAR *text)
	{
	long number;
	const MENU_ROW *rows = GetPageRows(&number);

	if (rows)
		StringCchPrintf( text, MAX_MENU_TEXT, L"%ls", rows[row].text );
	else if (row == LEAGUE_ROW)
		StringCchPrintf( text, MAX_MENU_TEXT, L"League  < %ls >", bSuperLeague ? L"Super" : L"Standard" );
	else if (row == QUIT_ROW)
		StringCchPrintf( text, MAX_MENU_TEXT, L"Quit" );
	else
		StringCchPrintf( text, MAX_MENU_TEXT, L"'%ld' -  %ls", row - FIRST_TRACK_ROW + 1, GetTrackName(row - FIRST_TRACK_ROW) );
	}

/*	======================================================================================= */
/*	Function:		MenuAction																*/
/*																							*/
/*	Description:	Move the bar, or do what the row says									*/
/*	======================================================================================= */

static void TrackMenuAction (MenuActionType action)
	{
	switch (action)
		{
		case MENU_LEFT:
		case MENU_RIGHT:
			if (bar == LEAGUE_ROW) SwitchLeague();
			break;

		case MENU_CHOOSE:
			if (bar == LEAGUE_ROW) SwitchLeague();
			else if (bar == QUIT_ROW) QuitGame();
			else ShowTrackPreview();
			break;

		case MENU_BACK:
			// Only the way to Quit, so that one press too many doesn't end the game
			if (NUM_TRACK_MENU_ROWS > QUIT_ROW) bar = QUIT_ROW;
			break;

		default:
			// Show the track that the bar is on now
			if ((bar >= FIRST_TRACK_ROW) && (bar < QUIT_ROW) && (bar - FIRST_TRACK_ROW != TrackID))
				SelectTrack(bar - FIRST_TRACK_ROW);
			break;
		}
	}

bool MenuAction (MenuActionType action)
	{
	long number;
	const MENU_ROW *rows = GetPageRows(&number);
	MenuPageType page = GetMenuPage();

	if (page == MENU_NONE)
		return false;

	if ((action == MENU_UP) && (bar > 0)) --bar;
	if ((action == MENU_DOWN) && (bar < number - 1)) ++bar;

	if (page == MENU_TRACKS)
		TrackMenuAction(action);
	else if (action == MENU_CHOOSE)
		rows[bar].choose();
	else if (action == MENU_BACK)
		{
		if (page == MENU_PAUSED) ContinueRace();
		else ShowTrackMenu();
		}
	return true;
	}

/*	======================================================================================= */
/*	Function:		MenuKeyDown, MenuKeyUp, MenuKeysReleased								*/
/*																							*/
/*	Description:	The menu keys on the keyboard											*/
/*	======================================================================================= */

#define	MAX_HELD_KEYS	(8)

static struct
	{
	UINT key;		// 0 = free
	bool used;		// by a menu
	} HeldKeys[MAX_HELD_KEYS];

bool MenuKeyDown (UINT key, MenuActionType action)
	{
	long i, free = -1;

	for (i = 0; i < MAX_HELD_KEYS; i++)
		{
		if (HeldKeys[i].key == key)
			return HeldKeys[i].used;	// the key is repeating
		if (HeldKeys[i].key == 0)
			free = i;
		}

	bool used;
	if ((action == MENU_BACK) && (GetMenuPage() == MENU_NONE))
		{
		PauseRace();
		used = true;
		}
	else if ((action == MENU_BACK) && (GetMenuPage() == MENU_TRACKS))
		{
		QuitGame();
		used = true;
		}
	else
		used = MenuAction(action);

	if (free >= 0)
		{
		HeldKeys[free].key = key;
		HeldKeys[free].used = used;
		}
	return used;
	}

void MenuKeyUp (UINT key)
	{
	for (long i = 0; i < MAX_HELD_KEYS; i++)
		if (HeldKeys[i].key == key) HeldKeys[i].key = 0;
	}

void MenuKeysReleased (void)
	{
	for (long i = 0; i < MAX_HELD_KEYS; i++)
		HeldKeys[i].key = 0;
	}
