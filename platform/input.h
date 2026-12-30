#ifndef _PLATFORM_INPUT_H_
#define _PLATFORM_INPUT_H_

// Handle the SDL events waiting: keys, gamepads, window changes, quitting.
// Once per game tick. False when the game should quit.
bool process_events();

// The game's reactions, in StuntCarRacer.cpp. Keys are SDL key codes.
void GameKeyDown( UINT key, bool repeat, bool alt );
void GameKeyUp( UINT key );
#ifdef USE_SDL2
void GameWindowResized( int drawable_width, int drawable_height );
#endif

#endif
