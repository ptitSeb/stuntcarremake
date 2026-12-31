#version 450

layout(location = 0) in vec2 inUV;
layout(location = 0) out vec4 outColour;

// SDL GPU: a fragment shader's textures are in set 2 and its uniform buffers in set 3
layout(set = 2, binding = 0) uniform sampler2D atlas;
layout(set = 3, binding = 0) uniform Text
{
	vec4 colour;
};

void main()
{
	outColour = colour * texture(atlas, inUV);
}
