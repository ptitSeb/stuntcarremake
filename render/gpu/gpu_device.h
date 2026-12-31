// The GPU device that the hi-res renderer draws with. It holds the game's window.

#ifndef _GPU_DEVICE_H_
#define _GPU_DEVICE_H_

#include "render/gpu/gpu_shaders.h"		// SDL 3

// Whether this computer has a GPU driver that SDL can use (asked before the window is opened)
bool GpuAvailable( void );

// The device, with the game's window (PlatformGPUWindow). Exits with a message if it can't be made
SDL_GPUDevice *GetGpuDevice( void );
void GiveBackGpuDevice( void );

// Vsync as the game asks for it now (PlatformSetSwapInterval): call before each picture
void ApplyGpuSwapInterval( void );

#endif
