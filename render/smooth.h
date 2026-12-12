#ifndef _SMOOTH
#define _SMOOTH

// Draws the cars and camera part way between the last two physics steps. The physics runs
// once every frameGap ticks, but pictures can be drawn at any time. Only drawn positions are
// worked out here: nothing is ever passed back to the game.

#include "dxstdafx.h"

#define MAX_SHADOW_VERTICES	(6)

// Where an object is drawn. Positions are in drawing units, with y upwards.
struct SmoothObject
{
	double x, y, z;
	double x_angle, y_angle, z_angle;	// radians
};

// Everything that moves between two physics steps
struct SmoothScene
{
	SmoothObject camera, player, opponent;
	long numShadowVertices;
	D3DXVECTOR3 shadow[MAX_SHADOW_VERTICES];
};

// Forget earlier steps, so that the next one is drawn exactly where it is
extern void SmoothReset( void );

// Store the scene after a physics step. If cut is true, don't move smoothly to it
extern void SmoothStep( const SmoothScene *scene, bool cut );

// Get the scene to draw. amount is the time since the last physics step, from 0 to 1 steps.
// The scene is always one step late, so that both ends are known and nothing is guessed.
// Returns false if the game's own positions should be drawn instead
extern bool SmoothGetScene( SmoothScene *scene, double amount );

extern void SmoothViewMatrix( D3DXMATRIX *pOut, const SmoothObject *camera );
extern void SmoothCarMatrix( D3DXMATRIX *pOut, const SmoothObject *car );

#endif	/* _SMOOTH */
