#include <wchar.h>

#include "audio/IAudio.h"

static IAudio *current = NULL;

IAudio *GameAudio( void )
{
	return current;
}

void SetGameAudio( IAudio *audio )
{
	current = audio;
}

SoundId SoundIdFromName( const wchar_t *name )
{
	static const wchar_t *names[SOUND_COUNT] = { L"TICKOVER", L"ENGINEPITCH2", L"ENGINEPITCH3", L"ENGINEPITCH4", L"ENGINEPITCH5",
		L"ENGINEPITCH6", L"ENGINEPITCH7", L"ENGINEPITCH8", L"GROUNDED", L"SMASH", L"CREAK", L"OFFROAD", L"WRECK", L"HITCAR" };

	for (int i = 0; i < SOUND_COUNT; i++)
		if (!wcscasecmp( names[i], name ))
			return static_cast<SoundId>(i);
	return SOUND_NONE;
}
