#include "dxstdafx.h"

#include "StuntCarRacer.h"
#include "Car_Behaviour.h"
#include "Opponent_Behaviour.h"
#include "core/GameState.h"

#include <math.h>

// Game variables shared between files
extern GameModeType GameMode;
extern long TrackID, NumTrackPieces, StartLinePiece;
extern TRACK_PIECE Track[MAX_PIECES_PER_TRACK];
extern bool bSuperLeague, bPaused, raceFinished, raceWon, carWrecked;
extern double gameStartTime, gameEndTime;
extern long new_damage, nholes, boostReserve, boost_activated;
extern long StandardBoost, SuperBoost;
extern bool bCrane, drop_start_done;
extern long leftwheel_angle, rightwheel_angle;
extern long front_left_amount_below_road, front_right_amount_below_road;
extern long player_current_piece, opponents_current_piece;
extern long lapNumber[NUM_CARS];
extern long opponentsID;
extern bool opponent_behind_player;
extern long player_z_speed, touching_road;

// Lap times, kept as the game steps (RecordGameStep), on a clock that stops while it's paused
static double raceClock = 0.0, clockRead = 0.0;
static long lapSeen[MAX_CARS];
static float lapStarted[MAX_CARS], lastLap[MAX_CARS];

const GameState &CurrentGameState( void )
{
	static GameState state;

	// Today's game: two cars, one driver and one view, the whole window
	state.car_count = 2;
	state.driver_count = 1;
	state.view_count = 1;
	FillMainState( &state );		// the cars' positions and angles, and views[0].camera

	CarView &player = state.cars[PLAYER_CAR];
	player.role = CAR_PLAYER;
	player.id = NO_OPPONENT;
	player.piece = player_current_piece;
	player.lap = lapNumber[PLAYER];
	player.forward_speed = player_z_speed;
	player.on_chains = PlayerOnChains();

	CarView &opponent = state.cars[OPPONENT_CAR];
	opponent.role = CAR_OPPONENT;
	opponent.id = opponentsID;
	opponent.piece = opponents_current_piece;
	opponent.lap = lapNumber[OPPONENT];
	OpponentSoundValues( &opponent.forward_speed, &opponent.accelerating );
	opponent.on_chains = bCrane && !drop_start_done;

	DriverView &driver = state.drivers[0];
	driver.car = PLAYER_CAR;
	driver.rival = OPPONENT_CAR;
	driver.speed = CalculateDisplaySpeed();
	driver.damage = new_damage;
	driver.holes = nholes;
	driver.boost_left = boostReserve;
	driver.boost_full = bSuperLeague ? SuperBoost : StandardBoost;		// as StuntCarRacer.cpp sets it
	driver.boost_on = (boost_activated != 0);
	driver.steering = PlayerSteering();
	driver.left_wheel_angle = leftwheel_angle;
	driver.right_wheel_angle = rightwheel_angle;
	driver.front_left_below_road = front_left_amount_below_road;
	driver.front_right_below_road = front_right_amount_below_road;
	driver.chains = CraneChainsBottom();
	driver.rival_distance = CalculateOpponentsDistance();
	driver.rival_behind = opponent_behind_player;
	PlayerSoundValues( &driver.revs, &driver.slide, &player.accelerating );
	driver.on_road = (touching_road != 0);
	driver.edge_side = PlayerEdgeSide();

	ViewOf &view = state.views[0];
	view.kind = VIEW_GAME;
	view.car = PLAYER_CAR;
	view.driver = 0;
	ScreenPart whole = { 0.0f, 0.0f, 1.0f, 1.0f };
	view.part = whole;
	view.look_yaw = view.look_pitch = 0.0f;

	state.race.mode = static_cast<int>(GameMode);
	state.race.track = TrackID;
	state.race.super_league = bSuperLeague;
	state.race.paused = bPaused;
	state.race.finished = raceFinished;
	state.race.won = raceWon;
	state.race.wrecked = carWrecked;
	state.race.crane_prompt = CranePrompt();
	state.race.start_piece = StartLinePiece;
	state.race.start_time = gameStartTime;
	state.race.end_time = gameEndTime;
	state.race.clock = static_cast<float>( raceClock );
	for (int c = 0; c < state.car_count; c++)
	{
		state.cars[c].lap_started = lapStarted[c];
		state.cars[c].last_lap = lastLap[c];
	}

	return state;
}


static GameSteps steps;
static int stepsStored = 0;					// 0 to 3
static CarView earlierCars[MAX_CARS];		// the cars a step before steps.previous, once stepsStored is 3
static bool cutNext = false;				// the next step doesn't follow from the one before

// Larger changes than these in one step are not driving, e.g. being put back on the track. A Super
// League car with boost moves further than this in a step, but its speed changes a little at a time,
// so a step must also differ from the step before it by as much
#define CUT_DISTANCE	(732.0)				// drawing units
#define CUT_ANGLE		(D3DX_PI / 3.0)

// Difference between two angles, the short way round
static double AngleChange( double from, double to )
{
	return remainder( to - from, 2.0 * D3DX_PI );
}

// before: where the car was a step before from, or NULL if that isn't known (then as if it stood still)
static bool IsCut( const CarView *before, const CarView &from, const CarView &to )
{
	const double units = 1 << LOG_PRECISION;
	double dx = (to.x - from.x) / units, dy = (to.y - from.y) / units, dz = (to.z - from.z) / units;
	double cx = dx, cy = dy, cz = dz;		// the change from the step before
	if (before)
	{
		cx -= (from.x - before->x) / units;
		cy -= (from.y - before->y) / units;
		cz -= (from.z - before->z) / units;
	}
	return ((dx*dx + dy*dy + dz*dz > CUT_DISTANCE*CUT_DISTANCE) &&
			(cx*cx + cy*cy + cz*cz > CUT_DISTANCE*CUT_DISTANCE)) ||
		   (fabs( AngleChange( from.x_angle, to.x_angle ) ) > CUT_ANGLE) ||
		   (fabs( AngleChange( from.y_angle, to.y_angle ) ) > CUT_ANGLE) ||
		   (fabs( AngleChange( from.z_angle, to.z_angle ) ) > CUT_ANGLE);
}

const GameSteps &RecentGameSteps( void )
{
	return steps;
}

void RecordGameStep( bool moved, bool cut )
{
	static int screen = -1;
	if (screen != GameScreen( GameMode ))
	{
		screen = GameScreen( GameMode );
		stepsStored = 0;
		steps.known = false;
		raceClock = 0.0;
		for (int c = 0; c < MAX_CARS; c++)
		{
			lapSeen[c] = 0;
			lapStarted[c] = lastLap[c] = 0.0f;
		}
	}

	const double now = DXUTGetTime();
	if (GameMode == GAME_IN_PROGRESS && !bPaused && now > clockRead)
		raceClock += now - clockRead;
	clockRead = now;

	if (moved)
	{
		for (int c = 0; c < MAX_CARS; c++)
			earlierCars[c] = steps.previous.cars[c];
		steps.previous = steps.latest;
		steps.latest = CurrentGameState();
		if (stepsStored < 3)
			++stepsStored;
		steps.known = (stepsStored >= 2);
		for (int c = 0; c < steps.latest.car_count; c++)
			steps.cut[c] = IsCut( (stepsStored == 3) ? &earlierCars[c] : NULL, steps.previous.cars[c], steps.latest.cars[c] );
		steps.cut[PLAYER_CAR] = steps.cut[PLAYER_CAR] || cutNext;
		cutNext = false;

		// A lap begins as the car crosses the line; the first time starts lap 1
		for (int c = 0; c < steps.latest.car_count; c++)
		{
			const long lap = steps.latest.cars[c].lap;
			if (lap < lapSeen[c])				// a new race
				lapStarted[c] = lastLap[c] = 0.0f;
			else if (lap > lapSeen[c])
			{
				if (lapSeen[c] >= 1)
					lastLap[c] = static_cast<float>( raceClock ) - lapStarted[c];
				lapStarted[c] = static_cast<float>( raceClock );
			}
			lapSeen[c] = lap;
		}
	}
	if (cut)
		cutNext = true;
}

const TRACK_PIECE *TrackPieces( long *count )
{
	*count = NumTrackPieces;
	return Track;
}
