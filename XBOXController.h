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
#ifndef _XBOX_CONTROLLER_H_
#define _XBOX_CONTROLLER_H_

// No MFC
#define WIN32_LEAN_AND_MEAN

// We need the Windows Header and the XInput Header
#ifdef linux
#if defined(USE_SDL3)
#include "dx_linux.h"	// includes SDL 3 the way the game needs it
#elif defined(USE_SDL2)
#include <SDL2/SDL.h>
#else
#include <SDL/SDL.h>
#endif
#define XINPUT_STATE int
#else
#include <windows.h>
#include <XInput.h>
#endif

// Now, the XInput Library
// NOTE: COMMENT THIS OUT IF YOU ARE NOT USING A COMPILER THAT SUPPORTS THIS METHOD OF LINKING LIBRARIES
#pragma comment(lib, "XInput.lib")

// XBOX Controller Class Definition
class CXBOXController
{
private:
	XINPUT_STATE _controllerState;
	int _controllerNum;
public:
	// ctor - playerNumber 1<>4
	CXBOXController(const int playerNumber);
	XINPUT_STATE GetState();
	bool IsConnected();
	void Vibrate(const unsigned short leftVal = 0, const unsigned short rightVal = 0);
};

#ifndef linux
// Works the menus with player 1's controller, as platform/gamepad.cpp does in the SDL2 builds. Call once per frame
void XInputMenus();
#endif

#endif
