//--------------------------------------------------------------------------------------
// File: StuntCarRacer.cpp
//
// NOTE: This project builds with Microsoft Visual C++ 2008 Express Edition and requires
// Microsoft DirectX SDK (April 2007).  It is based on examples from that DirectX SDK.
//
// Copyright (c) Microsoft Corporation. All rights reserved.
//--------------------------------------------------------------------------------------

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
 * The DXUT scaffolding, and the Microsoft copyright notice above this
 * header, belong to Microsoft and are not relicensed here.
 */

#include "dxstdafx.h"

#include "resource.h"

#include "StuntCarRacer.h"
#include "3D_Engine.h"
#include "Backdrop.h"
#include "Track.h"
#include "Car.h"
#include "Car_Behaviour.h"
#include "Opponent_Behaviour.h"
#include "wavefunctions.h"
#include "Atlas.h"
#include "version.h"
#include "menu.h"
#include "render/smooth.h"
#ifdef __APPLE__
#include "platform/macos/window.h"
#endif
#include "platform/gamepad.h"
#ifndef linux
#include "XBOXController.h"
#endif

#ifdef linux
#include <unistd.h>
#define STRING "%S"
#else
#define STRING L"%s"
#endif
#ifdef __EMSCRIPTEN__
#include <emscripten.h>
#endif


//-----------------------------------------------------------------------------
// Defines, constants, and global variables
//-----------------------------------------------------------------------------

// Game logic runs every this many 50Hz ticks. Amiga StuntCarRacer uses 6 (called MIN.FRAMES).
#define DEFAULT_FRAME_GAP	(6)

#define	HEIGHT_ABOVE_ROAD	(100)

#define	FURTHEST_Z (131072.0f)

GameModeType GameMode = TRACK_MENU;

// Both the following are used for keyboard input
UINT keyPress = '\0';
DWORD lastInput = 0;

static IDirectSound8 *ds;
IDirectSoundBuffer8 *WreckSoundBuffer = NULL;
IDirectSoundBuffer8 *HitCarSoundBuffer = NULL;
IDirectSoundBuffer8 *GroundedSoundBuffer = NULL;
IDirectSoundBuffer8 *CreakSoundBuffer = NULL;
IDirectSoundBuffer8 *SmashSoundBuffer = NULL;
IDirectSoundBuffer8 *OffRoadSoundBuffer = NULL;
IDirectSoundBuffer8 *EngineSoundBuffers[8] = {NULL};

IDirect3DTexture9 *g_pAtlas = NULL;

int wideScreen = 0;

// Current drawable size in pixels. On Linux/Emscripten this tracks the actual
// window (or canvas) size and is updated when the window is resized.
int g_screenWidth = BASE_WIDTH_WIDESCREEN;
int g_screenHeight = BASE_HEIGHT;

static long frameGap = DEFAULT_FRAME_GAP;
static bool bFrameMoved = FALSE;

// Smooth drawing needs SDL2, to find the refresh rate and wait for the screen
#if defined(USE_SDL2) && !defined(__EMSCRIPTEN__)
#define SMOOTH_DRAWING
static bool bSmoothDrawing = FALSE;			// --smooth, or the I key while playing
static bool bSmoothPicture = FALSE;			// drawing between steps now, so FinishGameTick does the game logic
static double smoothLabelEndTime = 0.0;		// when to stop showing whether it is on
#endif
static bool bReversePressed = FALSE;	// R key pressed (SDL) or chosen from a menu, remembered until the next game step

bool bShowStats = FALSE;
bool bNewGame = FALSE;
bool bPaused = FALSE;
bool bPlayerPaused = FALSE;
bool bOpponentPaused = FALSE;
long bTrackDrawMode = 0;
bool bOutsideView = FALSE;
long engineSoundPlaying = FALSE;
double gameStartTime, gameEndTime;
bool bSuperLeague = FALSE;

#if defined(DEBUG) || defined(_DEBUG)
FILE *out;
bool bTestKey = FALSE;
char OutputFile[] = "SCRlog.txt";
long VALUE1 = 1, VALUE2 = 2, VALUE3 = 3;
#endif

extern long TrackID;
extern long boostReserve, boostUnit, StandardBoost, SuperBoost;
extern long INITIALISE_PLAYER;
extern bool raceFinished, raceWon;
extern bool bWreckEndsRace, carWrecked;
extern bool bCrane;
extern long lapNumber[];

// League / Super League variable
extern long damaged_limit;
extern long road_cushion_value;
extern long engine_power;
extern long boost_unit_value;
extern long opp_engine_power;

//-----------------------------------------------------------------------------
// Static variables
//-----------------------------------------------------------------------------
// Player 1 orientation
static long player1_x = 0,
			player1_y = 0,
			player1_z = 0;

static long player1_x_angle = (0<<6),
			player1_y_angle = (0<<6),
			player1_z_angle = (0<<6);

// Opponent orientation
static long opponent_x = 0,
			opponent_y = 0,
			opponent_z = 0;

static float opponent_x_angle = 0.0f, opponent_y_angle = 0.0f, opponent_z_angle = 0.0f;

// Viewpoint 1 orientation
static long viewpoint1_x, viewpoint1_y, viewpoint1_z;
static long viewpoint1_x_angle, viewpoint1_y_angle, viewpoint1_z_angle;

// Target (lookat) point
static long target_x, target_y, target_z;

/**************************************************************************
  DSInit

  Description:
    Initialize all the DirectSound specific stuff
 **************************************************************************/

bool DSInit()
	{
    HRESULT err;

	//
	//	First create a DirectSound object

	err = DirectSoundCreate8(NULL, &ds, NULL);

    if (err != DS_OK)
        return FALSE;

	//
	//	Now set the cooperation level

    err = ds->SetCooperativeLevel(DXUTGetHWND(), DSSCL_NORMAL );

    if (err != DS_OK)
        return FALSE;
	
	return TRUE;
	}

/**************************************************************************
  DSSetMode

	Initialises all DirectSound samples etc

 **************************************************************************/

bool DSSetMode()
	{
	int i;

	// Amiga channels 1 and 2 are right side, channels 0 and 3 are left side

	if ((WreckSoundBuffer = MakeSoundBuffer(ds, L"WRECK")) == NULL)
		return FALSE;
	WreckSoundBuffer->SetPan(DSBPAN_RIGHT);
	WreckSoundBuffer->SetVolume(AmigaVolumeToDirectX(64));

	if ((HitCarSoundBuffer = MakeSoundBuffer(ds, L"HITCAR")) == NULL)
		return FALSE;
	HitCarSoundBuffer->SetFrequency(AMIGA_PAL_HZ / 238);
	HitCarSoundBuffer->SetPan(DSBPAN_RIGHT);
	HitCarSoundBuffer->SetVolume(AmigaVolumeToDirectX(56));

	if ((GroundedSoundBuffer = MakeSoundBuffer(ds, L"GROUNDED")) == NULL)
		return FALSE;
	GroundedSoundBuffer->SetFrequency(AMIGA_PAL_HZ / 400);
	GroundedSoundBuffer->SetPan(DSBPAN_RIGHT);

	if ((CreakSoundBuffer = MakeSoundBuffer(ds, L"CREAK")) == NULL)
		return FALSE;
	CreakSoundBuffer->SetFrequency(AMIGA_PAL_HZ / 238);
	CreakSoundBuffer->SetPan(DSBPAN_RIGHT);
	CreakSoundBuffer->SetVolume(AmigaVolumeToDirectX(64));

	if ((SmashSoundBuffer = MakeSoundBuffer(ds, L"SMASH")) == NULL)
		return FALSE;
	SmashSoundBuffer->SetFrequency(AMIGA_PAL_HZ / 280);
	SmashSoundBuffer->SetPan(DSBPAN_LEFT);
	SmashSoundBuffer->SetVolume(AmigaVolumeToDirectX(64));

	if ((OffRoadSoundBuffer = MakeSoundBuffer(ds, L"OFFROAD")) == NULL)
		return FALSE;
	OffRoadSoundBuffer->SetPan(DSBPAN_RIGHT);
	OffRoadSoundBuffer->SetVolume(AmigaVolumeToDirectX(64));

	if ((EngineSoundBuffers[0] = MakeSoundBuffer(ds, L"TICKOVER")) == NULL)
		return FALSE;
	if ((EngineSoundBuffers[1] = MakeSoundBuffer(ds, L"ENGINEPITCH2")) == NULL)
		return FALSE;
	if ((EngineSoundBuffers[2] = MakeSoundBuffer(ds, L"ENGINEPITCH3")) == NULL)
		return FALSE;
	if ((EngineSoundBuffers[3] = MakeSoundBuffer(ds, L"ENGINEPITCH4")) == NULL)
		return FALSE;
	if ((EngineSoundBuffers[4] = MakeSoundBuffer(ds, L"ENGINEPITCH5")) == NULL)
		return FALSE;
	if ((EngineSoundBuffers[5] = MakeSoundBuffer(ds, L"ENGINEPITCH6")) == NULL)
		return FALSE;
	if ((EngineSoundBuffers[6] = MakeSoundBuffer(ds, L"ENGINEPITCH7")) == NULL)
		return FALSE;
	if ((EngineSoundBuffers[7] = MakeSoundBuffer(ds, L"ENGINEPITCH8")) == NULL)
		return FALSE;

	for (i = 0; i < 8; i++)
	{
		EngineSoundBuffers[i]->SetPan(DSBPAN_LEFT);
		// Original Amiga volume was 48, but have reduced this for testing
		EngineSoundBuffers[i]->SetVolume(AmigaVolumeToDirectX(48/2));
	}

	return TRUE;
	}

/**************************************************************************
  DSTerm
 **************************************************************************/

void DSTerm()
	{
    if (WreckSoundBuffer)		WreckSoundBuffer->Release(),	WreckSoundBuffer = NULL;
    if (HitCarSoundBuffer)		HitCarSoundBuffer->Release(),	HitCarSoundBuffer = NULL;
    if (GroundedSoundBuffer)	GroundedSoundBuffer->Release(),	GroundedSoundBuffer = NULL;
    if (CreakSoundBuffer)		CreakSoundBuffer->Release(),	CreakSoundBuffer = NULL;
    if (SmashSoundBuffer)		SmashSoundBuffer->Release(),	SmashSoundBuffer = NULL;
    if (OffRoadSoundBuffer)		OffRoadSoundBuffer->Release(),	OffRoadSoundBuffer = NULL;

	for (int i = 0; i < 8; i++)
	{
		if (EngineSoundBuffers[i]) EngineSoundBuffers[i]->Release(), EngineSoundBuffers[i] = NULL;
	}

    if (ds) ds->Release(), ds = NULL;
	}

/*	======================================================================================= */
/*	Function:		InitialiseData															*/
/*																							*/
/*	Description:																			*/
/*	======================================================================================= */

static long InitialiseData( void )
	{
	long success = FALSE;
#if defined(DEBUG) || defined(_DEBUG)
	errno_t err;

	if ((err = fopen_s( &out, OutputFile, "w" )) != 0)
		return FALSE;
#endif

	CreateSinCosTable();

	ConvertAmigaTrack(GetSetting(SETTING_TRACK) - 1);	// Little Ramp, or the last one raced on

	// Seed the random-number generator with current time so that
	// the numbers will be different every time we run
	srand( (unsigned)time( NULL ) );

	success = TRUE;

	return(success);
	}

/*	======================================================================================= */
/*	Function:		FreeData																*/
/*																							*/
/*	Description:																			*/
/*	======================================================================================= */

static void FreeData( void )
	{
	FreeTrackData();
	DSTerm();
#if defined(DEBUG) || defined(_DEBUG)
	fclose( out );
#endif
//	CloseAmigaRecording();
	return;
	}

/*	======================================================================================= */
/*	Function:		GetScreenDimensions														*/
/*																							*/
/*	Description:	Provide screen width and height											*/
/*	======================================================================================= */

/*	======================================================================================= */
/*	Function:		GetScreenDimensions															*/
/*																									*/
/*	Description:	Retrieve current screen/backbuffer width and height					*/
/*																									*/
/*	Parameters:		screen_width  - Output: current screen width in pixels				*/
/*					screen_height - Output: current screen height in pixels				*/
/*	======================================================================================= */

void GetScreenDimensions( long *screen_width,
						  long *screen_height )
	{
#ifdef linux
	*screen_width = g_screenWidth;
	*screen_height = g_screenHeight;
#else
	const D3DSURFACE_DESC *desc;
	desc = DXUTGetBackBufferSurfaceDesc();

	*screen_width = desc->Width;
	*screen_height = desc->Height;
#endif
	}

//--------------------------------------------------------------------------------------
// Colours
//--------------------------------------------------------------------------------------

#define NUM_PALETTE_ENTRIES     (42+6)
//#define	PALETTE_COMPONENT_BITS	(8)		// bits per colour r/g/b component

static PALETTEENTRY SCPalette[NUM_PALETTE_ENTRIES] =
	{
		{0x00, 0x00, 0x00},
		{0x00, 0x00, 0x00},
		{0x00, 0x00, 0x00},
		{0x00, 0x00, 0x00},
		{0x00, 0x00, 0x00},
		{0x00, 0x00, 0x00},
		{0x00, 0x00, 0x00},
		{0x00, 0x00, 0x00},
		{0x00, 0x00, 0x00},
		{0x00, 0x00, 0x00},

		// car colours 1
		{0x00, 0x00, 0x00},
		{0x88, 0x00, 0x22},
		{0xaa, 0x00, 0x33},
		{0xcc, 0x00, 0x44},
		{0xee, 0x00, 0x55},
		{0x22, 0x22, 0x33},
		{0x44, 0x44, 0x44},
		{0x33, 0x33, 0x33},

		// car colours 2
		{0x00, 0x00, 0x00},
		{0x22, 0x00, 0x88},
		{0x33, 0x00, 0xaa},
		{0x44, 0x00, 0xcc},
		{0x55, 0x00, 0xee},
		{0x22, 0x22, 0x33},
		{0x44, 0x44, 0x44},
		{0x33, 0x33, 0x33},

		// track colours (i.e. Stunt Car Racer car colours)
		{0x00, 0x00, 0x00},
		{0x99, 0x99, 0x77},
		{0xbb, 0xbb, 0x99},
		{0xff, 0xff, 0x00},
		{0x99, 0xbb, 0x33},
		{0x55, 0x77, 0x77},
		{0x55, 0xbb, 0xff},
		{0x55, 0x99, 0xff},
		{0x33, 0x55, 0x77},
		{0x55, 0x00, 0x00}, // 9
		{0x77, 0x33, 0x33},	//10
		{0x99, 0x55, 0x55},
		{0xdd, 0x99, 0x99}, //12
		{0x77, 0x77, 0x55},
		{0xbb, 0xbb, 0xbb},
		{0xff, 0xff, 0xff},

		// extra track colours (altered super league)
		{ 51,   51,  119},	// SCR_BASE_COLOUR+16
		{119,  153,  119},
		{ 85,  153,   85},
		{0x00, 0x00, 0x55}, //19
		{0x33, 0x33, 0x77},	//20
		{0x99, 0x99, 0xdd}, //21
	};


DWORD SCRGB (long colour_index)		// return full RGB value
	{
	return(D3DCOLOR_XRGB(SCPalette[colour_index].peRed,
					SCPalette[colour_index].peGreen,
					SCPalette[colour_index].peBlue));
	}

DWORD Fill_Colour, Line_Colour;

void SetSolidColour (long colour_index)
	{
/*
    static DWORD reducedSCPalette[NUM_PALETTE_ENTRIES];
    static long first_time = TRUE;

    // make all reduced palette values on first call
    if (first_time)
        {
        long i;
        for (i = 0; i < NUM_PALETTE_ENTRIES; i++)
            {
            // reduce R/G/B to 5/8 of original
            reducedSCPalette[i] = D3DCOLOR_XRGB((5*SCPalette[i].peRed)/8,
			                               (5*SCPalette[i].peGreen)/8,
			                               (5*SCPalette[i].peBlue)/8);
            }

        first_time = FALSE;
        }

	Fill_Colour = reducedSCPalette[colour_index];
*/
	Fill_Colour = SCRGB(colour_index);
	}


void SetLineColour (long colour_index)
	{
	Line_Colour = SCRGB(colour_index);
	}


void SetTextureColour (long colour_index)
	{
	Fill_Colour = SCRGB(colour_index);
	}

#ifdef NOT_USED
/*	======================================================================================= */
/*	Function:		EnforceConstantFrameRate												*/
/*																							*/
/*	Description:	Attempt to keep frame rate close to MAX_FRAME_RATE						*/
/*	======================================================================================= */

static void EnforceConstantFrameRate( long max_frame_rate )
	{
	static long first_time = TRUE;

	static DWORD last_time_ms;
	DWORD this_time_ms, frame_time_ms;
	DWORD min_frame_time_ms = (1000/max_frame_rate);
	long remaining_ms;	// use long because it is signed (DWORD isn't)


	if (first_time)
		{
		first_time = FALSE;
		last_time_ms = timeGetTime();
		}
	else
	{
	this_time_ms = timeGetTime();
	frame_time_ms = this_time_ms - last_time_ms;

	remaining_ms = static_cast<long>(min_frame_time_ms) - static_cast<long>(frame_time_ms);
	last_time_ms = this_time_ms;	if (remaining_ms > 0)
		{
		Sleep(remaining_ms);
		last_time_ms += static_cast<DWORD>(remaining_ms);
		}
	}	return;
	}
#endif

//--------------------------------------------------------------------------------------
// Global variables
//--------------------------------------------------------------------------------------
#ifdef linux
TTF_Font *g_pFont = NULL;
TTF_Font *g_pFontLarge = NULL;
GLuint   g_pSprite = 0;	// Texture for batching text calls
#else
ID3DXFont *g_pFont = NULL;         // Font for drawing text
ID3DXFont *g_pFontLarge = NULL;    // Font for drawing large text
ID3DXSprite *g_pSprite = NULL;       // Sprite for batching draw text calls
#endif

/*	======================================================================================= */
/*	Function:		GetTextScale															*/
/*																									*/
/*	Description:	Calculate text scaling factor based on current vs base resolution		*/
/*					Used to scale font sizes and text positions for different window sizes	*/
/*																									*/
/*	Returns:		Scaling factor (1.0 = base resolution, 2.0 = double size, etc.)		*/
/*	======================================================================================= */

// Helper function to get text scale based on current resolution
float GetTextScale()
{
	long current_width, current_height;
	GetScreenDimensions(&current_width, &current_height);
	float base_width = wideScreen ? static_cast<float>(BASE_WIDTH_WIDESCREEN) : static_cast<float>(BASE_WIDTH_STANDARD);
	return static_cast<float>(current_width) / base_width;
}

#ifndef linux
//--------------------------------------------------------------------------------------
// Rejects any devices that aren't acceptable by returning false
//--------------------------------------------------------------------------------------
bool CALLBACK IsDeviceAcceptable( D3DCAPS9 *pCaps, D3DFORMAT AdapterFormat, 
                                  D3DFORMAT BackBufferFormat, bool bWindowed, void *pUserContext )
{
    // Typically want to skip backbuffer formats that don't support alpha blending
    IDirect3D9 *pD3D = DXUTGetD3DObject(); 
    if( FAILED( pD3D->CheckDeviceFormat( pCaps->AdapterOrdinal, pCaps->DeviceType,
                    AdapterFormat, D3DUSAGE_QUERY_POSTPIXELSHADER_BLENDING, 
                    D3DRTYPE_TEXTURE, BackBufferFormat ) ) )
        return false;

    return true;
}


//--------------------------------------------------------------------------------------
// Before a device is created, modify the device settings as needed
//--------------------------------------------------------------------------------------
bool CALLBACK ModifyDeviceSettings( DXUTDeviceSettings *pDeviceSettings, const D3DCAPS9 *pCaps, void *pUserContext )
{
    // For the first device created if its a REF device, optionally display a warning dialog box
    static bool s_bFirstTime = true;
    if( s_bFirstTime )
    {
        s_bFirstTime = false;
        if( pDeviceSettings->DeviceType == D3DDEVTYPE_REF )
            DXUTDisplaySwitchingToREFWarning();
    }

    return true;
}


//--------------------------------------------------------------------------------------
// Create any D3DPOOL_MANAGED resources here 
//--------------------------------------------------------------------------------------
HRESULT CALLBACK OnCreateDevice( IDirect3DDevice9 *pd3dDevice, const D3DSURFACE_DESC *pBackBufferSurfaceDesc, void *pUserContext )
{
    HRESULT hr;

//    V_RETURN( g_DialogResourceManager.OnCreateDevice( pd3dDevice ) );
//    V_RETURN( g_SettingsDlg.OnCreateDevice( pd3dDevice ) );

    // Initialize the fonts with scaled sizes
	float textScale = GetTextScale();
    V_RETURN( D3DXCreateFont( pd3dDevice, static_cast<int>(15 * textScale), 0, FW_BOLD, 1, FALSE, DEFAULT_CHARSET, 
                              OUT_DEFAULT_PRECIS, DEFAULT_QUALITY, DEFAULT_PITCH | FF_DONTCARE, 
                              L"Arial", &g_pFont ) );

    V_RETURN( D3DXCreateFont( pd3dDevice, static_cast<int>(25 * textScale), 0, FW_BOLD, 1, FALSE, DEFAULT_CHARSET, 
                              OUT_DEFAULT_PRECIS, DEFAULT_QUALITY, DEFAULT_PITCH | FF_DONTCARE, 
                              L"Arial", &g_pFontLarge ) );

    return S_OK;
}


//--------------------------------------------------------------------------------------
// Create any D3DPOOL_DEFAULT resources here 
//--------------------------------------------------------------------------------------
HRESULT CALLBACK OnResetDevice( IDirect3DDevice9 *pd3dDevice, 
                                const D3DSURFACE_DESC *pBackBufferSurfaceDesc, void *pUserContext )
{
    HRESULT hr;

//    V_RETURN( g_DialogResourceManager.OnResetDevice() );
//    V_RETURN( g_SettingsDlg.OnResetDevice() );

    // Recreate fonts with proper scaling for new resolution
	if( g_pFont )
	{
		g_pFont->Release();
		g_pFont = NULL;
	}
	if( g_pFontLarge )
	{
		g_pFontLarge->Release();
		g_pFontLarge = NULL;
	}
	
	float textScale = GetTextScale();
	V_RETURN( D3DXCreateFont( pd3dDevice, static_cast<int>(15 * textScale), 0, FW_BOLD, 1, FALSE, DEFAULT_CHARSET, 
	                          OUT_DEFAULT_PRECIS, DEFAULT_QUALITY, DEFAULT_PITCH | FF_DONTCARE, 
	                          L"Arial", &g_pFont ) );
	
	V_RETURN( D3DXCreateFont( pd3dDevice, static_cast<int>(25 * textScale), 0, FW_BOLD, 1, FALSE, DEFAULT_CHARSET, 
	                          OUT_DEFAULT_PRECIS, DEFAULT_QUALITY, DEFAULT_PITCH | FF_DONTCARE, 
	                          L"Arial", &g_pFontLarge ) );

    // Create a sprite to help batch calls when drawing many lines of text
    V_RETURN( D3DXCreateSprite( pd3dDevice, &g_pSprite ) );

	if (FAILED(D3DXCreateTextureFromResource(pd3dDevice, NULL, L"ATLAS", &g_pAtlas)))
	{
		OutputDebugStringW(L"ERROR: Failed to create texture from ATLAS resource\n");
		return E_FAIL;
	}

	InitAtlasCoord();

	if ((hr = CreatePolygonVertexBuffer(pd3dDevice)) != S_OK)
	{
		OutputDebugStringW(L"ERROR: Failed to create polygon vertex buffer\n");
		return hr;
	}
	if ((hr = CreateTrackVertexBuffer(pd3dDevice)) != S_OK)
	{
		OutputDebugStringW(L"ERROR: Failed to create track vertex buffer\n");
		return hr;
	}
	if ((hr = CreateShadowVertexBuffer(pd3dDevice)) != S_OK)
	{
		OutputDebugStringW(L"ERROR: Failed to create shadow vertex buffer\n");
		return hr;
	}
	if ((hr = CreateCarVertexBuffer(pd3dDevice)) != S_OK)
	{
		OutputDebugStringW(L"ERROR: Failed to create car vertex buffer\n");
		return hr;
	}
	if ((hr = CreateCockpitVertexBuffer(pd3dDevice)) != S_OK)
	{
		OutputDebugStringW(L"ERROR: Failed to create cockpit vertex buffer\n");
		return hr;
	}

	// Set the projection transform (view and world are updated per frame)
    D3DXMATRIX matProj;
	FLOAT fAspect = pBackBufferSurfaceDesc->Width / static_cast<FLOAT>(pBackBufferSurfaceDesc->Height);
    D3DXMatrixPerspectiveFovLH( &matProj, D3DX_PI/4, fAspect, 0.5f, FURTHEST_Z );
    pd3dDevice->SetTransform( D3DTS_PROJECTION, &matProj );

    pd3dDevice->SetRenderState( D3DRS_ZENABLE,      TRUE );
    pd3dDevice->SetRenderState( D3DRS_SHADEMODE,    D3DSHADE_FLAT );
    pd3dDevice->SetRenderState( D3DRS_LIGHTING,     FALSE );

	// Disable texture mapping by default (only DrawTrack() enables it)
	pd3dDevice->SetTextureStageState( 0, D3DTSS_COLOROP, D3DTOP_DISABLE );

	return S_OK;
}
#else
// some helper functions....
void CreateFonts()
{
	if(!TTF_WasInit() && TTF_Init()==-1) {
		printf("TTF_Init: %s\n", TTF_GetError());
		exit(1);
	}

	int smallSize = static_cast<int>(15 * GetTextScale());
	int largeSize = static_cast<int>(25 * GetTextScale());
	if (smallSize < 1) smallSize = 1;
	if (largeSize < 1) largeSize = 1;

	if (g_pFont==NULL)
	{
		g_pFont = TTF_OpenFont("DejaVuSans-Bold.ttf", smallSize);
	}
	if (g_pFontLarge==NULL)
	{
		g_pFontLarge = TTF_OpenFont("DejaVuSans-Bold.ttf", largeSize);
	}
	printf("Font created (%p / %p)\n", g_pFont, g_pFontLarge);
}
void CloseFonts()
{
	if (g_pFont!=NULL)
	{
		TTF_CloseFont(g_pFont);
		g_pFont = 0;
	}
	if (g_pFontLarge!=NULL)
	{
		TTF_CloseFont(g_pFontLarge);
		g_pFontLarge = NULL;
	}
}
void LoadTextures()
{
	if (!g_pAtlas) g_pAtlas = new IDirect3DTexture9();
	g_pAtlas->LoadTexture("Bitmap/atlas.png");
	InitAtlasCoord();
	printf("Texture loaded\n");
}
void CreateBuffers(IDirect3DDevice9 *pd3dDevice)
{
	if (CreatePolygonVertexBuffer(pd3dDevice) != S_OK)
		printf("Error creating PolygonVertexBuffer\n");
	if (CreateTrackVertexBuffer(pd3dDevice) != S_OK)
		printf("Error creating TrackVertexBuffer\n");
	if (CreateShadowVertexBuffer(pd3dDevice) != S_OK)
		printf("Error creating ShadowVertexBuffer\n");
	if (CreateCarVertexBuffer(pd3dDevice) != S_OK)
		printf("Error creating CarVertexBuffer\n");
	if (CreateCockpitVertexBuffer(pd3dDevice) != S_OK)
		printf("Error creating CarVertexBuffer\n");

}
#endif	//!linux
/*	======================================================================================= */
/*	Function:		CalcTrackMenuViewpoint													*/
/*																							*/
/*	Description:	*/
/*	======================================================================================= */

static void CalcTrackMenuViewpoint( void )
{
static long circle_y_angle = 0;

short sin, cos;
long centre = (NUM_TRACK_CUBES * CUBE_SIZE)/2;
long radius = ((NUM_TRACK_CUBES - 2) * CUBE_SIZE)/PRECISION;

	// Target orientation - centre of world
	target_x = (NUM_TRACK_CUBES * CUBE_SIZE)/2;
	target_y = 0;
	target_z = (NUM_TRACK_CUBES * CUBE_SIZE)/2;

	// camera moves in a circle around the track
	if (!bPaused) circle_y_angle += 128;
	circle_y_angle &= (MAX_ANGLE - 1);

	GetSinCos(circle_y_angle, &sin, &cos);

	viewpoint1_x = centre + (sin * radius);
	viewpoint1_y = -CUBE_SIZE * 3;
	viewpoint1_z = centre + (cos * radius);

	LockViewpointToTarget(viewpoint1_x,
						  viewpoint1_y,
						  viewpoint1_z,
						  target_x,
						  target_y,
						  target_z,
						  &viewpoint1_x_angle,
						  &viewpoint1_y_angle);
	viewpoint1_z_angle = 0;
}

/*	======================================================================================= */
/*	Function:		CalcTrackPreviewViewpoint												*/
/*																							*/
/*	Description:	*/
/*	======================================================================================= */

#define NUM_PREVIEW_CAMERAS (9)

static void CalcTrackPreviewViewpoint( void )
{
	// Target orientation - opponent
	target_x = opponent_x,
	target_y = opponent_y,
	target_z = opponent_z;

#ifndef  PREVIEW_METHOD1
	long centre = (NUM_TRACK_CUBES * CUBE_SIZE)/2;

	viewpoint1_x = centre;

	if (TrackID == DRAW_BRIDGE)
		viewpoint1_y = opponent_y - (CUBE_SIZE*5)/2;	// Draw Bridge requires a higher viewpoint
	else
		viewpoint1_y = opponent_y - CUBE_SIZE/2;

	viewpoint1_z = centre;

    viewpoint1_x += (target_x-viewpoint1_x)/2;
    viewpoint1_z += (target_z-viewpoint1_z)/2;

	// lock viewpoint y angle to target
	LockViewpointToTarget(viewpoint1_x,
						  viewpoint1_y,
						  viewpoint1_z,
						  target_x,
						  target_y,
						  target_z,
						  &viewpoint1_x_angle,
						  &viewpoint1_y_angle);
#else
    // cameras - four at corners, four half way along, one at centre
    long camera_x[NUM_PREVIEW_CAMERAS] =
                                        {CUBE_SIZE,
                                         CUBE_SIZE,
                                         (NUM_TRACK_CUBES-1) * CUBE_SIZE,
                                         (NUM_TRACK_CUBES-1) * CUBE_SIZE,
                                         //
                                         0,
                                         (NUM_TRACK_CUBES/2) * CUBE_SIZE,
                                         (NUM_TRACK_CUBES) * CUBE_SIZE,
                                         (NUM_TRACK_CUBES/2) * CUBE_SIZE,
                                         //
                                         (NUM_TRACK_CUBES/2) * CUBE_SIZE
                                        };
    long camera_z[NUM_PREVIEW_CAMERAS] =
                                        {CUBE_SIZE,
                                         (NUM_TRACK_CUBES-1) * CUBE_SIZE,
                                         (NUM_TRACK_CUBES-1) * CUBE_SIZE,
                                         CUBE_SIZE,
                                         //
                                         (NUM_TRACK_CUBES/2) * CUBE_SIZE,
                                         (NUM_TRACK_CUBES) * CUBE_SIZE,
                                         (NUM_TRACK_CUBES/2) * CUBE_SIZE,
                                         0,
                                         //
                                         (NUM_TRACK_CUBES/2) * CUBE_SIZE
                                        };

    // calculate nearest camera
    long camera, distance, shortest_distance = 0, nearest = 0;
    double o, a;
    for (camera = 0; camera < NUM_PREVIEW_CAMERAS; camera++)
        {
        o = double(camera_x[camera] - target_x);
        a = double(camera_z[camera] - target_z);
        distance = static_cast<long>(sqrt((o*o) + (a*a)));

        if (camera == 0)
            {
            shortest_distance = distance;
            nearest = camera;
            }
        else if (distance < shortest_distance)
            {
            shortest_distance = distance;
            nearest = camera;
            }
        }

	viewpoint1_x = camera_x[nearest];
	viewpoint1_y = player1_y - CUBE_SIZE/2;
	viewpoint1_z = camera_z[nearest];

	LockViewpointToTarget(viewpoint1_x,
						  viewpoint1_y,
						  viewpoint1_z,
						  target_x,
						  target_y,
						  target_z,
						  &viewpoint1_x_angle,
						  &viewpoint1_y_angle);
#endif

	viewpoint1_z_angle = 0;
}

/*	======================================================================================= */
/*	Function:		CalcGameViewpoint														*/
/*																							*/
/*	Description:	*/
/*	======================================================================================= */

static void CalcGameViewpoint( void )
{
long x_offset, y_offset, z_offset;

	if (bOutsideView)
	{
		// set Viewpoint 1 to behind Player 1
		// 04/11/1998 - would probably need to do a final rotation (i.e. of the trig. coefficients)
		//			    to allow a viewpoint with e.g. a different X angle to that of the player.
		//				For the car this would mean the following rotations: Y,X,Z, Y,X,Z, X
		//				For the viewpoint this would mean the following rotations: Y,X,Z, X (possibly!)
		CalcYXZTrigCoefficients(player1_x_angle,
								player1_y_angle,
								player1_z_angle);

		// vector from centre of car
		x_offset = 0;
		y_offset = 0xc0;
		z_offset = 0x300;
		WorldOffset(&x_offset, &y_offset, &z_offset);
		viewpoint1_x = (player1_x - x_offset);
		viewpoint1_y = (player1_y - y_offset);
		viewpoint1_z = (player1_z - z_offset);

		viewpoint1_x_angle = player1_x_angle;
		//viewpoint1_x_angle = (player1_x_angle + (48<<6)) & (MAX_ANGLE-1);
		viewpoint1_y_angle = player1_y_angle;
		//viewpoint1_y_angle = (player1_y_angle - (64<<6)) & (MAX_ANGLE-1);
		viewpoint1_z_angle = player1_z_angle;
		//viewpoint1_x_angle = 0;
		//viewpoint1_z_angle = 0;
	}
	else
	{
		viewpoint1_x = player1_x;
		viewpoint1_y = player1_y - (HEIGHT_ABOVE_ROAD << LOG_PRECISION);
//		viewpoint1_y = player1_y - (90 << LOG_PRECISION);
		viewpoint1_z = player1_z;

		viewpoint1_x_angle = player1_x_angle;
		viewpoint1_y_angle = player1_y_angle;
		viewpoint1_z_angle = player1_z_angle;
	}
}

//--------------------------------------------------------------------------------------
// Handle updates to the scene
//--------------------------------------------------------------------------------------
static D3DXMATRIX matWorldTrack, matWorldCar, matWorldOpponentsCar;


static void SetCarWorldTransform( void )
{
D3DXMATRIX matRot, matTemp, matTrans;

	D3DXMatrixIdentity(&matRot);
	float xa = ((static_cast<float>(player1_x_angle) * 2 * D3DX_PI) / 65536.0f);
	float ya = ((static_cast<float>(player1_y_angle) * 2 * D3DX_PI) / 65536.0f);
	float za = ((static_cast<float>(player1_z_angle) * 2 * D3DX_PI) / 65536.0f);
	// Produce and combine the rotation matrices
	D3DXMatrixRotationZ(&matTemp, za);
	D3DXMatrixMultiply(&matRot, &matRot, &matTemp);
	D3DXMatrixRotationX(&matTemp, xa);
	D3DXMatrixMultiply(&matRot, &matRot, &matTemp);
	D3DXMatrixRotationY(&matTemp, ya);
	D3DXMatrixMultiply(&matRot, &matRot, &matTemp);
	// Produce the translation matrix
	// Position car slightly higher than wheel height (VCAR_HEIGHT/4) so wheels are fully visible
	D3DXMatrixTranslation( &matTrans, static_cast<float>(player1_x>>LOG_PRECISION), static_cast<float>(-player1_y>>LOG_PRECISION)+VCAR_HEIGHT/3, static_cast<float>(player1_z>>LOG_PRECISION) );
	// Combine the rotation and translation matrices to complete the world matrix
	D3DXMatrixMultiply(&matWorldCar, &matRot, &matTrans);
}


static void SetOpponentsCarWorldTransform( void )
{
D3DXMATRIX matRot, matTemp, matTrans;

	D3DXMatrixIdentity(&matRot);
//	float xa = (((float)opponent_x_angle * 2 * D3DX_PI) / 65536.0f);
//	float ya = (((float)opponent_y_angle * 2 * D3DX_PI) / 65536.0f);
//	float za = (((float)opponent_z_angle * 2 * D3DX_PI) / 65536.0f);
	// Produce and combine the rotation matrices
	D3DXMatrixRotationZ(&matTemp, opponent_z_angle);
	D3DXMatrixMultiply(&matRot, &matRot, &matTemp);
	D3DXMatrixRotationX(&matTemp, opponent_x_angle);
	D3DXMatrixMultiply(&matRot, &matRot, &matTemp);
	D3DXMatrixRotationY(&matTemp, opponent_y_angle);
	D3DXMatrixMultiply(&matRot, &matRot, &matTemp);
	// Produce the translation matrix
	// Position car at wheel height (VCAR_HEIGHT/4)
	D3DXMatrixTranslation( &matTrans, static_cast<float>(opponent_x>>LOG_PRECISION), static_cast<float>(-opponent_y>>LOG_PRECISION)+VCAR_HEIGHT/4, static_cast<float>(opponent_z>>LOG_PRECISION) );
	// Combine the rotation and translation matrices to complete the world matrix
	D3DXMatrixMultiply(&matWorldOpponentsCar, &matRot, &matTrans);
}


static void StopEngineSound( void )
{
	if (engineSoundPlaying)
	{
		for (int i = 0; i < 8; i++)
			EngineSoundBuffers[i]->Stop();

		engineSoundPlaying = FALSE;
	}
}


void CALLBACK OnFrameMove( IDirect3DDevice9 *pd3dDevice, double fTime, float fElapsedTime, void *pUserContext )
{
static D3DXVECTOR3 vUpVec( 0.0f, 1.0f, 0.0f );
static long frameCount = 0;
DWORD input = lastInput;	// take copy of user input
#ifdef USE_SDL2
	if (!input) input = GamepadInput();	// keys take priority, as in CarControl
#endif
D3DXMATRIX matRot, matTemp, matTrans, matView;

#ifndef linux
// Crude cap method: keep the game logic at the 50Hz game tick rate, as the
// SDL builds' paced main loop does. The frame loop still runs at the display
// rate, but passes without a game tick are skipped.
static float lastFrame = 0.0f;
#define FPSMAX (1.0f/50.f)
	lastFrame += fElapsedTime;
	if (lastFrame < FPSMAX)
		return;
	lastFrame -= FPSMAX;

	XInputMenus();
#endif
	bFrameMoved = FALSE;
//	VALUE3 = frameGap;

	if (GameMode == GAME_OVER)
	{
		StopEngineSound();
		return;
	}

	if (bPaused)
	{
		StopEngineSound();
	}

	if (TrackID == NO_TRACK)
		return;

	// Track preview and game mode run at reduced frame rate
	if ((GameMode == TRACK_PREVIEW) || (GameMode == GAME_IN_PROGRESS))
	{
		if (GameMode == GAME_IN_PROGRESS)
		{
			// Following function should run at 50Hz
			if (!bPaused) FramesWheelsEngine(EngineSoundBuffers);
		}

		if (frameCount > 0)
			--frameCount;

		if (frameCount == 0)
		{
			frameCount = frameGap;
			//DXUTPause( false, false );	//pausing doesn't work properly
		}
		else
		{
			//if (frameCount == frameGap-1) DXUTPause( true, true );	//pausing doesn't work properly
			return;
		}
	}
	else if (GameMode == TRACK_MENU)
	{
		// Stop engine sound if at track menu or if game has finished
		StopEngineSound();
	}

	if ((GameMode == GAME_IN_PROGRESS) && ((keyPress == 'R') || bReversePressed))
	{
		// point car in opposite direction
		bReversePressed = FALSE;
		player1_y_angle += _180_DEGREES;
		player1_y_angle &= (MAX_ANGLE-1);
		INITIALISE_PLAYER = TRUE;
		keyPress = '\0';
	}

	if (!bPaused)
		MoveDrawBridge();

	// Car behaviour
	if ((GameMode == TRACK_PREVIEW) || (GameMode == GAME_IN_PROGRESS))
	{
		if (!bPaused)
		{
			if ((GameMode == GAME_IN_PROGRESS) && (!bPlayerPaused))
				CarBehaviour(input,
							 &player1_x,
							 &player1_y,
							 &player1_z,
							 &player1_x_angle,
							 &player1_y_angle,
							 &player1_z_angle);

			OpponentBehaviour(&opponent_x,
							  &opponent_y,
							  &opponent_z,
							  &opponent_x_angle,
							  &opponent_y_angle,
							  &opponent_z_angle,
							  bOpponentPaused);
		}

		LimitViewpointY(&player1_y);
	}

	if ((GameMode == TRACK_MENU) || (GameMode == TRACK_PREVIEW))
	{
		if (GameMode == TRACK_MENU)
			CalcTrackMenuViewpoint();
		else
		{
			CalcTrackPreviewViewpoint();

			// Set the car's world transform matrix
			SetOpponentsCarWorldTransform();
		}

		// Set Direct3D transforms, ready for OnFrameRender
		viewpoint1_x >>= LOG_PRECISION;
		// NOTE: viewpoint1_y must be preserved for use by DrawBackdrop
		viewpoint1_z >>= LOG_PRECISION;

		target_x >>= LOG_PRECISION;
		target_y = -target_y;
		target_y >>= LOG_PRECISION;
		target_z >>= LOG_PRECISION;

		// Set the track's world transform matrix
		D3DXMatrixIdentity( &matWorldTrack );

		//
		// Set the view transform matrix
		//
		// Set the eye point
		D3DXVECTOR3 vEyePt( static_cast<float>(viewpoint1_x), static_cast<float>(-viewpoint1_y>>LOG_PRECISION), static_cast<float>(viewpoint1_z) );
		// Set the lookat point
		D3DXVECTOR3 vLookatPt( static_cast<float>(target_x), static_cast<float>(target_y), static_cast<float>(target_z) );
		D3DXMatrixLookAtLH( &matView, &vEyePt, &vLookatPt, &vUpVec );
		pd3dDevice->SetTransform( D3DTS_VIEW, &matView );
	}
	else if (GameMode == GAME_IN_PROGRESS)
	{
		CalcGameViewpoint();

		// Set Direct3D transforms, ready for OnFrameRender
		viewpoint1_x >>= LOG_PRECISION;
		// NOTE: viewpoint1_y must be preserved for use by DrawBackdrop
		viewpoint1_z >>= LOG_PRECISION;

		// Set the track's world transform matrix
		D3DXMatrixIdentity( &matWorldTrack );

		// Set the opponent's car world transform matrix
		/*
		// temp set opponent's position to same as player
		if ((opponent_x == 0) && (opponent_y == 0) && (opponent_z == 0))
		{
			opponent_x = player1_x;
			opponent_y = player1_y + (0xc00 * 256 * 4);	// Subtract amount above road, added by PositionCarAbovePiece()
			opponent_z = player1_z;
			opponent_x_angle = player1_x_angle;
			opponent_y_angle = player1_y_angle;
			opponent_z_angle = player1_z_angle;
		}
		*/
		SetOpponentsCarWorldTransform();

		if (bOutsideView)
		{
			// Set the car's world transform matrix
			SetCarWorldTransform();
		}

		//
		// Set the view transform matrix
		//
		// Produce the translation matrix
		D3DXMatrixTranslation( &matTrans, static_cast<float>(-viewpoint1_x), static_cast<float>(viewpoint1_y>>LOG_PRECISION), static_cast<float>(-viewpoint1_z) );
		D3DXMatrixIdentity(&matRot);
		float xa = ((static_cast<float>(-viewpoint1_x_angle) * 2 * D3DX_PI) / 65536.0f);
		float ya = ((static_cast<float>(-viewpoint1_y_angle) * 2 * D3DX_PI) / 65536.0f);
		float za = ((static_cast<float>(-viewpoint1_z_angle) * 2 * D3DX_PI) / 65536.0f);
		// Produce and combine the rotation matrices
#ifdef linux
		D3DXMatrixRotationY(&matTemp, ya + D3DX_PI);
		D3DXMatrixMultiply(&matRot, &matRot, &matTemp);
		D3DXMatrixRotationX(&matTemp, -xa);
		D3DXMatrixMultiply(&matRot, &matRot, &matTemp);
		D3DXMatrixRotationZ(&matTemp, -za);
		D3DXMatrixMultiply(&matRot, &matRot, &matTemp);
#else
		D3DXMatrixRotationY(&matTemp, ya);
		D3DXMatrixMultiply(&matRot, &matRot, &matTemp);
		D3DXMatrixRotationX(&matTemp, xa);
		D3DXMatrixMultiply(&matRot, &matRot, &matTemp);
		D3DXMatrixRotationZ(&matTemp, za);
		D3DXMatrixMultiply(&matRot, &matRot, &matTemp);
#endif
		// Combine the rotation and translation matrices to complete the world matrix
		D3DXMatrixMultiply(&matView, &matTrans, &matRot);
#ifdef linux
		D3DXMatrixScaling(&matTrans, +1, -1, +1);
		D3DXMatrixMultiply(&matView, &matView, &matTrans);
#endif
		pd3dDevice->SetTransform( D3DTS_VIEW, &matView );
	}

	if (!bPaused)
		bFrameMoved = TRUE;
}


/*	======================================================================================= */
/*	Functions:		SelectTrack, SwitchLeague, ShowTrackMenu, ShowTrackPreview,				*/
/*					StartRace, RestartRace, PauseRace, ContinueRace, TurnCarRound, QuitGame	*/
/*																							*/
/*	Description:	Everything that the menus can do, from a menu row or an old key			*/
/*	======================================================================================= */
extern long opponentsID;

bool SelectTrack( long track_number )
	{
	if (! ConvertAmigaTrack(track_number))
		{
#if defined(DEBUG) || defined(_DEBUG)
		fprintf(out, "Failed to convert track %d\n", track_number);
#endif
		MessageBox(NULL, L"Failed to convert track", L"Error", MB_OK);	//temp
		return false;
		}

	if (CreateTrackVertexBuffer(DXUTGetD3DDevice()) != S_OK)
		{
#if defined(DEBUG) || defined(_DEBUG)
		fprintf(out, "Failed to create track vertex buffer %d\n", track_number);
#endif
		MessageBox(NULL, L"Failed to create track vertex buffer", L"Error", MB_OK);	//temp
		return false;
		}

	return true;
	}

void SwitchLeague( void )
	{
	bSuperLeague = !bSuperLeague;
	SetSetting(SETTING_SUPER_LEAGUE, bSuperLeague);
	CreateCarVertexBuffer(DXUTGetD3DDevice());	// recreate car
	if (TrackID != NO_TRACK) SelectTrack(TrackID);
	}

static void EndRace( void )
	{
	if (GameMode == TRACK_MENU)
		return;

	GameMode = TRACK_MENU;
	bPaused = FALSE;

	opponentsID = NO_OPPONENT;

	// reset all animated objects
	ResetDrawBridge();
	}

void ShowMainMenu( void )
	{
	EndRace();
	OpenMenuPage(MENU_MAIN);
	}

void ShowTrackMenu( void )
	{
	EndRace();
	OpenMenuPage(MENU_TRACKS);
	}

void ShowTrackPreview( void )
	{
	if (TrackID == NO_TRACK)
		return;

	SetSetting(SETTING_TRACK, TrackID + 1);

	bNewGame = TRUE;	// Used here just to reset the opponent's car, which is then shown during the track preview
	ResetPlayer();		// Also reset player to clear values if there was a previous game (CarBehaviour normally does this, but isn't called for track preview)
	GameMode = TRACK_PREVIEW;
	bPlayerPaused = bOpponentPaused = FALSE;
	}

void StartRace( void )
	{
	bNewGame = TRUE;
	GameMode = GAME_IN_PROGRESS;
	// initialise game data
	ResetLapData(OPPONENT);
	ResetLapData(PLAYER);
	gameStartTime = DXUTGetTime();
	gameEndTime = 0;
	if(bSuperLeague) {
		boostReserve = SuperBoost;
		road_cushion_value = 1;
		engine_power = 320;
		boost_unit_value = 12;
		opp_engine_power = 314;
	} else {
		boostReserve = StandardBoost;	// SuperBoost for super league
		road_cushion_value = 0;
		engine_power = 240;
		boost_unit_value = 16;
		opp_engine_power = 236;
	}
	boostUnit = 0;
	bPaused = bPlayerPaused = bOpponentPaused = FALSE;
	}

// The same as going back to the track menu and starting from there
void RestartRace( void )
	{
	ShowTrackMenu();
	ShowTrackPreview();
	StartRace();
	}

void PauseRace( void )
	{
	bPaused = TRUE;
	}

void ContinueRace( void )
	{
	bPaused = FALSE;
	}

void TurnCarRound( void )
	{
	bReversePressed = TRUE;
	ContinueRace();
	}

void QuitGame( void )
	{
#ifdef linux
	SDL_Event event;
	memset( &event, 0, sizeof(event) );
	event.type = SDL_QUIT;
	SDL_PushEvent( &event );
#else
	PostMessage( DXUTGetHWND(), WM_CLOSE, 0, 0 );
#endif
	}


/*	======================================================================================= */
/*	Function:		IsSettingUsed, GetGameSetting, UseSetting, ChangeGameSetting				*/
/*																							*/
/*	Description:	Where the game keeps each setting										*/
/*	======================================================================================= */

bool IsSettingUsed( SettingType setting )
	{
#ifndef SMOOTH_DRAWING
	if (setting == SETTING_SMOOTH) return false;
#endif
#ifndef linux
	if (setting == SETTING_VOLUME) return false;
#endif
	return true;
	}

long GetGameSetting( SettingType setting )
	{
	switch (setting)
		{
#ifdef SMOOTH_DRAWING
		case SETTING_SMOOTH:	return bSmoothDrawing;
#endif
		case SETTING_WRECK:		return bWreckEndsRace;
		case SETTING_CRANE:		return bCrane;
		case SETTING_SCENERY:	return GetSceneryType();
		default:				return GetSetting(setting);
		}
	}

static void UseSetting( SettingType setting, long value )
	{
	switch (setting)
		{
#ifdef SMOOTH_DRAWING
		case SETTING_SMOOTH:	bSmoothDrawing = (value != 0); break;
#endif
		case SETTING_WRECK:		bWreckEndsRace = (value != 0); break;
		case SETTING_CRANE:		bCrane = (value != 0); break;
		case SETTING_SCENERY:	SetSceneryType(value); break;
#ifdef linux
		case SETTING_VOLUME:	sound_set_level(value); break;
#endif
		case SETTING_SUPER_LEAGUE:	bSuperLeague = (value != 0); break;
		default:				break;
		}
	}

void ChangeGameSetting( SettingType setting, long value )
	{
	SetSetting(setting, value);
	UseSetting(setting, value);

	if ((setting == SETTING_VOLUME) && HitCarSoundBuffer)
		HitCarSoundBuffer->Play(0, 0, 0);	// to hear the new volume
	}

// When the game starts. The sound isn't ready yet, so main sets the volume
static void UseSavedSettings( void )
	{
	LoadSettings();
	for (long i = 0; i < NUM_SETTINGS; i++)
		if (i != SETTING_VOLUME) UseSetting((SettingType)i, GetSetting((SettingType)i));
	}


/*	======================================================================================= */
/*	Function:		DrawMenuRows															*/
/*																							*/
/*	Description:	Output the rows of the open menu page, with the bar's row in white		*/
/*	======================================================================================= */

// Text over the picture of a race has a black shadow
static void DrawMenuText( CDXUTTextHelper &txtHelper, int x, int y, const WCHAR *text, const D3DXCOLOR &colour, int shadow )
	{
	if (shadow > 0)
		{
		txtHelper.SetForegroundColor( D3DXCOLOR( 0.0f, 0.0f, 0.0f, 1.0f ) );
		txtHelper.SetInsertionPos( x + shadow, y + shadow );
		txtHelper.DrawTextLine( text );
		}
	txtHelper.SetForegroundColor( colour );
	txtHelper.SetInsertionPos( x, y );
	txtHelper.DrawTextLine( text );
	}

static void DrawMenuRows( CDXUTTextHelper &txtHelper, int x, int y, int lineHeight, int shadow )
	{
	const D3DXCOLOR white( 1.0f, 1.0f, 1.0f, 1.0f ), yellow( 1.0f, 1.0f, 0.0f, 1.0f );
	const long bar = GetMenuBar(), rows = GetMenuRows();
	const int valueX = x + lineHeight * 15;		// beyond the longest text on the settings page
	WCHAR text[MAX_MENU_TEXT];

	for (long row = 0; row < rows; row++, y += lineHeight)
		{
		GetMenuText( row, text );
		if (row == bar)
			DrawMenuText( txtHelper, x, y, L">", white, shadow );
		DrawMenuText( txtHelper, x + lineHeight, y, text, (row == bar) ? white : yellow, shadow );
		if (GetMenuValue( row, text ))
			DrawMenuText( txtHelper, valueX, y, text, (row == bar) ? white : yellow, shadow );
		}
	txtHelper.SetForegroundColor( yellow );
	}


/*	======================================================================================= */
/*	Function:		HandleTrackMenu															*/
/*																							*/
/*	Description:	Output track menu text													*/
/*	======================================================================================= */
#ifdef linux
#define FIRSTMENU SDLK_1
#define STARTMENU SDLK_s
#define LEAGUEMENU SDLK_l
#else
#define FIRSTMENU '1'
#define STARTMENU 'S'
#define LEAGUEMENU 'L'
#endif

static void HandleTrackMenu( CDXUTTextHelper &txtHelper )
	{
	const UINT firstMenuOption = FIRSTMENU, lastMenuOption = FIRSTMENU + NUM_TRACKS - 1;
	float textScale = GetTextScale();
	const int x = static_cast<int>((2+(wideScreen?10:0)) * textScale);
	txtHelper.SetInsertionPos( x, static_cast<int>(15*7*textScale) );
	const MenuPageType page = GetMenuPage();
	txtHelper.DrawTextLine( (page == MENU_MAIN) ? L"Stunt Car Racer" : (page == MENU_SETTINGS) ? L"Settings :-" : L"Choose track :-" );
	DrawMenuRows( txtHelper, x, static_cast<int>(15*8*textScale), static_cast<int>(15*textScale), 0 );

	// output instructions
	const D3DSURFACE_DESC *pd3dsdBackBuffer = DXUTGetBackBufferSurfaceDesc();
	txtHelper.SetInsertionPos( x, static_cast<int>(pd3dsdBackBuffer->Height-15*8*textScale) );
	txtHelper.DrawFormattedTextLine( L"Current track - " STRING, (TrackID == NO_TRACK ? L"None" : GetTrackName(TrackID)));
	if (page == MENU_SETTINGS)
		{
		txtHelper.DrawTextLine( L"Up and down to move, left and right to change, Escape to go back" );

		// The keys for tracks are for the other pages. The letters and numbers aren't used here
		if (((keyPress >= firstMenuOption) && (keyPress <= lastMenuOption)) || (keyPress == LEAGUEMENU) || (keyPress == STARTMENU))
			keyPress = '\0';
		return;
		}
	if (page == MENU_MAIN)
		txtHelper.DrawTextLine( L"Arrow keys to move, Enter or Space to choose" );
	else
		txtHelper.DrawTextLine( L"Arrow keys to move, Enter or Space to choose, Escape to go back" );
	txtHelper.DrawTextLine( L"Or '1' to '8', then 'S' to select.  'L' to switch Super League On/Off" );

	if ((keyPress >= firstMenuOption) && (keyPress <= lastMenuOption))
		{
		if (! SelectTrack(keyPress - firstMenuOption))	// start at 0
			return;
		ShowTrackMenu();	// from the main menu
		keyPress = '\0';
		}
	else if (keyPress == LEAGUEMENU)
		{
		SwitchLeague();
		ShowTrackMenu();
		keyPress = '\0';
		}

	if ((keyPress == STARTMENU) && (TrackID != NO_TRACK))
		{
		ShowTrackPreview();
		keyPress = '\0';
		}

	return;
	}


/*	======================================================================================= */
/*	Function:		HandleTrackPreview														*/
/*																							*/
/*	Description:	Output track preview text												*/
/*	======================================================================================= */

static void HandleTrackPreview( CDXUTTextHelper &txtHelper )
	{
	// output instructions
	const D3DSURFACE_DESC *pd3dsdBackBuffer = DXUTGetBackBufferSurfaceDesc();
	float textScale = GetTextScale();
	DrawMenuRows( txtHelper, static_cast<int>((2+(wideScreen?10:0)) * textScale), static_cast<int>(15*8*textScale), static_cast<int>(15*textScale), 0 );
	txtHelper.SetInsertionPos( static_cast<int>((2+(wideScreen?10:0)) * textScale), static_cast<int>(pd3dsdBackBuffer->Height-15*9*textScale) );
	txtHelper.DrawFormattedTextLine( L"Selected track - " STRING L".  Press 'S' to start game", (TrackID == NO_TRACK ? L"None" : GetTrackName(TrackID)));
	txtHelper.DrawTextLine( L"'M' or Escape for track menu");
	txtHelper.DrawTextLine( L"(Press F4 to change scenery, F9 / F10 for game speed)" );

	txtHelper.SetInsertionPos( static_cast<int>((2+(wideScreen?10:0)) * textScale), static_cast<int>(pd3dsdBackBuffer->Height-15*6*textScale) );
	txtHelper.DrawTextLine( L"Keyboard controls during game :-" );
	#if defined(PANDORA) || defined(PYRA)
	txtHelper.DrawTextLine( L"  DPad = Steer, (X) = Accelerate, (B) = Brake, (R) = Nitro" );
	#else
	txtHelper.DrawTextLine( L"  Arrow left = Steer left, Arrow right = Steer right" );
	txtHelper.DrawTextLine( L"  Arrow up = Accelerate, Arrow down = Brake, Space = Boost" );
	#endif
	txtHelper.DrawTextLine( L"  R = Point car in opposite direction, P = Pause, O = Unpause" );
	txtHelper.DrawTextLine( L"  M = Back to track menu, Escape = Pause menu" );

	if (keyPress == STARTMENU)
		{
		StartRace();
		keyPress = '\0';
		}

	return;
	}


//--------------------------------------------------------------------------------------
// Render the help and statistics text. This function uses the ID3DXFont interface for 
// efficient text rendering.  Also render text specific to GameMode.
//--------------------------------------------------------------------------------------
extern long new_damage;
extern WCHAR *opponentNames[];

// Race finished text is shown for six seconds, then the game ends
static void CheckRaceEnd( double currentTime )
{
	if (!raceFinished || bPaused)
		return;

	if (gameEndTime == 0.0)
		gameEndTime = currentTime;

	if ((currentTime - gameEndTime) > 6.0)
		GameMode = GAME_OVER;
}


void RenderText( double fTime )
{
    // The helper object simply helps keep track of text position, and color
    // and then it calls pFont->DrawText( m_pSprite, strMsg, -1, &rc, DT_NOCLIP, m_clr );
    // If NULL is passed in as the sprite object, then it will work fine however the 
    // pFont->DrawText() will not be batched together.  Batching calls will improve perf.
	float textScale = GetTextScale();
#ifdef linux
	// Cache the text helper so the glyph atlas is not rebuilt every frame, but
	// recreate it when the window (and therefore font size) changes.
	static CDXUTTextHelper *pTextHelper = NULL;
	static TTF_Font *pTextHelperFont = NULL;
	static int textHelperSize = 0;
	int helperSize = static_cast<int>(15 * textScale);
	if(pTextHelper == NULL || pTextHelperFont != g_pFont || textHelperSize != helperSize) {
		delete pTextHelper;
		pTextHelper = new CDXUTTextHelper( g_pFont, g_pSprite, helperSize );
		pTextHelperFont = g_pFont;
		textHelperSize = helperSize;
	}
	CDXUTTextHelper &txtHelper = *pTextHelper;
#else
    CDXUTTextHelper txtHelper( g_pFont, g_pSprite, static_cast<int>(15 * textScale) );
#endif

    // Output statistics
    txtHelper.Begin();
	txtHelper.SetForegroundColor( D3DXCOLOR( 1.0f, 1.0f, 0.0f, 1.0f ) );
	if (bShowStats)
	{
		txtHelper.SetInsertionPos( static_cast<int>((2+(wideScreen?10:0)) * textScale), 0 );
#ifndef linux
		txtHelper.DrawTextLine( DXUTGetFrameStats(true) );
		txtHelper.DrawTextLine( DXUTGetDeviceStats() );
#else
		
		txtHelper.DrawFormattedTextLine( L"fTime: %0.1f  sin(fTime): %0.4f", fTime, sin(fTime) );
#endif

#if defined(DEBUG) || defined(_DEBUG)
		// Output VALUE1, VALUE, VALUE3
		txtHelper.DrawFormattedTextLine( L"V1: %08x, V2: %08x, V3: %08x", VALUE1, VALUE2, VALUE3 );
#else
		// Output version
		txtHelper.DrawTextLine( L"Version 1.0" );
#endif
	}

	switch (GameMode)
		{
		case TRACK_MENU:
			HandleTrackMenu(txtHelper);
			txtHelper.End();
			break;

		case TRACK_PREVIEW:
			HandleTrackPreview(txtHelper);
			txtHelper.End();
			break;

		case GAME_IN_PROGRESS:
		case GAME_OVER:
			// Show car speed, damage and race details
			const D3DSURFACE_DESC *pd3dsdBackBuffer = DXUTGetBackBufferSurfaceDesc();
			WCHAR lapText[3] = L"  ";
			const bool menuOpen = (GetMenuPage() != MENU_NONE);	// its rows are where the messages are
#ifdef SMOOTH_DRAWING
			if ((DXUTGetTime() < smoothLabelEndTime) && !menuOpen)
			{
				txtHelper.SetInsertionPos( static_cast<int>((250+(wideScreen?80:0)) * textScale), static_cast<int>(pd3dsdBackBuffer->Height-15*18*textScale) );
				txtHelper.DrawTextLine( bSmoothDrawing ? L"Smooth drawing: on" : L"Smooth drawing: off" );
			}
#endif
			// Output opponent's name for four seconds at race start
			if (((DXUTGetTime() - gameStartTime) < 4.0) && (opponentsID != NO_OPPONENT) && !menuOpen)
			{
				txtHelper.SetInsertionPos( static_cast<int>((250+(wideScreen?80:0)) * textScale), static_cast<int>(pd3dsdBackBuffer->Height-15*20*textScale) );
				txtHelper.DrawFormattedTextLine( L"Opponent: " STRING, opponentNames[opponentsID] );
			}
			txtHelper.SetInsertionPos( static_cast<int>((2+(wideScreen?80:0)) * textScale), static_cast<int>(pd3dsdBackBuffer->Height-15*2*textScale) );
			if (lapNumber[PLAYER] > 0)
				StringCchPrintf( lapText, 3, L"%d", lapNumber[PLAYER] );
			txtHelper.SetForegroundColor( D3DXCOLOR( 0.0f, 0.0f, 0.0f, 1.0f ) );
			
			// Position text using base 800x480 coordinates, then scale
			float base_height = static_cast<float>(BASE_HEIGHT);
		float scaleY = static_cast<float>(pd3dsdBackBuffer->Height) / base_height;
		
#ifdef linux
		// DejaVu Sans is wider than Arial, which Windows uses, so it has its own positions
		long opponentsDistance = CalculateOpponentsDistance();
		txtHelper.SetInsertionPos( static_cast<int>((75+(wideScreen?80:0)) * textScale), static_cast<int>((BASE_HEIGHT - 52.0f) * scaleY) );
		txtHelper.DrawFormattedTextLine( L"L" STRING L"        B%02d", lapText, boostReserve );
		// the plus sign is wider than the minus sign
		txtHelper.SetInsertionPos( static_cast<int>(((opponentsDistance >= 0 ? 69 : 76)+(wideScreen?80:0)) * textScale), static_cast<int>((BASE_HEIGHT - 29.0f) * scaleY) );
		txtHelper.DrawFormattedTextLine( L"         %+05d", opponentsDistance );
#else
		// Boost text - positioned in top dashboard box
		txtHelper.SetInsertionPos( static_cast<int>((88+(wideScreen?80:0)) * textScale), static_cast<int>((BASE_HEIGHT - 48.0f) * scaleY) );
		txtHelper.DrawFormattedTextLine( L"L" STRING L"       B%02d", lapText, boostReserve );			// Distance text - positioned in bottom dashboard box
			txtHelper.SetInsertionPos( static_cast<int>((84+(wideScreen?80:0)) * textScale), static_cast<int>((BASE_HEIGHT - 25.0f) * scaleY) );
			txtHelper.DrawFormattedTextLine( L"        %+05d", CalculateOpponentsDistance() );
#endif

			txtHelper.End();

			const long cranePrompt = (raceFinished || menuOpen) ? 0 : CranePrompt();
			if (raceFinished || cranePrompt || menuOpen)
			{
#ifdef linux
				static CDXUTTextHelper *pTextHelperLarge = NULL;
				static TTF_Font *pTextHelperLargeFont = NULL;
				static int textHelperLargeSize = 0;
				int helperLargeSize = static_cast<int>(25 * textScale);
				if(pTextHelperLarge == NULL || pTextHelperLargeFont != g_pFontLarge || textHelperLargeSize != helperLargeSize) {
					delete pTextHelperLarge;
					pTextHelperLarge = new CDXUTTextHelper( g_pFontLarge, g_pSprite, helperLargeSize );
					pTextHelperLargeFont = g_pFontLarge;
					textHelperLargeSize = helperLargeSize;
				}
				CDXUTTextHelper &txtHelperLarge = *pTextHelperLarge;
#else
				CDXUTTextHelper txtHelperLarge( g_pFontLarge, g_pSprite, static_cast<int>(25 * textScale) );
#endif

				txtHelperLarge.Begin();

				double currentTime = DXUTGetTime(), diffTime;
#ifdef SMOOTH_DRAWING
				if (!bSmoothPicture)
#endif
					CheckRaceEnd( currentTime );
				diffTime = currentTime - gameEndTime;

				if (cranePrompt)
				{
					txtHelperLarge.SetInsertionPos( static_cast<int>((236+(wideScreen?80:0)) * textScale), static_cast<int>(pd3dsdBackBuffer->Height-25*12*textScale) );
					txtHelperLarge.SetForegroundColor( D3DXCOLOR( 1.0f, 1.0f, 1.0f, 1.0f ) );
					txtHelperLarge.DrawTextLine( (cranePrompt == 1) ? L"DROP START" : L"PRESS BOOST" );
				}
				else if (GetMenuPage() != MENU_NONE)	// paused, or CheckRaceEnd has just ended the game
				{
					const int x = static_cast<int>((215+(wideScreen?80:0)) * textScale), lineHeight = static_cast<int>(25*textScale);
					const int shadow = static_cast<int>(textScale + 0.5f);
					DrawMenuText( txtHelperLarge, x + lineHeight, static_cast<int>(pd3dsdBackBuffer->Height-25*14*textScale), (GameMode == GAME_OVER) ? L"GAME OVER" : L"PAUSED",
								  D3DXCOLOR( 1.0f, 1.0f, 1.0f, 1.0f ), shadow );
					DrawMenuRows( txtHelperLarge, x, static_cast<int>(pd3dsdBackBuffer->Height-25*12.5f*textScale), lineHeight, shadow );
				}
				else
				{
					long intTime = static_cast<long>(diffTime);
					// Text flashes white/black, changing every half second
					if ((diffTime - (double)intTime) < 0.5)
						txtHelperLarge.SetForegroundColor( D3DXCOLOR( 1.0f, 1.0f, 1.0f, 1.0f ) );
					else
						txtHelperLarge.SetForegroundColor( D3DXCOLOR( 0.0f, 0.0f, 0.0f, 1.0f ) );

					txtHelperLarge.SetInsertionPos( static_cast<int>((250+(wideScreen?80:0)) * textScale), static_cast<int>(pd3dsdBackBuffer->Height-25*12*textScale) );

					if (carWrecked)
						txtHelperLarge.DrawTextLine( L"WRECKED" );
					else if (raceWon)
						txtHelperLarge.DrawTextLine( L"RACE WON" );
					else
						txtHelperLarge.DrawTextLine( L"RACE LOST" );
				}

				txtHelperLarge.End();
			}
			break;
		}
//	VALUE2 = raceFinished ? 1 : 0;
//	VALUE3 = (long)gameEndTime;
}


#ifdef NOT_USED
//-----------------------------------------------------------------------------
// Name: SetupLights()
// Desc: Sets up the lights and materials for the scene.
//-----------------------------------------------------------------------------
void SetupLights( IDirect3DDevice9 *pd3dDevice )
{
D3DXVECTOR3 vecDir;
D3DLIGHT9 light;

    // Set up a material. The material here just has the diffuse and ambient
    // colors set to white. Note that only one material can be used at a time.
    D3DMATERIAL9 mtrl;
    ZeroMemory( &mtrl, sizeof(D3DMATERIAL9) );
    mtrl.Diffuse.r = mtrl.Ambient.r = 1.0f;
    mtrl.Diffuse.g = mtrl.Ambient.g = 1.0f;
    mtrl.Diffuse.b = mtrl.Ambient.b = 1.0f;
    mtrl.Diffuse.a = mtrl.Ambient.a = 1.0f;
    pd3dDevice->SetMaterial( &mtrl );

	/*
    // Set up a white spotlight
    ZeroMemory( &light, sizeof(D3DLIGHT9) );
    light.Type       = D3DLIGHT_SPOT;
    light.Diffuse.r  = 1.0f;
    light.Diffuse.g  = 1.0f;
    light.Diffuse.b  = 1.0f;
	// Set position vector
//	light.Position = D3DXVECTOR3(32768.0f, 1000.0f, 32768.0f);
	if (GameMode == TRACK_MENU)
	{
		light.Position.x = 32768.0f;
		light.Position.y = 16384.0f;
		light.Position.z = 32768.0f;
	}
	else
	{
		light.Position.x = (player1_x>>LOG_PRECISION);
		light.Position.y = 16384.0f;
		light.Position.z = (player1_z>>LOG_PRECISION);
	}
	// Set direction vector to simulate sunlight
    vecDir = D3DXVECTOR3(0.0f, -1.0f, 0.0f);
    D3DXVec3Normalize( (D3DXVECTOR3*)&light.Direction, &vecDir );
    light.Range       = 32768;//((float)sqrt(FLT_MAX));
	light.Falloff = 1.0f;
	light.Attenuation0 = 1.0f;
	light.Attenuation1 = 0.0f;
	light.Attenuation2 = 0.0f;
	light.Theta = PI/3;
	light.Phi = PI/2;
	pd3dDevice->SetLight( 0, &light );
    pd3dDevice->LightEnable( 0, TRUE );
	*/

	/**/
    // Set up four white, directional lights
    ZeroMemory( &light, sizeof(D3DLIGHT9) );
    light.Type       = D3DLIGHT_DIRECTIONAL;
    light.Diffuse.r  = 0.33f;
    light.Diffuse.g  = 0.33f;
    light.Diffuse.b  = 0.33f;
	// Set direction vector to simulate sunlight
    vecDir = D3DXVECTOR3(0.2f, -0.7f, 0.5f);
    D3DXVec3Normalize( (D3DXVECTOR3*)&light.Direction, &vecDir );
    light.Range       = 10000.0f;
    pd3dDevice->SetLight( 1, &light );
    pd3dDevice->LightEnable( 1, TRUE );
	/**/
    vecDir = D3DXVECTOR3(0.2f, -0.7f, -0.5f);
    D3DXVec3Normalize( (D3DXVECTOR3*)&light.Direction, &vecDir );
    pd3dDevice->SetLight( 2, &light );
    pd3dDevice->LightEnable( 2, TRUE );
	/**/
    vecDir = D3DXVECTOR3(-0.2f, -0.7f, 0.5f);
    D3DXVec3Normalize( (D3DXVECTOR3*)&light.Direction, &vecDir );
    pd3dDevice->SetLight( 3, &light );
    pd3dDevice->LightEnable( 3, TRUE );
	/**/
    vecDir = D3DXVECTOR3(-0.2f, -0.7f, -0.5f);
    D3DXVec3Normalize( (D3DXVECTOR3*)&light.Direction, &vecDir );
    pd3dDevice->SetLight( 4, &light );
    pd3dDevice->LightEnable( 4, TRUE );
	/**/

    // Finally, turn on some ambient light and turn lighting on
    pd3dDevice->SetRenderState( D3DRS_AMBIENT, 0x00303030 );
	pd3dDevice->SetRenderState( D3DRS_LIGHTING, TRUE );
}
#endif


//--------------------------------------------------------------------------------------
// Smooth drawing between physics steps (see render/smooth.h)
//--------------------------------------------------------------------------------------
#ifdef SMOOTH_DRAWING
extern long GetShadowVertices( D3DXVECTOR3 *vertices );
extern void RemoveShadowTriangles( void );
extern void StoreShadowTriangle( D3DXVECTOR3 v1, D3DXVECTOR3 v2, D3DXVECTOR3 v3, long other_colour );

extern bool bMoveFlames;

static bool smoothDrawing = FALSE;			// the game's own values below need to be put back
static SmoothScene smoothGameScene;
static D3DXMATRIX matSmoothView, matSmoothCar, matSmoothOpponentsCar;
static long smooth_y, smooth_x_angle, smooth_y_angle, smooth_z_angle;

static SmoothObject GetSmoothObject( double x, double y, double z, double x_angle, double y_angle, double z_angle )
{
	SmoothObject object = { x, y, z, x_angle, y_angle, z_angle };
	return object;
}

static void SetShadow( const SmoothScene *scene )
{
	RemoveShadowTriangles();
	for (long i = 0; i+2 < scene->numShadowVertices; i += 3)
		StoreShadowTriangle( scene->shadow[i], scene->shadow[i+1], scene->shadow[i+2], 0 );
}

static long smoothTicks = 0;				// game ticks since the last physics step
static double smoothFraction = 1.0;			// how far to draw from the previous step to the latest one

// Store the scene if the physics has just run. Call after every OnFrameMove, even if no picture is drawn
static void SmoothTick( void )
{
static bool cut = FALSE;
const double units = 1 << LOG_PRECISION, radians = (2 * D3DX_PI) / 65536.0;

	if ((GameMode != GAME_IN_PROGRESS) && (GameMode != GAME_OVER))
	{
		SmoothReset();
		return;
	}

	if (bFrameMoved)
	{
		// viewpoint1_x and viewpoint1_z are already in drawing units
		SmoothScene scene;
		scene.camera = GetSmoothObject( viewpoint1_x, -viewpoint1_y/units, viewpoint1_z,
										viewpoint1_x_angle*radians, viewpoint1_y_angle*radians, viewpoint1_z_angle*radians );
		scene.player = GetSmoothObject( player1_x/units, -player1_y/units + VCAR_HEIGHT/3, player1_z/units,
										player1_x_angle*radians, player1_y_angle*radians, player1_z_angle*radians );
		scene.opponent = GetSmoothObject( opponent_x/units, -opponent_y/units + VCAR_HEIGHT/4, opponent_z/units,
										  opponent_x_angle, opponent_y_angle, opponent_z_angle );
		scene.numShadowVertices = GetShadowVertices( scene.shadow );
		SmoothStep( &scene, cut );
		smoothGameScene = scene;
		smoothTicks = 0;
		cut = FALSE;
	}
	else if (!bPaused)
		++smoothTicks;

	if (INITIALISE_PLAYER || bNewGame)
		cut = TRUE;		// the next step will put the car somewhere else
}

static void BeginSmoothDrawing( IDirect3DDevice9 *pd3dDevice )
{
const double units = 1 << LOG_PRECISION, radians = (2 * D3DX_PI) / 65536.0;
SmoothScene scene;

	if (!bSmoothPicture || !SmoothGetScene( &scene, smoothFraction ))
		return;

	// Keep the game's own values, for EndSmoothDrawing to put back
	smoothDrawing = TRUE;
	pd3dDevice->GetTransform( D3DTS_VIEW, &matSmoothView );
	matSmoothCar = matWorldCar;
	matSmoothOpponentsCar = matWorldOpponentsCar;
	smooth_y = viewpoint1_y;
	smooth_x_angle = viewpoint1_x_angle;
	smooth_y_angle = viewpoint1_y_angle;
	smooth_z_angle = viewpoint1_z_angle;

	D3DXMATRIX matView;
	SmoothViewMatrix( &matView, &scene.camera );
	pd3dDevice->SetTransform( D3DTS_VIEW, &matView );
	SmoothCarMatrix( &matWorldCar, &scene.player );
	SmoothCarMatrix( &matWorldOpponentsCar, &scene.opponent );
	SetShadow( &scene );

	// for DrawBackdrop
	viewpoint1_y = lround( -scene.camera.y * units );
	viewpoint1_x_angle = lround( scene.camera.x_angle / radians ) & (MAX_ANGLE-1);
	viewpoint1_y_angle = lround( scene.camera.y_angle / radians ) & (MAX_ANGLE-1);
	viewpoint1_z_angle = lround( scene.camera.z_angle / radians ) & (MAX_ANGLE-1);
}

static void EndSmoothDrawing( IDirect3DDevice9 *pd3dDevice )
{
	if (!smoothDrawing)
		return;

	smoothDrawing = FALSE;
	pd3dDevice->SetTransform( D3DTS_VIEW, &matSmoothView );
	matWorldCar = matSmoothCar;
	matWorldOpponentsCar = matSmoothOpponentsCar;
	SetShadow( &smoothGameScene );
	viewpoint1_y = smooth_y;
	viewpoint1_x_angle = smooth_x_angle;
	viewpoint1_y_angle = smooth_y_angle;
	viewpoint1_z_angle = smooth_z_angle;
}

// Game logic that is otherwise done while drawing. It must run exactly once per game tick:
// the dust sound, for one, uses the same random numbers as the opponent.
static void FinishGameTick( double fTime )
{
	if (GameMode == GAME_IN_PROGRESS)
	{
		DrawOtherGraphics();
		if (bFrameMoved) UpdateDamage();
		UpdateLapData();
	}
	CheckRaceEnd( fTime );
	bMoveFlames = TRUE;
}
#endif


//--------------------------------------------------------------------------------------
// Render the scene 
//--------------------------------------------------------------------------------------

void CALLBACK OnFrameRender( IDirect3DDevice9 *pd3dDevice, double fTime, float fElapsedTime, void *pUserContext )
{
HRESULT hr;

//    // Clear the render target and the zbuffer
//    V( pd3dDevice->Clear(0, NULL, D3DCLEAR_TARGET | D3DCLEAR_ZBUFFER, D3DCOLOR_ARGB(0, 45, 50, 170), 1.0f, 0) );

    // Clear the zbuffer
    V( pd3dDevice->Clear(0, NULL, D3DCLEAR_ZBUFFER, 0, 1.0f, 0) );

    // Render the scene
    if( SUCCEEDED( pd3dDevice->BeginScene() ) )
    {
		// Disable Z buffer and polygon culling, ready for DrawBackdrop()
		pd3dDevice->SetRenderState( D3DRS_ZENABLE, FALSE );
		pd3dDevice->SetRenderState( D3DRS_CULLMODE, D3DCULL_NONE );

#ifdef SMOOTH_DRAWING
		BeginSmoothDrawing(pd3dDevice);
#endif

		// Draw Backdrop
		DrawBackdrop(viewpoint1_y, viewpoint1_x_angle, viewpoint1_y_angle, viewpoint1_z_angle);

//		SetupLights(pd3dDevice);

		// Draw Track
		pd3dDevice->SetTransform( D3DTS_WORLD, &matWorldTrack );
		DrawTrack(pd3dDevice);

		switch (GameMode)
			{
			case TRACK_MENU:
				break;

			case TRACK_PREVIEW:
				// Draw Opponent's Car
				pd3dDevice->SetTransform( D3DTS_WORLD, &matWorldOpponentsCar );
				DrawCar(pd3dDevice);
				break;

			case GAME_IN_PROGRESS:
			case GAME_OVER:
				// Draw Opponent's Car
				pd3dDevice->SetTransform( D3DTS_WORLD, &matWorldOpponentsCar );
				DrawCar(pd3dDevice);

				if (bOutsideView)
				{
				// Draw Player1's Car
				pd3dDevice->SetTransform( D3DTS_WORLD, &matWorldCar );
				DrawCar(pd3dDevice);
				}
				else
				{
				// draw cockpit...
				DrawCockpit(pd3dDevice);
				}
				break;
			}

#ifdef SMOOTH_DRAWING
		EndSmoothDrawing(pd3dDevice);

		if ((GameMode == GAME_IN_PROGRESS) && !bSmoothPicture)
#else
		if (GameMode == GAME_IN_PROGRESS)
#endif
		{
			DrawOtherGraphics();

			//jsr	display.speed.bar
			if (bFrameMoved) UpdateDamage();

			UpdateLapData();
			//jsr	display.opponents.distance
		}

		RenderText( fTime );

		// End the scene
		pd3dDevice->EndScene();
	}
}

#ifndef linux
//--------------------------------------------------------------------------------------
// Handle messages to the application 
//--------------------------------------------------------------------------------------
LRESULT CALLBACK MsgProc( HWND hWnd, UINT uMsg, WPARAM wParam, LPARAM lParam, 
                          bool *pbNoFurtherProcessing, void *pUserContext )
{
	// Escape is a menu key (see KeyboardProc), but DXUT would quit
	if ((uMsg == WM_KEYDOWN) && (wParam == VK_ESCAPE))
	{
		*pbNoFurtherProcessing = true;
		return 0;
	}

	// No key releases arrive while another window has the keyboard
	if (uMsg == WM_KILLFOCUS)
		MenuKeysReleased();

	// Handle window resizing to preserve aspect ratio
	if (uMsg == WM_SIZING)
	{
		RECT* pRect = (RECT*)lParam;
		int width = pRect->right - pRect->left;
		int height = pRect->bottom - pRect->top;
		
		// Preserve aspect ratio based on wideScreen setting
		// wideScreen=1 means 16:10 (800:480), wideScreen=0 would be 4:3
		float targetAspect = wideScreen ? (800.0f / 480.0f) : (4.0f / 3.0f);
		float currentAspect = static_cast<float>(width) / static_cast<float>(height);
		
		// Adjust based on which edge is being dragged
		if (currentAspect > targetAspect)
		{
			// Too wide, adjust width
			int newWidth = static_cast<int>(height * targetAspect);
			if (wParam == WMSZ_LEFT || wParam == WMSZ_TOPLEFT || wParam == WMSZ_BOTTOMLEFT)
				pRect->left = pRect->right - newWidth;
			else
				pRect->right = pRect->left + newWidth;
		}
		else if (currentAspect < targetAspect)
		{
			// Too tall, adjust height
			int newHeight = static_cast<int>(width / targetAspect);
			if (wParam == WMSZ_TOP || wParam == WMSZ_TOPLEFT || wParam == WMSZ_TOPRIGHT)
				pRect->top = pRect->bottom - newHeight;
			else
				pRect->bottom = pRect->top + newHeight;
		}
		
		*pbNoFurtherProcessing = true;
		return 0;
	}
	
	return 0;
}

//--------------------------------------------------------------------------------------
// As a convenience, DXUT inspects the incoming windows messages for
// keystroke messages and decodes the message parameters to pass relevant keyboard
// messages to the application.  The framework does not remove the underlying keystroke 
// messages, which are still passed to the application's MsgProc callback.
//--------------------------------------------------------------------------------------
void CALLBACK KeyboardProc( UINT nChar, bool bKeyDown, bool bAltDown, void *pUserContext )
{
    if( bKeyDown )
    {
		keyPress = nChar;
        switch( nChar )
        {
#if defined(DEBUG) || defined(_DEBUG)
        case VK_F1:
            bTestKey = !bTestKey;
            break;
#endif
        case VK_F2:
            ++bTrackDrawMode;
			if (bTrackDrawMode > 1) bTrackDrawMode = 0;
			DXUTReset3DEnvironment();
            break;

        case VK_F4:
            NextSceneryType();
            SetSetting(SETTING_SCENERY, GetSceneryType());
            break;

        case VK_F5:
            bShowStats = !bShowStats;
            break;

        case VK_F6:
            bPlayerPaused = !bPlayerPaused;
            break;

        case VK_F7:
            bOpponentPaused = !bOpponentPaused;
            break;

		case VK_F9:
			if (frameGap > 1) frameGap--;
			break;

		case VK_F10:
			frameGap++;
			break;

#if defined(DEBUG) || defined(_DEBUG)
		case VK_BACK:
			bOutsideView = !bOutsideView;
            break;
#endif
		case 'M':
			ShowTrackMenu();
            break;

		case 'O':
			bPaused = FALSE;
            break;

		case 'P':
			bPaused = TRUE;
            break;

		case 'Z':
			bNewGame = TRUE;		// for testing to try stopping car positioning bug
            break;

		// controls for Car Behaviour, Player 1
        case VK_LEFT:
            MenuKeyDown( nChar, MENU_LEFT );
            lastInput |= KEY_P1_LEFT;
            break;

        case VK_RIGHT:
            MenuKeyDown( nChar, MENU_RIGHT );
            lastInput |= KEY_P1_RIGHT;
            break;

        case VK_SPACE:
            // no boost until it is pressed again, if it was for a menu
            if (! MenuKeyDown( nChar, MENU_CHOOSE ))
                lastInput |= KEY_P1_BOOST;
            break;

		case VK_DOWN:
            MenuKeyDown( nChar, MENU_DOWN );
            lastInput |= KEY_P1_BRAKE;
            break;

        case VK_UP:
            MenuKeyDown( nChar, MENU_UP );
            lastInput |= KEY_P1_ACCEL;
            break;

		case VK_RETURN:
			if (! bAltDown) MenuKeyDown( nChar, MENU_CHOOSE );
            break;

		case VK_ESCAPE:
			MenuKeyDown( nChar, MENU_BACK );
            break;
        }

#ifdef NOT_USED
        switch( nChar )
        {
            case VK_LEFT: fEyeX -= 1000.0f; break;
            case VK_RIGHT: fEyeX += 1000.0f; break;
            case VK_UP: fEyeY -= 1000.0f; break;
            case VK_DOWN: fEyeY += 1000.0f; break;
            case VK_PRIOR: fEyeZ -= 1000.0f; break;	// pgup
            case VK_NEXT: fEyeZ += 1000.0f; break;	// pgdn
        }
#endif
    }
	else
	{
		keyPress = '\0';
		MenuKeyUp( nChar );
        switch( nChar )
        {
		// controls for Car Behaviour, Player 1
        case VK_LEFT:
            lastInput &= ~KEY_P1_LEFT;
            break;

        case VK_RIGHT:
            lastInput &= ~KEY_P1_RIGHT;
            break;

        case VK_SPACE:	// couldn't find VK_ definition for HASH key
            lastInput &= ~KEY_P1_BOOST;
            break;

		case VK_DOWN:
            lastInput &= ~KEY_P1_BRAKE;
            break;

        case VK_UP:
            lastInput &= ~KEY_P1_ACCEL;
            break;
		}
	}
}


//--------------------------------------------------------------------------------------
// Release resources created in the OnResetDevice callback here 
//--------------------------------------------------------------------------------------
void CALLBACK OnLostDevice( void *pUserContext )
{
//    g_DialogResourceManager.OnLostDevice();
//    g_SettingsDlg.OnLostDevice();
//    CDXUTDirectionWidget::StaticOnLostDevice();
    if( g_pFont )
        g_pFont->OnLostDevice();
    if( g_pFontLarge )
        g_pFontLarge->OnLostDevice();
    SAFE_RELEASE(g_pSprite);

	FreePolygonVertexBuffer();
	FreeTrackVertexBuffer();
	FreeShadowVertexBuffer();
	FreeCarVertexBuffer();
	FreeCockpitVertexBuffer();

	if (g_pAtlas) g_pAtlas->Release(), g_pAtlas = NULL;
}


//--------------------------------------------------------------------------------------
// Release resources created in the OnCreateDevice callback here
//--------------------------------------------------------------------------------------
void CALLBACK OnDestroyDevice( void *pUserContext )
{
//    g_DialogResourceManager.OnDestroyDevice();
//    g_SettingsDlg.OnDestroyDevice();
    SAFE_RELEASE(g_pFont);
    SAFE_RELEASE(g_pFontLarge);

	FreePolygonVertexBuffer();
	FreeTrackVertexBuffer();
	FreeShadowVertexBuffer();
	FreeCarVertexBuffer();
	FreeCockpitVertexBuffer();
}


//--------------------------------------------------------------------------------------
// Initialize everything and go into a render loop
//--------------------------------------------------------------------------------------
INT WINAPI WinMain( HINSTANCE, HINSTANCE, LPSTR, int )
{
    // Enable run-time memory check for debug builds.
	wchar_t maintitle[50] = {0};
	wsprintf(maintitle, L"StuntCarRemake v%d.%02d.%02d", V_MAJOR, V_MINOR, V_PATCH);
#if defined(DEBUG) | defined(_DEBUG)
    _CrtSetDbgFlag( _CRTDBG_ALLOC_MEM_DF | _CRTDBG_LEAK_CHECK_DF );
#endif

    // Set the callback functions
    DXUTSetCallbackDeviceCreated( OnCreateDevice );
    DXUTSetCallbackDeviceReset( OnResetDevice );
    DXUTSetCallbackDeviceLost( OnLostDevice );
    DXUTSetCallbackDeviceDestroyed( OnDestroyDevice );
    DXUTSetCallbackMsgProc( MsgProc );
    DXUTSetCallbackKeyboard( KeyboardProc );
    DXUTSetCallbackFrameRender( OnFrameRender );
    DXUTSetCallbackFrameMove( OnFrameMove );
   
    // Perform any application-level initialization here
	UseSavedSettings();
	if (!InitialiseData())
	    return DXUTGetExitCode();

    // Initialize DXUT and create the desired Win32 window and Direct3D device for the application
    DXUTInit( true, true, true, false ); // Parse the command line, handle the default hotkeys, show msgboxes, don't handle Alt-Enter
    DXUTSetCursorSettings( true, true ); // Show the cursor and clip it when in full screen
    DXUTCreateWindow( maintitle );
	
	// Get screen resolution and set initial window size to roughly half
	int screenWidth = GetSystemMetrics(SM_CXSCREEN);
	int screenHeight = GetSystemMetrics(SM_CYSCREEN);
	int initialWidth = screenWidth / 2;
	int initialHeight = screenHeight / 2;
	// Maintain 16:10 aspect ratio
	if (initialWidth * 10 != initialHeight * 16) {
		initialHeight = (initialWidth * 10) / 16;
	}
	
    DXUTCreateDevice( D3DADAPTER_DEFAULT, true, initialWidth, initialHeight, IsDeviceAcceptable, ModifyDeviceSettings );
	wideScreen = 1;

//	DXUTSetConstantFrameTime( true, 0.033f );	// Doesn't seem to work

	//
	//	Initialise sound objects
	//
	if (!DSInit())
		return FALSE;

	if (!DSSetMode())
		return FALSE;

    // Start the render loop
    DXUTMainLoop();

    // Perform any application-level cleanup here
	FreeData();

    return DXUTGetExitCode();
}

#else

static void OnWindowResized( int width, int height );
#ifdef USE_SDL2
static void ConstrainWindowAspect( int *width, int *height );
#endif

IDirect3DDevice9 pd3dDevice;
#ifdef USE_SDL2
SDL_Window *window = NULL;
#endif

#ifdef __APPLE__
static void ToggleFullscreen()
{
	bool fullscreen = (SDL_GetWindowFlags( window ) & SDL_WINDOW_FULLSCREEN) != 0;
	// the resize event that follows updates the viewport and fonts
	if( SDL_SetWindowFullscreen( window, fullscreen ? 0 : SDL_WINDOW_FULLSCREEN_DESKTOP ) == 0 )
		SDL_ShowCursor( fullscreen ? SDL_ENABLE : SDL_DISABLE );
}
#endif

bool process_events()
{
    SDL_Event event;
    while( SDL_PollEvent( &event ) ) {
#ifdef USE_SDL2
        GamepadEvent( event, GameMode, bPaused );
#endif
        switch( event.type ) {
        case SDL_KEYDOWN:
#ifdef __APPLE__
			// Cmd+key is a shortcut, never a game key
			if( event.key.keysym.mod & KMOD_GUI ) {
				if( event.key.keysym.sym == SDLK_RETURN && !event.key.repeat )
					ToggleFullscreen();
				break;
			}
#endif
			keyPress = event.key.keysym.sym;
			// some special cases for French keyboards
			if((event.key.keysym.mod & KMOD_SHIFT) == 0)
			switch(event.key.keysym.sym) {
				case SDLK_AMPERSAND:	keyPress = SDLK_1; break;
				case 233:				keyPress = SDLK_2; break;
				case SDLK_QUOTEDBL:		keyPress = SDLK_3; break;
				case SDLK_QUOTE:		keyPress = SDLK_4; break;
				case SDLK_LEFTPAREN:	keyPress = SDLK_5; break;
				case SDLK_MINUS:		keyPress = SDLK_6; break;
				case 232:				keyPress = SDLK_7; break;
				case SDLK_UNDERSCORE:	keyPress = SDLK_8; break;
				case 231:				keyPress = SDLK_9; break;
				case 224:				keyPress = SDLK_0; break;
			}
            switch( keyPress ) {
#if defined(DEBUG) || defined(_DEBUG)
				case SDLK_F1:
					bTestKey = !bTestKey;
					break;
#endif
				case SDLK_F2:
					++bTrackDrawMode;
					if (bTrackDrawMode > 1) bTrackDrawMode = 0;
					DXUTReset3DEnvironment();
					break;

				case SDLK_F4:
					NextSceneryType();
					SetSetting(SETTING_SCENERY, GetSceneryType());
					break;

				case SDLK_F5:
					bShowStats = !bShowStats;
					break;

				case SDLK_F6:
					bPlayerPaused = !bPlayerPaused;
					break;

				case SDLK_F7:
					bOpponentPaused = !bOpponentPaused;
					break;

				case SDLK_F9:
					if (frameGap > 1) frameGap--;
					break;

				case SDLK_F10:
					frameGap++;
					break;

#if defined(DEBUG) || defined(_DEBUG)
				case SDLK_BACK:
					bOutsideView = !bOutsideView;
					break;
#endif
				case SDLK_m:
					ShowTrackMenu();
					break;

#ifdef SMOOTH_DRAWING
				case SDLK_i:
					ChangeGameSetting(SETTING_SMOOTH, !bSmoothDrawing);
					smoothLabelEndTime = DXUTGetTime() + 2.0;
					break;
#endif

				case SDLK_r:
#ifdef USE_SDL2
					if (event.key.repeat) break;	// turn once only while the key is held
#endif
					if (GameMode == GAME_IN_PROGRESS) bReversePressed = TRUE;
					break;

				case SDLK_o:
					bPaused = FALSE;
					break;

				case SDLK_p:
					bPaused = TRUE;
					break;

				case SDLK_z:
					bNewGame = TRUE;		// for testing to try stopping car positioning bug
					break;

				// controls for Car Behaviour, Player 1
				case SDLK_LEFT:
					MenuKeyDown( keyPress, MENU_LEFT );
					lastInput |= KEY_P1_LEFT;
					break;

				case SDLK_RIGHT:
					MenuKeyDown( keyPress, MENU_RIGHT );
					lastInput |= KEY_P1_RIGHT;
					break;

#if defined(PANDORA) || defined(PYRA)
				case SDLK_RCTRL:
					lastInput |= KEY_P1_BOOST;
					break;

				case SDLK_SPACE:
					MenuKeyDown( keyPress, MENU_CHOOSE );
					break;

				// the arrow keys are only for steering and the menus
				case SDLK_UP:
					MenuKeyDown( keyPress, MENU_UP );
					break;

				case SDLK_DOWN:
					MenuKeyDown( keyPress, MENU_DOWN );
					break;

				case SDLK_END:
                                        if (MenuKeyDown( keyPress, MENU_BACK ))
                                                break;
					lastInput |= KEY_P1_BRAKE;
					break;

				case SDLK_PAGEDOWN:
					if (MenuKeyDown( keyPress, MENU_CHOOSE ))
						break;
					lastInput |= KEY_P1_ACCEL;
					break;
#else
				case SDLK_SPACE:
					// no boost until it is pressed again, if it was for a menu
					if (MenuKeyDown( keyPress, MENU_CHOOSE ))
						break;
					// fall through
				case SDLK_RSHIFT:
				case SDLK_LSHIFT:
					lastInput |= KEY_P1_BOOST;
					break;

				case SDLK_DOWN:
					MenuKeyDown( keyPress, MENU_DOWN );
					lastInput |= KEY_P1_BRAKE;
					break;

				case SDLK_UP:
					MenuKeyDown( keyPress, MENU_UP );
					lastInput |= KEY_P1_ACCEL;
					break;
#endif

				case SDLK_RETURN:
				case SDLK_KP_ENTER:
					if ((event.key.keysym.mod & KMOD_ALT) == 0)
						MenuKeyDown( keyPress, MENU_CHOOSE );
					break;

				case SDLK_ESCAPE:
					MenuKeyDown( keyPress, MENU_BACK );
					break;
				}
            break;
        case SDL_KEYUP:
			keyPress = 0;
			MenuKeyUp( event.key.keysym.sym );
            switch( event.key.keysym.sym ) {
				// controls for Car Behaviour, Player 1
				case SDLK_LEFT:
					lastInput &= ~KEY_P1_LEFT;
					break;

				case SDLK_RIGHT:
					lastInput &= ~KEY_P1_RIGHT;
					break;

#if defined(PANDORA) || defined(PYRA)
				case SDLK_RCTRL:
#else
				case SDLK_SPACE:
				case SDLK_RSHIFT:
				case SDLK_LSHIFT:
#endif
					lastInput &= ~KEY_P1_BOOST;
					break;

#if defined(PANDORA) || defined(PYRA)
				case SDLK_END:
#else
				case SDLK_DOWN:
#endif
					lastInput &= ~KEY_P1_BRAKE;
					break;

#if defined(PANDORA) || defined(PYRA)
				case SDLK_PAGEDOWN:
#else
				case SDLK_UP:
#endif
					lastInput &= ~KEY_P1_ACCEL;
					break;
				}
			break;
#ifdef USE_SDL2
        case SDL_WINDOWEVENT:
            if( event.window.event == SDL_WINDOWEVENT_SIZE_CHANGED ||
                event.window.event == SDL_WINDOWEVENT_RESIZED )
            {
                int width = event.window.data1;
                int height = event.window.data2;
                ConstrainWindowAspect( &width, &height );
                int drawable_width, drawable_height;
                SDL_GL_GetDrawableSize( window, &drawable_width, &drawable_height );
                OnWindowResized( drawable_width, drawable_height );
            }
            break;
#endif
        case SDL_QUIT:
            return false;
        }
    }
	return true;
}

#ifdef USE_SDL2
// Keep the same aspect ratio as the Windows build while the user drags the
// window borders. SDL2 has no WM_SIZING equivalent, so resize the window when
// a size change would break the ratio.
static void ConstrainWindowAspect( int *width, int *height )
{
	if( *width <= 0 || *height <= 0 )
		return;

	if( SDL_GetWindowFlags( window ) & (SDL_WINDOW_FULLSCREEN | SDL_WINDOW_FULLSCREEN_DESKTOP) )
		return;

#ifdef __APPLE__
	// Resizing the window here would fight with macOS while it zooms the window.
	// Set on every resize, because SDL clears it when leaving full screen.
	SetWindowAspect( window, wideScreen ? 800.0f : 4.0f, wideScreen ? 480.0f : 3.0f );
	return;
#endif

	float targetAspect = wideScreen ? (800.0f / 480.0f) : (4.0f / 3.0f);
	float currentAspect = static_cast<float>(*width) / static_cast<float>(*height);

	if( currentAspect > targetAspect )
	{
		int newWidth = static_cast<int>(*height * targetAspect + 0.5f);
		if( newWidth < 1 ) newWidth = 1;
		if( abs( newWidth - *width ) > 1 )
		{
			SDL_SetWindowSize( window, newWidth, *height );
			*width = newWidth;
		}
	}
	else if( currentAspect < targetAspect )
	{
		int newHeight = static_cast<int>(*width / targetAspect + 0.5f);
		if( newHeight < 1 ) newHeight = 1;
		if( abs( newHeight - *height ) > 1 )
		{
			SDL_SetWindowSize( window, *width, newHeight );
			*height = newHeight;
		}
	}
}
#endif

// Apply a new drawable size to the OpenGL viewport, 2D coordinate system and
// 3D projection. This mirrors what OnResetDevice() does on Windows when the
// Direct3D back buffer is resized.
static void ApplyScreenSize( int width, int height )
{
	if( width < 1 ) width = 1;
	if( height < 1 ) height = 1;

	int left = 0, bottom = 0;
#ifdef __APPLE__
	if( SDL_GetWindowFlags( window ) & SDL_WINDOW_FULLSCREEN )
	{
		// Keep the window's aspect ratio in full screen, with black bars
		float aspect = wideScreen ? (800.0f / 480.0f) : (4.0f / 3.0f);
		int fullWidth = width, fullHeight = height;
		if( width > height * aspect )
			width = static_cast<int>(height * aspect + 0.5f);
		else
			height = static_cast<int>(width / aspect + 0.5f);
		left = (fullWidth - width) / 2;
		bottom = (fullHeight - height) / 2;
	}
#endif

	g_screenWidth = width;
	g_screenHeight = height;

	glViewport( left, bottom, width, height );
	glMatrixMode( GL_PROJECTION );
	glLoadIdentity();
	glOrtho( 0, width, height, 0, 0, FURTHEST_Z );
	glMatrixMode( GL_MODELVIEW );
	glLoadIdentity();

	D3DXMATRIX matProj;
	FLOAT fAspect = static_cast<FLOAT>(width) / static_cast<FLOAT>(height);
	D3DXMatrixPerspectiveFovLH( &matProj, D3DX_PI/4, fAspect, 0.5f, FURTHEST_Z );
	pd3dDevice.SetTransform( D3DTS_PROJECTION, &matProj );
}

static void OnWindowResized( int width, int height )
{
	if( width < 1 || height < 1 )
		return;

	ApplyScreenSize( width, height );

	// Fonts are rendered at a fixed pixel size on Linux, so recreate them to
	// match the new text scale (equivalent to OnResetDevice on Windows).
	CloseFonts();
	CreateFonts();
}

#ifdef __EMSCRIPTEN__
extern "C"
void initialize_gl4es();
double fLastTime;
void em_main_loop()
{
	glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

	double fTime = DXUTGetTime();
	process_events();	// no quit...
	OnFrameMove( &pd3dDevice, fTime, fTime - fLastTime, NULL );
	OnFrameRender( &pd3dDevice, fTime, fTime - fLastTime, NULL );
#ifdef USE_SDL2
	SDL_GL_SwapWindow(window);
#else
	SDL_GL_SwapBuffers();
#endif

	int32_t timetowait = (1.0f/50.0f - (fTime-fLastTime))*1000;
	//int32_t timetowait = (1.0f/60.0f - (fTime-fLastTime))*1000;
	if (timetowait>0)
		SDL_Delay(timetowait);

	fLastTime = fTime;
}
#endif

int GL_MSAA = 0;
#ifdef SMOOTH_DRAWING
//--------------------------------------------------------------------------------------
// Main loop passes for smooth drawing: one picture per screen refresh, with the game
// ticks run when they are due. Menus and the track preview use the normal loop.
//--------------------------------------------------------------------------------------
static bool bSmoothPasses = FALSE;
static int normalSwapInterval = 0;

static bool SmoothDrawingWanted( void )
{
	return bSmoothDrawing && ((GameMode == GAME_IN_PROGRESS) || (GameMode == GAME_OVER));
}

// Milliseconds between screen refreshes
static double GetRefreshPeriod( void )
{
	SDL_DisplayMode mode;
	int display = SDL_GetWindowDisplayIndex( window );

	if ((display >= 0) && (SDL_GetCurrentDisplayMode( display, &mode ) == 0) && (mode.refresh_rate > 0))
		return 1000.0 / mode.refresh_rate;
	return 1000.0 / 60;
}

static void EndSmoothPasses( void )
{
	if (!bSmoothPasses)
		return;

	bSmoothPasses = FALSE;
	bMoveFlames = TRUE;
	SDL_GL_SetSwapInterval( normalSwapInterval );
}

static bool SmoothPass( IDirect3DDevice9 *pd3dDevice, Uint32 *nextTick )
{
const double tickLength = 1000/50;
static double period;			// between pictures
static double pictureTime;		// time of this picture, in ms after *nextTick
static long pictures;
Uint32 passStart = SDL_GetTicks();
double now = static_cast<int32_t>(passStart - *nextTick);
bool run = true;

	if (!bSmoothPasses)
	{
		bSmoothPasses = TRUE;
		normalSwapInterval = SDL_GL_GetSwapInterval();
		SDL_GL_SetSwapInterval( 1 );
		period = GetRefreshPeriod();
		pictureTime = now;
		pictures = 0;
	}
	else
	{
		if (++pictures % 60 == 0)
			period = GetRefreshPeriod();	// the window may have moved to another screen

		// Pictures are shown at even intervals, but passes don't start at exactly even times.
		// So move on by one refresh, and correct any drift from the real time gradually.
		double previousTime = pictureTime;
		pictureTime += period;
		double drift = now - pictureTime;
		if (fabs( drift ) > period)
			pictureTime = (now > previousTime) ? now : previousTime;
		else
			pictureTime += drift * 0.1;
	}

	if (pictureTime > 100)
	{
		// long stall: carry on from now, don't race to catch up
		*nextTick = passStart;
		pictureTime = 0;
	}

	bSmoothPicture = TRUE;
	while (run && bSmoothPicture && (pictureTime >= 0))
	{
		double fTime = *nextTick / 1000.0;

		run = process_events();
		bSmoothPicture = SmoothDrawingWanted();		// if not, finish with a normal pass
		OnFrameMove( pd3dDevice, fTime, static_cast<float>(tickLength / 1000), NULL );
		SmoothTick();
		if (bSmoothPicture)
			FinishGameTick( fTime );

		*nextTick += static_cast<Uint32>(tickLength);
		pictureTime -= tickLength;
	}

	// pictureTime is now the time before the next tick, as a negative number
	if (!bPaused)
		smoothFraction = (smoothTicks + 1 + pictureTime / tickLength) / frameGap;

	glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
	OnFrameRender( pd3dDevice, DXUTGetTime(), static_cast<float>(period / 1000), NULL );
	bSmoothPicture = FALSE;
	bMoveFlames = FALSE;	// until the next tick
	SDL_GL_SwapWindow( window );

	// The swap doesn't always wait for the screen, e.g. when the window is hidden
	double elapsed = SDL_GetTicks() - passStart;
	if (elapsed < period / 2)
		SDL_Delay( static_cast<Uint32>(period - elapsed) );

	return run;
}
#endif

int main(int argc, const char** argv)
{
#ifdef __EMSCRIPTEN__
	initialize_gl4es();
#endif
	char maintitle[50] = {0};
	sprintf(maintitle, "StuntCarRemake v%d.%02d.%02d", V_MAJOR, V_MINOR, V_PATCH);
	printf("%s\n", maintitle);
	// get executable folder and cd into it...
#ifdef __APPLE__
	// in an app bundle, the base path is Contents/Resources
	char *basePath = SDL_GetBasePath();
	if(basePath) {
		chdir(basePath);
		printf("chdir(\"%s\")\n", basePath);
		SDL_free(basePath);
	}
#else
	// this is linux only, will not work on BSD
	char buf[500];
	ssize_t bufsized = readlink("/proc/self/exe", buf, sizeof(buf)-1);
	if(bufsized>0) {
		buf[bufsized] = 0;	// readlink() doesn't terminate the string
		char* p = strrchr(buf, '/');
		if(*p) {
			*p=0;
			chdir(buf);
			printf("chdir(\"%s\")\n", buf);
		}
	}
#endif
#ifdef USE_SDL2
	SDL_GLContext context = NULL;
	if(SDL_Init(SDL_INIT_VIDEO | SDL_INIT_TIMER | SDL_INIT_JOYSTICK)==-1) {
		printf("Could not initialise SDL2: %s\n", SDL_GetError());
		exit(-1);
	}
#else
	SDL_Surface *screen = NULL;
	if(SDL_Init(SDL_INIT_VIDEO | SDL_INIT_TIMER | SDL_INIT_JOYSTICK | SDL_INIT_EVENTTHREAD)==-1) {
		printf("Could not initialise SDL: %s\n", SDL_GetError());
		exit(-1);
	}
#endif
	atexit(SDL_Quit);
#ifdef USE_SDL2
	GamepadInit();
#endif

	TTF_Init();

	// before the command line, which is for this time only
	UseSavedSettings();

	// crude command line parameter reading
	int nomsaa = 0;
	int fullscreen = 0;
	int desktop = 0;
	int givehelp = 0;
	int customWidth = 0;
	int customHeight = 0;
	float customScale = 0.0f;

	for (int i=1; i<argc; i++) {
		if(!strcmp(argv[i], "--wreck"))
			bWreckEndsRace = true;
		else if(!strcmp(argv[i], "--crane"))
			bCrane = true;
		else if(!strcmp(argv[i], "-f"))
			fullscreen = 1;
		else if(!strcmp(argv[i], "--fullscreen"))
			fullscreen = 1;
		else if(!strcmp(argv[i], "-d"))
			desktop = 1;
		else if(!strcmp(argv[i], "--desktop"))
			desktop = 1;
		else if(!strcmp(argv[i], "-n"))
			nomsaa = 1;
		else if(!strcmp(argv[i], "--nomsaa"))
			nomsaa = 1;
		else if(!strcmp(argv[i], "--smooth")) {
#ifdef SMOOTH_DRAWING
			bSmoothDrawing = TRUE;
#else
			printf("Smooth drawing needs an SDL2 build, ignoring --smooth\n");
#endif
		}
		else if((!strcmp(argv[i], "-w") || !strcmp(argv[i], "--width")) && i+1 < argc) {
			customWidth = atoi(argv[++i]);
			if(customWidth <= 0) {
				printf("Error: Invalid width value\n");
				givehelp = 1;
			}
		}
		else if((!strcmp(argv[i], "-h") || !strcmp(argv[i], "--height")) && i+1 < argc) {
			customHeight = atoi(argv[++i]);
			if(customHeight <= 0) {
				printf("Error: Invalid height value\n");
				givehelp = 1;
			}
		}
		else if((!strcmp(argv[i], "-s") || !strcmp(argv[i], "--scale")) && i+1 < argc) {
			customScale = static_cast<float>(atof(argv[++i]));
			if(customScale <= 0.0f) {
				printf("Error: Invalid scale value\n");
				givehelp = 1;
			}
		}
		else givehelp = 1;
	}
	if(givehelp) {
		printf("Unrecognized parameter.\nOptions are:\n");
		printf("\t-f|--fullscreen\t\tUse fullscreen\n");
		printf("\t-d|--desktop\t\tUse desktop fullscreen\n");
		printf("\t-n|--nomsaa\t\tDisable MSAA\n");
		printf("\t--smooth\t\tDraw smoothly between physics steps (SDL2)\n");
		printf("\t--wreck\t\t\tToo much damage wrecks the car and loses the race\n");
		printf("\t--crane\t\t\tA crane puts the car on the track\n");
		printf("\t-w|--width <pixels>\tSet window width (e.g., 640, 800, 1280)\n");
		printf("\t-h|--height <pixels>\tSet window height (e.g., 480, 600, 720)\n");
		printf("\t-s|--scale <factor>\tSet scale factor (e.g., 1.0, 1.5, 2.0)\n");
		exit(0);
	}

    SDL_GL_SetAttribute( SDL_GL_RED_SIZE, 5 );
    SDL_GL_SetAttribute( SDL_GL_GREEN_SIZE, 5 );
    SDL_GL_SetAttribute( SDL_GL_BLUE_SIZE, 5 );
    SDL_GL_SetAttribute( SDL_GL_DEPTH_SIZE, 16 );
    SDL_GL_SetAttribute( SDL_GL_DOUBLEBUFFER, 1 );

#if defined(PANDORA)
	int revision = 5;
	FILE *f = fopen("/etc/powervr-esrev", "r");
	if (f) {
		fscanf(f, "%d", &revision);
		fclose(f);
		printf("Pandora Model detected = %d\n", revision);
	}
	if(revision==5 && !nomsaa) {
		// only do MSAA for Gigahertz model
		SDL_GL_SetAttribute( SDL_GL_MULTISAMPLEBUFFERS, 1);
		SDL_GL_SetAttribute( SDL_GL_MULTISAMPLESAMPLES, 2);
		GL_MSAA=1;
	}
#else
	if(!nomsaa) {
		SDL_GL_SetAttribute( SDL_GL_MULTISAMPLEBUFFERS, 1);
		SDL_GL_SetAttribute( SDL_GL_MULTISAMPLESAMPLES, 4);
		GL_MSAA=1;
	}
#endif
	int flags = 0;
	wideScreen = 0;
	int screenH, screenW;
#ifdef USE_SDL2
	flags = SDL_WINDOW_OPENGL | SDL_WINDOW_RESIZABLE;
#ifdef __APPLE__
	flags |= SDL_WINDOW_ALLOW_HIGHDPI;	// draw at full Retina resolution
#endif
#else
	flags = SDL_OPENGL | SDL_DOUBLEBUF;
#endif
	if(fullscreen)
#ifdef USE_SDL2
		flags |= SDL_WINDOW_FULLSCREEN;
#else
		flags |= SDL_FULLSCREEN;
#endif
#ifdef PANDORA
#ifdef USE_SDL2
		flags |= SDL_WINDOW_FULLSCREEN;
#else
	flags |= SDL_FULLSCREEN;
#endif
	screenW = 800; screenH = 480;
#elif defined(CHIP)
#ifdef USE_SDL2
		flags |= SDL_WINDOW_FULLSCREEN;
#else
	flags |= SDL_FULLSCREEN;
#endif
	screenW = 480; screenH = 272;
#else
	// Use custom dimensions if provided
	if(customWidth > 0 && customHeight > 0) {
		screenW = customWidth;
		screenH = customHeight;
	} else if(desktop || fullscreen) {
#ifdef USE_SDL2
		flags |= (desktop)?SDL_WINDOW_FULLSCREEN_DESKTOP:SDL_WINDOW_FULLSCREEN;
#else
		flags |= SDL_FULLSCREEN;
#endif
		if(desktop) {
#ifdef USE_SDL2
			screenW = customWidth > 0 ? customWidth : 640;
			screenH = customHeight > 0 ? customHeight : 480;
#else
			const SDL_VideoInfo* infos = SDL_GetVideoInfo();
			screenW = customWidth > 0 ? customWidth : infos->current_w;
			screenH = customHeight > 0 ? customHeight : infos->current_h;
#endif
		} else {
			screenW = customWidth > 0 ? customWidth : 640;
			screenH = customHeight > 0 ? customHeight : 480;
		}
	} else {
		// Match the Windows build: open at roughly half the desktop size,
		// keeping the 16:10 aspect ratio. Custom dimensions/scale still win.
		if(customWidth > 0) {
			screenW = customWidth;
			screenH = customHeight > 0 ? customHeight : (screenW * 10) / 16;
		} else if(customHeight > 0) {
			screenH = customHeight;
			screenW = (screenH * 16) / 10;
		} else if(customScale > 0.0f) {
			screenW = static_cast<int>(BASE_WIDTH_WIDESCREEN * customScale);
			screenH = static_cast<int>(BASE_HEIGHT * customScale);
		} else {
#ifdef USE_SDL2
			SDL_DisplayMode desktopMode;
			if(SDL_GetDesktopDisplayMode(0, &desktopMode) == 0 &&
			   desktopMode.w > 0 && desktopMode.h > 0) {
				screenW = desktopMode.w / 2;
				screenH = (screenW * 10) / 16;
			} else {
				screenW = BASE_WIDTH_WIDESCREEN;
				screenH = BASE_HEIGHT;
			}
#else
			const SDL_VideoInfo* infos = SDL_GetVideoInfo();
			if(infos && infos->current_w > 0 && infos->current_h > 0) {
				screenW = infos->current_w / 2;
				screenH = (screenW * 10) / 16;
			} else {
				screenW = BASE_WIDTH_WIDESCREEN;
				screenH = BASE_HEIGHT;
			}
#endif
		}
		if(screenW < 1) screenW = 1;
		if(screenH < 1) screenH = 1;
	}
#endif
#ifdef USE_SDL2
	window = SDL_CreateWindow(maintitle, SDL_WINDOWPOS_UNDEFINED, SDL_WINDOWPOS_UNDEFINED, screenW, screenH, flags);
	if(window==NULL && GL_MSAA) {
		// fallback to no MSAA
		GL_MSAA=0;
		SDL_GL_SetAttribute( SDL_GL_MULTISAMPLEBUFFERS, 0);
		SDL_GL_SetAttribute( SDL_GL_MULTISAMPLESAMPLES, 0);
		window = SDL_CreateWindow(maintitle, SDL_WINDOWPOS_UNDEFINED, SDL_WINDOWPOS_UNDEFINED, screenW, screenH, flags);
	}
	if(window==NULL) {
		printf("Couldn't create Window (%dx%d): %s\n", screenW, screenH, SDL_GetError());
		exit(-2);
	}
	context = SDL_GL_CreateContext(window);
	if(context==NULL) {
			printf("Couldn't create OpenGL Context: %s\n", SDL_GetError());
			exit(-3);
	}
	SDL_GetWindowSize(window, &screenW, &screenH);
	SDL_SetWindowTitle(window, maintitle);
#endif
#ifndef __APPLE__	// on a Mac it would replace the app's own icon in the Dock while the game runs
	{
		// icon...
		int x,y,n;
		unsigned char *img = stbi_load("Bitmap/icon.png", &x, &y, &n, STBI_rgb_alpha);
		if(img) {
			SDL_Surface *icon = 
			#ifdef USE_SDL2
				SDL_CreateRGBSurfaceWithFormatFrom(img, x, y, 32, x*4, SDL_PIXELFORMAT_RGBA32);
			#else
				SDL_CreateRGBSurfaceFrom(img, x, y, 32, x*4, 0x000000ff, 0x0000ff00, 0x00ff0000, 0xff000000);
			#endif
			if(icon) {
				#ifdef USE_SDL2
				SDL_SetWindowIcon(window, icon);
				SDL_FreeSurface(icon);
				#else
				SDL_WM_SetIcon(icon, NULL);
				#endif
			}
			free(img);
		}
	}
#endif
#ifndef USE_SDL2
	screen = SDL_SetVideoMode( screenW, screenH, 32, flags );
    if ( screen == NULL ) {
		// fallback to no MSAA
		GL_MSAA=0;
		SDL_GL_SetAttribute( SDL_GL_MULTISAMPLEBUFFERS, 0);
		SDL_GL_SetAttribute( SDL_GL_MULTISAMPLESAMPLES, 0);
		screen = SDL_SetVideoMode( screenW, screenH, 32, flags );
    	if ( screen == NULL ) {
#ifdef PANDORA
			printf("Couldn't set 800x480x16 video mode: %s\n", SDL_GetError());
#else
			printf("Couldn't set %dx%dx32 video mode: %s\n", screenW, screenH, SDL_GetError());
#endif
        	exit(-2);
		}
    } else {
		glEnable(GL_MULTISAMPLE);
	}
	SDL_WM_SetCaption(maintitle, NULL);
	screenW = screen->w;
	screenH = screen->h;
#endif
	// Choose the logical layout from the window aspect ratio. The Windows build
	// uses the same 3:2 threshold to select widescreen or standard layout.
	wideScreen = (screenW * 2 >= screenH * 3);
#ifdef __APPLE__
	SetWindowAspect( window, wideScreen ? 800.0f : 4.0f, wideScreen ? 480.0f : 3.0f );
#endif

	int drawableW = screenW;
	int drawableH = screenH;
#ifdef USE_SDL2
	SDL_GL_GetDrawableSize(window, &drawableW, &drawableH);
#endif
	ApplyScreenSize(drawableW, drawableH);

	printf("Display mode: %s, Scale: %.2f, Resolution: %dx%d\n",
		   wideScreen ? "Widescreen" : "Standard", GetTextScale(), g_screenWidth, g_screenHeight);
#ifdef USE_SDL2
	if(flags&SDL_WINDOW_FULLSCREEN || flags&SDL_WINDOW_FULLSCREEN_DESKTOP)
#else
	if(flags&SDL_FULLSCREEN)
#endif
		SDL_ShowCursor(SDL_DISABLE);
	glPixelStorei(GL_PACK_ALIGNMENT, 1);
	glPixelStorei(GL_UNPACK_ALIGNMENT, 1);

	glEnable(GL_DEPTH_TEST);
	glAlphaFunc(GL_NOTEQUAL, 0);
//	glEnable(GL_ALPHA_TEST);
//	glShadeModel(GL_FLAT);
	glDisable(GL_LIGHTING);
	// Disable texture mapping by default (only DrawTrack() enables it)
	pd3dDevice.SetTextureStageState( 0, D3DTSS_COLOROP, D3DTOP_DISABLE );

	sound_init();
	if (GetSetting(SETTING_VOLUME) != GetSettingMaximum(SETTING_VOLUME))
		sound_set_level(GetSetting(SETTING_VOLUME));

	CreateFonts();
	LoadTextures();

	if (!InitialiseData()) {
		printf("Error initialising data\n");
		exit(-3);
	}

	CreateBuffers(&pd3dDevice);

	DSInit();
	DSSetMode();

	glClearColor(0,0,0,1);
#ifdef __EMSCRIPTEN__
	fLastTime = DXUTGetTime();
	emscripten_set_main_loop(em_main_loop, 0, 1);
#else
	bool run = true;
	double fLastTime = DXUTGetTime();
	Uint32 nextTick = SDL_GetTicks();
    while( run ) {
#ifdef SMOOTH_DRAWING
		if (SmoothDrawingWanted())
		{
			run = SmoothPass( &pd3dDevice, &nextTick );
			fLastTime = DXUTGetTime();
			continue;
		}
		EndSmoothPasses();
#endif
		glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

		double fTime = DXUTGetTime();
		run = process_events();
		OnFrameMove( &pd3dDevice, fTime, fTime - fLastTime, NULL );
#ifdef SMOOTH_DRAWING
		SmoothTick();
#endif
        OnFrameRender( &pd3dDevice, fTime, fTime - fLastTime, NULL );
#ifdef USE_SDL2
		SDL_GL_SwapWindow(window);
#else
		SDL_GL_SwapBuffers();
#endif

		// Each pass is one 50Hz game tick. Wait for a fixed deadline rather than
		// using the length of the previous pass, which already includes its delay.
		nextTick += 1000/50;
		int32_t timetowait = static_cast<int32_t>(nextTick - SDL_GetTicks());
		if (timetowait > 0)
			SDL_Delay(timetowait);
		else if (timetowait < -100)
			nextTick = SDL_GetTicks();	// long stall: carry on from now, don't race to catch up

		fLastTime = fTime;
    }
#endif
	FreeData();

	CloseFonts();

	sound_destroy();
	TTF_Quit();
	SDL_Quit();
	
	exit(0);
}
#endif
