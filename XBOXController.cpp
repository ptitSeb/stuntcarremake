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
#include "dxstdafx.h"

#include "StuntCarRacer.h"
#include "menu.h"
#include "XBOXController.h"

#ifndef linux
// Player 1's buttons that were pressed for a menu. They don't drive the car until they are pressed again
static WORD menuUsed = 0;
#endif

// ctor - playerNumber 1<>4
CXBOXController::CXBOXController(const int playerNumber)
{
	// Set the Controller Number
	_controllerNum = playerNumber - 1;
}

XINPUT_STATE CXBOXController::GetState()
{
	// Zeroise the state
	ZeroMemory(&_controllerState, sizeof(XINPUT_STATE));

	// Get the state
	#ifdef linux
#warning TODO...
	_controllerState = 0;
	#else
	XInputGetState(_controllerNum, &_controllerState);
	if(_controllerNum == 0)
		_controllerState.Gamepad.wButtons &= ~menuUsed;
	#endif

	return _controllerState;
}

bool CXBOXController::IsConnected()
{
	// Zeroise the state
	ZeroMemory(&_controllerState, sizeof(XINPUT_STATE));

	// Get the state
	#ifdef linux
#warning TODO
	DWORD Result = 0xFFFF;
	#else
	DWORD Result = XInputGetState(_controllerNum, &_controllerState);
	#endif

	if(Result == ERROR_SUCCESS)
	{
		return true;
	}
	else
	{
		return false;
	}
}

void CXBOXController::Vibrate(const unsigned short leftVal, const unsigned short rightVal)
{
	#ifdef linux
#warning TODO
	#else
	// Create a Vibraton State
	XINPUT_VIBRATION Vibration;

	// Zeroise the Vibration
	ZeroMemory(&Vibration, sizeof(XINPUT_VIBRATION));

	// Set the Vibration Values
	Vibration.wLeftMotorSpeed = leftVal;
	Vibration.wRightMotorSpeed = rightVal;

	// Vibrate the controller
	XInputSetState(_controllerNum, &Vibration);
	#endif
}

#ifndef linux
// How far to push the left stick to move in a menu, and how far it must come back first to move again
#define STICK_MENU_PUSHED	(20000)
#define STICK_MENU_RELEASED	(10000)

// Looking for a controller that isn't there is slow, so only do it now and then (in frames)
#define CONNECT_INTERVAL	(60)

extern GameModeType GameMode;
extern bool bPaused;

// One push of the stick moves once
static void MenuStick(int value, MenuActionType negative, MenuActionType positive, int *pushed, bool active)
{
	if(abs(value) < STICK_MENU_RELEASED)
		*pushed = 0;

	int direction = (value < -STICK_MENU_PUSHED) ? -1 : (value > STICK_MENU_PUSHED) ? 1 : 0;
	if(direction && direction != *pushed)
	{
		*pushed = direction;
		if(active)
			MenuAction((direction < 0) ? negative : positive);
	}
}

void XInputMenus()
{
	static bool connected = false;
	static int wait = 0;
	static WORD previousButtons = 0;
	static int pushedX = 0, pushedY = 0;
	XINPUT_STATE state;

	if(!connected && (wait > 0))
	{
		--wait;
		return;
	}

	ZeroMemory(&state, sizeof(state));
	if(XInputGetState(0, &state) != ERROR_SUCCESS)
	{
		connected = false;
		wait = CONNECT_INTERVAL;
		menuUsed = previousButtons = 0;
		pushedX = pushedY = 0;
		return;
	}

	// Anything already held when the controller is found, or while another window is in use, is followed
	// but does nothing. So is the stick while driving: MenuAction does nothing then
	const bool active = connected && (GetForegroundWindow() == DXUTGetHWND());
	const XINPUT_GAMEPAD &pad = state.Gamepad;
	const WORD pressed = active ? (pad.wButtons & ~previousButtons) : 0;
	connected = true;
	previousButtons = pad.wButtons;
	menuUsed &= pad.wButtons;	// let go

	if((pressed & XINPUT_GAMEPAD_A) && MenuAction(MENU_CHOOSE))
		menuUsed |= XINPUT_GAMEPAD_A;	// boost while driving
	if((pressed & XINPUT_GAMEPAD_B) && MenuAction(MENU_BACK))
		menuUsed |= XINPUT_GAMEPAD_B;	// brake while driving
	if(pressed & XINPUT_GAMEPAD_DPAD_UP)
		MenuAction(MENU_UP);
	if(pressed & XINPUT_GAMEPAD_DPAD_DOWN)
		MenuAction(MENU_DOWN);
	if(pressed & XINPUT_GAMEPAD_DPAD_LEFT)
		MenuAction(MENU_LEFT);
	if(pressed & XINPUT_GAMEPAD_DPAD_RIGHT)
		MenuAction(MENU_RIGHT);

	if((pressed & XINPUT_GAMEPAD_START) && (GameMode == GAME_IN_PROGRESS))
	{
		if(bPaused)
			ContinueRace();
		else
			PauseRace();
	}
	if(pressed & XINPUT_GAMEPAD_BACK)
		ShowTrackMenu();

	MenuStick(pad.sThumbLX, MENU_LEFT, MENU_RIGHT, &pushedX, active);
	MenuStick(-pad.sThumbLY, MENU_UP, MENU_DOWN, &pushedY, active);	// XInput's up is positive
}
#endif
