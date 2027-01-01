// Loading the detailed car and cockpit: Models/car.glb and Models/cockpit.glb, made in Blender (or
// anything else that writes glTF 2.0) and laid out as Models/README.md says. Each returns false, with
// a message saying why, when the file is missing or isn't usable; the simple car and the classic
// cockpit are drawn then.

#ifndef _RENDER_MODEL_LOADER_H_
#define _RENDER_MODEL_LOADER_H_

#include "render/gpu/car_model.h"
#include "render/gpu/cockpit_model.h"

#define CAR_MODEL_FILE		"Models/car.glb"
#define COCKPIT_MODEL_FILE	"Models/cockpit.glb"

bool LoadCarModel( const char *path, CarModel &car, bool superLeague );
bool LoadCockpitModel( const char *path, CockpitModel &cockpit, bool superLeague );

#endif
