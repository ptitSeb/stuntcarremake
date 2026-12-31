// platform/window.h on SDL 3: the same window as platform/window.cpp makes
// with SDL 2. The handheld platforms (Pandora, CHIP) are not here.

#include "dxstdafx.h"

#include "StuntCarRacer.h"	// BASE_WIDTH_WIDESCREEN, BASE_HEIGHT
#include "stb_image.h"
#include "platform/window.h"
#include "platform/frame_stats.h"

int GL_MSAA = 0;

static SDL_Window *window = NULL;
static SDL_Window *glWindow = NULL;	// where the OpenGL context is: the window, or a hidden one
static SDL_GLContext context = NULL;
static int gpuSwapInterval = 0;		// the swap interval, when the window isn't OpenGL's
static int lastWidth, lastHeight;	// the window size the last resize event gave

static void SetAspect( bool wide )
{
	float aspect = wide ? (800.0f / 480.0f) : (4.0f / 3.0f);
	SDL_SetWindowAspectRatio( window, aspect, aspect );
}

void PlatformCreateWindow( const char *title, const WindowOptions &options, int *width, int *height )
{
	SDL_GL_SetAttribute( SDL_GL_RED_SIZE, 5 );
	SDL_GL_SetAttribute( SDL_GL_GREEN_SIZE, 5 );
	SDL_GL_SetAttribute( SDL_GL_BLUE_SIZE, 5 );
	SDL_GL_SetAttribute( SDL_GL_ALPHA_SIZE, 0 );	// SDL 2's default; SDL 3 asks for 8 bits
	// SDL 3 prefers Wayland, where a window gets the smallest depth buffer that will do. With 16 bits,
	// parts of the track disappear in the distance. X11 gives 24 bits whichever is asked for.
	SDL_GL_SetAttribute( SDL_GL_DEPTH_SIZE, 24 );
	SDL_GL_SetAttribute( SDL_GL_DOUBLEBUFFER, 1 );
	if( !options.nomsaa ) {
		SDL_GL_SetAttribute( SDL_GL_MULTISAMPLEBUFFERS, 1 );
		SDL_GL_SetAttribute( SDL_GL_MULTISAMPLESAMPLES, 4 );
		GL_MSAA = 1;
	}

	SDL_WindowFlags flags = (options.opengl ? SDL_WINDOW_OPENGL : 0) | SDL_WINDOW_RESIZABLE;
#ifdef __APPLE__
	flags |= SDL_WINDOW_HIGH_PIXEL_DENSITY;	// draw at full Retina resolution
#endif

	// The size, chosen as platform/window.cpp chooses it
	int screenW, screenH;
	if( options.width > 0 && options.height > 0 ) {
		screenW = options.width;
		screenH = options.height;
	} else if( options.desktop || options.fullscreen ) {
		screenW = options.width > 0 ? options.width : 640;
		screenH = options.height > 0 ? options.height : 480;
	} else {
		// Match the Windows build: open at roughly half the desktop size,
		// keeping the 16:10 aspect ratio. Custom dimensions/scale still win.
		if( options.width > 0 ) {
			screenW = options.width;
			screenH = options.height > 0 ? options.height : (screenW * 10) / 16;
		} else if( options.height > 0 ) {
			screenH = options.height;
			screenW = (screenH * 16) / 10;
		} else if( options.scale > 0.0f ) {
			screenW = static_cast<int>(BASE_WIDTH_WIDESCREEN * options.scale);
			screenH = static_cast<int>(BASE_HEIGHT * options.scale);
		} else {
			const SDL_DisplayMode *desktopMode = SDL_GetDesktopDisplayMode( SDL_GetPrimaryDisplay() );
			if( desktopMode && desktopMode->w > 0 && desktopMode->h > 0 ) {
				screenW = desktopMode->w / 2;
				screenH = (screenW * 10) / 16;
			} else {
				screenW = BASE_WIDTH_WIDESCREEN;
				screenH = BASE_HEIGHT;
			}
		}
		if( screenW < 1 ) screenW = 1;
		if( screenH < 1 ) screenH = 1;
	}

	window = SDL_CreateWindow( title, screenW, screenH, flags );
	if( window == NULL ) {
		SDL_GL_SetAttribute( SDL_GL_DEPTH_SIZE, 16 );
		window = SDL_CreateWindow( title, screenW, screenH, flags );
	}
	if( window == NULL && GL_MSAA ) {
		// fallback to no MSAA
		GL_MSAA = 0;
		SDL_GL_SetAttribute( SDL_GL_MULTISAMPLEBUFFERS, 0 );
		SDL_GL_SetAttribute( SDL_GL_MULTISAMPLESAMPLES, 0 );
		window = SDL_CreateWindow( title, screenW, screenH, flags );
	}
	if( window == NULL ) {
		printf( "Couldn't create Window (%dx%d): %s\n", screenW, screenH, SDL_GetError() );
		exit( -2 );
	}
	glWindow = window;
	if( !options.opengl ) {
		glWindow = SDL_CreateWindow( "OpenGL", 16, 16, SDL_WINDOW_OPENGL | SDL_WINDOW_HIDDEN );
		if( glWindow == NULL ) {
			SDL_GL_SetAttribute( SDL_GL_DEPTH_SIZE, 16 );
			SDL_GL_SetAttribute( SDL_GL_MULTISAMPLEBUFFERS, 0 );
			SDL_GL_SetAttribute( SDL_GL_MULTISAMPLESAMPLES, 0 );
			glWindow = SDL_CreateWindow( "OpenGL", 16, 16, SDL_WINDOW_OPENGL | SDL_WINDOW_HIDDEN );
		}
		if( glWindow == NULL ) {
			printf( "Couldn't create the OpenGL window: %s\n", SDL_GetError() );
			exit( -2 );
		}
	}
	context = SDL_GL_CreateContext( glWindow );
	if( context == NULL ) {
		printf( "Couldn't create OpenGL Context: %s\n", SDL_GetError() );
		exit( -3 );
	}

	// Full screen: -f at the size asked for (the nearest mode the screen has), -d at the desktop's size
	if( options.fullscreen || options.desktop ) {
		SDL_DisplayMode mode;
		if( options.fullscreen && !options.desktop &&
			SDL_GetClosestFullscreenDisplayMode( SDL_GetDisplayForWindow( window ), screenW, screenH, 0.0f, true, &mode ) )
			SDL_SetWindowFullscreenMode( window, &mode );
		SDL_SetWindowFullscreen( window, true );
		SDL_SyncWindow( window );
		SDL_HideCursor();
	}
	SDL_GetWindowSize( window, &screenW, &screenH );

	// icon. Not on a Mac: it would replace the app's own icon in the Dock while the game runs
#ifndef __APPLE__
	int x, y, n;
	unsigned char *img = stbi_load( "Bitmap/icon.png", &x, &y, &n, STBI_rgb_alpha );
	if( img ) {
		SDL_Surface *icon = SDL_CreateSurfaceFrom( x, y, SDL_PIXELFORMAT_RGBA32, img, x*4 );
		if( icon ) {
			SDL_SetWindowIcon( window, icon );
			SDL_DestroySurface( icon );
		}
		free( img );
	}
#endif

	lastWidth = screenW;
	lastHeight = screenH;
	*width = screenW;
	*height = screenH;
}

void PlatformDrawableSize( int *width, int *height )
{
	SDL_GetWindowSizeInPixels( window, width, height );
}

void PlatformSwap()
{
	if( glWindow == window )
		SDL_GL_SwapWindow( window );
	FrameStatsPicture();
}

SDL_Window *PlatformGPUWindow()
{
	return (glWindow == window) ? NULL : window;
}

bool PlatformIsGameWindow( SDL_WindowID windowID )
{
	return windowID == SDL_GetWindowID( window );
}

bool PlatformIsFullscreen()
{
	return (SDL_GetWindowFlags( window ) & SDL_WINDOW_FULLSCREEN) != 0;
}

// Keep the window's shape while it is resized. SDL 3 asks the system to do
// it; where the system doesn't (some Linux window managers), the window is
// put right afterwards, as platform/window.cpp does.
void PlatformKeepAspect( int *width, int *height, bool wide )
{
	if( *width <= 0 || *height <= 0 )
		return;

	if( PlatformIsFullscreen() )
		return;

	// SDL 3 also sends a resize event when the window first appears, which
	// SDL 2 doesn't. Only a real change of size counts, as with SDL 2.
	if( *width == lastWidth && *height == lastHeight )
		return;
	lastWidth = *width;
	lastHeight = *height;

	SetAspect( wide );	// set on every resize: leaving full screen may clear it
#ifdef __APPLE__
	return;			// macOS keeps the shape itself, also when zooming
#endif

	float targetAspect = wide ? (800.0f / 480.0f) : (4.0f / 3.0f);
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

// Milliseconds between screen refreshes. SDL 2 gave whole hertz, so round the same way.
double PlatformRefreshPeriod()
{
	const SDL_DisplayMode *mode = SDL_GetCurrentDisplayMode( SDL_GetDisplayForWindow( window ) );
	if( mode && mode->refresh_rate > 0 )
		return 1000.0 / static_cast<int>(mode->refresh_rate + 0.5f);
	return 1000.0 / 60;
}

const char *PlatformDisplayName()
{
	return SDL_GetDisplayName( SDL_GetDisplayForWindow( window ) );
}

int PlatformGetSwapInterval()
{
	if( glWindow != window )
		return gpuSwapInterval;
	int interval = 0;
	SDL_GL_GetSwapInterval( &interval );
	return interval;
}

void PlatformSetSwapInterval( int interval )
{
	if( glWindow != window )
		gpuSwapInterval = interval;
	else
		SDL_GL_SetSwapInterval( interval );
}

#ifdef __APPLE__
void PlatformSetAspect( bool wide )
{
	SetAspect( wide );
}

void PlatformToggleFullscreen()
{
	bool fullscreen = PlatformIsFullscreen();
	// the resize event that follows updates the viewport and fonts
	SDL_SetWindowFullscreenMode( window, NULL );	// desktop full screen, as SDL 2's FULLSCREEN_DESKTOP
	if( SDL_SetWindowFullscreen( window, !fullscreen ) ) {
		if( fullscreen ) SDL_ShowCursor();
		else SDL_HideCursor();
	}
}
#endif
