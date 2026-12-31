#include <math.h>
#include <string.h>
#include "audio/sound_synth.h"

namespace {

const float PI = 3.14159265f;

// How long each knock lasts (s). Nothing here rings: ringing modes, however short, made the
// knocks sound like pans being hit, so every sound is shaped noise with no note in it.
const float LENGTH[EFFECT_COUNT] = { 0.5f, 0.7f, 0.5f, 0.45f };
// A landing: a thud through the tyres and the chassis, and the suspension
// clunking at the bottom of its travel and again as it comes back (s after the landing)
const float CLUNK_AGAIN = 0.075f;
// A landing soon after another (the game repeats its sound while the car stays down hard) is quieter
const float LANDING_REPEAT = 0.25f, LANDING_REPEAT_STRENGTH = 0.3f;

// How loud each knock is, against the engine
const float VOICE_GAIN[EFFECT_COUNT] = { 1.1f, 2.3f, 2.0f, 1.25f };

// Scraping along the edge: a metal rasp, made of four bands of noise (a rumble, the body, grit
// and rasp) and sparks crackling. The metal catches and slips: "grabs" come more often the faster
// the car goes, each dying away over a few milliseconds. The levels give about this share of the
// sound in each band:
// 10% under 200 Hz, 27% to 800, 30% to 2 kHz, 30% to 5 kHz and 3% sparks.
const float SCRAPE_RUMBLE = 1.417f, SCRAPE_BODY = 1.519f, SCRAPE_GRIT = 1.211f, SCRAPE_RASP = 1.408f,
	SCRAPE_SPARKS = 0.431f;
const float SCRAPE_GRABS_SLOW = 120.0f, SCRAPE_GRABS_FAST = 620.0f;	// a second
const float SCRAPE_GRAB_TIME = 0.005f;		// s for a grab to die away
const float SCRAPE_BETWEEN = 0.2f;			// how much grinding goes on between the grabs
// It is heard from the side of the edge being scraped, though not in one ear only; and it moves
// across over this long (s), so a change of side doesn't click
const float SCRAPE_SIDE = 0.7f, SCRAPE_PAN_TIME = 0.05f;

// How quickly the lasting sounds follow the game (s)
const float EASE_UP = 0.04f, EASE_DOWN = 0.15f;

// The opponent's engine. The game moves the opponent only about 8 times a second, so everything
// about it is eased over longer than that, or it would be heard in steps (s).
const float OPPONENT_EASE = 0.16f;
// Its loudness falls to half at this distance and to nothing at the far one (m). Right beside
// the player it is a little quieter than the player's own engine.
const float OPPONENT_GAIN = 0.36f, OPPONENT_HALF = 22.0f, OPPONENT_FAR = 180.0f;
// and the air takes the top off: the low-pass, close to and far off (Hz)
const float OPPONENT_BRIGHT = 7000.0f, OPPONENT_DULL = 500.0f;
// How far to one side it goes when it is right beside the player: not all the way, as nothing
// real is heard in one ear only
const float OPPONENT_SIDE = 0.75f;

// side: -1 to 1, all the way to one side; 1 on each side in the middle
void Pan( float side, float *left, float *right )
{
	float angle = (side + 1.0f) * PI / 4.0f;
	*left = cosf( angle ) * 1.41421356f;
	*right = sinf( angle ) * 1.41421356f;
}

// the opponent: side -1 to 1
void Sides( float side, float *left, float *right )
{
	Pan( side * OPPONENT_SIDE, left, right );
}

float Ease( float now, float target, float dt )
{
	float t = target > now ? EASE_UP : EASE_DOWN;
	return now + (target - now) * (1.0f - expf( -dt / t ));
}

}

void SoundSynth::Band::Set( float hz, float q, float rate )
{
	f = 2.0f * sinf( PI * hz / rate );
	damp = 1.0f / q;
}

float SoundSynth::Band::Step( float in )
{
	low += f * band;
	float high = in - low - damp * band;
	band += f * high;
	return band;
}

SoundSynth::SoundSynth( float sampleRate )
	: rate( sampleRate ), random( 12345 ), engine( sampleRate, 7 ), opponent( sampleRate, 4001 ),
	  engineLevel( 0.0f ), opponentLevel( 0.0f ), opponentMuffle( 0.0f ), sinceLanding( 1.0f ),
	  skidWobble( 0 ), skidRough( 0 ), offLp1( 0 ), offLp2( 0 ), gravelLp( 0 ), windLp1( 0 ), windLp2( 0 ),
	  scrapeGrab( 0 ), scrapeRumble1( 0 ), scrapeRumble2( 0 ), scrapeTop1( 0 ), scrapeTop2( 0 ),
	  scrapePan( 0 ), scrapePanBefore( 0 )
{
	memset( &target, 0, sizeof(target) );
	target.rpm = target.opponentRpm = 850.0f;
	target.opponentDistance = OPPONENT_FAR;
	now = target;
	for (int i = 0; i < VOICES; i++)
		voices[i].active = false;
	skidBand.low = skidBand.band = 0.0f;
	skidBand.Set( 1100.0f, 1.2f, rate );
	Band *scrapeBands[] = { &scrapeBody, &scrapeGrit, &scrapeRasp, &scrapeSparks };
	for (Band *b : scrapeBands)
		b->low = b->band = 0.0f;
	scrapeSparks.Set( 6500.0f, 0.7f, rate );
}

float SoundSynth::Noise( void )
{
	random = random * 1664525u + 1013904223u;
	return static_cast<float>( random >> 8 ) / 8388608.0f - 1.0f;
}

void SoundSynth::SetScene( const SoundScene &scene )
{
	target = scene;
}

void SoundSynth::Trigger( SoundEffect effect, float strength )
{
	if (effect == EFFECT_LANDING)
	{
		if (sinceLanding < LANDING_REPEAT)
			strength *= LANDING_REPEAT_STRENGTH;
		sinceLanding = 0.0f;
	}
	// a free voice, or else the oldest
	Voice *v = &voices[0];
	for (int i = 0; i < VOICES; i++)
	{
		if (!voices[i].active) { v = &voices[i]; break; }
		if (voices[i].age > v->age) v = &voices[i];
	}
	v->effect = effect;
	v->age = 0.0f;
	v->strength = strength;
	v->phase = 0.0f;
	v->lp = v->hp = v->body = v->click = v->grain = v->grainLp = v->crumple = 0.0f;
	v->active = true;
}

float SoundSynth::RenderVoice( Voice &v, float dt )
{
	float t = v.age, out = 0.0f;
	switch (v.effect)
	{
	case EFFECT_LANDING:
	case EFFECT_HIT_CAR:
	case EFFECT_SMASH:
	{
		// The thud: noise, low-passed twice to a dull rumble with no note in it
		float thudLength = v.effect == EFFECT_HIT_CAR ? 0.05f : 0.09f;
		float attack = t < 0.004f ? t / 0.004f : 1.0f;
		float n = Noise() * attack * expf( -t / thudLength );
		v.lp += (n - v.lp) * 0.012f;
		v.hp += (v.lp - v.hp) * 0.012f;
		out += v.hp * 9.0f;
		// the body: a duller knock, a little higher
		v.body += (n - v.body) * 0.06f;
		out += (v.body - v.hp) * 0.6f * expf( -t / 0.04f );
		// the suspension's clunks: short, and soft-edged
		float clunk = (t < 0.006f ? 1.0f : 0.0f) + (t >= CLUNK_AGAIN && t < CLUNK_AGAIN + 0.005f ? 0.5f : 0.0f);
		v.click += (Noise() * clunk - v.click) * 0.2f;
		out += v.click * (v.effect == EFFECT_LANDING ? 0.5f : 0.3f);
		if (v.effect != EFFECT_LANDING)
		{
			// Panels crumpling: noise, dulled, its loudness lurching at random, and fragments:
			// clicks at random moments, thinning out. None of it has a pitch.
			float length = v.effect == EFFECT_SMASH ? 0.16f : 0.06f;
			float env = expf( -t / length );
			if (Noise() > 0.995f)
				v.crumple = 0.3f + 0.7f * (Noise() * 0.5f + 0.5f);
			v.crumple *= 0.9995f;
			v.grainLp += (Noise() - v.grainLp) * 0.3f;
			out += v.grainLp * env * (0.25f + 0.5f * v.crumple) * 0.5f;
			if (Noise() > 1.0f - 0.01f * env)
				v.grain = Noise();
			v.grain *= 0.97f;		// each fragment a few ms long
			out += v.grain * env * 0.4f;
		}
		break;
	}
	case EFFECT_CREAK:
	{
		// The frame straining: a rough, uneven rasp, low and dull. The slips come at random
		// moments, so there is no buzz with a pitch.
		float env = (t < 0.03f ? t / 0.03f : expf( -(t - 0.03f) / 0.15f ));
		float rateNow = 90.0f + 60.0f * (Noise() * 0.5f + 0.5f);
		if (Noise() * 0.5f + 0.5f < rateNow * dt)
			v.grain = 0.6f + 0.4f * Noise();
		v.grain *= 0.85f;
		float n = v.grain + Noise() * 0.08f;
		v.lp += (n - v.lp) * 0.08f;
		v.hp += (v.lp - v.hp) * 0.08f;
		out += (v.lp * 0.6f + v.hp * 0.8f) * env * 1.5f;
		break;
	}
	default:
		break;
	}
	v.age += dt;
	if (v.age > LENGTH[v.effect])
		v.active = false;
	return out * v.strength * VOICE_GAIN[v.effect];
}

// The opponent's engine, added to out (stereo)
void SoundSynth::RenderOpponent( float *out, int count )
{
	enum { PART = 128 };
	float part[PART];
	for (int at = 0; at < count; at += PART)
	{
		int n = count - at < PART ? count - at : PART;
		float before = opponentLevel;
		float ease = 1.0f - expf( -n / rate / OPPONENT_EASE );
		if (before < 0.0005f)
		{
			now.opponentDistance = target.opponentDistance;	// not heard yet: nothing to ease from
			now.opponentSide = target.opponentSide;
		}
		now.opponentRpm += (target.opponentRpm - now.opponentRpm) * ease;
		now.opponentThrottle += (target.opponentThrottle - now.opponentThrottle) * ease;
		now.opponentDistance += (target.opponentDistance - now.opponentDistance) * ease;
		float sideBefore = now.opponentSide;
		now.opponentSide += (target.opponentSide - now.opponentSide) * ease;

		float d = now.opponentDistance, loud = 0.0f;
		if (target.opponentOn && d < OPPONENT_FAR)
			loud = OPPONENT_GAIN / (1.0f + d / OPPONENT_HALF) * (1.0f - d / OPPONENT_FAR);
		opponentLevel += (loud - opponentLevel) * ease;
		if (opponentLevel < 0.0005f && loud < 0.0005f)
		{
			opponentLevel = 0.0f;
			continue;
		}

		memset( part, 0, sizeof(part) );
		opponent.Set( now.opponentRpm, now.opponentThrottle );
		opponent.Render( part, n );
		float cut = 1.0f - expf( -2.0f * PI * (OPPONENT_DULL + (OPPONENT_BRIGHT - OPPONENT_DULL) / (1.0f + d / OPPONENT_HALF)) / rate );
		// equal power: as loud in all wherever it is, and 1 on each side in the middle
		float left0, right0, left1, right1;
		Sides( sideBefore, &left0, &right0 );
		Sides( now.opponentSide, &left1, &right1 );
		left0 *= before; right0 *= before; left1 *= opponentLevel; right1 *= opponentLevel;
		for (int i = 0; i < n; i++)
		{
			opponentMuffle += (part[i] - opponentMuffle) * cut;
			float along = static_cast<float>(i + 1) / n;
			out[(at + i) * 2] += opponentMuffle * (left0 + (left1 - left0) * along);
			out[(at + i) * 2 + 1] += opponentMuffle * (right0 + (right1 - right0) * along);
		}
	}
}

void SoundSynth::Render( float *out, int count )
{
	const float dt = 1.0f / rate;
	sinceLanding += count * dt;
	memset( out, 0, sizeof(float) * count );

	// the engine: set once a block; it eases on its own
	engine.Set( target.rpm, target.throttle );
	const float grabFade = expf( -dt / SCRAPE_GRAB_TIME );
	const float panFollow = 1.0f - expf( -dt / SCRAPE_PAN_TIME );
	if (static_cast<int>(scrapeOut.size()) < count)
		scrapeOut.resize( count );

	for (int i = 0; i < count; i++)
	{
		now.skid = Ease( now.skid, target.skid, dt );
		now.scrape = Ease( now.scrape, target.scrape, dt );
		now.offRoad = Ease( now.offRoad, target.offRoad, dt );
		now.speed = Ease( now.speed, target.speed, dt );
		engineLevel = Ease( engineLevel, target.engineOn ? 1.0f : 0.0f, dt );

		float mix = 0.0f;
		scrapeOut[i] = 0.0f;
		scrapePan += (target.scrapeSide * SCRAPE_SIDE - scrapePan) * panFollow;

		// the tyres sliding: a broad band of noise, a hiss with a little squeal in it but no clear
		// note, its loudness rough and its centre drifting
		if (now.skid > 0.001f)
		{
			skidWobble += (Noise() - skidWobble) * 0.0005f;
			skidRough += (Noise() - skidRough) * 0.02f;
			skidBand.Set( 1000.0f + 250.0f * now.skid + 600.0f * skidWobble, 1.2f, rate );
			float hiss = skidBand.Step( Noise() );
			mix += hiss * (0.7f + 0.6f * skidRough) * now.skid * 0.26f;
		}

		// scraping along the edge: a metal rasp, and sparks crackling
		if (now.scrape > 0.001f)
		{
			float grabs = SCRAPE_GRABS_SLOW + (SCRAPE_GRABS_FAST - SCRAPE_GRABS_SLOW) * now.speed;
			if (0.5f * (Noise() + 1.0f) < grabs * dt)
			{
				float u = 0.5f * (Noise() + 1.0f), grab = 0.4f + 0.6f * u * u;
				if (grab > scrapeGrab) scrapeGrab = grab;
			}
			scrapeGrab *= grabFade;
			float rough = SCRAPE_BETWEEN + (1.0f - SCRAPE_BETWEEN) * scrapeGrab;
			scrapeBody.Set( 450.0f + 350.0f * now.speed, 0.8f, rate );
			scrapeGrit.Set( 1100.0f + 500.0f * now.speed, 0.9f, rate );
			scrapeRasp.Set( 2800.0f + 900.0f * now.speed, 1.0f, rate );
			scrapeRumble1 += (Noise() - scrapeRumble1) * 0.02f;
			scrapeRumble2 += (scrapeRumble1 - scrapeRumble2) * 0.02f;
			float crackle = (Noise() > 0.992f - 0.006f * now.speed) ? Noise() : 0.0f;
			float grind = scrapeRumble2 * (0.6f + 0.4f * rough) * SCRAPE_RUMBLE
				+ scrapeBody.Step( Noise() ) * rough * SCRAPE_BODY
				+ scrapeGrit.Step( Noise() ) * rough * SCRAPE_GRIT
				+ scrapeRasp.Step( Noise() ) * scrapeGrab * SCRAPE_RASP;
			scrapeTop1 += (grind - scrapeTop1) * 0.43f;		// the top taken off (4 kHz), so it doesn't fizz
			scrapeTop2 += (scrapeTop1 - scrapeTop2) * 0.43f;
			scrapeOut[i] = (scrapeTop2 + scrapeSparks.Step( crackle ) * SCRAPE_SPARKS) * now.scrape;
		}

		// off the track: a low rumble, and gravel
		if (now.offRoad > 0.001f)
		{
			float n = Noise();
			offLp1 += (n - offLp1) * 0.02f;
			offLp2 += (offLp1 - offLp2) * 0.02f;
			float stones = Noise() > 0.97f ? Noise() : 0.0f;
			gravelLp += (stones - gravelLp) * 0.25f;
			mix += (offLp2 * 3.0f + gravelLp * 0.6f) * now.offRoad * 0.45f;
		}

		// the wind, rising with speed
		if (now.speed > 0.01f)
		{
			float n = Noise();
			windLp1 += (n - windLp1) * (0.03f + 0.08f * now.speed);
			windLp2 += (windLp1 - windLp2) * 0.5f;
			mix += (windLp1 - windLp2 * 0.6f) * now.speed * now.speed * 0.25f;
		}

		// the knocks
		for (int v = 0; v < VOICES; v++)
			if (voices[v].active)
				mix += RenderVoice( voices[v], dt );

		out[i] = mix;
	}

	// the engine, faded in and out as it starts and stops
	float engineGain = 0.42f * engineLevel;
	if (engineGain > 0.0005f)
		engine.Render( out, count, engineGain );

	// the same on both sides, and then the scrape and the opponent on their own sides
	for (int i = count - 1; i >= 0; i--)
		out[i * 2] = out[i * 2 + 1] = out[i];
	float fromLeft, fromRight, toLeft, toRight;
	Pan( scrapePanBefore, &fromLeft, &fromRight );
	Pan( scrapePan, &toLeft, &toRight );
	for (int i = 0; i < count; i++)
	{
		float f = static_cast<float>( i + 1 ) / count;	// across the block from the last one's side to this one's
		out[i * 2] += scrapeOut[i] * (fromLeft + (toLeft - fromLeft) * f);
		out[i * 2 + 1] += scrapeOut[i] * (fromRight + (toRight - fromRight) * f);
	}
	scrapePanBefore = scrapePan;
	RenderOpponent( out, count );

	// a gentle limit, so a crash over the engine doesn't clip
	for (int i = 0; i < count * 2; i++)
		out[i] = tanhf( out[i] );
}
