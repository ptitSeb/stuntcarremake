#include <string.h>
#include "render/gpu/gpu_shaders.h"
#include "render/gpu/shaders_generated.h"

namespace {

struct ShaderCode
{
	const char *name;
	const unsigned char *spirv;
	unsigned int spirvSize;
	const unsigned char *msl;		// Metal source, ending in a 0
	unsigned int mslSize;
};

#define SHADER(n) { #n, n##_spv, n##_spv_len, n##_msl, n##_msl_len }
const ShaderCode shaders[] = {
	SHADER(solid_vert), SHADER(solid_frag), SHADER(ground_frag), SHADER(track_vert), SHADER(track_frag),
	SHADER(sky_vert), SHADER(sky_frag), SHADER(shadow_vert), SHADER(shadow_frag),
	SHADER(model_vert), SHADER(model_frag), SHADER(flame_frag),
	SHADER(sprite_vert), SHADER(sprite_frag), SHADER(text_vert), SHADER(text_frag),
};
#undef SHADER

}

SDL_GPUShaderFormat GpuShaderFormats( void )
{
	return SDL_GPU_SHADERFORMAT_SPIRV | SDL_GPU_SHADERFORMAT_MSL;
}

SDL_GPUShader *CreateGpuShader( SDL_GPUDevice *device, const char *name, SDL_GPUShaderStage stage,
								Uint32 samplers, Uint32 uniformBuffers )
{
	const ShaderCode *code = NULL;
	for (size_t i = 0; i < sizeof(shaders) / sizeof(shaders[0]); i++)
		if (strcmp( shaders[i].name, name ) == 0)
			code = &shaders[i];
	if (!code)
	{
		SDL_SetError( "No shader called %s", name );
		return NULL;
	}

	SDL_GPUShaderCreateInfo info;
	SDL_zero( info );
	SDL_GPUShaderFormat formats = SDL_GetGPUShaderFormats( device );
	if (formats & SDL_GPU_SHADERFORMAT_SPIRV)
	{
		info.code = code->spirv;
		info.code_size = code->spirvSize;
		info.format = SDL_GPU_SHADERFORMAT_SPIRV;
		info.entrypoint = "main";
	}
	else if (formats & SDL_GPU_SHADERFORMAT_MSL)
	{
		info.code = code->msl;
		info.code_size = code->mslSize - 1;		// without the 0
		info.format = SDL_GPU_SHADERFORMAT_MSL;
		info.entrypoint = "main0";			// spirv-cross renames main
	}
	else
	{
		SDL_SetError( "The GPU takes neither SPIR-V nor Metal shaders" );
		return NULL;
	}
	info.stage = stage;
	info.num_samplers = samplers;
	info.num_uniform_buffers = uniformBuffers;
	return SDL_CreateGPUShader( device, &info );
}
