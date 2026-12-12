#ifndef _GAMEPAD_H_
#define _GAMEPAD_H_

#ifdef USE_SDL2
#include "dx_linux.h"

// Gamepad support for the SDL2 builds, with the same driving controls as the
// XInput code in CarControl() (Car_Behaviour.cpp), plus the D-pad for turning.

void GamepadInit();

// Pass every SDL event to this. Opens and closes pads, and turns menu buttons
// into the matching key presses.
void GamepadEvent( const SDL_Event &event, GameModeType gameMode, long trackID, bool paused );

// The driving controls held now, as KEY_P1_ flags
DWORD GamepadInput();
#endif

#endif
