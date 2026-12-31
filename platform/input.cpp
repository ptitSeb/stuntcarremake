#include "dxstdafx.h"

#include "StuntCarRacer.h"
#include "Car_Behaviour.h"
#include "platform/input.h"
#include "platform/window.h"
#include "platform/gamepad.h"

// Game variables the gamepad and the window need
extern GameModeType GameMode;
extern bool bPaused;
extern int wideScreen;

// The key of a key event, and the modifier keys held
#ifdef USE_SDL3
static UINT KeyCode( const SDL_Event &event ) { return event.key.key; }
static UINT KeyMod( const SDL_Event &event ) { return event.key.mod; }
#else
static UINT KeyCode( const SDL_Event &event ) { return event.key.keysym.sym; }
static UINT KeyMod( const SDL_Event &event ) { return event.key.keysym.mod; }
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
		{
#ifdef __APPLE__
			// Cmd+key is a shortcut, never a game key
			if( KeyMod( event ) & KMOD_GUI ) {
				if( KeyCode( event ) == SDLK_RETURN && !event.key.repeat )
					PlatformToggleFullscreen();
				break;
			}
#endif
			UINT key = KeyCode( event );
			// some special cases for French keyboards
			if((KeyMod( event ) & KMOD_SHIFT) == 0)
			switch(KeyCode( event )) {
				case SDLK_AMPERSAND:	key = SDLK_1; break;
				case 233:				key = SDLK_2; break;
				case SDLK_QUOTEDBL:		key = SDLK_3; break;
				case SDLK_QUOTE:		key = SDLK_4; break;
				case SDLK_LEFTPAREN:	key = SDLK_5; break;
				case SDLK_MINUS:		key = SDLK_6; break;
				case 232:				key = SDLK_7; break;
				case SDLK_UNDERSCORE:	key = SDLK_8; break;
				case 231:				key = SDLK_9; break;
				case 224:				key = SDLK_0; break;
			}
#ifdef USE_SDL2
			bool repeat = event.key.repeat != 0;
#else
			bool repeat = false;	// SDL 1.2 doesn't say
#endif
			GameKeyDown( key, repeat, (KeyMod( event ) & KMOD_ALT) != 0 );
			break;
		}
		case SDL_KEYUP:
			GameKeyUp( KeyCode( event ) );
			break;
#ifdef USE_SDL3
		case SDL_EVENT_WINDOW_RESIZED:
		case SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED:
			if( !PlatformIsGameWindow( event.window.windowID ) )
				break;		// the hidden one (platform/window_sdl3.cpp)
			{
#elif defined(USE_SDL2)
		case SDL_WINDOWEVENT:
			if( event.window.event == SDL_WINDOWEVENT_SIZE_CHANGED ||
				event.window.event == SDL_WINDOWEVENT_RESIZED )
			{
#endif
#ifdef USE_SDL2
				int width = event.window.data1;
				int height = event.window.data2;
				PlatformKeepAspect( &width, &height, wideScreen != 0 );
				int drawable_width, drawable_height;
				PlatformDrawableSize( &drawable_width, &drawable_height );
				GameWindowResized( drawable_width, drawable_height );
			}
			break;
#endif
		case SDL_QUIT:
			return false;
		}
	}
	return true;
}
