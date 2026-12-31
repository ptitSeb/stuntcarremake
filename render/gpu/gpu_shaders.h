// The hi-res renderer's shaders (shaders/, compiled by tools/build_shaders.sh), for SDL's GPU API.

#ifndef _GPU_SHADERS_H_
#define _GPU_SHADERS_H_

#if defined(__APPLE__) && defined(linux)
// The game defines "linux" to mean "not Windows"; SDL 3 would take it as Linux (as in dx_linux.h)
#undef linux
#include <SDL3/SDL.h>
#define linux 1
#else
#include <SDL3/SDL.h>
#endif

// The shader formats this build has: pass to SDL_CreateGPUDevice
SDL_GPUShaderFormat GpuShaderFormats( void );

// The shader called name ("solid_vert", "text_frag", ...) for device, or NULL (SDL_GetError says why).
// samplers and uniformBuffers: how many the shader uses.
SDL_GPUShader *CreateGpuShader( SDL_GPUDevice *device, const char *name, SDL_GPUShaderStage stage,
								Uint32 samplers, Uint32 uniformBuffers );

#endif
