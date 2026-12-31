// All the new sounds, made as they play (no recordings): the V8 (audio/engine_synth.h),
// the knocks and crashes, and the sounds that last while something goes on (the tyres skidding,
// scraping along the track's edge, running on the ground off the track, the wind).

#ifndef _SOUND_SYNTH_H_
#define _SOUND_SYNTH_H_

#include <stdint.h>
#include <vector>
#include "audio/engine_synth.h"

enum SoundEffect
{
	EFFECT_LANDING,		// the car lands: a thump through the suspension
	EFFECT_SMASH,		// a hole in the frame: a crash of metal
	EFFECT_CREAK,		// the frame takes a knock: metal groaning
	EFFECT_HIT_CAR,		// the cars touch: a bang
	EFFECT_COUNT
};

// What goes on while it plays, each 0 to 1. Changes are eased, so they can be set as rarely as
// the game's frames come.
struct SoundScene
{
	bool engineOn;
	float rpm, throttle;		// the engine (rpm 0 to about 6500)
	float skid;					// the tyres sliding on the road
	float scrape;				// the car scraping along the track's edge
	float offRoad;				// the wheels running on the ground off the track
	float speed;				// the car's speed, for the wind and how the scrapes sound
	float scrapeSide;			// where the scrape is heard: -1 left, 0 both sides, 1 right
	// the other car's engine, heard from this one
	bool opponentOn;
	float opponentRpm, opponentThrottle;
	float opponentDistance;		// metres
	float opponentSide;			// where it is: -1 to the left, 0 ahead or behind, 1 to the right
};

class SoundSynth
{
public:
	explicit SoundSynth( float sampleRate );

	void Trigger( SoundEffect effect, float strength );
	void SetScene( const SoundScene &scene );

	// The next count samples, stereo (left, right, left...: 2 * count values), about -1 to 1,
	// written to out. Only the opponent is to one side: the rest is the player's own car.
	void Render( float *out, int count );

private:
	struct Band				// a broad band-pass (a state-variable filter), for coloured noise
	{
		float f, damp, low, band;
		void Set( float hz, float q, float rate );
		float Step( float in );
	};
	enum { VOICES = 12 };
	struct Voice
	{
		SoundEffect effect;
		float age, strength, phase, lp, hp, body, click, grain, grainLp, crumple;
		bool active;
	};

	float rate;
	uint32_t random;
	EngineSynth engine, opponent;
	SoundScene target, now;
	float engineLevel, opponentLevel;
	float opponentMuffle;		// the opponent's low-pass
	float sinceLanding;		// s since the last landing
	Voice voices[VOICES];

	// the lasting sounds' filters
	float skidWobble, skidRough, offLp1, offLp2, gravelLp, windLp1, windLp2;
	float scrapeGrab, scrapeRumble1, scrapeRumble2, scrapeTop1, scrapeTop2;
	float scrapePan, scrapePanBefore;	// scrapeSide, eased, now and at the end of the last block
	std::vector<float> scrapeOut;		// the scrape, kept apart from the rest so it can go to one side
	Band skidBand, scrapeBody, scrapeGrit, scrapeRasp, scrapeSparks;

	float Noise( void );
	float RenderVoice( Voice &v, float dt );
	void RenderOpponent( float *out, int count );
};

#endif
