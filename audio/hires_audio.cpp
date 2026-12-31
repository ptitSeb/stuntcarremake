// The hi-res audio (--audio=hires, or "Sounds" on the settings page): the game's sound calls, heard
// as sounds made while playing instead of the original samples (audio/sound_synth.h). The game makes
// the same calls as before; this reads them as events (a landing, a smash, the engine's pitch), and
// reads the rest from the game's state (the revs, the throttle, a skid). Nothing here changes the game.
//
// The sound is made on its own thread and streamed to OpenAL, a few milliseconds at a time. OpenAL's
// device must be open already (the classic audio's Create). It is closed by the classic audio too.

#include <math.h>
#include <stdlib.h>
#include <string.h>
#include <atomic>
#include <mutex>
#include <thread>
#include <chrono>
#include <AL/al.h>
#include <AL/alc.h>
#include <AL/alext.h>
#include "dxstdafx.h"
#include "3D_Engine.h"
#include "Opponent_Behaviour.h"
#include "audio/IAudio.h"
#include "audio/sound_synth.h"
#include "core/GameState.h"

namespace {

const int RATE = 44100;
const int BLOCK = 512;				// samples per streamed buffer (12 ms)
const int BUFFERS = 4;

// The game's rev counter (engineRevs, 0 to 4782 at most) as an engine's revs per minute
const float REVS_FULL = 4782.0f, RPM_IDLE = 850.0f, RPM_TOP = 6400.0f;
// how long the sound of running off the track, which the game repeats every tick, lasts after its
// last call, in ticks
const int HOLD_TICKS = 2;
// The scrape is called only when the car moves, every frame gap (6 ticks at normal speed), but the
// scene is set every tick, so it is held for a whole frame gap and one tick more
int ScrapeHoldTicks( void )
{
	float speed = CurrentGameState().race.speed;	// DEFAULT_FRAME_GAP (6) / the frame gap
	int gap = speed > 0.0f ? static_cast<int>( lroundf( 6.0f / speed ) ) : 6;
	return gap + 1;
}
// below this speed (of SPEED_FULL) the gravel under the wheels fades out, to nothing when the car stops
const float OFFROAD_STILL = 0.1f;
// sideways speed (player_x_speed) where a skid starts to be heard, and where it is loudest
const float SLIDE_START = 1800.0f, SLIDE_FULL = 7000.0f;
// The opponent's revs are worked out from its speed as the game does the player's on the road
// (UpdateEngineRevs). Each opponent's engine is tuned a little lower than the player's, so the two
// can be told apart when the cars run together: by this much, and a little less for each in turn
const float OPPONENT_TUNE = 0.80f, OPPONENT_TUNE_STEP = 0.01f;
// the speed bar's top
const float SPEED_FULL = 160.0f;

bool IsEngine( SoundId id ) { return id >= SOUND_ENGINE_1 && id <= SOUND_ENGINE_8; }

float VolumeToStrength( long millibels )
{
	return powf( 10.0f, static_cast<float>(millibels) / 2000.0f );
}

struct HiresAudio : public IAudio
{
	SoundSynth synth;
	std::mutex lock;				// guards scene and the triggers between the game and the sound thread
	SoundScene scene;
	struct Trigger { SoundEffect effect; float strength; };
	Trigger triggers[16];
	int triggerCount;

	// on the game's side only
	long volume[SOUND_COUNT];
	int scrapeFrames, offRoadFrames;
	float scrapeSide;				// the edge being scraped: -1 left, 1 right, 0 neither (the car scraping on its body)
	bool engineOn;

	ALuint source, buffers[BUFFERS];
	bool streaming;
	std::atomic<bool> running;
	std::thread thread;

	HiresAudio() : synth( static_cast<float>(RATE) ), triggerCount( 0 ), scrapeFrames( 0 ), offRoadFrames( 0 ), scrapeSide( 0 ),
		engineOn( false ), source( 0 ), streaming( false ), running( false )
	{
		memset( &scene, 0, sizeof(scene) );
		scene.rpm = RPM_IDLE;
		for (int i = 0; i < SOUND_COUNT; i++)
			volume[i] = 0;
	}

	bool Create( void )
	{
		if (!alcGetCurrentContext())
			return false;
		alGetError();
		alGenSources( 1, &source );
		alGenBuffers( BUFFERS, buffers );
		alSourcei( source, AL_SOURCE_RELATIVE, AL_TRUE );
		alSourcef( source, AL_GAIN, 0.596f );	// and the listener is at half (sound_init)
		PlayStraightThrough();
		short silence[BLOCK * 2] = { 0 };
		for (int i = 0; i < BUFFERS; i++)
			alBufferData( buffers[i], AL_FORMAT_STEREO16, silence, sizeof(silence), RATE );
		alSourceQueueBuffers( source, BUFFERS, buffers );
		alSourcePlay( source );
		streaming = true;
		if (alGetError() != AL_NO_ERROR)
			return false;
		running = true;
		thread = std::thread( &HiresAudio::Stream, this );
		return true;
	}

	// Each side to its own speaker, without OpenAL placing them round the listener. (With a mono
	// device, or anything else without a left and right, it mixes them as it sees fit.)
	void PlayStraightThrough( void )
	{
#ifdef AL_REMIX_UNMATCHED_SOFT		// not in older versions of OpenAL Soft
		if (alIsExtensionPresent( "AL_SOFT_direct_channels_remix" ))
			alSourcei( source, AL_DIRECT_CHANNELS_SOFT, AL_REMIX_UNMATCHED_SOFT );
#endif
	}

	void Destroy( void )
	{
		if (running)
		{
			running = false;
			thread.join();
		}
		if (streaming)
		{
			alSourceStop( source );
			alDeleteSources( 1, &source );
			alDeleteBuffers( BUFFERS, buffers );
			streaming = false;
		}
	}

	// The sound thread: keeps OpenAL's queue full
	void Stream( void )
	{
		float block[BLOCK * 2];
		short pcm[BLOCK * 2];
		while (running)
		{
			ALint done = 0;
			alGetSourcei( source, AL_BUFFERS_PROCESSED, &done );
			while (done-- > 0)
			{
				ALuint b;
				alSourceUnqueueBuffers( source, 1, &b );
				{
					std::lock_guard<std::mutex> hold( lock );
					synth.SetScene( scene );
					for (int i = 0; i < triggerCount; i++)
						synth.Trigger( triggers[i].effect, triggers[i].strength );
					triggerCount = 0;
				}
				synth.Render( block, BLOCK );
				for (int i = 0; i < BLOCK * 2; i++)
					pcm[i] = static_cast<short>( block[i] * 32000.0f );
				alBufferData( b, AL_FORMAT_STEREO16, pcm, sizeof(pcm), RATE );
				alSourceQueueBuffers( source, 1, &b );
			}
			ALint state;
			alGetSourcei( source, AL_SOURCE_STATE, &state );
			if (state != AL_PLAYING)
				alSourcePlay( source );		// it ran dry: start again
			std::this_thread::sleep_for( std::chrono::milliseconds( 3 ) );
		}
	}

	void Fire( SoundEffect effect, float strength )
	{
		std::lock_guard<std::mutex> hold( lock );
		if (triggerCount < 16)
		{
			Trigger t = { effect, strength };
			triggers[triggerCount++] = t;
		}
	}

	// The other car's engine, as heard from the first view's car: the nearest computer driver's
	// (today there's only the opponent; one voice for now)
	static void UpdateOpponent( const GameState &state, SoundScene *s )
	{
		const ViewOf &listener = state.views[0];
		const CarView &p = state.cars[listener.car];
		const double metre = 100.0 * (1 << LOG_PRECISION);		// a drawing unit is about a centimetre
		int heard = -1;
		double nearest = 0.0;
		for (int c = 0; c < state.car_count; c++)
		{
			const CarView &o = state.cars[c];
			if (c == listener.car || o.role != CAR_OPPONENT)
				continue;
			double dx = (o.x - p.x) / metre, dy = (o.y - p.y) / metre, dz = (o.z - p.z) / metre;
			double distance = sqrt( dx*dx + dy*dy + dz*dz );
			if (heard < 0 || distance < nearest)
			{
				heard = c;
				nearest = distance;
			}
		}
		if (heard < 0)
		{
			s->opponentOn = false;
			return;
		}
		const CarView &o = state.cars[heard];
		s->opponentOn = s->engineOn && o.id != NO_OPPONENT;
		float revs = static_cast<float>((labs( o.forward_speed ) + 0x580) >> 3) / REVS_FULL;
		s->opponentRpm = (RPM_IDLE + (RPM_TOP - RPM_IDLE) * (revs > 1.0f ? 1.0f : revs)) * (OPPONENT_TUNE + OPPONENT_TUNE_STEP * o.id);
		s->opponentThrottle = o.accelerating ? 1.0f : 0.12f;
		s->opponentDistance = static_cast<float>( nearest );
		// The side it is on, seen from the camera. The metre added eases it through the middle when the
		// cars are almost touching
		const CameraView &camera = listener.camera;
		const float x = static_cast<float>((o.x >> LOG_PRECISION) - camera.x), z = static_cast<float>((o.z >> LOG_PRECISION) - camera.z);
		const float y = static_cast<float>((camera.y - o.y) >> LOG_PRECISION);
		const float turn = camera.y_angle * 6.2831853f / 65536.0f;
		s->opponentSide = (x * cosf( turn ) - z * sinf( turn )) / (sqrtf( x*x + y*y + z*z ) + 100.0f);
	}

	// Once a tick (the engine's pitch is set every tick): what's going on now
	void UpdateScene( void )
	{
		const GameState &state = CurrentGameState();
		const DriverView &p = state.drivers[state.views[0].driver];
		const CarView &car = state.cars[p.car];
		SoundScene s;
		s.engineOn = engineOn && !state.race.paused;
		float revs = static_cast<float>(p.revs) / REVS_FULL;
		s.rpm = RPM_IDLE + (RPM_TOP - RPM_IDLE) * (revs > 1.0f ? 1.0f : revs);
		s.throttle = (car.accelerating || p.boost_on) ? 1.0f : 0.12f;
		float slide = fabsf( static_cast<float>(p.slide) );
		s.skid = p.on_road ? (slide - SLIDE_START) / (SLIDE_FULL - SLIDE_START) : 0.0f;
		s.skid = s.skid < 0.0f ? 0.0f : (s.skid > 1.0f ? 1.0f : s.skid);
		s.speed = static_cast<float>(p.speed) / SPEED_FULL;
		s.speed = s.speed > 1.0f ? 1.0f : s.speed;
		s.scrape = scrapeFrames > 0 ? 0.5f + 0.5f * s.speed : 0.0f;
		s.scrapeSide = scrapeSide;
		// Off the track the game stops the car dead within a second, then it waits on the ground to be
		// put back, still "running off the track": a car standing still makes no gravel noise.
		float moving = fabsf( s.speed ) / OFFROAD_STILL;
		moving = moving > 1.0f ? 1.0f : moving;
		s.offRoad = offRoadFrames > 0 ? (0.4f + 0.6f * s.speed) * moving : 0.0f;
		if (scrapeFrames > 0) scrapeFrames--;
		if (offRoadFrames > 0) offRoadFrames--;
		if (!s.engineOn)
			s.skid = s.scrape = s.offRoad = s.speed = 0.0f;	// paused, or between races
		UpdateOpponent( state, &s );
		std::lock_guard<std::mutex> hold( lock );
		scene = s;
	}

	void Load( SoundId, const void *, long ) {}		// the samples aren't used
	void Unload( SoundId ) {}

	bool Play( SoundId id, bool )
	{
		switch (id)
		{
		case SOUND_GROUNDED: Fire( EFFECT_LANDING, VolumeToStrength( volume[id] ) ); break;
		case SOUND_SMASH:    Fire( EFFECT_SMASH, 1.0f ); break;
		case SOUND_CREAK:    Fire( EFFECT_CREAK, VolumeToStrength( volume[id] ) ); break;
		case SOUND_HITCAR:   Fire( EFFECT_HIT_CAR, 1.0f ); break;
		case SOUND_WRECK:		// sparks: scraping along the edge, or on the car's body when it is wrecked
			scrapeFrames = ScrapeHoldTicks();
			scrapeSide = static_cast<float>( CurrentGameState().drivers[0].edge_side );	// the track's edge, not the car's
			break;
		case SOUND_OFFROAD:  offRoadFrames = HOLD_TICKS; break;	// dust: running off the track
		default:
			if (IsEngine( id ))
				engineOn = true;
			break;
		}
		return true;
	}

	bool Stop( SoundId id )
	{
		if (IsEngine( id ))
		{
			engineOn = false;		// started again straight away when the game only changes sample
			UpdateScene();
		}
		return true;
	}

	bool SetFrequency( SoundId id, long )
	{
		if (IsEngine( id ))
			UpdateScene();
		return true;
	}

	bool SetVolume( SoundId id, long millibels )
	{
		if (id > SOUND_NONE && id < SOUND_COUNT)
			volume[id] = millibels;
		return true;
	}

	bool SetPan( SoundId, long ) { return true; }
	bool SetPosition( SoundId, long ) { return true; }
	bool GetPosition( SoundId, long *position ) { *position = 0; return true; }
};

}

IAudio *CreateHiresAudio( void )
{
	return new HiresAudio();
}
