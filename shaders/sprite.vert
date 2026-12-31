// The cockpit and dashboard: flat pictures from the atlas, and plain coloured rectangles, in pixels
#version 450

layout(location = 0) in vec2 inPosition;	// pixels from the top left
layout(location = 1) in vec2 inUv;			// in the atlas; x below 0 for a plain colour
layout(location = 2) in vec4 inColour;

layout(location = 0) out vec2 outUv;
layout(location = 1) out vec4 outColour;

layout(set = 1, binding = 0) uniform Transform
{
	mat4 pixelsToClip;
};

void main()
{
	outUv = inUv;
	outColour = inColour;
	gl_Position = pixelsToClip * vec4(inPosition, 0.0, 1.0);
}
