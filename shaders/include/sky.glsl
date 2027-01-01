// The sky in a direction: deep blue overhead, hazy at the horizon, and clouds drifting on a layer
// high above the track. Used for the sky itself (sky.frag) and for reflections in the cars'
// paint and chrome (model.frag). Include noise.glsl and atmosphere.glsl first.

const float CLOUD_HEIGHT = 30000.0;			// above the camera (a track cube is 4096 units across)
const vec2 WIND = vec2(90.0, 35.0);			// units a second

// The height of a ridge on the horizon at an angle round it: noise round a circle, so it joins up
float Ridge( float angle, float seed, float frequency )
{
	vec3 p = vec3(cos(angle) * frequency, sin(angle) * frequency, seed);
	return Noise(p) * 0.5 + Noise(p * 2.03 + 11.0) * 0.26 + Noise(p * 4.1 + 23.0) * 0.15 + Noise(p * 8.3 + 37.0) * 0.09;
}

// Hills and mountains all round, far beyond the track, so far that they never come nearer: a
// range blue with distance, snow on its highest peaks, and green hills in front of it, both
// fading into the haze towards their feet. They reach below the horizon, to meet the far ground.
// blur: as for SkyColour (in reflections)
vec3 Mountains( vec3 direction, vec3 sky, float blur )
{
	float height = dot(direction, up.xyz);
	if (height > 0.22 || height < -0.12)
		return sky;
	vec3 across = direction - up.xyz * height;
	float angle = atan(across.z, across.x);
	float edge = max(fwidth(height), 0.0003) + blur * 0.004;
	vec3 sunAcross = normalize(sun.xyz - up.xyz * dot(sun.xyz, up.xyz));
	float towardsSun = dot(normalize(across + vec3(1e-6)), sunAcross);	// -1 away from the sun, 1 into it
	vec3 horizon = HorizonColour(direction);
	vec3 colour = sky;

	// The far range: rock lit from the side away from the sun, darker against it
	float r = Ridge(angle, 3.7, 2.4);
	float top = 0.008 + 0.19 * pow(r, 2.1);
	float cover = smoothstep(top + edge, top - edge, height);
	if (cover > 0.0)
	{
		float rock = Noise(vec3(angle * 90.0, height * 700.0, 5.0)) * 0.6 + Noise(vec3(angle * 260.0, height * 2000.0, 9.0)) * 0.4;
		vec3 c = vec3(0.40, 0.45, 0.55) * mix(1.15, 0.8, towardsSun * 0.5 + 0.5) * (0.85 + 0.3 * rock);
		float snowLine = 0.075 + 0.02 * (rock - 0.5);
		c = mix(c, vec3(0.93, 0.95, 0.98) * mix(1.05, 0.82, towardsSun * 0.5 + 0.5), smoothstep(snowLine - 0.004, snowLine + 0.004, height) * smoothstep(0.05, 0.09, top));
		c = mix(c, horizon, mix(0.72, 0.36, smoothstep(-0.01, 0.09, height)));
		colour = mix(colour, c, cover);
	}

	// Nearer hills: green, with darker woods and paler fields
	float h = Ridge(angle, 8.1, 5.0);
	float hillTop = -0.002 + 0.05 * pow(h, 1.5);
	float hills = smoothstep(hillTop + edge, hillTop - edge, height);
	if (hills > 0.0)
	{
		float fields = Noise(vec3(angle * 140.0, height * 900.0, 2.0)) * 0.7 + Noise(vec3(angle * 420.0, height * 2600.0, 3.0)) * 0.3;
		vec3 c = mix(vec3(0.22, 0.33, 0.17), vec3(0.47, 0.52, 0.30), smoothstep(0.35, 0.65, fields));
		c *= mix(1.1, 0.85, towardsSun * 0.5 + 0.5);
		c = mix(c, horizon, mix(0.66, 0.3, smoothstep(-0.01, 0.04, height)));
		colour = mix(colour, c, hills);
	}
	return colour;
}

// blur: at least this much of the cloud layer (units) is averaged into each point, for blurry
// reflections; 0 for the sky as it is
vec3 SkyColour( vec3 direction, float blur )
{
	float height = dot(direction, up.xyz);

	// Haze at the horizon, deepening to blue overhead
	vec3 colour = mix(HorizonColour(direction), zenith.rgb, pow(clamp(height, 0.0, 1.0), 0.5));

	// Clouds, where the direction meets the cloud layer, thinning and fading into the haze towards the horizon
	if (height > 0.0)
	{
		float distance = CLOUD_HEIGHT / height;
		vec2 at = (direction * distance).xz + WIND * zenith.a;
		vec3 q = vec3(at, 0.0);
		float footprint = max(length(fwidth(at)), blur * distance / CLOUD_HEIGHT);
		float shape = Detail(q, 1.0 / 14000.0, footprint) * 0.5 + Detail(q, 1.0 / 5000.0, footprint) * 0.28
					+ Detail(q, 1.0 / 1700.0, footprint) * 0.14 + Detail(q, 1.0 / 600.0, footprint) * 0.08;
		float cover = smoothstep(0.52, 0.72, shape);
		// lit from above: thicker parts are greyer underneath
		vec3 cloud = mix(vec3(1.0, 0.99, 0.97), vec3(0.72, 0.75, 0.82), smoothstep(0.6, 0.85, shape));
		float far = 1.0 - exp(-distance / 260000.0);
		cloud = mix(cloud, HorizonColour(direction), far);
		colour = mix(colour, cloud, cover * 0.92 * smoothstep(0.0, 0.08, height));
	}
	return Mountains(direction, colour, blur);
}

// The sun and its glow, added to the sky
vec3 SunGlow( vec3 direction )
{
	float toSun = max(dot(direction, sun.xyz), 0.0);
	return SUN_COLOUR * (0.25 * pow(toSun, 40.0) + 0.35 * pow(toSun, 400.0) + 1.5 * smoothstep(0.99955, 0.9998, toSun));
}
