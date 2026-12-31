// The ground: grass, its colour from the vertices (the classic ground colour, made greener: see
// GROUND in render/gpu/gpu_renderer.cpp), dried out in patches and with clumps and blades.
#version 450
#extension GL_GOOGLE_include_directive : require

layout(location = 0) in vec4 inColour;
layout(location = 1) in vec3 inWorld;
layout(location = 2) in vec3 inNormal;
layout(location = 0) out vec4 outColour;

#include "include/noise.glsl"
#include "include/atmosphere.glsl"
#include "include/lighting.glsl"

const vec3 DRY = vec3(0.74, 0.66, 0.38);	// straw
const vec3 LUSH = vec3(0.30, 0.50, 0.20);

void main()
{
	vec3 p = vec3(inWorld.x, 0.0, inWorld.z);	// the ground is flat
	float footprint = length(fwidth(inWorld));

	// Big patches, sun-dried or greener (a track cube is 4096 units across)
	float patches = Detail(p, 1.0 / 5000.0, footprint) * 0.65 + Detail(p, 1.0 / 1300.0, footprint) * 0.35;
	vec3 colour = inColour.rgb;
	colour = mix(colour, DRY * dot(inColour.rgb, vec3(0.33)) / 0.59, smoothstep(0.45, 0.75, patches) * 0.55);
	colour = mix(colour, LUSH, smoothstep(0.45, 0.2, patches) * 0.35);

	// Clumps and blades: brightness only (the car is 162 units wide)
	float clumps = Detail(p, 1.0 / 220.0, footprint);
	float blades = Detail(p, 1.0 / 9.0, footprint) * 0.6 + Detail(p, 1.0 / 3.5, footprint) * 0.4;
	colour *= 0.86 + 0.18 * clumps + 0.24 * (blades - 0.5);

	outColour = vec4(Hazed(Lit(colour, inWorld, inNormal), inWorld), 1.0);
}
