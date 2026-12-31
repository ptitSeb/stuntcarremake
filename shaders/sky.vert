// The sky: a rectangle over the whole picture; sky.frag works out where each pixel looks.
#version 450

layout(location = 0) in vec3 inPosition;		// already in clip space

layout(location = 0) out vec2 outClip;

void main()
{
	outClip = inPosition.xy;
	gl_Position = vec4(inPosition.xy, 0.0, 1.0);
}
