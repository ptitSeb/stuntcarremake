#ifndef _MACOS_WINDOW_H_
#define _MACOS_WINDOW_H_

#include <SDL2/SDL.h>

// Make macOS itself keep the window's shape, when dragging its edges and when
// zooming it (double-click on the title bar).
void SetWindowAspect( SDL_Window *window, float width, float height );

#endif
