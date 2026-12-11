#import <Cocoa/Cocoa.h>
#include <SDL2/SDL.h>
#include <SDL2/SDL_syswm.h>

#include "platform/macos/window.h"

void SetWindowAspect( SDL_Window *window, float width, float height )
{
	SDL_SysWMinfo info;
	SDL_VERSION( &info.version );
	if( SDL_GetWindowWMInfo( window, &info ) && info.subsystem == SDL_SYSWM_COCOA )
		info.info.cocoa.window.contentAspectRatio = NSMakeSize( width, height );
}
