// The detailed car of the hi-res picture, as loaded from its file (model_loader.h). The wheels are
// separate, so they can spin.

#ifndef _RENDER_CAR_MODEL_H_
#define _RENDER_CAR_MODEL_H_

#include <vector>
#include "render/gpu/model_builder.h"

struct CarModel
{
	std::vector<ModelVertex> body;
	std::vector<ModelVertex> frontWheel, rearWheel;	// centred, the axle along x, the outside at +x
	glm::vec3 wheelCentre[4];							// front left, front right, rear left, rear right
	float wheelRadius[4];
	std::vector<ModelVertex> flame;						// the boost's flames from the exhausts
};

// It's in the drawing's units, its front towards +z, and stands on y = CAR_GROUND: the bottom of the
// classic car's wheels (-VCAR_HEIGHT / 4)
const float CAR_GROUND = -40.5f;

#endif
