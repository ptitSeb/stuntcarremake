// The shadow maps: how far things are from the sun (render/gpu/gpu_renderer.cpp, DrawShadowMap)
#version 450

layout(location = 0) in vec3 inPosition;

layout(set = 1, binding = 0) uniform Transform
{
	mat4 sunViewProjection;
	mat4 model;
};

void main()
{
	gl_Position = sunViewProjection * model * vec4(inPosition, 1.0);
}
