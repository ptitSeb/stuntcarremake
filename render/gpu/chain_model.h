#ifndef _RENDER_CHAIN_MODEL_H_
#define _RENDER_CHAIN_MODEL_H_

#include <vector>
#include "render/gpu/model_builder.h"

// A chain of the crane's (--crane), from its hook on the car at the origin straight up for length
// (cm, as the cars)
void BuildChain( std::vector<ModelVertex> &out, float length );

#endif
