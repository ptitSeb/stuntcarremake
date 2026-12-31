// A V8's sound, made as it plays: eight cylinders firing in a cross-plane crank's order, each
// firing a pulse of exhaust into its bank's pipe; the pipes ring, a silencer softens them, and
// noise from the combustion rides on each pulse. The two banks' uneven pulses give the burble.
// No recordings: everything is made here.

#ifndef _ENGINE_SYNTH_H_
#define _ENGINE_SYNTH_H_

#include <stdint.h>

class EngineSynth
{
public:
	explicit EngineSynth( float sampleRate, uint32_t seed = 1 );

	// What the engine is doing: revs per minute, and the throttle from 0 (closed) to 1. They move
	// smoothly towards these, so they can be set as often or as rarely as wanted.
	void Set( float rpm, float throttle );

	// The next count samples, from about -1 to 1, added to out
	void Render( float *out, int count, float gain = 1.0f );

private:
	float rate;
	float rpm, targetRpm, throttle, targetThrottle;
	double crank;				// the crank's angle through the four-stroke cycle, 0 to 1 (720 degrees)
	int nextFiring;				// which of the eight firings comes next
	uint32_t random;

	struct Pulse { float age, strength; int bank; };
	Pulse pulses[8];
	int pulseCount;

	// each bank's pipe: a delay line whose echo makes it ring
	enum { PIPE_MAX = 4096 };
	float pipe[2][PIPE_MAX];
	int pipeAt;
	float pipeLowpass[2];

	// the silencer and the body: simple filters
	float lp1, lp2, bodyA, bodyB, hp, noiseLp, noiseBp1, noiseBp2;
	float svLow, svBand;		// the high-pass that follows the revs

	float Noise( void );
};

#endif
