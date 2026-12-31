// The track: asphalt with a grain to it, and painted lines and sides with less, and the rubber the
// cars have laid along the racing line. The vertex colour's alpha says how much grain a surface has,
// and inRoad where on the road it is (render/gpu/gpu_renderer.cpp).
#version 450
#extension GL_GOOGLE_include_directive : require

layout(location = 0) in vec4 inColour;
layout(location = 1) in vec3 inWorld;
layout(location = 2) in vec3 inNormal;
layout(location = 3) in vec4 inRoad;	// x: across from the racing line, y: along the track (units);
										// z: how much rubber is laid there (0: not road); w: across the road, 0 to 1
layout(location = 0) out vec4 outColour;

#include "include/noise.glsl"
#include "include/atmosphere.glsl"
#include "include/lighting.glsl"

const float WHEELS = 58.0;			// from the middle of a car to the middle of its tyres
const float TYRE = 21.0;			// half a tyre's width
const float SKID_EVERY = 2600.0;	// one skid mark at most starts in each of these lengths

// Streaks along the road: noise drawn out lengthways (frequency: changes per unit across and along),
// faded to its average where it's finer than the pixels can show, as Detail does
float Streaks( vec2 road, vec2 frequency, vec2 footprint, float seed )
{
	vec2 fine = frequency * footprint;
	float keep = clamp(1.5 - 2.0 * max(fine.x, fine.y), 0.0, 1.0);
	return mix(0.5, Noise(vec3(road * frequency, seed)), keep);
}

// How much of a pixel a line covers: half its width, how far its middle is, and the pixel's size across
float Line( float half_, float from, float footprint )
{
	float soft = max(footprint, half_ * 0.35);
	return (1.0 - smoothstep(half_ - soft * 0.5, half_ + soft, abs(from))) * half_ / max(half_, footprint * 0.5);
}

// The marks of cars that slid: here and there a pair of dark lines, curving away from the racing line
float Skids( vec2 road, float footprint )
{
	float dark = 0.0;
	float cell = floor(road.y / SKID_EVERY);
	for (float c = cell - 1.0; c <= cell; c += 1.0)
	{
		vec3 id = vec3(c, 3.0, 11.0);
		if (Hash(id) > 0.6)
			continue;
		float from = (c + Hash(id + 1.0)) * SKID_EVERY;
		float length_ = mix(500.0, 1500.0, Hash(id + 2.0));
		float t = (road.y - from) / length_;
		if (t <= 0.0 || t >= 1.0)
			continue;
		float middle = (Hash(id + 4.0) - 0.5) * 190.0 + (Hash(id + 5.0) - 0.5) * 260.0 * t * t;
		float off = road.x - middle;
		float strength = smoothstep(0.0, 0.12, t) * (1.0 - smoothstep(0.55, 1.0, t)) * mix(0.45, 1.0, Hash(id + 6.0));
		// one side presses harder than the other
		float lean = Hash(id + 7.0);
		dark = max(dark, strength * max(Line(TYRE * 0.7, off - WHEELS, footprint) * mix(0.35, 1.0, lean),
										Line(TYRE * 0.7, off + WHEELS, footprint) * mix(1.0, 0.35, lean)));
	}
	return dark;
}

void main()
{
	float footprint = length(fwidth(inWorld));
	float grain = inColour.a;

	// Wear: wide soft patches, a little lighter or darker
	float wear = Detail(inWorld, 1.0 / 900.0, footprint) * 0.6 + Detail(inWorld, 1.0 / 160.0, footprint) * 0.4;
	// Stones in the asphalt: fine grit, with some lighter flecks and darker pits
	float grit = Detail(inWorld, 1.0 / 2.2, footprint) * 0.55 + Detail(inWorld, 1.0 / 0.9, footprint) * 0.45;
	float flecks = smoothstep(0.66, 0.78, Detail(inWorld + vec3(31.0), 1.0 / 1.6, footprint));
	float pits = smoothstep(0.7, 0.82, Detail(inWorld + vec3(77.0), 1.0 / 1.8, footprint));

	float shade = 1.0 + grain * (0.14 * (wear - 0.5) + 0.28 * (grit - 0.5) + 0.16 * flecks - 0.14 * pits);
	vec3 colour = inColour.rgb * shade;
	vec3 polish = vec3(0.0);

	if (inRoad.z > 0.0)
	{
		vec2 road = inRoad.xy, across = fwidth(road);
		// Streaks of several widths, each several car lengths long
		float broad = Streaks(road, vec2(1.0 / 70.0, 1.0 / 5200.0), across, 5.0);
		float middling = Streaks(road, vec2(1.0 / 17.0, 1.0 / 2300.0), across, 19.0);
		float fine = Streaks(road, vec2(1.0 / 4.5, 1.0 / 1100.0), across, 43.0);
		float finest = Streaks(road, vec2(1.0 / 1.6, 1.0 / 420.0), across, 71.0);
		float streak = broad * 0.30 + middling * 0.32 + fine * 0.24 + finest * 0.14;

		// Most rubber where the tyres run on the racing line, some all round it, none at the edges
		float from = abs(road.x);
		float line = 0.6 * exp(-(from * from) / (125.0 * 125.0)) + 0.4 * exp(-pow((from - WHEELS) / 32.0, 2.0));
		line = max(line, 0.22 * exp(-pow(from / 270.0, 4.0)));
		float laid = inRoad.z * line * smoothstep(0.24, 0.60, streak + 0.12 * line);
		float skid = Skids(road, across.x) * (0.75 + 0.5 * fine);
		float rubber = clamp(max(laid, skid * 0.85), 0.0, 1.0);

		// Off the line the road is dusty and paler, in streaks too
		float dusty = (1.0 - line) * (streak - 0.42);
		colour *= 1.0 + grain * 0.5 * dusty;
		colour *= mix(1.0, 0.30, rubber * mix(0.55, 1.0, grain));

		// Rubber fills the gaps between the stones, so the line shines a little, most at a low angle
		vec3 towards = normalize(camera.xyz - inWorld);
		vec3 n = normalize(inNormal);
		if (dot(n, towards) < 0.0) n = -n;
		float low = pow(1.0 - clamp(dot(n, towards), 0.0, 1.0), 5.0);
		vec3 mirrored = reflect(-towards, n);
		float glint = pow(max(dot(mirrored, sun.xyz), 0.0), 24.0) * Sunlight(inWorld, inNormal);
		float smooth_ = (0.35 + 0.65 * line * inRoad.z) * smoothstep(0.35, 0.75, 0.6 * middling + 0.4 * fine);
		polish = smooth_ * grain * (HorizonColour(mirrored) * low * 0.20 + SUN_COLOUR * glint * 0.35);
	}
	outColour = vec4(Hazed(Lit(colour, inWorld, inNormal) + polish, inWorld), 1.0);
}
