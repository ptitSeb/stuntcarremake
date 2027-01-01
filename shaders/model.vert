// The detailed models (cars, cockpit): render/gpu/model_builder.h makes their vertices
#version 450

layout(location = 0) in vec3 inPosition;
layout(location = 1) in vec3 inNormal;
layout(location = 2) in vec3 inColour;
layout(location = 3) in vec3 inMaterial;		// metalness, roughness, pattern
layout(location = 4) in vec4 inExtra;			// occlusion, u, v, extra

layout(location = 0) out vec3 outColour;
layout(location = 1) out vec3 outMaterial;
layout(location = 2) out vec3 outWorld;
layout(location = 3) out vec3 outNormal;
layout(location = 4) out vec4 outExtra;
layout(location = 5) out vec3 outLocal;		// the position on the model, for patterns that stay put on it

layout(set = 1, binding = 0) uniform Transform
{
	mat4 viewProjection;
	mat4 model;
};

void main()
{
	vec4 world = model * vec4(inPosition, 1.0);
	outNormal = transpose(inverse(mat3(model))) * inNormal;
	outColour = inColour;
	outMaterial = inMaterial;
	outExtra = inExtra;
	outLocal = inPosition;
	outWorld = world.xyz;
	gl_Position = viewProjection * world;
}
