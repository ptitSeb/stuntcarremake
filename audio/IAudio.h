#ifndef _IAUDIO_H_
#define _IAUDIO_H_

// What plays the game's sounds. The game drives 14 samples through DirectSound-style calls on
// IDirectSoundBuffer8 objects. On every system but Windows those objects (dx_linux) pass each call
// on to the IAudio in use, so the game code is the same whatever plays them.

#include <wchar.h>

// The game's samples, in the order of GetWAVRes (wavefunctions.cpp)
enum SoundId
{
	SOUND_NONE = -1,
	SOUND_ENGINE_1,		// TICKOVER: the engine, slowest of 8 pitches
	SOUND_ENGINE_2, SOUND_ENGINE_3, SOUND_ENGINE_4, SOUND_ENGINE_5, SOUND_ENGINE_6, SOUND_ENGINE_7, SOUND_ENGINE_8,
	SOUND_GROUNDED,		// the car lands
	SOUND_SMASH,		// damage
	SOUND_CREAK,		// a smaller knock
	SOUND_OFFROAD,		// wheels off the track
	SOUND_WRECK,		// the car is wrecked
	SOUND_HITCAR,		// the cars touch
	SOUND_COUNT
};

// Calls that return a bool return false when that sound can't be played (not loaded, or no sound
// device). The IDirectSoundBuffer8 call then fails
struct IAudio
{
	virtual bool Create( void ) = 0;
	virtual void Destroy( void ) = 0;

	virtual void Load( SoundId id, const void *pcm, long bytes ) = 0;	// 8-bit unsigned mono, 11025 Hz
	virtual void Unload( SoundId id ) = 0;
	virtual bool Play( SoundId id, bool looping ) = 0;
	virtual bool Stop( SoundId id ) = 0;
	virtual bool SetFrequency( SoundId id, long hz ) = 0;
	virtual bool SetVolume( SoundId id, long millibels ) = 0;	// DirectSound units: 0 is full, -10000 silent
	virtual bool SetPan( SoundId id, long pan ) = 0;			// DirectSound units: -10000 left to 10000 right
	virtual bool SetPosition( SoundId id, long position ) = 0;
	virtual bool GetPosition( SoundId id, long *position ) = 0;

	virtual ~IAudio() {}
};

// The game's own samples, played with OpenAL
IAudio *CreateClassicAudio( void );

// New sounds, made while playing (not on the web). They share the classic audio's OpenAL device, so
// Create fails unless that is open
IAudio *CreateHiresAudio( void );

// The audio the game plays through. Set the classic one before the first sound is loaded, as the
// others don't keep the samples
IAudio *GameAudio( void );
void SetGameAudio( IAudio *audio );

// The sample with this resource name (L"TICKOVER", L"SMASH"...), or SOUND_NONE
SoundId SoundIdFromName( const wchar_t *name );

#endif	/* _IAUDIO_H_ */
