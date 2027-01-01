// The boost's flames from the exhausts: added to what's behind them, flickering, white-yellow at
// the pipe fading through orange to nothing at the tip. Drawn on cones (v along, u round).
#version 450
#extension GL_GOOGLE_include_directive : require

layout(location = 0) in vec3 inColour;
layout(location = 1) in vec3 inMaterial;
layout(location = 2) in vec3 inWorld;
layout(location = 3) in vec3 inNormal;
layout(location = 4) in vec4 inExtra;		// occlusion, u, v, extra (which flame)
layout(location = 5) in vec3 inLocal;
layout(location = 0) out vec4 outColour;

#include "include/noise.glsl"
#include "include/atmosphere.glsl"

layout(set = 3, binding = 1) uniform Model
{
	vec4 state;			// z: boost (0 or 1), w: seconds
	vec4 options;
};

void main()
{
	float along = inExtra.z, t = state.w + inExtra.w * 1.7;
	float flicker = Noise(vec3(inExtra.y * 5.0, along * 3.0 - t * 22.0, t * 4.0)) * 0.65
				  + Noise(vec3(inExtra.y * 11.0, along * 7.0 - t * 35.0, t * 7.0)) * 0.35;
	// the flame's length changes from moment to moment
	float reach = 0.55 + 0.45 * Noise(vec3(t * 9.0, inExtra.w * 3.1, 0.0));
	float fade = clamp(1.0 - along / reach, 0.0, 1.0);
	vec3 n = normalize(inNormal), v = normalize(camera.xyz - inWorld);
	float edge = pow(abs(dot(n, v)), 1.2);			// soft at its sides, like a body of flame
	float heat = fade * fade;
	vec3 colour = mix(vec3(1.0, 0.28, 0.04), vec3(1.0, 0.88, 0.55), heat * heat);
	float amount = state.z * edge * fade * (0.35 + 0.9 * flicker) * 1.4;
	outColour = vec4(colour * amount, 1.0);
}
