// The detailed models' materials: metal and roughness lighting (the sun, with its shadows; light
// from the sky and the ground; reflections of the real sky), and surface detail made here for each
// pattern (render/gpu/model_builder.h, ModelPattern).
#version 450
#extension GL_GOOGLE_include_directive : require

layout(location = 0) in vec3 inColour;
layout(location = 1) in vec3 inMaterial;	// metalness, roughness, pattern
layout(location = 2) in vec3 inWorld;
layout(location = 3) in vec3 inNormal;
layout(location = 4) in vec4 inExtra;		// occlusion, u, v, extra
layout(location = 5) in vec3 inLocal;
layout(location = 0) out vec4 outColour;

#include "include/noise.glsl"
#include "include/atmosphere.glsl"
#include "include/lighting.glsl"
#include "include/sky.glsl"

layout(set = 2, binding = 2) uniform sampler2D instruments;	// the dashboard's display
layout(set = 2, binding = 3) uniform sampler2DShadow shadowCockpitMap;	// the cockpit's own shadows

// What changes from model to model (render/gpu/gpu_renderer.cpp, ModelParams)
layout(set = 3, binding = 1) uniform Model
{
	vec4 state;			// x: damage (0 to 1 along the frame's top), y: holes, z: boost, w: seconds
	vec4 options;		// x: 1 for the cockpit
	mat4 shadowCockpit;	// the world to the cockpit's shadow map
};

// The cockpit's shadows on itself: the cage, the steering wheel and the front wheels' arms
float SunlightCockpit( vec3 world, vec3 normal )
{
	vec3 towardsSun = dot(normal, sun.xyz) < 0.0 ? -normal : normal;
	vec3 at = InMap(shadowCockpit, world + towardsSun * 0.6 + sun.xyz * 0.6);
	if (at.z >= 1.0 || any(lessThan(at.xy, vec2(0.0))) || any(greaterThan(at.xy, vec2(1.0))))
		return 1.0;
	return SunIn(shadowCockpitMap, at);
}

const float PI = 3.14159265;
const int PLAIN = 0, PAINT = 1, CHROME = 2, BRUSHED = 3, CAST = 4, TYRE = 5, CARBON = 6, PADDING = 7,
		  DISPLAY = 8, EXHAUST = 9, FRAME = 10, RUBBER = 11, GLOW = 12, VISOR = 13, FOLIAGE = 14, LED = 15;

// The normal tilted by a bump height (in model units) that varies over the surface, without
// needing tangents: from how the position and the height change across the pixel
vec3 Bumped( vec3 n, vec3 position, float height )
{
	vec3 dpdx = dFdx(position), dpdy = dFdy(position);
	float dhdx = dFdx(height), dhdy = dFdy(height);
	vec3 r1 = cross(dpdy, n), r2 = cross(n, dpdx);
	float det = dot(dpdx, r1);
	if (abs(det) < 1e-12)
		return n;
	vec3 gradient = sign(det) * (dhdx * r1 + dhdy * r2);
	return normalize(abs(det) * n - gradient);
}

// Light from the sky and the ground arriving at a surface facing n (no shadows), before occlusion
vec3 AroundLight( vec3 n )
{
	float upward = dot(n, up.xyz) * 0.5 + 0.5;
	vec3 sky = mix(haze.rgb, zenith.rgb, 0.35) * 0.78 + vec3(0.06);
	vec3 ground = vec3(0.40, 0.40, 0.30);
	return mix(ground, sky, upward);
}

// What a reflection shows in direction r, blurred by roughness: the sky above the horizon, the
// sunlit ground below it
vec3 Reflected( vec3 r, float rough )
{
	float height = dot(r, up.xyz);
	vec3 sky = SkyColour(normalize(r + up.xyz * max(0.0, 0.02 - height)), rough * rough * 60000.0);
	vec3 ground = vec3(0.36, 0.37, 0.35) * (0.6 + 0.6 * sun.y);		// road, grass and bodywork, blurred together
	vec3 seen = mix(ground, sky, smoothstep(-0.04 - rough * 0.3, 0.02 + rough * 0.2, height));
	return mix(seen, AroundLight(r), clamp(rough * 1.2 - 0.15, 0.0, 1.0));
}

// The split-sum environment term, approximated (Karis, "Physically Based Shading on Mobile")
vec2 EnvironmentBRDF( float rough, float nDotV )
{
	const vec4 c0 = vec4(-1.0, -0.0275, -0.572, 0.022);
	const vec4 c1 = vec4(1.0, 0.0425, 1.04, -0.04);
	vec4 r = rough * c0 + c1;
	float a004 = min(r.x * r.x, exp2(-9.28 * nDotV)) * r.x + r.y;
	return vec2(-1.04, 1.04) * a004 + r.zw;
}

// The sun's highlight (GGX, Smith, Schlick)
vec3 SunSpecular( vec3 n, vec3 v, vec3 f0, float rough )
{
	vec3 h = normalize(sun.xyz + v);
	float nDotH = max(dot(n, h), 0.0), nDotL = max(dot(n, sun.xyz), 0.0), nDotV = max(dot(n, v), 1e-3);
	float a = max(rough * rough, 0.002), a2 = a * a;
	float d = a2 / (PI * pow(nDotH * nDotH * (a2 - 1.0) + 1.0, 2.0));
	float k = (rough + 1.0) * (rough + 1.0) / 8.0;
	float g = (nDotL / (nDotL * (1.0 - k) + k)) * (nDotV / (nDotV * (1.0 - k) + k));
	vec3 f = f0 + (1.0 - f0) * pow(1.0 - max(dot(h, v), 0.0), 5.0);
	return d * g * f / max(4.0 * nDotV, 1e-3);		// times nDotL, which cancels the one in the denominator
}

// How far a polished tube's reflections are tilted up towards the open sky: an upright pipe in
// the cockpit otherwise mirrors only the road and the cockpit, and looks dull in shade
float reflectLift = 0.0;

// A surface lit: base colour, metalness, roughness, normal, occlusion; plus a clear coat on top
vec3 Shade( vec3 base, float metal, float rough, vec3 n, vec3 v, float ao, float coat, float sunlight )
{
	const float SUN = 2.05;		// the sun's strength: a white surface facing it gets about the classic 0.6
	float nDotV = max(dot(n, v), 1e-3), nDotL = max(dot(n, sun.xyz), 0.0);
	vec3 f0 = mix(vec3(0.04), base, metal);
	vec3 diffuse = base * (1.0 - metal);
	vec3 r = normalize(reflect(-v, n) + up.xyz * reflectLift);
	vec2 ab = EnvironmentBRDF(rough, nDotV);
	float specularAo = clamp(pow(nDotV + ao, exp2(-16.0 * rough - 1.0)) - 1.0 + ao, 0.0, 1.0);

	vec3 colour = diffuse * (AroundLight(n) * ao + SUN_COLOUR * SUN / PI * nDotL * sunlight);
	colour += Reflected(r, rough) * (f0 * ab.x + ab.y) * specularAo;
	colour += SunSpecular(n, v, f0, rough) * SUN_COLOUR * SUN * nDotL * sunlight;
	if (coat > 0.0)
	{
		vec2 abCoat = EnvironmentBRDF(0.03, nDotV);
		float fCoat = 0.04 * abCoat.x + abCoat.y;
		colour = colour * (1.0 - fCoat * coat) + coat * (Reflected(r, 0.03) * fCoat * specularAo
					+ SunSpecular(n, v, vec3(0.04), 0.06) * SUN_COLOUR * SUN * nDotL * sunlight);
	}
	return colour;
}

// Chrome turning straw, gold, bronze-brown, purple and blue with heat (0 cool, 1 hottest), as
// exhaust headers do
vec3 HeatTint( float heat )
{
	vec3 c = mix(vec3(1.0), vec3(1.0, 0.88, 0.6), smoothstep(0.1, 0.25, heat));		// straw
	c = mix(c, vec3(0.95, 0.68, 0.36), smoothstep(0.22, 0.38, heat));					// gold
	c = mix(c, vec3(0.8, 0.55, 0.36), smoothstep(0.35, 0.5, heat));					// bronze-brown
	c = mix(c, vec3(0.7, 0.5, 0.8), smoothstep(0.5, 0.64, heat));						// purple
	c = mix(c, vec3(0.45, 0.6, 1.0), smoothstep(0.62, 0.8, heat));					// blue
	return c;
}

void main()
{
	int pattern = int(inMaterial.z + 0.5);
	vec3 base = inColour;
	float metal = inMaterial.x, rough = inMaterial.y, ao = inExtra.x, coat = 0.0;
	vec2 uv = inExtra.yz;
	vec3 local = inLocal;
	float footprint = length(fwidth(local));
	vec3 n = normalize(inNormal);
	vec3 v = normalize(camera.xyz - inWorld);
	if (dot(n, v) < 0.0)
		n = -n;		// seen from its other side (the builder doesn't always know which way is out)
	float height = 0.0;	// bump, in model units

	if (pattern == GLOW)
	{
		outColour = vec4(base, 1.0);
		return;
	}
	if (pattern == LED)
	{
		// The damage lights (render/gpu/cockpit_model.cpp, BuildDamageLights). The crack's row fills
		// green, amber, then red as the crack grows, and flashes when it's nearly across; the holes'
		// row has a red light for each hole.
		float which = inExtra.w;
		bool on;
		vec3 light;
		if (which < 1.5)
		{
			float i = floor(which * 14.0 + 0.5);
			on = state.x > 0.0 && state.x * 15.0 > i;
			light = i < 8.0 ? vec3(0.25, 1.0, 0.3) : i < 12.0 ? vec3(1.0, 0.62, 0.08) : vec3(1.0, 0.12, 0.08);
			if (state.x >= 0.8 && fract(state.w * 3.0) < 0.5)
				on = false;
		}
		else
		{
			on = state.y > which - 2.0 + 0.5;
			light = vec3(1.0, 0.1, 0.06);
		}
		// lit: its colour at the centre, darker towards the rim; unlit: a dark lens tinted by its colour.
		// (abs: the domes' normals may face either way)
		float centre = abs(dot(normalize(inNormal), v));
		vec3 lens = on ? light * 0.6 * mix(0.2, 1.0, smoothstep(0.25, 0.95, centre)) : light * 0.06 + vec3(0.025) * centre;
		outColour = vec4(lens, 1.0);
		return;
	}
	if (pattern == PAINT || pattern == FRAME)
	{
		// Metallic flakes under a clear coat; slight orange peel in the coat
		float flakes = Detail(local, 2.2, footprint);
		base *= 0.9 + 0.2 * flakes;
		rough = clamp(rough + (flakes - 0.5) * 0.25, 0.05, 1.0);
		height = (Detail(local, 0.35, footprint) - 0.5) * 0.015;
		coat = 1.0;
	}
	if (pattern == FRAME)
	{
		// The cockpit's top bar, along u: chips and scuffs where the paint is worn, and the damage:
		// a crack along the bar's driver-facing side, and holes through it
		float along = uv.y / max(inExtra.w, 1e-3);
		float scuff = smoothstep(0.62, 0.78, Detail(local, 0.6, footprint) * 0.6 + Detail(local, 3.0, footprint) * 0.4);
		base = mix(base, vec3(0.55, 0.55, 0.57), scuff * 0.5);
		metal = mix(metal, 1.0, scuff * 0.5);
		float around = abs(fract(uv.x - 0.5 + 0.5) - 0.5);		// 0 on the side facing the driver
		if (along < state.x)
		{
			float wiggle = (Noise(vec3(along * 90.0, 0.0, 0.0)) - 0.5) * 0.12 + (Noise(vec3(along * 400.0, 3.0, 0.0)) - 0.5) * 0.04;
			float d = abs(around - 0.08 - wiggle);
			float crack = 1.0 - smoothstep(0.004, 0.012, d);
			float edge = (1.0 - smoothstep(0.012, 0.04, d)) * (1.0 - crack);
			base = mix(base, vec3(0.6, 0.6, 0.62), edge * 0.8);		// paint flaked off round it
			metal = mix(metal, 1.0, edge * 0.8);
			coat *= 1.0 - edge;
			base = mix(base, vec3(0.02), crack);
			height -= crack * 0.3;
		}
		for (int i = 0; i < 10; i++)
		{
			if (float(i) >= state.y)
				break;
			float centre = (47.0 + 24.0 * float(9 - i) + 6.0 - 41.0) / 238.0;		// as the classic holes (Car.cpp)
			vec2 q = vec2((along - centre) * inExtra.w * 10.0, around * 14.0);
			float angle = atan(q.y, q.x);
			float r = length(q) * (1.0 + 0.25 * (Noise(vec3(angle * 2.5, float(i) * 7.0, 0.0)) - 0.5));
			float hole = 1.0 - smoothstep(1.0, 1.25, r);
			float rim = (1.0 - smoothstep(1.25, 2.1, r)) * (1.0 - hole);
			base = mix(base, vec3(0.62), rim * 0.9);
			metal = mix(metal, 1.0, rim);
			coat *= 1.0 - rim;
			height += rim * 0.15;
			base = mix(base, vec3(0.0), hole);
			ao *= 1.0 - hole;
		}
	}
	else if (pattern == CHROME)
	{
		ao = mix(ao, 1.0, 0.5);
		reflectLift = 0.2;
		rough = clamp(rough + (Detail(local, 1.5, footprint) - 0.5) * 0.04, 0.02, 1.0);
	}
	else if (pattern == EXHAUST)
	{
		// hottest at the engine, cooling along the pipe; uneven, in streaks round it
		// by distance back from the outlet: straw at the tip, through gold and bronze-brown to purple
		// and blue a pipe's width or two down, as real headers colour
		float fromOutlet = max(inExtra.w - uv.y, 0.0) * 10.0;
		float heat = clamp(0.1 + fromOutlet / 9.0, 0.0, 1.0);
		heat *= 0.85 + 0.3 * Detail(vec3(uv.x * 6.0, uv.y * 0.8, 0.0), 1.0, 0.0) + 0.1 * (Detail(local, 0.4, footprint) - 0.5);
		base *= HeatTint(heat);
		rough = mix(rough, 0.22, heat * 0.5);
		ao = mix(ao, 1.0, 0.8);		// polished: the baked shading between the pipes is too heavy for its reflections
		reflectLift = 0.45;
		base = mix(base, vec3(1.0, 0.35, 0.08), state.z * heat * heat * 0.6);	// glowing on boost
	}
	else if (pattern == BRUSHED)
	{
		float streaks = Detail(vec3(uv.x * 2.0, uv.y * 400.0, 0.0), 1.0, length(fwidth(uv.y * 400.0)));
		base *= 0.92 + 0.12 * streaks;
		rough = clamp(rough + (streaks - 0.5) * 0.15, 0.05, 1.0);
	}
	else if (pattern == CAST)
	{
		float speckle = Detail(local, 1.6, footprint) * 0.6 + Detail(local, 5.0, footprint) * 0.4;
		base *= 0.8 + 0.4 * speckle;
		rough = clamp(rough + (speckle - 0.5) * 0.3, 0.2, 1.0);
		height = (speckle - 0.5) * 0.08;
	}
	else if (pattern == TYRE)
	{
		// v across: sidewall, shoulder, tread, shoulder, sidewall; u round
		float across = abs(uv.y - 0.5) * 2.0;		// 0 in the middle of the tread
		float tread = 1.0 - smoothstep(0.55, 0.62, across);
		float blocks = fract(uv.x * 48.0 + across * 0.9);
		float groove = tread * max(1.0 - smoothstep(0.08, 0.14, abs(blocks - 0.5) * 2.0 - 0.72),
								   1.0 - smoothstep(0.02, 0.06, abs(across - 0.3)));
		height = -groove * 0.6;
		// the sidewall: fine ribs and a band of raised lettering
		float wall = smoothstep(0.62, 0.7, across);
		float band = wall * (1.0 - smoothstep(0.02, 0.04, abs(across - 0.8)));
		float letters = band * step(0.5, Noise(vec3(uv.x * 90.0, 1.0, 0.0))) * step(0.35, fract(uv.x * 180.0));
		height += wall * sin(across * 140.0) * 0.03 + letters * 0.15;
		base = mix(base, vec3(0.16), letters * 0.6);
		// worn and dusty on the tread
		float dust = Detail(local, 0.4, footprint);
		base = mix(base, vec3(0.20, 0.18, 0.16), tread * (1.0 - groove) * (0.3 + 0.3 * dust));
		rough = mix(0.88, 0.7, tread * (1.0 - groove));
	}
	else if (pattern == CARBON)
	{
		// A 2 by 2 twill of flat tows under a thick clear coat, as real carbon fibre is. The weave
		// shows because each tow's fibres run one way, and a tow brightens or darkens with how its
		// fibres lie to the light and the eye, so the checks change as the view moves. (Raised
		// tows looked like treadplate.)
		const float WEAVE = 36.0;
		vec2 w = uv * WEAVE;
		vec2 cell = floor(w);
		bool across = mod(cell.x + cell.y, 4.0) < 2.0;
		vec2 f = fract(w);
		float side = across ? f.y : f.x;				// across the tow
		// the directions of u and v on the surface, in the world
		vec3 dpx = dFdx(inWorld), dpy = dFdy(inWorld);
		vec2 dux = dFdx(uv), duy = dFdy(uv);
		float det = dux.x * duy.y - dux.y * duy.x;
		vec3 alongU = dpx * duy.y - dpy * dux.y, alongV = dpy * dux.x - dpx * duy.x;
		vec3 fibre = across ? alongU : alongV;
		fibre = abs(det) > 1e-14 && dot(fibre, fibre) > 1e-20 ? normalize(fibre - n * dot(fibre, n)) : vec3(0.0);
		// how the tow scatters: fibres across the eye look light, fibres along it dark, and the
		// sun gives a streak across the fibres where it would be mirrored
		vec3 flat_v = v - n * dot(v, n);
		float facing = dot(flat_v, flat_v) > 1e-6 ? abs(dot(fibre, normalize(flat_v))) : 0.5;
		vec3 h = normalize(sun.xyz + v);
		float streak = pow(sqrt(max(0.0, 1.0 - dot(fibre, h) * dot(fibre, h))), 40.0) * max(dot(n, sun.xyz), 0.0);
		float tone = mix(1.45, 0.6, facing) + streak * 1.5;
		tone *= 0.88 + 0.12 * sin(side * PI);								// rounded a little across the tow
		tone *= mix(0.55, 1.0, smoothstep(0.0, 0.06, side) * smoothstep(1.0, 0.94, side));	// the gaps between tows
		// fade to the average where the weave is finer than a pixel
		float fade = clamp(1.5 - 2.0 * WEAVE * length(fwidth(uv)), 0.0, 1.0);
		base *= mix(1.0, tone, fade);
		rough = 0.35;
		coat = 1.0;
	}
	else if (pattern == PADDING)
	{
		float grain = Detail(local, 3.0, footprint) * 0.5 + Detail(local, 0.8, footprint) * 0.5;
		height = (grain - 0.5) * 0.05;
		base *= 0.9 + 0.2 * grain;
	}
	else if (pattern == RUBBER)
	{
		float grain = Detail(local, 4.0, footprint);
		height = (grain - 0.5) * 0.03;
		base *= 0.9 + 0.2 * grain;
	}
	else if (pattern == DISPLAY)
	{
		// The instruments, lit from behind, under glass
		vec4 shown = texture(instruments, uv);
		// (the glass's reflections, the sun's included, kept faint so they never hide the readings)
		vec3 glass = min(Shade(vec3(0.0), 0.0, 0.05, n, v, ao, 0.0, 1.0), vec3(0.18));
		outColour = vec4(Hazed(shown.rgb + base * 0.15 + glass, inWorld), 1.0);
		return;
	}
	else if (pattern == VISOR)
	{
		coat = 0.0;
	}
	else if (pattern == FOLIAGE)
	{
		// Leaves: clumps catching the light, with gaps of shade between them, and the odd lighter
		// or darker spray. (World units: a tree is 1000 to 2500 tall.)
		vec3 q = local + vec3(inExtra.w * 517.0);
		float clumps = Detail(q, 1.0 / 140.0, footprint) * 0.55 + Detail(q, 1.0 / 45.0, footprint) * 0.3
					 + Detail(q, 1.0 / 14.0, footprint) * 0.15;
		base *= 0.55 + 0.9 * clumps;
		height = (clumps - 0.5) * 60.0;
	}

	n = Bumped(n, inWorld, height);
	float sunlight = dot(n, sun.xyz) <= 0.0 ? 0.0
				   : options.x > 0.5 ? min(SunlightFar(inWorld, normalize(inNormal)), SunlightCockpit(inWorld, normalize(inNormal)))
				   : Sunlight(inWorld, normalize(inNormal));
	vec3 colour = Shade(base, metal, rough, n, v, ao, coat, sunlight);

	// A soft shoulder instead of clipping bright highlights
	vec3 over = max(colour - 0.85, 0.0);
	colour = min(colour, 0.85) + over / (1.0 + over / 0.25);
	outColour = vec4(Hazed(colour, inWorld), 1.0);
}
