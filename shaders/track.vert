// The track: as solid.vert, and where on the road each point is, for the rubber on it (track.frag)
#version 450

layout(location = 0) in vec3 inPosition;
layout(location = 1) in vec3 inNormal;
layout(location = 2) in vec4 inColour;
layout(location = 3) in vec4 inRoad;		// render/gpu/gpu_renderer.cpp, RoadPlace

layout(location = 0) out vec4 outColour;
layout(location = 1) out vec3 outWorld;		// the position in the world
layout(location = 2) out vec3 outNormal;	// the face's normal in the world
layout(location = 3) out vec4 outRoad;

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
	outRoad = inRoad;
	gl_Position = viewProjection * world;
}
