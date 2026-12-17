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

#ifndef	_BACKDROP
#define	_BACKDROP

/*	========= */
/*	Constants */
/*	========= */

/*	===================== */
/*	Structure definitions */
/*	===================== */

/*	============================== */
/*	External function declarations */
/*	============================== */
extern void DrawBackdrop( long viewpoint_y,
						  long viewpoint_x_angle,
						  long viewpoint_y_angle,
						  long viewpoint_z_angle );

extern void NextSceneryType( void );
extern long GetSceneryType( void );
extern void SetSceneryType( long scenery_type );

#endif	/* _BACKDROP */
