#include <math.h>
#include <string.h>
#include "audio/engine_synth.h"

namespace {

const float PI = 3.14159265f;

// The firing order of a cross-plane V8 (1-8-4-3-6-5-7-2), as the bank each firing goes into:
// 0 the left (odd cylinders), 1 the right. A firing every 90 degrees of the crank, but each
// bank's pipe gets them unevenly, which is the V8's burble.
const int FIRING_BANK[8] = { 0, 1, 1, 0, 1, 0, 0, 1 };
// small differences between the cylinders, as in a real engine: in strength, and in when each
// fires (in eighths of the cycle). Differences in timing colour the higher harmonics most, as heard.
const float CYLINDER_STRENGTH[8] = { 1.0f, 0.98f, 1.02f, 0.99f, 1.02f, 0.985f, 1.01f, 0.975f };
const float CYLINDER_TIMING[8] = { 0.0f, 0.05f, -0.04f, 0.03f, -0.06f, 0.02f, 0.045f, -0.035f };

// The pipes: their echo times (s) and how much comes back (negative: an open end inverts it)
const float PIPE_ECHO[2] = { 0.0068f, 0.0074f };
const float PIPE_FEEDBACK = -0.55f;

}

EngineSynth::EngineSynth( float sampleRate, uint32_t seed )
	: rate( sampleRate ), rpm( 900.0f ), targetRpm( 900.0f ), throttle( 0.0f ), targetThrottle( 0.0f ),
	  crank( 0.0 ), nextFiring( 0 ), random( seed ? seed : 1 ), pulseCount( 0 ), pipeAt( 0 ),
	  lp1( 0 ), lp2( 0 ), bodyA( 0 ), bodyB( 0 ), hp( 0 ), noiseLp( 0 ), noiseBp1( 0 ), noiseBp2( 0 ), svLow( 0 ), svBand( 0 )
{
	memset( pipe, 0, sizeof(pipe) );
	pipeLowpass[0] = pipeLowpass[1] = 0.0f;
}

void EngineSynth::Set( float r, float t )
{
	targetRpm = r < 300.0f ? 300.0f : r;
	targetThrottle = t < 0.0f ? 0.0f : (t > 1.0f ? 1.0f : t);
}

float EngineSynth::Noise( void )
{
	random = random * 1664525u + 1013904223u;
	return static_cast<float>( random >> 8 ) / 8388608.0f - 1.0f;
}

void EngineSynth::Render( float *out, int count, float gain )
{
	const float dt = 1.0f / rate;
	// smoothing: the revs within about 40 ms, the throttle within about 25 ms
	const float rpmEase = 1.0f - expf( -dt / 0.04f ), throttleEase = 1.0f - expf( -dt / 0.025f );
	int echo[2] = { static_cast<int>( PIPE_ECHO[0] * rate ), static_cast<int>( PIPE_ECHO[1] * rate ) };

	for (int i = 0; i < count; i++)
	{
		rpm += (targetRpm - rpm) * rpmEase;
		throttle += (targetThrottle - throttle) * throttleEase;

		// the crank turns; a cylinder fires every eighth of the cycle
		crank += rpm / 60.0f / 2.0f * dt;
		if (crank >= (nextFiring + 1 + CYLINDER_TIMING[(nextFiring + 1) & 7]) / 8.0)
		{
			float strength = CYLINDER_STRENGTH[nextFiring] * (0.25f + 0.75f * throttle) * (1.0f + 0.04f * Noise());
			if (pulseCount < 8)
			{
				Pulse p = { 0.0f, strength, FIRING_BANK[nextFiring] };
				pulses[pulseCount++] = p;
			}
			nextFiring = (nextFiring + 1) & 7;
			if (nextFiring == 0)
				crank -= 1.0;
		}

		// the pulses: a quick push of gas, dying away (shorter at higher revs)
		float into[2] = { 0.0f, 0.0f };
		float roar = 0.0f;
		float tau = 0.0016f * (1500.0f / (rpm + 500.0f)) + 0.0004f;
		for (int p = 0; p < pulseCount; )
		{
			float a = pulses[p].age / tau;
			float v = a * expf( 1.0f - a );
			into[pulses[p].bank] += v * pulses[p].strength;
			roar += v * pulses[p].strength;
			pulses[p].age += dt;
			if (pulses[p].age > tau * 12.0f)
				pulses[p] = pulses[--pulseCount];
			else
				p++;
		}

		// each bank's pipe rings
		float pipes = 0.0f;
		for (int b = 0; b < 2; b++)
		{
			int from = (pipeAt - echo[b] + PIPE_MAX) & (PIPE_MAX - 1);
			pipeLowpass[b] += (pipe[b][from] - pipeLowpass[b]) * 0.45f;
			float y = into[b] + PIPE_FEEDBACK * pipeLowpass[b];
			pipe[b][pipeAt] = y;
			pipes += y;
		}
		pipeAt = (pipeAt + 1) & (PIPE_MAX - 1);

		// combustion noise riding on the pulses: the rasp
		float n = Noise() * roar;
		noiseLp += (n - noiseLp) * 0.35f;
		float rasp = n - noiseLp;
		noiseBp1 += (rasp - noiseBp1) * 0.25f;

		// the silencer (two low-passes), a body resonance near 110 Hz, and no DC
		float x = pipes + noiseBp1 * (0.15f + 0.25f * throttle);
		float cut = 0.18f + 0.12f * throttle;
		lp1 += (x - lp1) * cut;
		lp2 += (lp1 - lp2) * cut;
		float w = 2.0f * PI * 110.0f * dt;
		bodyA += w * bodyB;
		bodyB += w * (lp2 - bodyA) - w * 0.35f * bodyB;
		// hiss from the tailpipe: the combustion noise the silencer lets through
		noiseBp2 += (rasp - noiseBp2) * 0.6f;
		float y = lp2 + 0.25f * bodyA + noiseBp2 * (0.14f + 0.28f * throttle);
		hp += (y - hp) * 0.002f;
		y -= hp;

		// less below the firing note than the burble would give on its own, as recorded V8s have:
		// a high-pass that follows the revs (a state-variable filter)
		float f = 2.0f * sinf( PI * 0.55f * rpm / 15.0f * dt );
		float high = y - svLow - 1.2f * svBand;
		svBand += f * high;
		svLow += f * svBand;
		y = high;

		// a little drive: louder pulses squash, as a real exhaust does
		y = tanhf( y * 1.6f ) * gain;
		out[i] += y;
	}
}
