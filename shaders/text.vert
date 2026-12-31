// Text from SDL_ttf's GPU text engine: positions in pixels, texture coordinates in its glyph atlas.
#version 450

layout(location = 0) in vec2 inPosition;
layout(location = 1) in vec2 inUV;

layout(location = 0) out vec2 outUV;

layout(set = 1, binding = 0) uniform Screen
{
	mat4 pixelsToClip;
};

void main()
{
	outUV = inUV;
	gl_Position = pixelsToClip * vec4(inPosition, 0.0, 1.0);
}
