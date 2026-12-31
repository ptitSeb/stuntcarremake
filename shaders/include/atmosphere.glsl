// The sky's colours and the haze over distant things, shared by the fragment shaders, so that far
// ground fades into exactly the sky behind it. render/gpu/gpu_renderer.cpp fills this in once a picture.

// SDL GPU: a fragment shader's uniform buffers are in set 3
layout(set = 3, binding = 0) uniform Atmosphere
{
	mat4 clipToDirection;		// sky.frag: a point on the screen to a direction in the world
	vec4 camera;				// where the camera is
	vec4 up;					// which way is up
	vec4 sun;					// towards the sun
	vec4 haze;					// rgb: the haze at the horizon; a: how far until things fade
	vec4 zenith;				// rgb: the sky straight up; a: time in seconds, for the clouds
	mat4 shadowNear;			// the world to the near shadow map (include/lighting.glsl)
	mat4 shadowFar;				// and to the far one
	vec4 light;					// x: light from all round; y: sunlight
};

const vec3 SUN_COLOUR = vec3(1.0, 0.9, 0.72);

// The sky at the horizon in a direction: the haze, brighter and warmer towards the sun
vec3 HorizonColour( vec3 direction )
{
	vec3 across = normalize(direction - up.xyz * dot(direction, up.xyz) + vec3(1e-5));
	vec3 sunAcross = normalize(sun.xyz - up.xyz * dot(sun.xyz, up.xyz));
	float towards = max(dot(across, sunAcross), 0.0);
	return haze.rgb + SUN_COLOUR * 0.16 * pow(towards, 6.0);
}

// Fade something at world position world into the haze, more the further away it is
vec3 Hazed( vec3 colour, vec3 world )
{
	vec3 offset = world - camera.xyz;
	float distance = length(offset) / haze.a;
	float amount = 1.0 - exp(-distance * distance);
	return mix(colour, HorizonColour(offset / max(length(offset), 1e-3)), amount);
}
