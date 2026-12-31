#include "dxstdafx.h"

#include <wchar.h>

#include "platform/frame_stats.h"
#include "platform/timing.h"
#include "platform/window.h"

static Uint32 periodStart = 0;
static int pictures = 0, ticks = 0;

// Ticks are counted over the last five seconds. Smooth drawing runs them in twos and threes
// between pictures, so a one-second count is often one tick out (49 or 51) on a steady 50 Hz.
const int TICK_SECONDS = 5;
static int tickCounts[TICK_SECONDS];
static Uint32 tickTimes[TICK_SECONDS];
static int tickSlot = 0;
static wchar_t ratesText[100] = L"Measuring...";
static wchar_t displayText[200] = L"";

static void UpdateDisplayText()
{
#ifdef USE_SDL2
	const char *name = PlatformDisplayName();
	wchar_t wideName[100];
	size_t i = 0;
	for (; name && name[i] && i + 1 < sizeof(wideName)/sizeof(wideName[0]); i++)
		wideName[i] = (name[i] > 0) ? name[i] : L'?';	// plain ASCII only
	wideName[i] = 0;
	int hz = static_cast<int>(1000.0 / PlatformRefreshPeriod() + 0.5);
	swprintf( displayText, sizeof(displayText)/sizeof(displayText[0]), L"%ls: %d Hz, vsync %ls",
		i ? wideName : L"Display", hz, PlatformGetSwapInterval() ? L"on" : L"off" );
#endif
}

// Recount once a second; called for each picture and each tick
static void Update()
{
	Uint32 now = PlatformTicks();
	if (periodStart == 0)
	{
		periodStart = now;
		pictures = ticks = 0;
		UpdateDisplayText();
		return;
	}
	Uint32 elapsed = now - periodStart;
	if (elapsed < 1000)
		return;
	tickCounts[tickSlot] = ticks;
	tickTimes[tickSlot] = elapsed;
	tickSlot = (tickSlot + 1) % TICK_SECONDS;
	int tickSum = 0;
	Uint32 timeSum = 0;
	for (int i = 0; i < TICK_SECONDS; i++)
		tickSum += tickCounts[i], timeSum += tickTimes[i];
	swprintf( ratesText, sizeof(ratesText)/sizeof(ratesText[0]), L"%.1f pictures/s, %.1f ticks/s",
		pictures * 1000.0 / elapsed, tickSum * 1000.0 / timeSum );
	UpdateDisplayText();
	periodStart = now;
	pictures = ticks = 0;
}

void FrameStatsPicture()
{
	++pictures;
	Update();
}

void FrameStatsTick()
{
	++ticks;
	Update();
}

const wchar_t *FrameStatsRates()
{
	return ratesText;
}

const wchar_t *FrameStatsDisplay()
{
	return displayText;
}
