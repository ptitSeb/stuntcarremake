/*
 * SPDX-License-Identifier: LGPL-3.0-or-later
 * SPDX-FileCopyrightText: 2012-2026 ptitSeb and contributors
 *
 * This file is part of Stunt Car Racer Remake and is licensed under the GNU
 * Lesser General Public License v3 or later.
 *
 * This library is free software; you can redistribute it and/or modify it
 * under the terms of the GNU Lesser General Public License as published by
 * the Free Software Foundation; either version 3 of the License, or (at your
 * option) any later version. See LICENSE for the full text.
 *
 * Code inherited from the upstream StuntCarRemake source, and the game
 * assets, are not covered by this licence: see THIRD-PARTY.md.
 */

#ifndef	_CAR_BEHAVIOUR
#define	_CAR_BEHAVIOUR

/*	========= */
/*	Constants */
/*	========= */
#define	CAR_WIDTH	64
#define	CAR_LENGTH	128

// Wheel rotation speed constants
#define WHEEL_SPEED_LOW_THRESHOLD   0x800    // Threshold for low speed wheel calculation
#define WHEEL_SPEED_HIGH_OFFSET     0x3000   // Added to high speed wheel calculation
#define WHEEL_SPEED_MAX             0xffff   // Maximum wheel rotation speed
#define WHEEL_SPEED_MAX_CLAMPED     0xff00   // Clamped maximum wheel speed
#define WHEEL_ANGLE_MASK            0xfffff  // Mask for wheel angle wrapping

// new new controls for Car Behaviour, Player 1
// must not clash with other KEY definitions
#define KEY_P1_LEFT		0x00000001l
#define KEY_P1_RIGHT	0x00000002l
#define KEY_P1_ACCEL	0x00000004l
#define KEY_P1_BRAKE	0x00000008l
#define KEY_P1_BOOST	0x00000010l

#define	AMIGA_PAL_HZ	(3546895)

#define	MAX_HOLES	(10)		// in the roll cage, from hard knocks

#define	REDUCTION	238		// (238/256)
#define	INCREASE	276		// (276/256)

typedef enum
	{
	OPPONENT = 0,
	PLAYER,
	NUM_CARS
	} CarType;

/*	===================== */
/*	Structure definitions */
/*	===================== */

/*	============================== */
/*	External function declarations */
/*	============================== */
extern void ResetPlayer (void);

extern void CarBehaviour (DWORD input,
						  long *x,
						  long *y,
						  long *z,
						  long *x_angle,
						  long *y_angle,
						  long *z_angle);

extern void LimitViewpointY (long *y);

extern long AmigaVolumeToDirectX (long amiga_volume);

extern long CalculateDisplaySpeed (void);

extern void FramesWheelsEngine (IDirectSoundBuffer8 *engineSoundBuffers[]);
extern void EngineSoundStopped (void);

extern void CalculatePlayersRoadPosition (void);

extern long CraneChainsBottom (void);

extern long CranePrompt (void);

extern void DrawOtherGraphics (void);
extern void UpdateDamage (void);

extern void ResetLapData (long car);
extern void UpdateLapData (void);

extern void PlayerSoundValues (long *revs, long *slide, bool *accelerator);
extern long PlayerEdgeSide (void);
extern long PlayerSteering (void);
extern bool PlayerOnChains (void);

#ifdef USE_AMIGA_RECORDING
extern void RequestGameReplay (void);
extern void RequestStoredReplay (void);

// Following only used for testing against Amiga
extern bool GetRecordedAmigaWord( long *value_out );
extern bool GetRecordedAmigaLong( long *value_out );
extern void CompareAmigaWord( char *name, long amiga_value, long *value );
extern void CompareRecordedAmigaWord( char *name, long *value );
extern void CloseAmigaRecording( void );
#endif

#endif	/* _CAR_BEHAVIOUR */
