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
#ifndef __ATLAS_H_
#define __ATLAS_H_

enum eAtlas {
    eWheel0 = 0,
    eWheel1,
    eWheel2,
    eWheel3,
    eWheel4,
    eWheel5,
    eHole,
    eNoHole,
    eCracking,
    eCockpitTop,
    eCockpitLeft,
    eCockpitRight,
    eCockpitBottom,
    eCockpitWL,
    eCockpitWR,
    eHole2,
    eNoHole2,
    eCracking2,
    eCockpitTop2,
    eCockpitLeft2,
    eCockpitRight2,
    eCockpitBottom2,
    eCockpitWL2,
    eCockpitWR2,
    eEngine,
    eEngineFlames0,
    eEngineFlames1,
    eEngineFlames2,
    eRoadYellowDark,
    eRoadYellowLight,
    eRoadRedDark,
    eRoadRedLight,
    eRoadBlack,
    eRoadWhite,
    eRoadYellowDark2,
    eRoadYellowLight2,
    eRoadRedDark2,
    eRoadRedLight2,
    eChain,
    eLAST
};

extern float atlas_tx1[eLAST], atlas_tx2[eLAST], atlas_ty1[eLAST], atlas_ty2[eLAST];

void InitAtlasCoord();

#endif //__ATLAS_H_