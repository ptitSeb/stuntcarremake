// The countryside round a track, for the hi-res picture: woods, hedges, lone trees and a few farms,
// kept well clear of the track. It's only to look at: the game doesn't know it's there. (The
// mountains on the horizon are in the sky: shaders/include/sky.glsl.)

#ifndef _RENDER_GPU_SCENERY_H_
#define _RENDER_GPU_SCENERY_H_

#include <vector>
#include <glm/glm.hpp>
#include "render/gpu/model_builder.h"

// A square of the countryside: its triangles are count vertices from first, all inside the box
// lo to hi, so that what can't be seen can be skipped
struct SceneryTile
{
	unsigned first, count;
	glm::vec3 lo, hi;
};

// track: points along the track's edges (x, z). The same seed (the track's number) always gives the
// same scenery. The vertices are in the world's units, in the order of the tiles.
void BuildScenery( const std::vector<glm::vec2> &track, unsigned seed, std::vector<ModelVertex> &out,
				   std::vector<SceneryTile> &tiles );

#endif
