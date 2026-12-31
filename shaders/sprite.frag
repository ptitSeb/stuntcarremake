#version 450

layout(location = 0) in vec2 inUv;
layout(location = 1) in vec4 inColour;
layout(location = 0) out vec4 outColour;

layout(set = 2, binding = 0) uniform sampler2D atlas;

void main()
{
	vec4 picture = inUv.x < 0.0 ? vec4(1.0) : texture(atlas, inUv);
	outColour = inColour * picture;
}
