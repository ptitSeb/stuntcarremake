#ifdef USE_SDL2
#include "dxstdafx.h"

#include "StuntCarRacer.h"
#include "Car_Behaviour.h"
#include "Track.h"
#include "platform/gamepad.h"

// XInput's suggested dead zones, scaled to SDL's axis range
#define STICK_DEADZONE		(7849)
#define TRIGGER_THRESHOLD	(30*128)

static SDL_GameController *pad = NULL;

void GamepadInit()
{
	// Pads already connected are reported by SDL_CONTROLLERDEVICEADDED events
	if( SDL_InitSubSystem( SDL_INIT_GAMECONTROLLER ) != 0 )
		printf( "No gamepad support: %s\n", SDL_GetError() );
}

static void OpenPad( int index )
{
	pad = SDL_GameControllerOpen( index );
	if( pad )
		printf( "Gamepad: %s\n", SDL_GameControllerName( pad ) );
}

static void PressKey( SDL_Keycode key )
{
	SDL_Event event;
	memset( &event, 0, sizeof(event) );
	event.type = SDL_KEYDOWN;
	event.key.state = SDL_PRESSED;
	event.key.keysym.sym = key;
	SDL_PushEvent( &event );
}

static void MenuButton( int button, GameModeType gameMode, long trackID, bool paused )
{
	switch( button )
	{
	case SDL_CONTROLLER_BUTTON_A:
		// select track, start game, or leave a finished game (boost while driving)
		if( gameMode == TRACK_MENU || gameMode == TRACK_PREVIEW )
			PressKey( SDLK_s );
		else if( gameMode == GAME_OVER )
			PressKey( SDLK_m );
		break;

	case SDL_CONTROLLER_BUTTON_DPAD_UP:
	case SDL_CONTROLLER_BUTTON_DPAD_LEFT:
		if( gameMode == TRACK_MENU )
			PressKey( SDLK_1 + (trackID + NUM_TRACKS - 1) % NUM_TRACKS );
		break;

	case SDL_CONTROLLER_BUTTON_DPAD_DOWN:
	case SDL_CONTROLLER_BUTTON_DPAD_RIGHT:
		if( gameMode == TRACK_MENU )
			PressKey( SDLK_1 + (trackID + 1) % NUM_TRACKS );
		break;

	case SDL_CONTROLLER_BUTTON_START:
		if( gameMode == GAME_IN_PROGRESS )
			PressKey( paused ? SDLK_o : SDLK_p );
		break;

	case SDL_CONTROLLER_BUTTON_BACK:
		PressKey( SDLK_m );
		break;
	}
}

void GamepadEvent( const SDL_Event &event, GameModeType gameMode, long trackID, bool paused )
{
	switch( event.type )
	{
	case SDL_CONTROLLERDEVICEADDED:
		if( !pad )
			OpenPad( event.cdevice.which );
		break;

	case SDL_CONTROLLERDEVICEREMOVED:
		if( pad && event.cdevice.which == SDL_JoystickInstanceID( SDL_GameControllerGetJoystick( pad ) ) )
		{
			SDL_GameControllerClose( pad );
			pad = NULL;
			// use another pad if there is one
			for( int i = 0; i < SDL_NumJoysticks() && !pad; i++ )
				if( SDL_IsGameController( i ) )
					OpenPad( i );
		}
		break;

	case SDL_CONTROLLERBUTTONDOWN:
		MenuButton( event.cbutton.button, gameMode, trackID, paused );
		break;
	}
}

static bool Button( SDL_GameControllerButton button )
{
	return SDL_GameControllerGetButton( pad, button ) != 0;
}

DWORD GamepadInput()
{
	DWORD input = 0;

	if( !pad )
		return 0;

	if( SDL_GameControllerGetAxis( pad, SDL_CONTROLLER_AXIS_TRIGGERRIGHT ) > TRIGGER_THRESHOLD )
		input |= KEY_P1_ACCEL;

	if( Button( SDL_CONTROLLER_BUTTON_A ) )
		input |= KEY_P1_BOOST;

	if( Button( SDL_CONTROLLER_BUTTON_B ) ||
		SDL_GameControllerGetAxis( pad, SDL_CONTROLLER_AXIS_TRIGGERLEFT ) > TRIGGER_THRESHOLD )
	{
		input |= KEY_P1_BRAKE;
		input &= ~KEY_P1_ACCEL;
	}

	int x = SDL_GameControllerGetAxis( pad, SDL_CONTROLLER_AXIS_LEFTX );
	if( x < -STICK_DEADZONE || Button( SDL_CONTROLLER_BUTTON_DPAD_LEFT ) )
		input |= KEY_P1_LEFT;
	else if( x > STICK_DEADZONE || Button( SDL_CONTROLLER_BUTTON_DPAD_RIGHT ) )
		input |= KEY_P1_RIGHT;

	return input;
}
#endif
