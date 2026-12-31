#ifndef _PLATFORM_WINDOW_H_
#define _PLATFORM_WINDOW_H_

// The game's window and its OpenGL context, with SDL 1.2, SDL 2 (platform/window.cpp)
// or SDL 3 (platform/window_sdl3.cpp).

struct WindowOptions
{
	int fullscreen;		// -f
	int desktop;		// -d: full screen at the desktop's size
	int nomsaa;			// -n
	int width, height;	// -w, -h: 0 if not given
	float scale;		// -s: 0 if not given
	bool opengl;		// the renderer draws with OpenGL. If not (SDL 3's GPU API), the OpenGL
						// context, which the game still uses, goes on a hidden window of its own
};

extern int GL_MSAA;		// set when the window has multisampling

// Open the window, or exit with a message. Gives its size in window units.
void PlatformCreateWindow( const char *title, const WindowOptions &options, int *width, int *height );

// The size to draw at, in pixels (larger than the window size on a Retina screen)
void PlatformDrawableSize( int *width, int *height );

// Show the picture just drawn (OpenGL), or only count it (a renderer that shows its own)
void PlatformSwap();

#ifdef USE_SDL3
// The window, for a renderer that doesn't use OpenGL; NULL if the window has the OpenGL context
SDL_Window *PlatformGPUWindow();
// The game's window, not the hidden one with the OpenGL context
bool PlatformIsGameWindow( SDL_WindowID windowID );
#endif

#ifdef USE_SDL2
bool PlatformIsFullscreen();

// Keep the window's shape (800:480 when wide, else 4:3) while it is resized
void PlatformKeepAspect( int *width, int *height, bool wide );

// Milliseconds between screen refreshes
double PlatformRefreshPeriod();

// The name of the screen the window is on, or NULL
const char *PlatformDisplayName();

// OpenGL's swap interval: 0 no vsync, 1 vsync. Without OpenGL it is only kept, for the renderer to use
int PlatformGetSwapInterval();
void PlatformSetSwapInterval( int interval );
#endif

#ifdef __APPLE__
// Let macOS keep the window's shape, when dragging its edges and zooming it
void PlatformSetAspect( bool wide );

// Cmd+Enter
void PlatformToggleFullscreen();
#endif

#endif
