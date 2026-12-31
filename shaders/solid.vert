// Things in the world: placed by the model matrix, seen through the camera. Lighting is in the
// fragment shaders (include/lighting.glsl), so that shadows can darken the sunlight.
#version 450

layout(location = 0) in vec3 inPosition;
layout(location = 1) in vec3 inNormal;
layout(location = 2) in vec4 inColour;

layout(location = 0) out vec4 outColour;
layout(location = 1) out vec3 outWorld;		// the position in the world
layout(location = 2) out vec3 outNormal;	// the face's normal in the world

// SDL GPU: a vertex shader's uniform buffers are in set 1
layout(set = 1, binding = 0) uniform Transform
{
	mat4 viewProjection;
	mat4 model;					// the object's place in the world
};

void main()
{
	vec4 world = model * vec4(inPosition, 1.0);
	outNormal = mat3(model) * inNormal;
	outColour = inColour;
	outWorld = world.xyz;
	gl_Position = viewProjection * world;
}
