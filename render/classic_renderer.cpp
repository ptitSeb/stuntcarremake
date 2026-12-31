// The original drawing code (OnFrameRender in StuntCarRacer.cpp, dx_linux.cpp and friends) as an
// IRenderer. It wraps that code rather than moving it, so it still reads the game's variables
// itself, and smooth drawing's fraction from render/smooth.h, instead of what DrawFrame is given.

#include "dxstdafx.h"

#include "render/IRenderer.h"

// In StuntCarRacer.cpp
extern void CreateFonts();
extern void CloseFonts();
extern void LoadTextures();
extern void OnWindowResized( int width, int height );
extern IDirect3DDevice9 pd3dDevice;		// the game's device (not DXUTGetD3DDevice(), which is another one)
extern void CALLBACK OnFrameRender( IDirect3DDevice9 *pd3dDevice, double fTime, float fElapsedTime, void *pUserContext );

namespace {

struct ClassicRenderer : public IRenderer
{
	bool Create( void )
	{
		CreateFonts();
		LoadTextures();
		return true;
	}

	void Destroy( void )
	{
		CloseFonts();
	}

	void Resize( int width, int height )
	{
		OnWindowResized( width, height );
	}

	void DrawFrame( const GameState &, double )
	{
		glClear( GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT );
		OnFrameRender( &pd3dDevice, DXUTGetTime(), 0.0f, NULL );
	}
};

}

IRenderer *CreateClassicRenderer( void )
{
	return new ClassicRenderer();
}
