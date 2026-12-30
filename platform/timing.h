#ifndef _PLATFORM_TIMING_H_
#define _PLATFORM_TIMING_H_

// Milliseconds since the program started
Uint32 PlatformTicks();

void PlatformDelay( Uint32 ms );

// Keeps the main loop at one pass per 50 Hz game tick. It waits for fixed
// deadlines rather than using the length of the last pass, which already
// includes its wait.
struct TickPacer
{
	Uint32 next;	// when the next pass is due

	void Start();	// the first pass is due now
	void Wait();	// wait for the next pass; after a long stall, carry on from now
};

#endif
