#ifndef _PLATFORM_FRAME_STATS_H_
#define _PLATFORM_FRAME_STATS_H_

// What F5 shows: pictures shown and game ticks run per second, on the real clock, and the screen the
// window is on. Nothing here affects the game.

void FrameStatsPicture();		// a picture has just been shown
void FrameStatsTick();			// a game tick has just finished

// Two lines of text, updated once a second. The second is empty with SDL 1.2
const wchar_t *FrameStatsRates();
const wchar_t *FrameStatsDisplay();

#endif
