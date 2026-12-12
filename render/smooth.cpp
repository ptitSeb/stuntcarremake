// Draws the cars and camera part way between physics steps. See smooth.h

#include "smooth.h"
#include "3D_Engine.h"	// PI

#include <math.h>

// Larger changes than these in one step are not driving, e.g. being put back on the track
#define CUT_DISTANCE	(732.0)				// drawing units. 561 is about the fastest normal step
#define CUT_ANGLE		(D3DX_PI / 3.0)

static SmoothScene previous, latest;
static long stepsStored = 0;		// 0 to 2
static bool cutCar = false, cutOpponent = false;


// Difference between two angles, the short way round
static double AngleChange( double from, double to )
{
	return remainder( to - from, 2.0 * D3DX_PI );
}


static bool IsCut( const SmoothObject &from, const SmoothObject &to )
{
	double dx = to.x - from.x, dy = to.y - from.y, dz = to.z - from.z;

	return (dx*dx + dy*dy + dz*dz > CUT_DISTANCE*CUT_DISTANCE) ||
		   (fabs( AngleChange( from.x_angle, to.x_angle ) ) > CUT_ANGLE) ||
		   (fabs( AngleChange( from.y_angle, to.y_angle ) ) > CUT_ANGLE) ||
		   (fabs( AngleChange( from.z_angle, to.z_angle ) ) > CUT_ANGLE);
}


// amount is 0 at the previous step and 1 at the latest one
static SmoothObject Between( const SmoothObject &from, const SmoothObject &to, double amount )
{
	SmoothObject result;

	// Worked out from the latest step, so that an amount of 1 gives exactly that
	double back = 1.0 - amount;
	result.x = to.x - (to.x - from.x) * back;
	result.y = to.y - (to.y - from.y) * back;
	result.z = to.z - (to.z - from.z) * back;
	result.x_angle = to.x_angle - AngleChange( from.x_angle, to.x_angle ) * back;
	result.y_angle = to.y_angle - AngleChange( from.y_angle, to.y_angle ) * back;
	result.z_angle = to.z_angle - AngleChange( from.z_angle, to.z_angle ) * back;
	return result;
}


void SmoothReset( void )
{
	stepsStored = 0;
}


void SmoothStep( const SmoothScene *scene, bool cut )
{
	previous = latest;
	latest = *scene;
	if (stepsStored < 2)
		++stepsStored;

	cutCar = cut || IsCut( previous.player, latest.player );
	cutOpponent = IsCut( previous.opponent, latest.opponent );
}


bool SmoothGetScene( SmoothScene *scene, double amount )
{
	if (stepsStored < 2)
		return false;

	if (amount > 1.0)
		amount = 1.0;	// no new step yet, so stay where we are

	double carAmount = cutCar ? 1.0 : amount;
	double opponentAmount = cutOpponent ? 1.0 : amount;

	scene->camera = Between( previous.camera, latest.camera, carAmount );
	scene->player = Between( previous.player, latest.player, carAmount );
	scene->opponent = Between( previous.opponent, latest.opponent, opponentAmount );

	// The shadow isn't drawn over gaps in the road, so it may be missing from either step
	scene->numShadowVertices = latest.numShadowVertices;
	if (!cutOpponent && (previous.numShadowVertices != latest.numShadowVertices))
		scene->numShadowVertices = 0;

	float back = static_cast<float>(1.0 - opponentAmount);
	for (long i = 0; i < scene->numShadowVertices; i++)
	{
		const D3DXVECTOR3 &from = previous.shadow[i], &to = latest.shadow[i];
		scene->shadow[i] = D3DXVECTOR3( to.x - (to.x - from.x) * back,
										to.y - (to.y - from.y) * back,
										to.z - (to.z - from.z) * back );
	}
	return true;
}


// Same steps as the view matrix in OnFrameMove
void SmoothViewMatrix( D3DXMATRIX *pOut, const SmoothObject *camera )
{
	D3DXMATRIX matRot, matTemp, matTrans;
	float xa = static_cast<float>(-camera->x_angle);
	float ya = static_cast<float>(-camera->y_angle);
	float za = static_cast<float>(-camera->z_angle);

	D3DXMatrixTranslation( &matTrans, static_cast<float>(-camera->x), static_cast<float>(-camera->y), static_cast<float>(-camera->z) );
	D3DXMatrixIdentity( &matRot );
#ifdef linux
	D3DXMatrixRotationY( &matTemp, ya + D3DX_PI );
	D3DXMatrixMultiply( &matRot, &matRot, &matTemp );
	D3DXMatrixRotationX( &matTemp, -xa );
	D3DXMatrixMultiply( &matRot, &matRot, &matTemp );
	D3DXMatrixRotationZ( &matTemp, -za );
	D3DXMatrixMultiply( &matRot, &matRot, &matTemp );
#else
	D3DXMatrixRotationY( &matTemp, ya );
	D3DXMatrixMultiply( &matRot, &matRot, &matTemp );
	D3DXMatrixRotationX( &matTemp, xa );
	D3DXMatrixMultiply( &matRot, &matRot, &matTemp );
	D3DXMatrixRotationZ( &matTemp, za );
	D3DXMatrixMultiply( &matRot, &matRot, &matTemp );
#endif
	D3DXMatrixMultiply( pOut, &matTrans, &matRot );
#ifdef linux
	D3DXMatrixScaling( &matTrans, +1, -1, +1 );
	D3DXMatrixMultiply( pOut, pOut, &matTrans );
#endif
}


// Same steps as SetCarWorldTransform and SetOpponentsCarWorldTransform
void SmoothCarMatrix( D3DXMATRIX *pOut, const SmoothObject *car )
{
	D3DXMATRIX matRot, matTemp, matTrans;

	D3DXMatrixIdentity( &matRot );
	D3DXMatrixRotationZ( &matTemp, static_cast<float>(car->z_angle) );
	D3DXMatrixMultiply( &matRot, &matRot, &matTemp );
	D3DXMatrixRotationX( &matTemp, static_cast<float>(car->x_angle) );
	D3DXMatrixMultiply( &matRot, &matRot, &matTemp );
	D3DXMatrixRotationY( &matTemp, static_cast<float>(car->y_angle) );
	D3DXMatrixMultiply( &matRot, &matRot, &matTemp );
	D3DXMatrixTranslation( &matTrans, static_cast<float>(car->x), static_cast<float>(car->y), static_cast<float>(car->z) );
	D3DXMatrixMultiply( pOut, &matRot, &matTrans );
}
