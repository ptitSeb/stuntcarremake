#include "dxstdafx.h"

#include "StuntCarRacer.h"
#include "Car_Behaviour.h"
#include "Opponent_Behaviour.h"
#include "core/GameState.h"

// Game variables shared between files
extern GameModeType GameMode;
extern long TrackID;
extern bool bSuperLeague, bPaused, raceFinished, raceWon, carWrecked;
extern double gameStartTime, gameEndTime;
extern long new_damage, nholes, boostReserve, boost_activated;
extern long leftwheel_angle, rightwheel_angle;
extern long front_left_amount_below_road, front_right_amount_below_road;
extern long player_current_piece, opponents_current_piece;
extern long lapNumber[NUM_CARS];
extern long opponentsID;
extern bool opponent_behind_player;
extern long player_z_speed, touching_road;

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

	CarView &opponent = state.cars[OPPONENT_CAR];
	opponent.role = CAR_OPPONENT;
	opponent.id = opponentsID;
	opponent.piece = opponents_current_piece;
	opponent.lap = lapNumber[OPPONENT];
	OpponentSoundValues( &opponent.forward_speed, &opponent.accelerating );

	DriverView &driver = state.drivers[0];
	driver.car = PLAYER_CAR;
	driver.rival = OPPONENT_CAR;
	driver.speed = CalculateDisplaySpeed();
	driver.damage = new_damage;
	driver.holes = nholes;
	driver.boost_left = boostReserve;
	driver.boost_on = (boost_activated != 0);
	driver.left_wheel_angle = leftwheel_angle;
	driver.right_wheel_angle = rightwheel_angle;
	driver.front_left_below_road = front_left_amount_below_road;
	driver.front_right_below_road = front_right_amount_below_road;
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
	state.race.start_time = gameStartTime;
	state.race.end_time = gameEndTime;

	return state;
}
