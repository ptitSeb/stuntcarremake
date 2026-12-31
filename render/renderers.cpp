#include <string.h>
#include "dxstdafx.h"
#include "render/IRenderer.h"

IRenderer *CreateRenderer( const char *name )
{
	if (!strcmp( name, "classic" ))
		return CreateClassicRenderer();
#ifdef USE_GPU
	if (!strcmp( name, "hires" ))
		return CreateGpuRenderer();
#endif
	return NULL;
}
