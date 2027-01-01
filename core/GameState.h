#ifndef _GAME_STATE_H_
#define _GAME_STATE_H_

// A read-only view of the game, for drawing it and for its sounds: the cars, the players' dashboards, the views on
// the window and the race. Values are in the game's own units, copied from its variables (only the
// player's angles are turned into radians, as the drawing code always has). Reading it has no side
// effects and can be done any number of times.
//
// The game fills two cars (the player's and the opponent's), one driver and one view. The lists
// leave room for more cars, more players and split screen, without changing their shape.

#include "dxstdafx.h"
#include "Track.h"

#define MAX_CARS	8
#define MAX_DRIVERS	4					// people playing: one dashboard each
#define MAX_VIEWS	4

// Today's game: which car is which in cars[]
enum { PLAYER_CAR = 0, OPPONENT_CAR = 1 };

enum CarRole { CAR_PLAYER, CAR_OPPONENT };

// A car on the track, whoever drives it
struct CarView
{
	CarRole role;
	long x, y, z;						// world position, fixed point (>> LOG_PRECISION for drawing units; draw at -y)
	float x_angle, y_angle, z_angle;	// radians
	long id;							// a computer driver's name: 0 to 10 (opponentNames[]), or NO_OPPONENT
	long piece;							// track piece the car is on
	long lap;							// lapNumber[]
	long forward_speed;					// player_z_speed, opponents_z_speed
	bool accelerating;					// its engine is pushing it on
	bool on_chains;						// hanging from the crane's chains
	float lap_started;					// race.clock when its lap began
	float last_lap;						// how long its last whole lap took, in seconds, or 0
};

struct CameraView
{
	long x, y, z;						// x and z are in drawing units already, y is still fixed point
	long x_angle, y_angle, z_angle;		// 0 to 65535 for a full turn
	bool outside;						// outside view (behind the car) instead of the cockpit
	long target_x, target_y, target_z;	// track menu and preview only: the view looks from the camera
										// to here instead of using the angles (drawing units)
};

// What a person driving a car sees of it: the dashboard and the cockpit. One for each player, not each car
struct DriverView
{
	int car;							// the car they drive: an index into cars[]
	int rival;							// the car they race (rival_distance, rival_behind): an index, or -1
	long speed;							// speed bar value (CalculateDisplaySpeed)
	long damage;						// crack in the roll cage (new_damage)
	long holes;							// holes in the roll cage (nholes)
	long boost_left;					// boostReserve
	long boost_full;					// what it was at the start of the race
	bool boost_on;						// boost_activated: the flames are showing
	long steering;						// left_right_value: -15 (left) to 15 (right)
	long left_wheel_angle, right_wheel_angle;
	long front_left_below_road, front_right_below_road;	// for the cockpit's wheels
	long chains;						// how far down the cockpit the crane's chains reach (CraneChainsBottom)
	long rival_distance;				// as on the dashboard (CalculateOpponentsDistance)
	bool rival_behind;					// the rival is behind
	long revs;							// engineRevs: 0 to 4782
	long slide;							// player_x_speed: the car's sideways speed
	bool on_road;						// touching_road
	int edge_side;						// the track edge a wheel has just gone over: -1 left, 1 right, 0 neither
};

enum ViewKind
{
	VIEW_GAME,							// the game's own camera, as it worked it out: the cockpit, its outside
										// view, the track menu and preview
	VIEW_CHASE,							// not used yet: a camera behind the car, placed by the renderer
	VIEW_FREE							// not used yet: a position and angles from elsewhere (a camera by the track)
};

// Part of the window, 0 to 1 across and down: the whole window is 0, 0, 1, 1
struct ScreenPart { float x, y, w, h; };

// A picture on part of the window
struct ViewOf
{
	ViewKind kind;
	int car;							// the car it follows: an index into cars[]
	int driver;							// whose cockpit and dashboard it shows: an index into drivers[]
	ScreenPart part;
	CameraView camera;					// VIEW_GAME and VIEW_FREE: where it looks from
	float look_yaw, look_pitch;			// the player's free look, radians (0 today)
};

struct RaceView
{
	int mode;							// GameModeType: TRACK_MENU, TRACK_PREVIEW, GAME_IN_PROGRESS, GAME_OVER
	long track;							// LITTLE_RAMP to ROLLER_COASTER, or NO_TRACK
	bool super_league;
	bool paused;
	float speed;						// how fast the game runs: 1 is normal (F9 and F10)
	bool finished, won;
	bool wrecked;						// the player's car is wrecked, which lost the race (--wreck)
	long crane_prompt;					// CranePrompt: 1 the crane is about to drop the car, 2 when boost is pressed
	long start_piece;					// the start line is at the end of this piece (StartLinePiece)
	double start_time, end_time;		// DXUTGetTime() at the start and end of the race
	float clock;						// seconds raced, without the pauses
};

struct GameState
{
	int car_count;
	CarView cars[MAX_CARS];				// today: the player's and the opponent's (PLAYER_CAR, OPPONENT_CAR)
	int driver_count;
	DriverView drivers[MAX_DRIVERS];	// today: the player
	int view_count;
	ViewOf views[MAX_VIEWS];			// today: the whole window, the game's camera on the player's car
	RaceView race;
};

// The game as it is now
const GameState &CurrentGameState( void );

// The game at its last two physics steps. The game moves the cars only once every few ticks
// (frameGap), so a renderer that draws more often draws between these two, at the fraction
// DrawFrame is given (render/IRenderer.h). Only the moving parts (the cars and the cameras
// following them) are worth drawing between.
struct GameSteps
{
	GameState previous, latest;
	bool known;							// both steps are from this race; if not, draw the game as it is now
	bool cut[MAX_CARS];					// the car (and so a camera following it) jumped between the two steps:
										// a new race, or put back on the track. Draw the latest step
};
const GameSteps &RecentGameSteps( void );

// The screen a race.mode is drawn as: GAME_OVER (3) is still the race (2)
inline int GameScreen( int mode ) { return mode == 3 ? 2 : mode; }

// Called after every OnFrameMove. moved: the physics ran on this tick (bFrameMoved). cut: the
// player's car is about to be put somewhere else. Only reads the game.
void RecordGameStep( bool moved, bool cut );

// The current track's pieces (the game's own) and how many there are
const TRACK_PIECE *TrackPieces( long *count );

// Filled in StuntCarRacer.cpp, whose variables are private to it: the two cars' positions and
// angles, and the game's camera (views[0])
void FillMainState( GameState *state );

#endif	/* _GAME_STATE_H_ */
