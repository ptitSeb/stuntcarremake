// Sunlight and shadows, for the fragment shaders of things in the world. Include atmosphere.glsl first.
//
// Two shadow maps, made from the sun each picture: a detailed one round the camera, for the cars'
// shadows, and a coarse one over the whole track. The detailed one fades into the coarse one near
// its edges, so there's no line where they meet.

// SDL GPU: a fragment shader's samplers are in set 2
layout(set = 2, binding = 0) uniform sampler2DShadow shadowNearMap;
layout(set = 2, binding = 1) uniform sampler2DShadow shadowFarMap;

// How much of the sun reaches a point in one shadow map: 0 in shadow, 1 in sunlight. Four samples,
// each one blended over four texels by the sampler, soften the edges.
float SunIn( sampler2DShadow map, vec3 at )
{
	vec2 texel = 1.0 / vec2(textureSize(map, 0));
	float sum = 0.0;
	sum += texture(map, vec3(at.xy + vec2(-0.5, -0.5) * texel, at.z));
	sum += texture(map, vec3(at.xy + vec2( 0.5, -0.5) * texel, at.z));
	sum += texture(map, vec3(at.xy + vec2(-0.5,  0.5) * texel, at.z));
	sum += texture(map, vec3(at.xy + vec2( 0.5,  0.5) * texel, at.z));
	return sum * 0.25;
}

// Where a point is in a shadow map: x and y from 0 to 1 across the map, z its distance from the sun
vec3 InMap( mat4 map, vec3 world )
{
	vec4 p = map * vec4(world, 1.0);
	return vec3(p.x * 0.5 + 0.5, 0.5 - p.y * 0.5, p.z);
}

float Sunlight( vec3 world, vec3 normal )
{
	// Moved off its own surface and towards the sun, by about two texels of each map, so a surface
	// doesn't shadow itself
	vec3 towardsSun = dot(normal, sun.xyz) < 0.0 ? -normal : normal;
	vec3 near = InMap(shadowNear, world + towardsSun * 10.0 + sun.xyz * 10.0);
	vec3 far = InMap(shadowFar, world + towardsSun * 60.0 + sun.xyz * 60.0);
	float sunFar = (far.z >= 1.0 || any(lessThan(far.xy, vec2(0.0))) || any(greaterThan(far.xy, vec2(1.0)))) ? 1.0 : SunIn(shadowFarMap, far);
	vec2 edge = min(near.xy, 1.0 - near.xy);
	float useNear = smoothstep(0.0, 0.08, min(edge.x, edge.y));
	if (useNear <= 0.0 || near.z >= 1.0)
		return sunFar;
	return mix(sunFar, SunIn(shadowNearMap, near), useNear);
}

// The same from the far map only: for the cockpit, which the player's own car would shadow in the near one
float SunlightFar( vec3 world, vec3 normal )
{
	vec3 towardsSun = dot(normal, sun.xyz) < 0.0 ? -normal : normal;
	vec3 far = InMap(shadowFar, world + towardsSun * 60.0 + sun.xyz * 60.0);
	return (far.z >= 1.0 || any(lessThan(far.xy, vec2(0.0))) || any(greaterThan(far.xy, vec2(1.0)))) ? 1.0 : SunIn(shadowFarMap, far);
}

// A surface's colour as lit: light from all round, and sunlight where the sun reaches.
// Faces are lit from either side: the track's faces don't all wind the same way.
vec3 Lit( vec3 colour, vec3 world, vec3 normal )
{
	normal = normalize(normal);
	float facing = abs(dot(normal, sun.xyz));
	return colour * (light.x + light.y * facing * Sunlight(world, normal));
}
