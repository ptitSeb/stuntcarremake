#include "dxstdafx.h"

#include "platform/timing.h"

Uint32 PlatformTicks()
{
	return static_cast<Uint32>(SDL_GetTicks());	// 64-bit in SDL 3; wraps as SDL 2's did
}

void PlatformDelay( Uint32 ms )
{
	SDL_Delay( ms );
}

void TickPacer::Start()
{
	next = PlatformTicks();
}

void TickPacer::Wait()
{
	next += 1000/50;
	int32_t timetowait = static_cast<int32_t>(next - PlatformTicks());
	if (timetowait > 0)
		SDL_Delay(timetowait);
	else if (timetowait < -100)
		next = PlatformTicks();	// long stall: carry on from now, don't race to catch up
}
