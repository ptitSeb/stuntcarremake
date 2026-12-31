#include "dxstdafx.h"

#include "StuntCarRacer.h"	// BASE_WIDTH_WIDESCREEN, BASE_HEIGHT
#include "stb_image.h"
#include "platform/window.h"
#include "platform/frame_stats.h"
#ifdef __APPLE__
#include "platform/macos/window.h"
#endif

int GL_MSAA = 0;

#ifdef USE_SDL2
static SDL_Window *window = NULL;
static SDL_GLContext context = NULL;
#else
static SDL_Surface *screen = NULL;
#endif

void PlatformCreateWindow( const char *title, const WindowOptions &options, int *width, int *height )
{
    SDL_GL_SetAttribute( SDL_GL_RED_SIZE, 5 );
    SDL_GL_SetAttribute( SDL_GL_GREEN_SIZE, 5 );
    SDL_GL_SetAttribute( SDL_GL_BLUE_SIZE, 5 );
    SDL_GL_SetAttribute( SDL_GL_DEPTH_SIZE, 16 );
    SDL_GL_SetAttribute( SDL_GL_DOUBLEBUFFER, 1 );

#if defined(PANDORA)
	int revision = 5;
	FILE *f = fopen("/etc/powervr-esrev", "r");
	if (f) {
		fscanf(f, "%d", &revision);
		fclose(f);
		printf("Pandora Model detected = %d\n", revision);
	}
	if(revision==5 && !options.nomsaa) {
		// only do MSAA for Gigahertz model
		SDL_GL_SetAttribute( SDL_GL_MULTISAMPLEBUFFERS, 1);
		SDL_GL_SetAttribute( SDL_GL_MULTISAMPLESAMPLES, 2);
		GL_MSAA=1;
	}
#else
	if(!options.nomsaa) {
		SDL_GL_SetAttribute( SDL_GL_MULTISAMPLEBUFFERS, 1);
		SDL_GL_SetAttribute( SDL_GL_MULTISAMPLESAMPLES, 4);
		GL_MSAA=1;
	}
#endif
	int flags = 0;
	int screenH = 0, screenW = 0;
#ifdef USE_SDL2
	flags = SDL_WINDOW_OPENGL | SDL_WINDOW_RESIZABLE;
#ifdef __APPLE__
	flags |= SDL_WINDOW_ALLOW_HIGHDPI;	// draw at full Retina resolution
#endif
#else
	flags = SDL_OPENGL | SDL_DOUBLEBUF;
#endif
	if(options.fullscreen)
#ifdef USE_SDL2
		flags |= SDL_WINDOW_FULLSCREEN;
#else
		flags |= SDL_FULLSCREEN;
#endif
#ifdef PANDORA
#ifdef USE_SDL2
		flags |= SDL_WINDOW_FULLSCREEN;
#else
	flags |= SDL_FULLSCREEN;
#endif
	screenW = 800; screenH = 480;
#elif defined(CHIP)
#ifdef USE_SDL2
		flags |= SDL_WINDOW_FULLSCREEN;
#else
	flags |= SDL_FULLSCREEN;
#endif
	screenW = 480; screenH = 272;
#else
	// Use custom dimensions if provided
	if(options.width > 0 && options.height > 0) {
		screenW = options.width;
		screenH = options.height;
	} else if(options.desktop || options.fullscreen) {
#ifdef USE_SDL2
		flags |= (options.desktop)?SDL_WINDOW_FULLSCREEN_DESKTOP:SDL_WINDOW_FULLSCREEN;
#else
		flags |= SDL_FULLSCREEN;
#endif
		if(options.desktop) {
#ifdef USE_SDL2
			screenW = options.width > 0 ? options.width : 640;
			screenH = options.height > 0 ? options.height : 480;
#else
			const SDL_VideoInfo* infos = SDL_GetVideoInfo();
			screenW = options.width > 0 ? options.width : infos->current_w;
			screenH = options.height > 0 ? options.height : infos->current_h;
#endif
		} else {
			screenW = options.width > 0 ? options.width : 640;
			screenH = options.height > 0 ? options.height : 480;
		}
	} else {
		// Match the Windows build: open at roughly half the desktop size,
		// keeping the 16:10 aspect ratio. Custom dimensions/scale still win.
		if(options.width > 0) {
			screenW = options.width;
			screenH = options.height > 0 ? options.height : (screenW * 10) / 16;
		} else if(options.height > 0) {
			screenH = options.height;
			screenW = (screenH * 16) / 10;
		} else if(options.scale > 0.0f) {
			screenW = static_cast<int>(BASE_WIDTH_WIDESCREEN * options.scale);
			screenH = static_cast<int>(BASE_HEIGHT * options.scale);
		} else {
#ifdef USE_SDL2
			SDL_DisplayMode desktopMode;
			if(SDL_GetDesktopDisplayMode(0, &desktopMode) == 0 &&
			   desktopMode.w > 0 && desktopMode.h > 0) {
				screenW = desktopMode.w / 2;
				screenH = (screenW * 10) / 16;
			} else {
				screenW = BASE_WIDTH_WIDESCREEN;
				screenH = BASE_HEIGHT;
			}
#else
			const SDL_VideoInfo* infos = SDL_GetVideoInfo();
			if(infos && infos->current_w > 0 && infos->current_h > 0) {
				screenW = infos->current_w / 2;
				screenH = (screenW * 10) / 16;
			} else {
				screenW = BASE_WIDTH_WIDESCREEN;
				screenH = BASE_HEIGHT;
			}
#endif
		}
		if(screenW < 1) screenW = 1;
		if(screenH < 1) screenH = 1;
	}
#endif
#ifdef USE_SDL2
	window = SDL_CreateWindow(title, SDL_WINDOWPOS_UNDEFINED, SDL_WINDOWPOS_UNDEFINED, screenW, screenH, flags);
	if(window==NULL && GL_MSAA) {
		// fallback to no MSAA
		GL_MSAA=0;
		SDL_GL_SetAttribute( SDL_GL_MULTISAMPLEBUFFERS, 0);
		SDL_GL_SetAttribute( SDL_GL_MULTISAMPLESAMPLES, 0);
		window = SDL_CreateWindow(title, SDL_WINDOWPOS_UNDEFINED, SDL_WINDOWPOS_UNDEFINED, screenW, screenH, flags);
	}
	if(window==NULL) {
		printf("Couldn't create Window (%dx%d): %s\n", screenW, screenH, SDL_GetError());
		exit(-2);
	}
	context = SDL_GL_CreateContext(window);
	if(context==NULL) {
			printf("Couldn't create OpenGL Context: %s\n", SDL_GetError());
			exit(-3);
	}
	SDL_GetWindowSize(window, &screenW, &screenH);
	SDL_SetWindowTitle(window, title);
#endif
#ifndef __APPLE__	// on a Mac it would replace the app's own icon in the Dock while the game runs
	{
		// icon...
		int x,y,n;
		unsigned char *img = stbi_load("Bitmap/icon.png", &x, &y, &n, STBI_rgb_alpha);
		if(img) {
			SDL_Surface *icon = 
			#ifdef USE_SDL2
				SDL_CreateRGBSurfaceWithFormatFrom(img, x, y, 32, x*4, SDL_PIXELFORMAT_RGBA32);
			#else
				SDL_CreateRGBSurfaceFrom(img, x, y, 32, x*4, 0x000000ff, 0x0000ff00, 0x00ff0000, 0xff000000);
			#endif
			if(icon) {
				#ifdef USE_SDL2
				SDL_SetWindowIcon(window, icon);
				SDL_FreeSurface(icon);
				#else
				SDL_WM_SetIcon(icon, NULL);
				#endif
			}
			free(img);
		}
	}
#endif
#ifndef USE_SDL2
	screen = SDL_SetVideoMode( screenW, screenH, 32, flags );
    if ( screen == NULL ) {
		// fallback to no MSAA
		GL_MSAA=0;
		SDL_GL_SetAttribute( SDL_GL_MULTISAMPLEBUFFERS, 0);
		SDL_GL_SetAttribute( SDL_GL_MULTISAMPLESAMPLES, 0);
		screen = SDL_SetVideoMode( screenW, screenH, 32, flags );
    	if ( screen == NULL ) {
#ifdef PANDORA
			printf("Couldn't set 800x480x16 video mode: %s\n", SDL_GetError());
#else
			printf("Couldn't set %dx%dx32 video mode: %s\n", screenW, screenH, SDL_GetError());
#endif
        	exit(-2);
		}
    } else {
		glEnable(GL_MULTISAMPLE);
	}
	SDL_WM_SetCaption(title, NULL);
	screenW = screen->w;
	screenH = screen->h;
#endif
#ifdef USE_SDL2
	if(flags&SDL_WINDOW_FULLSCREEN || flags&SDL_WINDOW_FULLSCREEN_DESKTOP)
#else
	if(flags&SDL_FULLSCREEN)
#endif
		SDL_ShowCursor(SDL_DISABLE);

	*width = screenW;
	*height = screenH;
}

void PlatformDrawableSize( int *width, int *height )
{
#ifdef USE_SDL2
	SDL_GL_GetDrawableSize( window, width, height );
#else
	*width = screen->w;
	*height = screen->h;
#endif
}

void PlatformSwap()
{
#ifdef USE_SDL2
	SDL_GL_SwapWindow( window );
#else
	SDL_GL_SwapBuffers();
#endif
	FrameStatsPicture();
}

#ifdef USE_SDL2
bool PlatformIsFullscreen()
{
	return (SDL_GetWindowFlags( window ) & SDL_WINDOW_FULLSCREEN) != 0;
}

// Keep the same aspect ratio as the Windows build while the user drags the
// window borders. SDL2 has no WM_SIZING equivalent, so resize the window when
// a size change would break the ratio.
void PlatformKeepAspect( int *width, int *height, bool wide )
{
	if( *width <= 0 || *height <= 0 )
		return;

	if( SDL_GetWindowFlags( window ) & (SDL_WINDOW_FULLSCREEN | SDL_WINDOW_FULLSCREEN_DESKTOP) )
		return;

#ifdef __APPLE__
	// Resizing the window here would fight with macOS while it zooms the window.
	// Set on every resize, because SDL clears it when leaving full screen.
	SetWindowAspect( window, wide ? 800.0f : 4.0f, wide ? 480.0f : 3.0f );
	return;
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

// Milliseconds between screen refreshes
double PlatformRefreshPeriod()
{
	SDL_DisplayMode mode;
	int display = SDL_GetWindowDisplayIndex( window );

	if ((display >= 0) && (SDL_GetCurrentDisplayMode( display, &mode ) == 0) && (mode.refresh_rate > 0))
		return 1000.0 / mode.refresh_rate;
	return 1000.0 / 60;
}

const char *PlatformDisplayName()
{
	int display = SDL_GetWindowDisplayIndex( window );
	return (display >= 0) ? SDL_GetDisplayName( display ) : NULL;
}

int PlatformGetSwapInterval()
{
	return SDL_GL_GetSwapInterval();
}

void PlatformSetSwapInterval( int interval )
{
	SDL_GL_SetSwapInterval( interval );
}
#endif

#ifdef __APPLE__
void PlatformSetAspect( bool wide )
{
	SetWindowAspect( window, wide ? 800.0f : 4.0f, wide ? 480.0f : 3.0f );
}

void PlatformToggleFullscreen()
{
	bool fullscreen = (SDL_GetWindowFlags( window ) & SDL_WINDOW_FULLSCREEN) != 0;
	// the resize event that follows updates the viewport and fonts
	if( SDL_SetWindowFullscreen( window, fullscreen ? 0 : SDL_WINDOW_FULLSCREEN_DESKTOP ) == 0 )
		SDL_ShowCursor( fullscreen ? SDL_ENABLE : SDL_DISABLE );
}
#endif
