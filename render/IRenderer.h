#ifndef _IRENDERER_H_
#define _IRENDERER_H_

// What draws the game. The game logic of each tick is done apart from drawing (OnFrameMove and
// FinishGameTick in StuntCarRacer.cpp), so a renderer only reads the game, and one can be swapped
// for another without changing how it plays.

#include "core/GameState.h"

struct IRenderer
{
	virtual bool Create( void ) = 0;				// after the window and the OpenGL context exist
	virtual void Destroy( void ) = 0;
	virtual void Resize( int width, int height ) = 0;	// drawable size, in pixels

	// One picture: every view in state.views[] it can draw (MaxViews), each in its part of the
	// window, then anything over the whole window (dividers, a shared map). fraction: how far to
	// draw between the last two physics steps, up to 1 for the latest; below 1 only with smooth drawing
	virtual void DrawFrame( const GameState &state, double fraction ) = 0;

	// How many views it can draw at once. Nothing asks yet: it is for split screen
	virtual int MaxViews( void ) { return 1; }

	virtual ~IRenderer() {}
};

// The original picture
IRenderer *CreateClassicRenderer( void );

#endif	/* _IRENDERER_H_ */
