#version 450
#extension GL_GOOGLE_include_directive : require

layout(location = 0) in vec4 inColour;
layout(location = 1) in vec3 inWorld;
layout(location = 2) in vec3 inNormal;
layout(location = 0) out vec4 outColour;

#include "include/atmosphere.glsl"
#include "include/lighting.glsl"

void main()
{
	outColour = vec4(Hazed(Lit(inColour.rgb, inWorld, inNormal), inWorld), 1.0);
}
