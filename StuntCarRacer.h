/*
 * SPDX-License-Identifier: LGPL-3.0-or-later
 * SPDX-FileCopyrightText: 2012-2026 ptitSeb and contributors
 *
 * This file is part of Stunt Car Racer Remake and is licensed under the GNU
 * Lesser General Public License v3 or later.
 *
 * This library is free software; you can redistribute it and/or modify it
 * under the terms of the GNU Lesser General Public License as published by
 * the Free Software Foundation; either version 3 of the License, or (at your
 * option) any later version. See LICENSE for the full text.
 *
 * Code inherited from the upstream StuntCarRemake source, and the game
 * assets, are not covered by this licence: see THIRD-PARTY.md.
 */

#ifndef	_STUNT_CAR_RACER
#define	_STUNT_CAR_RACER

/*	========= */
/*	Constants */
/*	========= */
#define SCR_BASE_COLOUR	26

// Screen resolution constants
#define BASE_WIDTH_STANDARD		640		// Standard 4:3 base width
#define BASE_WIDTH_WIDESCREEN	800		// Widescreen 16:10 base width
#define BASE_HEIGHT				480		// Base height for both modes

typedef enum
	{
	TRACK_MENU = 0,
	TRACK_PREVIEW,
	GAME_IN_PROGRESS,
	GAME_OVER
	} GameModeType;

/*
// Untransformed coloured vertex
#define D3DFVF_UTVERTEX (D3DFVF_XYZ|D3DFVF_NORMAL|D3DFVF_DIFFUSE)
*/
// Untransformed coloured textured vertex
#define D3DFVF_UTVERTEX (D3DFVF_XYZ|D3DFVF_DIFFUSE|D3DFVF_TEX1)

/*	===================== */
/*	Structure definitions */
/*	===================== */
/*
// Untransformed coloured vertex
struct UTVERTEX
{
    D3DXVECTOR3 pos;	// The untransformed position for the vertex
	D3DXVECTOR3 normal;	// The surface normal for the vertex
    DWORD color;		// The vertex diffuse color value
};
*/
#ifndef linux
// Untransformed coloured textured vertex
struct UTVERTEX
{
    D3DXVECTOR3 pos;	// The untransformed position for the vertex
    DWORD color;		// The vertex diffuse color value
	FLOAT tu,tv;		// The texture co-ordinates
};
#endif

/*	============================== */
/*	External function declarations */
/*	============================== */
#include "settings.h"

// What the menus can do. The letter and number keys do the same things
extern bool SelectTrack (long track_number);
extern void SwitchLeague (void);
extern void ShowMainMenu (void);
extern void ShowTrackMenu (void);
extern void ShowTrackPreview (void);
extern void StartRace (void);
extern void RestartRace (void);
extern void PauseRace (void);
extern void ContinueRace (void);
extern void TurnCarRound (void);
extern void QuitGame (void);

// The settings as the game uses them now. An option on the command line changes them without saving
extern bool IsSettingUsed (SettingType setting);		// in this build
extern long GetGameSetting (SettingType setting);
extern void ChangeGameSetting (SettingType setting, long value);	// use it from now on, and save it

extern void GetScreenDimensions( long *screen_width,
								 long *screen_height );

extern DWORD SCRGB (long colour_index);
extern DWORD SCColour (long colour_index);

extern void SetSolidColour (long colour_index);
extern void SetLineColour (long colour_index);
extern void SetTextureColour (long colour_index);

// Debug
extern long VALUE1, VALUE2, VALUE3;

#endif	/* _STUNT_CAR_RACER */
