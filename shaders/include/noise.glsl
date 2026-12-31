// Value noise, shared by the fragment shaders (#include "include/noise.glsl")
// Value noise: smooth random values, about one change per unit
float Hash( vec3 p )
{
	p = fract(p * vec3(0.3183099, 0.3678794, 0.2357023) + vec3(0.1, 0.27, 0.43));	// a different scale per axis, so the noise has no mirror symmetry
	p *= 17.0;
	return fract(p.x * p.y * p.z * (p.x + p.y + p.z));
}

float Noise( vec3 p )
{
	vec3 i = floor(p), f = fract(p);
	vec3 u = f * f * (3.0 - 2.0 * f);
	return mix(mix(mix(Hash(i), Hash(i + vec3(1, 0, 0)), u.x), mix(Hash(i + vec3(0, 1, 0)), Hash(i + vec3(1, 1, 0)), u.x), u.y),
			   mix(mix(Hash(i + vec3(0, 0, 1)), Hash(i + vec3(1, 0, 1)), u.x), mix(Hash(i + vec3(0, 1, 1)), Hash(i + vec3(1, 1, 1)), u.x), u.y), u.z);
}

// Noise at a frequency (changes per world unit), faded to its average (0.5) where it would be
// finer than the pixels can show: footprint is how much of the world one pixel covers.
// Without this, fine detail far away shimmers as the camera moves.
float Detail( vec3 p, float frequency, float footprint )
{
	float keep = clamp(1.5 - 2.0 * frequency * footprint, 0.0, 1.0);
	return mix(0.5, Noise(p * frequency), keep);
}
