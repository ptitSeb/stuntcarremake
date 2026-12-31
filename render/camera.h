// Where the camera and the cars are, for a renderer that draws from GameState alone: the game's
// sizes, poses made from its values exactly as the classic drawing code makes them, and the view
// matrices. Matrices are glm's (OpenGL conventions).

#ifndef _RENDER_CAMERA_H_
#define _RENDER_CAMERA_H_

#include <glm/glm.hpp>
#include "core/GameState.h"

// The game's units and sizes, as the classic renderer uses them (3D_Engine.h, Track.h, StuntCarRacer.cpp)
const int LOG_PRECISION_BITS = 14;
const int PIECE_SHIFT = 26 - 14;				// LOG_CUBE_SIZE - LOG_PRECISION
const float FULL_TURN = 65536.0f;				// MAX_ANGLE
const float NEAR_Z = 0.5f, FAR_Z = 131072.0f;	// FURTHEST_Z
const float WORLD_SIZE = 16.0f * (1 << PIECE_SHIFT) * 4;	// track area (16 cubes), and some
const float kPi = 3.14159265358979f;

float Radians( long angle );

// Where something is drawn: drawing units, and radians
struct Pose
{
	float x, y, z;
	float x_angle, y_angle, z_angle;
};

Pose CameraPose( const CameraView &c );
Pose CarPose( const CarView &c );

// amount: 0 at from, 1 at to, the short way round for angles
Pose Between( const Pose &from, const Pose &to, float amount );

// What to draw a view's picture from: the game as it is now, or part way between its last two steps
struct ScenePoses
{
	bool racing;				// GAME_IN_PROGRESS or GAME_OVER
	Pose camera;
	int car_count;
	Pose cars[MAX_CARS];		// as in state.cars[]
	glm::mat4 view;				// the camera's view matrix
};
ScenePoses PosesFor( const GameState &state, double fraction, int view = 0 );

// Placed like SetCarWorldTransform: turn Z, X, Y, then move; lift raises it (the cars' boxes sit on their wheels)
glm::mat4 CarMatrix( const glm::mat4 &view, const Pose &car, float lift );

#endif
