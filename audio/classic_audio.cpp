// The game's own samples through OpenAL (sound_openal.cpp)

#include "dx_linux.h"
#include "audio/IAudio.h"

namespace {

struct ClassicAudio : public IAudio
{
	sound_buffer_t *buffers[SOUND_COUNT];
	sound_source_t *sources[SOUND_COUNT];

	ClassicAudio()
	{
		for (int i = 0; i < SOUND_COUNT; i++)
		{
			buffers[i] = NULL;
			sources[i] = NULL;
		}
	}

	static bool Valid( SoundId id ) { return id > SOUND_NONE && id < SOUND_COUNT; }
	sound_source_t *Source( SoundId id ) { return Valid( id ) ? sources[id] : NULL; }

	bool Create( void ) { return sound_init(); }
	void Destroy( void ) { sound_destroy(); }

	void Load( SoundId id, const void *pcm, long bytes )
	{
		if (!Valid( id ))
			return;
		Unload( id );
		buffers[id] = sound_load( const_cast<void *>(pcm), static_cast<int>(bytes), 8, 0, 1, 11025 );
		sources[id] = sound_source( buffers[id] );
	}

	void Unload( SoundId id )
	{
		if (!Valid( id ))
			return;
		if (sources[id])
			sound_release_source( sources[id] );
		sources[id] = NULL;
		if (buffers[id])
			sound_release_buffer( buffers[id] );
		buffers[id] = NULL;
	}

	bool Play( SoundId id, bool looping )
	{
		sound_source_t *source = Source( id );
		if (!source)
			return false;
		if (looping)
			sound_play_looping( source );
		else
			sound_play( source );
		return true;
	}

	bool Stop( SoundId id )
	{
		sound_source_t *source = Source( id );
		if (!source)
			return false;
		sound_stop( source );
		return true;
	}

	bool SetFrequency( SoundId id, long hz )
	{
		sound_source_t *source = Source( id );
		if (!source)
			return false;
		sound_set_frequency( source, hz );
		return true;
	}

	bool SetVolume( SoundId id, long millibels )
	{
		sound_source_t *source = Source( id );
		if (!source)
			return false;
		sound_volume( source, millibels );
		return true;
	}

	bool SetPan( SoundId id, long pan )
	{
		sound_source_t *source = Source( id );
		if (!source)
			return false;
#warning TODO: conversion lPan to OpenAL panning
		sound_pan( source, pan );
		return true;
	}

	bool SetPosition( SoundId id, long position )
	{
		sound_source_t *source = Source( id );
		if (!source)
			return false;
		sound_set_position( source, position );
		return true;
	}

	bool GetPosition( SoundId id, long *position )
	{
		sound_source_t *source = Source( id );
		if (!source)
			return false;
		*position = sound_get_position( source );
		return true;
	}
};

}

IAudio *CreateClassicAudio( void )
{
	return new ClassicAudio();
}
