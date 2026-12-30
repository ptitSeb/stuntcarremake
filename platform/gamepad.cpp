#ifdef USE_SDL2
#include "dxstdafx.h"

#include "StuntCarRacer.h"
#include "Car_Behaviour.h"
#include "menu.h"
#include "platform/gamepad.h"

// XInput's suggested dead zones, scaled to SDL's axis range
#define STICK_DEADZONE		(7849)
#define TRIGGER_THRESHOLD	(30*128)

// How far to push the left stick to move in a menu, and how far it must come back first to move again
#define STICK_MENU_PUSHED	(20000)
#define STICK_MENU_RELEASED	(10000)

static SDL_GameController *pad = NULL;

// Buttons pressed for a menu don't drive the car until they are pressed again
static bool menuUsed[SDL_CONTROLLER_BUTTON_MAX];

void GamepadInit()
{
	// Pads already connected are reported by SDL_CONTROLLERDEVICEADDED events
#ifdef USE_SDL3
	if( !SDL_InitSubSystem( SDL_INIT_GAMEPAD ) )
#else
	if( SDL_InitSubSystem( SDL_INIT_GAMECONTROLLER ) != 0 )
#endif
		printf( "No gamepad support: %s\n", SDL_GetError() );
}

// SDL 2 opens a pad by its index, SDL 3 by its id
static void OpenPad( int which )
{
	pad = SDL_GameControllerOpen( which );
	if( pad )
		printf( "Gamepad: %s\n", SDL_GameControllerName( pad ) );
}

static void PressKey( SDL_Keycode key )
{
	SDL_Event event;
	memset( &event, 0, sizeof(event) );
	event.type = SDL_KEYDOWN;
#ifdef USE_SDL3
	event.key.down = true;
	event.key.key = key;
#else
	event.key.state = SDL_PRESSED;
	event.key.keysym.sym = key;
#endif
	SDL_PushEvent( &event );
}

static void MenuButton( int button, GameModeType gameMode, bool paused )
{
	switch( button )
	{
	case SDL_CONTROLLER_BUTTON_A:
		// boost while driving
		menuUsed[button] = MenuAction( MENU_CHOOSE );
		break;

	case SDL_CONTROLLER_BUTTON_B:
		// brake while driving
		menuUsed[button] = MenuAction( MENU_BACK );
		break;

	case SDL_CONTROLLER_BUTTON_DPAD_UP:
		MenuAction( MENU_UP );
		break;

	case SDL_CONTROLLER_BUTTON_DPAD_DOWN:
		MenuAction( MENU_DOWN );
		break;

	case SDL_CONTROLLER_BUTTON_DPAD_LEFT:
		MenuAction( MENU_LEFT );
		break;

	case SDL_CONTROLLER_BUTTON_DPAD_RIGHT:
		MenuAction( MENU_RIGHT );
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

// One push of the stick moves once. It is followed while driving too, so that a menu
// that opens with the stick held doesn't move
static void MenuStick( int value, MenuActionType negative, MenuActionType positive, int *pushed )
{
	if( abs( value ) < STICK_MENU_RELEASED )
		*pushed = 0;

	int direction = (value < -STICK_MENU_PUSHED) ? -1 : (value > STICK_MENU_PUSHED) ? 1 : 0;
	if( direction && direction != *pushed )
	{
		*pushed = direction;
		MenuAction( (direction < 0) ? negative : positive );
	}
}

static bool ThisPad( SDL_JoystickID id )
{
#ifdef USE_SDL3
	return pad && id == SDL_GetGamepadID( pad );
#else
	return pad && id == SDL_JoystickInstanceID( SDL_GameControllerGetJoystick( pad ) );
#endif
}

void GamepadEvent( const SDL_Event &event, GameModeType gameMode, bool paused )
{
	static int pushedX = 0, pushedY = 0;

	switch( event.type )
	{
#ifdef USE_SDL3
	case SDL_EVENT_GAMEPAD_ADDED:
		if( !pad )
			OpenPad( event.gdevice.which );
		break;

	case SDL_EVENT_GAMEPAD_REMOVED:
		if( ThisPad( event.gdevice.which ) )
		{
			SDL_CloseGamepad( pad );
			pad = NULL;
			memset( menuUsed, 0, sizeof(menuUsed) );
			pushedX = pushedY = 0;
			// use another pad if there is one
			int count = 0;
			SDL_JoystickID *pads = SDL_GetGamepads( &count );
			for( int i = 0; i < count && !pad; i++ )
				OpenPad( pads[i] );
			SDL_free( pads );
		}
		break;

	case SDL_EVENT_GAMEPAD_BUTTON_DOWN:
		MenuButton( event.gbutton.button, gameMode, paused );
		break;

	case SDL_EVENT_GAMEPAD_BUTTON_UP:
		if( event.gbutton.button < SDL_CONTROLLER_BUTTON_MAX )
			menuUsed[event.gbutton.button] = false;
		break;

	case SDL_EVENT_GAMEPAD_AXIS_MOTION:
		if( !ThisPad( event.gaxis.which ) )
			break;
		if( event.gaxis.axis == SDL_CONTROLLER_AXIS_LEFTX )
			MenuStick( event.gaxis.value, MENU_LEFT, MENU_RIGHT, &pushedX );
		else if( event.gaxis.axis == SDL_CONTROLLER_AXIS_LEFTY )
			MenuStick( event.gaxis.value, MENU_UP, MENU_DOWN, &pushedY );
		break;
#else
	case SDL_CONTROLLERDEVICEADDED:
		if( !pad )
			OpenPad( event.cdevice.which );
		break;

	case SDL_CONTROLLERDEVICEREMOVED:
		if( ThisPad( event.cdevice.which ) )
		{
			SDL_GameControllerClose( pad );
			pad = NULL;
			memset( menuUsed, 0, sizeof(menuUsed) );
			pushedX = pushedY = 0;
			// use another pad if there is one
			for( int i = 0; i < SDL_NumJoysticks() && !pad; i++ )
				if( SDL_IsGameController( i ) )
					OpenPad( i );
		}
		break;

	case SDL_CONTROLLERBUTTONDOWN:
		MenuButton( event.cbutton.button, gameMode, paused );
		break;

	case SDL_CONTROLLERBUTTONUP:
		if( event.cbutton.button < SDL_CONTROLLER_BUTTON_MAX )
			menuUsed[event.cbutton.button] = false;
		break;

	case SDL_CONTROLLERAXISMOTION:
		if( !ThisPad( event.caxis.which ) )
			break;
		if( event.caxis.axis == SDL_CONTROLLER_AXIS_LEFTX )
			MenuStick( event.caxis.value, MENU_LEFT, MENU_RIGHT, &pushedX );
		else if( event.caxis.axis == SDL_CONTROLLER_AXIS_LEFTY )
			MenuStick( event.caxis.value, MENU_UP, MENU_DOWN, &pushedY );
		break;
#endif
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

	if( Button( SDL_CONTROLLER_BUTTON_A ) && !menuUsed[SDL_CONTROLLER_BUTTON_A] )
		input |= KEY_P1_BOOST;

	if( (Button( SDL_CONTROLLER_BUTTON_B ) && !menuUsed[SDL_CONTROLLER_BUTTON_B]) ||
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
