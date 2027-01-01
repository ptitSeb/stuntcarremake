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

static void ShowSettings (void)
	{
	OpenMenuPage(MENU_SETTINGS);
	}

static const MENU_ROW MainRows[] = {
	{L"Practice", ShowTrackMenu},
	{L"Settings", ShowSettings},
#ifndef __EMSCRIPTEN__		// a web page can't be quit
	{L"Quit", QuitGame}
#endif
};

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
	{L"Choose a track", ShowTrackMenu},
	{L"Main menu", ShowMainMenu}
};

#define	NUM_ROWS(rows)	((long)(sizeof(rows) / sizeof(rows[0])))

// Rows of the main menu
#define	SETTINGS_ROW	(1)
#define	QUIT_ROW		(2)

// Rows of the track menu
#define	LEAGUE_ROW		(0)
#define	FIRST_TRACK_ROW	(1)
#define	TRACKS_BACK_ROW	(FIRST_TRACK_ROW + NUM_TRACKS)

// Rows of the settings page, where the ones that this build can't use are left out
static const struct
	{
	const WCHAR *text;
	SettingType setting;
	} SettingRows[] = {
	{L"Smooth drawing", SETTING_SMOOTH},
	{L"Damage wrecks the car", SETTING_WRECK},
	{L"Crane", SETTING_CRANE},
	{L"Scenery", SETTING_SCENERY},
	{L"Sounds", SETTING_SOUNDS},
	{L"Sound volume", SETTING_VOLUME},
	{L"Renderer", SETTING_RENDERER},
	{L"Hi-res models", SETTING_MODELS}
};

static MenuPageType trackMenuPage = MENU_MAIN;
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
		case TRACK_MENU:		page = trackMenuPage; break;
		case TRACK_PREVIEW:		page = MENU_PREVIEW; break;
		case GAME_IN_PROGRESS:	page = bPaused ? MENU_PAUSED : MENU_NONE; break;
		case GAME_OVER:			page = MENU_GAME_OVER; break;
		}

	// The track menu opens at the track, and the number keys move the bar too
	if (page != previousPage)
		bar = ((page == MENU_MAIN) && (previousPage == MENU_SETTINGS)) ? SETTINGS_ROW : 0;
	if ((page == MENU_TRACKS) && ((page != previousPage) || (TrackID != previousTrackID)))
		bar = (TrackID == NO_TRACK) ? LEAGUE_ROW : FIRST_TRACK_ROW + TrackID;

	previousPage = page;
	previousTrackID = TrackID;
	return page;
	}

void OpenMenuPage (MenuPageType page)
	{
	GetMenuPage();		// see the page that is open now
	trackMenuPage = page;
	GetMenuPage();
	}

// The setting in a row of the settings page, or NUM_SETTINGS for the Back row
static SettingType GetRowSetting (long row, const WCHAR **text)
	{
	for (long i = 0; i < NUM_ROWS(SettingRows); i++)
		{
		if (!IsSettingUsed(SettingRows[i].setting))
			continue;
		if (row-- == 0)
			{
			*text = SettingRows[i].text;
			return SettingRows[i].setting;
			}
		}
	*text = L"Back";
	return NUM_SETTINGS;
	}

// Returns NULL for the pages whose rows are not fixed
static const MENU_ROW *GetPageRows (long *number)
	{
	const WCHAR *text;

	switch (GetMenuPage())
		{
		case MENU_MAIN:			*number = NUM_ROWS(MainRows);		return MainRows;
		case MENU_PREVIEW:		*number = NUM_ROWS(PreviewRows);	return PreviewRows;
		case MENU_PAUSED:		*number = NUM_ROWS(PausedRows);		return PausedRows;
		case MENU_GAME_OVER:	*number = NUM_ROWS(GameOverRows);	return GameOverRows;
		case MENU_TRACKS:		*number = TRACKS_BACK_ROW + 1;		return NULL;
		case MENU_SETTINGS:
			for (*number = 0; GetRowSetting(*number, &text) != NUM_SETTINGS; ++*number);
			++*number;		// Back
			return NULL;
		default:				*number = 0;						return NULL;
		}
	}

/*	======================================================================================= */
/*	Function:		GetMenuBar, GetMenuRows, GetMenuText, GetMenuValue						*/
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
	const WCHAR *name = L"Back";

	if (rows)
		name = rows[row].text;
	else if (GetMenuPage() == MENU_SETTINGS)
		GetRowSetting(row, &name);
	else if (row == LEAGUE_ROW)
		name = bSuperLeague ? L"League  < Super >" : L"League  < Standard >";
	else if (row < TRACKS_BACK_ROW)
		{
		StringCchPrintf( text, MAX_MENU_TEXT, L"'%ld' -  %ls", row - FIRST_TRACK_ROW + 1, GetTrackName(row - FIRST_TRACK_ROW) );
		return;
		}
	StringCchPrintf( text, MAX_MENU_TEXT, L"%ls", name );
	}

bool GetMenuValue (long row, WCHAR *text)
	{
	const WCHAR *name;
	SettingType setting;

	if ((GetMenuPage() != MENU_SETTINGS) || ((setting = GetRowSetting(row, &name)) == NUM_SETTINGS))
		return false;

	const long value = GetGameSetting(setting);
	if ((setting == SETTING_SOUNDS) || (setting == SETTING_RENDERER))
		StringCchPrintf( text, MAX_MENU_TEXT, L"< %ls >", value ? L"Hi-res" : L"Classic" );
	else if (GetSettingMaximum(setting) == 1)
		StringCchPrintf( text, MAX_MENU_TEXT, L"< %ls >", value ? L"On" : L"Off" );
	else
		StringCchPrintf( text, MAX_MENU_TEXT, L"< %ld >", value );
	return true;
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
			else if (bar == TRACKS_BACK_ROW) ShowMainMenu();
			else ShowTrackPreview();
			break;

		case MENU_BACK:
			ShowMainMenu();
			break;

		default:
			// Show the track that the bar is on now
			if ((bar >= FIRST_TRACK_ROW) && (bar < TRACKS_BACK_ROW) && (bar - FIRST_TRACK_ROW != TrackID))
				SelectTrack(bar - FIRST_TRACK_ROW);
			break;
		}
	}

static void SettingsAction (MenuActionType action)
	{
	const WCHAR *text;
	const SettingType setting = GetRowSetting(bar, &text);

	if ((action == MENU_BACK) || ((action == MENU_CHOOSE) && (setting == NUM_SETTINGS)))
		{
		ShowMainMenu();
		return;
		}
	if ((setting == NUM_SETTINGS) || (action == MENU_UP) || (action == MENU_DOWN))
		return;

	const long minimum = GetSettingMinimum(setting), maximum = GetSettingMaximum(setting);
	long value = GetGameSetting(setting) + ((action == MENU_LEFT) ? -1 : 1);

	// Left and right stop at the ends, except that On and Off just change. Choosing goes round
	if ((maximum - minimum == 1) || (action == MENU_CHOOSE))
		value = (value > maximum) ? minimum : (value < minimum) ? maximum : value;
	if ((value >= minimum) && (value <= maximum))
		ChangeGameSetting(setting, value);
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
	else if (page == MENU_SETTINGS)
		SettingsAction(action);
	else if (action == MENU_CHOOSE)
		rows[bar].choose();
	else if (action == MENU_BACK)
		{
		// On the main menu only the way to Quit, so that one press too many doesn't end the game
		if (page == MENU_MAIN) { if (number > QUIT_ROW) bar = QUIT_ROW; }
		else if (page == MENU_PAUSED) ContinueRace();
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
	else if ((action == MENU_BACK) && (GetMenuPage() == MENU_MAIN) && (bar == QUIT_ROW))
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
