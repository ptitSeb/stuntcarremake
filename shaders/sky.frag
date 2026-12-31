// The sky in the direction each pixel looks (include/sky.glsl), with the sun and its glow
#version 450
#extension GL_GOOGLE_include_directive : require

layout(location = 0) in vec2 inClip;
layout(location = 0) out vec4 outColour;

#include "include/noise.glsl"
#include "include/atmosphere.glsl"
#include "include/sky.glsl"

void main()
{
	vec4 p = clipToDirection * vec4(inClip, 0.5, 1.0);
	vec3 direction = normalize(p.xyz / p.w);
	outColour = vec4(SkyColour(direction, 0.0) + SunGlow(direction), 1.0);
}
