// The hi-res picture, on SDL 3's GPU API (Metal on the Mac, Vulkan on Linux): --renderer=hires.
// It reads the game only through core/GameState.h and menu.h. It owns the window (PlatformGPUWindow)
// and shows its own pictures; the game's OpenGL context is on a hidden window.

#include <math.h>
#include <string.h>
#include <wchar.h>
#include <algorithm>
#include <vector>
#include "render/gpu/gpu_device.h"		// SDL 3 first: see the note on "linux" in gpu_shaders.h
#if defined(__APPLE__) && defined(linux)
#undef linux
#include <SDL3_ttf/SDL_ttf.h>
#define linux 1
#else
#include <SDL3_ttf/SDL_ttf.h>
#endif
#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include "render/IRenderer.h"
#include "render/camera.h"
#include "render/gpu/model_loader.h"
#include "render/gpu/scenery.h"
#include "render/gpu/chain_model.h"
#include "platform/window.h"
#include "platform/frame_stats.h"
#include "Atlas.h"
#include "Car.h"				// the cars' size (VCAR_*) and the cockpit's layout (COCKPIT_*)
#include "Car_Behaviour.h"		// MAX_HOLES
#include "Opponent_Behaviour.h"	// NO_OPPONENT
#include "StuntCarRacer.h"		// the screen layouts (BASE_WIDTH_*, BASE_HEIGHT)
#include "menu.h"
#include "settings.h"			// SETTING_MODELS: whether the detailed models are drawn

extern WCHAR *opponentNames[];	// Opponent_Behaviour.cpp
extern int wideScreen;			// StuntCarRacer.cpp: 800 by 480 rather than 640 by 480
extern bool bShowStats;			// F5

namespace {

// How far above their game positions the cars are drawn, so that their wheels touch the road (the
// shadows show any gap). The classic draws them higher: the opponent at VCAR_HEIGHT/4, though the
// game already lifts it 10 units clear of the road (Opponent_Behaviour.cpp, "Raise the opponent
// slightly"), and the player at VCAR_HEIGHT/3, "so wheels are fully visible". The player's
// height was found by eye, side on, on a flat straight.
const float OPPONENT_LIFT = VCAR_HEIGHT / 4.0f - 10.0f;
const float PLAYER_LIFT = 50.0f;

// Colours, as 0xRRGGBB
// The ground: the classic ground colour (SCR_BASE_COLOUR + 13, 0x777755), made greener: grass in a heatwave
const unsigned GROUND = 0x7a8f4c;

// The track's colours: the game's palette from SCR_BASE_COLOUR on (StuntCarRacer.cpp, SCPalette).
// The track pieces hold indexes into it (TRACK_PIECE roadColour, sidesColour).
const int SCR_BASE = 26;
const unsigned TRACK_PALETTE[22] =
{
	0x000000, 0x999977, 0xbbbb99, 0xffff00, 0x99bb33, 0x557777, 0x55bbff, 0x5599ff,
	0x335577, 0x550000, 0x773333, 0x995555, 0xdd9999, 0x777755, 0xbbbbbb, 0xffffff,
	0x333377, 0x779977, 0x559955, 0x000055, 0x333377, 0x9999dd,
};
unsigned TrackColour( int index )
{
	index -= SCR_BASE;
	return (index >= 0 && index < 22) ? TRACK_PALETTE[index] : 0xff00ff;
}
// The road's edge lines alternate between these, segment by segment (as the classic road textures do)
const unsigned ROAD_LINES[2] = { 0xf2d21a, 0x8a2e2a };
const unsigned START_LINE = 0xf0f0ec;

// How much grain each surface has (shaders/track.frag): asphalt, paint, the track's sides
const float ASPHALT_GRAIN = 1.0f, PAINT_GRAIN = 0.4f, SIDE_GRAIN = 0.3f;

// Asphalt for each classic road colour: as far apart in shade as the classic colours, and the
// super league's greener road is greener asphalt
unsigned Asphalt( int index )
{
	switch (index - SCR_BASE)
	{
		case 0:  return 0x1f1f21;	// black: the steep segments
		case 1:  return 0x434448;	// darker
		case 2:  return 0x6a6a69;	// lighter
		case 17: return 0x687466;	// super league, lighter
		case 18: return 0x44543f;	// super league, darker
		default: return TrackColour( index );
	}
}
const float ROAD_LINE_WIDTH = 0.025f;		// of the road's width, each side
const int ROAD_STRIPS = 12;					// across the road between them
const int ROAD_VERTICES = (ROAD_STRIPS + 2 + 2) * 6;	// for a segment: the road's strips and the two sides

// Lighting (solid.vert): towards the sun (about 35 degrees up), how much light comes from all
// round, and how much from the sun. The sky (sky.frag) puts the sun in the same place.
const glm::vec4 UP = glm::vec4( 0.0f, 1.0f, 0.0f, 0.0f );
const glm::vec4 SUN_DIRECTION = glm::vec4( glm::normalize( glm::vec3( 0.655f, 0.574f, 0.491f ) ), 0.0f );
const glm::vec4 LIGHT = glm::vec4( 0.62f, 0.6f, 0.0f, 0.0f );

// The sky (shaders/include/atmosphere.glsl): the haze at the horizon, the blue overhead, and how
// far away things are before the haze takes them (about two thirds gone at that distance)
const glm::vec3 HAZE = glm::vec3( 0.76f, 0.84f, 0.92f );
const glm::vec3 ZENITH = glm::vec3( 0.19f, 0.40f, 0.76f );
const float HAZE_DISTANCE = 140000.0f;

// The shadow maps (shaders/include/lighting.glsl): the near one is a square this far across each
// way from its centre, round the camera; the far one covers the whole track (16 cubes of 4096,
// from 0). Depth: how far either way along the sun's direction they reach.
const Uint32 SHADOW_NEAR_SIZE = 4096, SHADOW_FAR_SIZE = 2048;
const float SHADOW_NEAR_HALF = 12000.0f, SHADOW_NEAR_DEPTH = 60000.0f;
const float SHADOW_FAR_HALF = 52000.0f, SHADOW_FAR_DEPTH = 90000.0f;
// and the cockpit's own, round the driver: the cage, the wheel and the arms shading the dashboard
const Uint32 SHADOW_COCKPIT_SIZE = 2048;
const float SHADOW_COCKPIT_HALF = 260.0f, SHADOW_COCKPIT_DEPTH = 3000.0f;
const glm::vec3 TRACK_CENTRE = glm::vec3( 32768.0f, 0.0f, 32768.0f );

// How far the camera sees: further than the classic (FAR_Z), so that the scenery fades into the haze
const float GPU_FAR_Z = 4.0f * FAR_Z;

// The sun's view of a square of the world centred on centre: half across each way. Its centre
// is moved to a whole texel, so the shadows' edges don't crawl as the camera moves.
glm::mat4 SunMatrix( const glm::vec3 &centre, float half, float depth, Uint32 size )
{
	glm::mat4 sunView = glm::lookAt( glm::vec3( SUN_DIRECTION ), glm::vec3( 0.0f ), glm::vec3( UP ) );
	glm::vec4 c = sunView * glm::vec4( centre, 1.0f );
	float texel = 2.0f * half / size;
	c.x = floorf( c.x / texel ) * texel;
	c.y = floorf( c.y / texel ) * texel;
	return glm::orthoRH_ZO( c.x - half, c.x + half, c.y - half, c.y + half, -c.z - depth, -c.z + depth ) * sunView;
}

struct SolidVertex
{
	float x, y, z;
	float nx, ny, nz;
	float r, g, b, a;
};

// Where a point of the track is on the road, for the rubber laid on it (track.vert, track.frag)
struct RoadPlace
{
	float fromLine;			// across from the racing line, in units
	float along;			// along the track from the start line, in units
	float rubber;			// how much is laid there, 0 to 1 (0: not road)
	float across;			// 0 at the road's left edge to 1 at its right
};

// What the fragment shaders' uniform buffer holds (atmosphere.glsl; std140: each part 16-byte
// aligned, as these are)
struct AtmosphereUniforms
{
	glm::mat4 clipToDirection;
	glm::vec4 camera;
	glm::vec4 up;
	glm::vec4 sun;
	glm::vec4 haze;
	glm::vec4 zenith;
	glm::mat4 shadowNear;
	glm::mat4 shadowFar;
	glm::vec4 light;
};

// What solid.vert's, track.vert's, model.vert's and shadow.vert's uniform buffer holds
struct SolidUniforms
{
	glm::mat4 viewProjection;
	glm::mat4 model;
};

// What model.frag's second uniform buffer holds: what changes from model to model
struct ModelParams
{
	glm::vec4 state;		// x: damage (0 to 1), y: holes, z: boost, w: seconds
	glm::vec4 options;		// x: 1 for the cockpit
	glm::mat4 shadowCockpit;	// the world to the cockpit's shadow map
};

// How far a car's wheels have turned: worked out from how far it moves, picture by picture
struct WheelSpin
{
	bool known;
	glm::vec3 last;			// where the car was
	float distance;			// rolled forwards, in units (kept small: wrapped round)
};

SolidVertex MakeVertex( float x, float y, float z, unsigned rgb )
{
	SolidVertex v = { x, y, z, 0.0f, 1.0f, 0.0f, ((rgb >> 16) & 0xff) / 255.0f, ((rgb >> 8) & 0xff) / 255.0f,
					  (rgb & 0xff) / 255.0f, 1.0f };
	return v;
}

SolidVertex Recolour( SolidVertex v, unsigned rgb, float alpha = 1.0f )
{
	v.a = alpha;
	v.r = ((rgb >> 16) & 0xff) / 255.0f;
	v.g = ((rgb >> 8) & 0xff) / 255.0f;
	v.b = (rgb & 0xff) / 255.0f;
	return v;
}

// Part way from a to b
SolidVertex Mix( const SolidVertex &a, const SolidVertex &b, float amount )
{
	SolidVertex v = a;
	v.x += (b.x - a.x) * amount;
	v.y += (b.y - a.y) * amount;
	v.z += (b.z - a.z) * amount;
	return v;
}

// A triangle, with its normal
void AddTriangle( SolidVertex *&out, SolidVertex a, SolidVertex b, SolidVertex c )
{
	glm::vec3 n = glm::cross( glm::vec3( b.x - a.x, b.y - a.y, b.z - a.z ), glm::vec3( c.x - a.x, c.y - a.y, c.z - a.z ) );
	float length = glm::length( n );
	n = length > 1e-6f ? n / length : glm::vec3( 0.0f, 1.0f, 0.0f );
	SolidVertex *corners[3] = { &a, &b, &c };
	for (int k = 0; k < 3; k++)
	{
		corners[k]->nx = n.x;
		corners[k]->ny = n.y;
		corners[k]->nz = n.z;
	}
	*out++ = a; *out++ = b; *out++ = c;
}

// Two triangles for the quad a b c d, with the quad's normal
void AddQuad( SolidVertex *&out, SolidVertex a, SolidVertex b, SolidVertex c, SolidVertex d )
{
	glm::vec3 diagonal1( c.x - a.x, c.y - a.y, c.z - a.z ), diagonal2( d.x - b.x, d.y - b.y, d.z - b.z );
	glm::vec3 n = glm::cross( diagonal1, diagonal2 );
	float length = glm::length( n );
	n = length > 1e-6f ? n / length : glm::vec3( 0.0f, 1.0f, 0.0f );	// a quad with no area: any normal will do
	SolidVertex *corners[4] = { &a, &b, &c, &d };
	for (int k = 0; k < 4; k++)
	{
		corners[k]->nx = n.x;
		corners[k]->ny = n.y;
		corners[k]->nz = n.z;
	}
	*out++ = a; *out++ = b; *out++ = c;
	*out++ = a; *out++ = c; *out++ = d;
}

// The classic projection (D3DXMatrixPerspectiveFovLH as dx_linux builds it), but with depth from 0 to 1, as SDL's GPU API has it, and reversed: 1 at the near
// plane, 0 at the far one. With a floating point depth buffer that keeps far things apart, where
// the classic depth range made the ground and the track flicker.
glm::mat4 Projection( float fov, float aspect, float zn, float zf )
{
	float fh = tanf( fov / 2 ) * zn, fw = fh * aspect;
	glm::mat4 reverse( 1.0f );
	reverse[2][2] = -1.0f;
	reverse[3][2] = 1.0f;		// z' = w - z
	return reverse * glm::scale( glm::mat4( 1.0f ), glm::vec3( -1, -1, 1 ) ) * glm::frustumRH_ZO( -fw, +fw, +fh, -fh, zn, zf );
}

// A mesh that doesn't change: triangles in a GPU buffer
struct Mesh
{
	SDL_GPUBuffer *buffer;
	Uint32 vertices;
};

struct TextVertex
{
	float x, y;		// pixels from the top left
	float u, v;
};

// A matrix that maps pixels (from the top left, y down) to clip space (y up), column-major
void PixelsToClip( float m[16], int width, int height )
{
	memset( m, 0, 16 * sizeof(float) );
	m[0] = 2.0f / width;
	m[5] = -2.0f / height;
	m[10] = 1.0f;
	m[12] = -1.0f;
	m[13] = 1.0f;
	m[15] = 1.0f;
}

// The cockpit and dashboard's vertices: pixels, atlas position (u below 0: a plain colour), colour
struct SpriteVertex
{
	float x, y, u, v;
	float r, g, b, a;
};
const Uint32 MAX_SPRITE_VERTICES = 1200;

// Text colours
enum { YELLOW, BLACK, WHITE, AMBER, PALE, DIM, NUM_TEXT_COLOURS };
const float TEXT_COLOURS[NUM_TEXT_COLOURS][4] = { { 1, 1, 0, 1 }, { 0, 0, 0, 1 }, { 1, 1, 1, 1 },
	{ 1.0f, 0.62f, 0.12f, 1 }, { 0.62f, 0.9f, 1.0f, 1 }, { 0.16f, 0.22f, 0.24f, 1 } };

// Where text and rectangles go: the window, or the cockpit's display (a texture)
enum { ON_SCREEN, ON_DISPLAY };

// One font, and the text lines drawn in it this picture
const int MAX_FONT_LINES = 40;
struct FontLines
{
	TTF_Font *font;
	int size;
	TTF_Text *lines[MAX_FONT_LINES];
	int used;
};

// A line of text to draw: top left in pixels
struct TextItem
{
	TTF_Text *text;
	float x, y;
	int colour;
	int layer;			// ON_SCREEN or ON_DISPLAY
};
const int MAX_TEXT_ITEMS = 60, MAX_TEXT_DRAWS = 96;

// The 3D cockpit
const float COCKPIT_DEPTHS = 0.96f;		// the world's depths go up to this, the cockpit's above it
const float COCKPIT_FULL_LOCK = 15.0f;			// left_right_value at full lock
const float COCKPIT_STEERING_TURN = kPi / 6;	// how far the steering wheel turns then (a twelfth of a turn)
const float COCKPIT_STEERING_EASE = 0.15f;		// seconds: how quickly it follows (smoothly, not snapping)
// The crane's chains (cm): how long, where they're hooked to the cockpit's front (either side, as in the
// classic picture) and to the car seen from outside, and how fast they're pulled away when they let go
const float CHAIN_LENGTH = 1200.0f;
const glm::vec3 CHAIN_COCKPIT( 43.0f, -20.0f, 138.0f );
const glm::vec3 CHAIN_FRONT( 36.0f, 2.0f, 126.0f ), CHAIN_REAR( 36.0f, 2.0f, -124.0f );
const float CHAIN_PULL = 900.0f;
const float COCKPIT_SPEED_TURN = kPi / 3;		// the game speed's needle: for each time the speed doubles
const float COCKPIT_SPEED_END = kPi * 0.78f;	// and no further than this
// The rev counter: from three-eighths of a turn left of straight up at no revs, the same right at
// COCKPIT_REVS_FULL (engineRevs goes up to 4782, into the red marks); it follows quickly
const float COCKPIT_REVS_FULL = 5000.0f, COCKPIT_REVS_EASE = 0.06f;
// The altimeter: the height of the car's tyres above the ground, from the amber mark at half past
// seven (on the ground) round to half past three at the height of the track's highest road, then
// on into the red towards half past four for jumps from the top, ever more slowly: halfway along
// it at ALTIMETER_JUMP above the highest road. Most jumps go up to an eighth higher than it; the
// super league's High Jump two and a half times as high
const float ALTIMETER_GROUND = -kPi * 3 / 4, ALTIMETER_TOP = kPi * 7 / 12, ALTIMETER_END = kPi * 3 / 4;
const float ALTIMETER_JUMP = 0.25f;			// of the highest road's height
const float ALTIMETER_LEAST = 200.0f;		// a track's highest road, for the dial, at least

// A UTF-8 copy of a short wide string (the game's text is plain ASCII)
void Narrow( const wchar_t *from, char *to, size_t size )
{
	size_t i = 0;
	for (; from[i] && i + 1 < size; i++)
		to[i] = (from[i] < 128) ? static_cast<char>(from[i]) : '?';
	to[i] = 0;
}

// A line across the road, from its left edge to its right, for working out where the rubber goes
struct RoadSection
{
	glm::vec3 left, right;
	float along, length;	// from the start line, and to the next section, in units
	float line;				// where the racing line crosses it, 0 (left) to 1 (right)
	float rubber;			// how much is laid there, 0 to 1
};

// The racing line and the rubber along it, for the road's segments (their near ends, in order;
// the last one leads to the first). For the picture only: the cars don't know about it.
// The line is a string pulled tight round the track, kept off the road's edges: it cuts the bends.
void LayRubber( std::vector<RoadSection> &road, size_t start )
{
	const float NEAREST = 0.27f;		// to the edges, across the road
	const int PULLS = 600;
	const size_t n = road.size();
	if (n < 3)
		return;
	for (size_t i = 0; i < n; i++)
		road[i].line = 0.5f;
	for (int pull = 0; pull < PULLS; pull++)
		for (size_t i = 0; i < n; i++)
		{
			const RoadSection &a = road[(i + n - 1) % n], &b = road[(i + 1) % n];
			glm::vec3 middle = 0.5f * (glm::mix( a.left, a.right, a.line ) + glm::mix( b.left, b.right, b.line ));
			glm::vec3 across = road[i].right - road[i].left;
			float width2 = glm::dot( across, across );
			if (width2 > 1.0f)
				road[i].line = glm::clamp( glm::dot( middle - road[i].left, across ) / width2, NEAREST, 1.0f - NEAREST );
		}

	// Distances, from the start line, so that the marks' only join is under its paint
	float along = 0.0f;
	for (size_t k = 0; k < n; k++)
	{
		size_t i = (start + k) % n;
		road[i].along = along;
		road[i].length = glm::distance( (road[i].left + road[i].right) * 0.5f, (road[(i + 1) % n].left + road[(i + 1) % n].right) * 0.5f );
		along += road[i].length;
	}

	// More rubber where the tyres work harder: in bends, and in dips, where the cars land
	std::vector<float> work( n );
	for (size_t i = 0; i < n; i++)
	{
		glm::vec3 a = (road[(i + n - 1) % n].left + road[(i + n - 1) % n].right) * 0.5f, at = (road[i].left + road[i].right) * 0.5f;
		glm::vec3 b = (road[(i + 1) % n].left + road[(i + 1) % n].right) * 0.5f;
		glm::vec3 in = at - a, out = b - at;
		float inLength = glm::length( in ), outLength = glm::length( out );
		if (inLength < 1.0f || outLength < 1.0f)
			continue;
		glm::vec3 turn = out / outLength - in / inLength;
		work[i] = (sqrtf( turn.x * turn.x + turn.z * turn.z ) + std::max( 0.0f, turn.y ) * 1.5f) / (0.5f * (inLength + outLength));
	}
	for (int pass = 0; pass < 12; pass++)		// spread along the road
	{
		std::vector<float> was = work;
		for (size_t i = 0; i < n; i++)
			work[i] = 0.25f * was[(i + n - 1) % n] + 0.5f * was[i] + 0.25f * was[(i + 1) % n];
	}
	const float HARD = 1.0f / 9000.0f;			// a bend this tight (1 / its radius) takes all it can
	for (size_t i = 0; i < n; i++)
		road[i].rubber = 0.75f + 0.25f * std::min( 1.0f, work[i] / HARD );
}

struct GpuRenderer : public IRenderer
{
	SDL_Window *window;
	SDL_GPUDevice *device;
	SDL_GPUGraphicsPipeline *textPipeline;
	SDL_GPUGraphicsPipeline *skyPipeline;			// no depth test (sky.vert, sky.frag)
	SDL_GPUGraphicsPipeline *groundPipeline;		// depth test, no depth written: nothing is below the ground
	SDL_GPUGraphicsPipeline *solidPipeline;			// depth test and depth written
	SDL_GPUGraphicsPipeline *trackPipeline;			// the same, with asphalt and paint (track.frag)
	SDL_GPUGraphicsPipeline *shadowPipeline;		// depth only, from the sun
	SDL_GPUTextureFormat shadowFormat;
	SDL_GPUTexture *shadowNearMap, *shadowFarMap, *shadowCockpitMap;
	SDL_GPUSampler *shadowSampler;
	SDL_GPUTextureFormat depthFormat;
	SDL_GPUSampleCount sampleCount;
	SDL_GPUTexture *depthTexture, *msaaTexture;		// for the window's size
	Uint32 targetWidth, targetHeight;
	Mesh sky, ground, track;
	Mesh car;								// the simple car, for when the detailed one's file is missing
	Mesh trackRoad;							// a RoadPlace for each of the track's vertices
	Mesh scenery;							// round the track (render/gpu/scenery.cpp)
	std::vector<SceneryTile> sceneryTiles;	// its squares, so that only those in view are drawn
	bool carBuiltSuperLeague;
	bool carBuiltModels;							// whether the last car was the detailed one
	SDL_GPUGraphicsPipeline *modelPipeline;			// the detailed models (model.vert, model.frag)
	SDL_GPUGraphicsPipeline *modelShadowPipeline;	// and their shadows
	SDL_GPUGraphicsPipeline *flamePipeline;			// the boost's flames, added to what's behind (flame.frag)
	CarModel carModel;
	Mesh carBody, frontWheel, rearWheel, carFlame;	// both cars alike; none if the simple car is drawn
	WheelSpin playerSpin, opponentSpin;
	CockpitModel cockpitModel;
	Mesh cockpitBody, cockpitWheel, cockpitArms, cockpitFlame;	// none if the classic cockpit is drawn
	Mesh cockpitSteering, cockpitNeedle[COCKPIT_NEEDLES];
	Mesh damageLights;						// the strip of them on the cockpit (BuildDamageLights)
	bool cockpitLoaded, cockpitBuiltSuperLeague;
	bool cockpitBuiltModels;						// whether the last cockpit was the detailed one
	float steeringTurn;						// the steering wheel's angle (radians), easing towards the steering
	float needleTurn[COCKPIT_NEEDLES];		// the same for the dials' needles (CockpitNeedle)
	Uint64 steeringTime;					// when they were last moved (SDL_GetTicksNS)
	float highestRoad;						// above the ground, for the altimeter (UpdateTrack)
	SDL_GPUTexture *instruments, *instrumentsMsaa, *instrumentsDepth;	// the cockpit's display, drawn each picture
	FontLines dialFont, dialMidFont, dialSmallFont;	// the display's
	int textLayer;							// where AddText's text goes
	Uint32 screenSprites;					// sprites before this are on the screen, after it on the display
	Mesh chain;								// one of the crane's (render/gpu/chain_model.cpp)
	struct Chains
	{
		Uint64 time;						// when the car last hung from them (SDL_GetTicksNS), 0 if they're gone
		float up;							// how far up they've gone since
	};
	Chains playerChains, opponentChains;
	long trackBuiltFor;							// race.track the track mesh is for, -2 if none
	bool trackBuiltSuperLeague;
	std::vector<RoadSection> sections;		// one for each of its segments
	SDL_GPUSampler *sampler;
	SDL_GPUBuffer *vertexBuffer, *indexBuffer;
	SDL_GPUTransferBuffer *transfer;
	Uint32 vertexCapacity, indexCapacity;	// in vertices and indices
	TTF_TextEngine *textEngine;
	FontLines smallFont, largeFont;			// the game's two (StuntCarRacer.cpp, CreateFonts)
	TextItem textItems[MAX_TEXT_ITEMS];
	int textItemCount;
	SDL_GPUGraphicsPipeline *spritePipeline;
	SDL_GPUTexture *atlasTexture;			// Bitmap/atlas.png: the cockpit
	SDL_GPUBuffer *spriteBuffer;
	SDL_GPUTransferBuffer *spriteTransfer;
	SpriteVertex sprites[MAX_SPRITE_VERTICES];
	Uint32 spriteCount;
	int left, top, width, height;			// the part of the window to draw on, in pixels

	GpuRenderer() : window( NULL ), device( NULL ), textPipeline( NULL ), skyPipeline( NULL ),
		groundPipeline( NULL ), solidPipeline( NULL ), trackPipeline( NULL ), shadowPipeline( NULL ), shadowFormat( SDL_GPU_TEXTUREFORMAT_D16_UNORM ),
		shadowNearMap( NULL ), shadowFarMap( NULL ), shadowCockpitMap( NULL ), shadowSampler( NULL ), depthFormat( SDL_GPU_TEXTUREFORMAT_D16_UNORM ),
		sampleCount( SDL_GPU_SAMPLECOUNT_1 ), depthTexture( NULL ), msaaTexture( NULL ), targetWidth( 0 ), targetHeight( 0 ),
		carBuiltSuperLeague( false ), carBuiltModels( false ), modelPipeline( NULL ), modelShadowPipeline( NULL ), flamePipeline( NULL ),
		cockpitLoaded( false ), cockpitBuiltSuperLeague( false ), cockpitBuiltModels( false ), steeringTurn( 0.0f ), steeringTime( 0 ), highestRoad( 0.0f ),
		instruments( NULL ), instrumentsMsaa( NULL ), instrumentsDepth( NULL ), textLayer( ON_SCREEN ), screenSprites( 0 ),
		trackBuiltFor( -2 ), trackBuiltSuperLeague( false ), sampler( NULL ),
		vertexBuffer( NULL ), indexBuffer( NULL ), transfer( NULL ), vertexCapacity( 0 ), indexCapacity( 0 ),
		textEngine( NULL ), textItemCount( 0 ), spritePipeline( NULL ), atlasTexture( NULL ), spriteBuffer( NULL ),
		spriteTransfer( NULL ), spriteCount( 0 ), left( 0 ), top( 0 ), width( 800 ), height( 480 )
	{
		FontLines noFont;
		SDL_zero( noFont );
		smallFont = largeFont = dialFont = dialMidFont = dialSmallFont = noFont;
		Mesh none = { NULL, 0 };
		sky = ground = track = trackRoad = scenery = car = chain = none;
		carBody = frontWheel = rearWheel = carFlame = none;
		cockpitBody = cockpitWheel = cockpitArms = cockpitFlame = cockpitSteering = damageLights = none;
		for (int k = 0; k < COCKPIT_NEEDLES; k++)
		{
			cockpitNeedle[k] = none;
			needleTurn[k] = 0.0f;
		}
		SDL_zero( playerSpin );
		SDL_zero( opponentSpin );
		SDL_zero( playerChains );
		SDL_zero( opponentChains );
	}

	// The view being drawn (only one: MaxViews), and the driver it shows
	const ViewOf &Shown( const GameState &s ) const { return s.views[0]; }
	const DriverView &ShownDriver( const GameState &s ) const { return s.drivers[Shown( s ).driver]; }

	bool UsesOpenGL( void ) { return false; }
	bool WantsSmoothPasses( void ) { return true; }

	bool Create( void )
	{
		window = PlatformGPUWindow();
		device = GetGpuDevice();
		printf( "Hi-res picture: %s\n", SDL_GetGPUDeviceDriver( device ) );

		ChooseFormats();
		if (!CreateTextPipeline() || !CreateSolidPipelines() || !CreateShadows() || !CreateModelPipelines())
		{
			printf( "The hi-res picture can't make its pipelines: %s\n", SDL_GetError() );
			exit( 1 );
		}
		if (!TTF_WasInit() && !TTF_Init())
		{
			printf( "TTF_Init: %s\n", SDL_GetError() );
			exit( 1 );
		}
		textEngine = TTF_CreateGPUTextEngine( device );
		CreateStaticMeshes();
		if (!CreateCockpit() || !CreateDisplay())
		{
			printf( "The hi-res picture can't make the cockpit: %s\n", SDL_GetError() );
			exit( 1 );
		}
		return textEngine != NULL;
	}

	void Destroy( void )
	{
		if (!device)
			return;
		SDL_WaitForGPUIdle( device );
		CloseFont( smallFont );
		CloseFont( largeFont );
		CloseFont( dialFont );
		CloseFont( dialMidFont );
		CloseFont( dialSmallFont );
		if (spritePipeline) SDL_ReleaseGPUGraphicsPipeline( device, spritePipeline );
		if (atlasTexture) SDL_ReleaseGPUTexture( device, atlasTexture );
		if (spriteBuffer) SDL_ReleaseGPUBuffer( device, spriteBuffer );
		if (spriteTransfer) SDL_ReleaseGPUTransferBuffer( device, spriteTransfer );
		if (textEngine) TTF_DestroyGPUTextEngine( textEngine );
		if (transfer) SDL_ReleaseGPUTransferBuffer( device, transfer );
		if (vertexBuffer) SDL_ReleaseGPUBuffer( device, vertexBuffer );
		if (indexBuffer) SDL_ReleaseGPUBuffer( device, indexBuffer );
		if (sampler) SDL_ReleaseGPUSampler( device, sampler );
		if (textPipeline) SDL_ReleaseGPUGraphicsPipeline( device, textPipeline );
		if (skyPipeline) SDL_ReleaseGPUGraphicsPipeline( device, skyPipeline );
		if (groundPipeline) SDL_ReleaseGPUGraphicsPipeline( device, groundPipeline );
		if (solidPipeline) SDL_ReleaseGPUGraphicsPipeline( device, solidPipeline );
		if (trackPipeline) SDL_ReleaseGPUGraphicsPipeline( device, trackPipeline );
		if (shadowPipeline) SDL_ReleaseGPUGraphicsPipeline( device, shadowPipeline );
		if (shadowNearMap) SDL_ReleaseGPUTexture( device, shadowNearMap );
		if (shadowFarMap) SDL_ReleaseGPUTexture( device, shadowFarMap );
		if (shadowCockpitMap) SDL_ReleaseGPUTexture( device, shadowCockpitMap );
		if (shadowSampler) SDL_ReleaseGPUSampler( device, shadowSampler );
		if (modelPipeline) SDL_ReleaseGPUGraphicsPipeline( device, modelPipeline );
		if (modelShadowPipeline) SDL_ReleaseGPUGraphicsPipeline( device, modelShadowPipeline );
		if (flamePipeline) SDL_ReleaseGPUGraphicsPipeline( device, flamePipeline );
		if (instruments) SDL_ReleaseGPUTexture( device, instruments );
		if (instrumentsMsaa) SDL_ReleaseGPUTexture( device, instrumentsMsaa );
		if (instrumentsDepth) SDL_ReleaseGPUTexture( device, instrumentsDepth );
		Mesh *meshes[] = { &sky, &ground, &track, &trackRoad, &scenery, &car, &carBody, &frontWheel, &rearWheel, &carFlame, &cockpitBody,
						   &cockpitWheel, &cockpitArms, &cockpitFlame, &cockpitSteering, &cockpitNeedle[NEEDLE_SPEED], &cockpitNeedle[NEEDLE_REVS],
						   &cockpitNeedle[NEEDLE_HEIGHT], &damageLights, &chain };
		for (size_t i = 0; i < sizeof(meshes) / sizeof(meshes[0]); i++)
			if (meshes[i]->buffer) SDL_ReleaseGPUBuffer( device, meshes[i]->buffer );
		if (depthTexture) SDL_ReleaseGPUTexture( device, depthTexture );
		if (msaaTexture) SDL_ReleaseGPUTexture( device, msaaTexture );
		GiveBackGpuDevice();
		device = NULL;
	}

	void Resize( int, int )
	{
		// DrawFrame asks the window each time
	}

	// The whole window, except in the Mac's full screen: there the picture keeps the window's shape,
	// with black bars, as the classic one does (StuntCarRacer.cpp, ApplyScreenSize)
	void ChooseArea( int w, int h )
	{
		left = top = 0;
		width = w;
		height = h;
#ifdef __APPLE__
		if (PlatformIsFullscreen())
		{
			float aspect = wideScreen ? (800.0f / 480.0f) : (4.0f / 3.0f);
			if (w > h * aspect)
				width = static_cast<int>(h * aspect + 0.5f);
			else
				height = static_cast<int>(w / aspect + 0.5f);
			left = (w - width) / 2;
			top = (h - height) / 2;
		}
#endif
	}

	bool CreateTextPipeline( void )
	{
		SDL_GPUShader *vs = CreateGpuShader( device, "text_vert", SDL_GPU_SHADERSTAGE_VERTEX, 0, 1 );
		SDL_GPUShader *fs = CreateGpuShader( device, "text_frag", SDL_GPU_SHADERSTAGE_FRAGMENT, 1, 1 );
		if (!vs || !fs)
			return false;

		SDL_GPUVertexBufferDescription buffer;
		SDL_zero( buffer );
		buffer.slot = 0;
		buffer.pitch = sizeof(TextVertex);
		buffer.input_rate = SDL_GPU_VERTEXINPUTRATE_VERTEX;
		SDL_GPUVertexAttribute attributes[2];
		SDL_zero( attributes );
		attributes[0].location = 0;
		attributes[0].format = SDL_GPU_VERTEXELEMENTFORMAT_FLOAT2;
		attributes[0].offset = 0;
		attributes[1].location = 1;
		attributes[1].format = SDL_GPU_VERTEXELEMENTFORMAT_FLOAT2;
		attributes[1].offset = 2 * sizeof(float);

		SDL_GPUColorTargetDescription target;
		SDL_zero( target );
		target.format = SDL_GetGPUSwapchainTextureFormat( device, window );
		target.blend_state.enable_blend = true;
		target.blend_state.src_color_blendfactor = SDL_GPU_BLENDFACTOR_SRC_ALPHA;
		target.blend_state.dst_color_blendfactor = SDL_GPU_BLENDFACTOR_ONE_MINUS_SRC_ALPHA;
		target.blend_state.color_blend_op = SDL_GPU_BLENDOP_ADD;
		target.blend_state.src_alpha_blendfactor = SDL_GPU_BLENDFACTOR_ONE;
		target.blend_state.dst_alpha_blendfactor = SDL_GPU_BLENDFACTOR_ONE_MINUS_SRC_ALPHA;
		target.blend_state.alpha_blend_op = SDL_GPU_BLENDOP_ADD;

		SDL_GPUGraphicsPipelineCreateInfo info;
		SDL_zero( info );
		info.vertex_shader = vs;
		info.fragment_shader = fs;
		info.vertex_input_state.vertex_buffer_descriptions = &buffer;
		info.vertex_input_state.num_vertex_buffers = 1;
		info.vertex_input_state.vertex_attributes = attributes;
		info.vertex_input_state.num_vertex_attributes = 2;
		info.primitive_type = SDL_GPU_PRIMITIVETYPE_TRIANGLELIST;
		info.rasterizer_state.cull_mode = SDL_GPU_CULLMODE_NONE;
		info.target_info.color_target_descriptions = &target;
		info.target_info.num_color_targets = 1;
		info.target_info.has_depth_stencil_target = true;
		info.target_info.depth_stencil_format = depthFormat;
		info.multisample_state.sample_count = sampleCount;
		textPipeline = SDL_CreateGPUGraphicsPipeline( device, &info );
		SDL_ReleaseGPUShader( device, vs );
		SDL_ReleaseGPUShader( device, fs );

		SDL_GPUSamplerCreateInfo samplerInfo;
		SDL_zero( samplerInfo );
		samplerInfo.min_filter = SDL_GPU_FILTER_LINEAR;
		samplerInfo.mag_filter = SDL_GPU_FILTER_LINEAR;
		samplerInfo.mipmap_mode = SDL_GPU_SAMPLERMIPMAPMODE_LINEAR;
		samplerInfo.address_mode_u = SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE;
		samplerInfo.address_mode_v = SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE;
		samplerInfo.address_mode_w = SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE;
		sampler = SDL_CreateGPUSampler( device, &samplerInfo );
		return textPipeline && sampler;
	}

	// The best depth format and edge smoothing the GPU has for the window
	void ChooseFormats( void )
	{
		const SDL_GPUTextureFormat depths[] = { SDL_GPU_TEXTUREFORMAT_D32_FLOAT, SDL_GPU_TEXTUREFORMAT_D24_UNORM,
												SDL_GPU_TEXTUREFORMAT_D16_UNORM };
		for (size_t i = 0; i < sizeof(depths) / sizeof(depths[0]); i++)
			if (SDL_GPUTextureSupportsFormat( device, depths[i], SDL_GPU_TEXTURETYPE_2D, SDL_GPU_TEXTUREUSAGE_DEPTH_STENCIL_TARGET ))
			{
				depthFormat = depths[i];
				break;
			}
		// The shadow maps are drawn to and then sampled
		const SDL_GPUTextureFormat shadowDepths[] = { SDL_GPU_TEXTUREFORMAT_D32_FLOAT, SDL_GPU_TEXTUREFORMAT_D16_UNORM };
		for (size_t i = 0; i < sizeof(shadowDepths) / sizeof(shadowDepths[0]); i++)
			if (SDL_GPUTextureSupportsFormat( device, shadowDepths[i], SDL_GPU_TEXTURETYPE_2D,
											  SDL_GPU_TEXTUREUSAGE_DEPTH_STENCIL_TARGET | SDL_GPU_TEXTUREUSAGE_SAMPLER ))
			{
				shadowFormat = shadowDepths[i];
				break;
			}
		SDL_GPUTextureFormat colourFormat = SDL_GetGPUSwapchainTextureFormat( device, window );
		if (GL_MSAA &&		// not --nomsaa (platform/window.h)
			SDL_GPUTextureSupportsSampleCount( device, colourFormat, SDL_GPU_SAMPLECOUNT_4 ) &&
			SDL_GPUTextureSupportsSampleCount( device, depthFormat, SDL_GPU_SAMPLECOUNT_4 ))
			sampleCount = SDL_GPU_SAMPLECOUNT_4;
	}

	// road: with a second buffer of RoadPlace, one for each vertex
	SDL_GPUGraphicsPipeline *CreateSolidPipeline( SDL_GPUShader *vs, SDL_GPUShader *fs, bool depthTest, bool depthWrite,
												  bool road = false )
	{
		SDL_GPUVertexBufferDescription buffers[2];
		SDL_zero( buffers );
		buffers[0].pitch = sizeof(SolidVertex);
		buffers[0].input_rate = SDL_GPU_VERTEXINPUTRATE_VERTEX;
		buffers[1].slot = 1;
		buffers[1].pitch = sizeof(RoadPlace);
		buffers[1].input_rate = SDL_GPU_VERTEXINPUTRATE_VERTEX;
		SDL_GPUVertexAttribute attributes[4];
		SDL_zero( attributes );
		attributes[0].location = 0;
		attributes[0].format = SDL_GPU_VERTEXELEMENTFORMAT_FLOAT3;
		attributes[1].location = 1;
		attributes[1].format = SDL_GPU_VERTEXELEMENTFORMAT_FLOAT3;
		attributes[1].offset = 3 * sizeof(float);
		attributes[2].location = 2;
		attributes[2].format = SDL_GPU_VERTEXELEMENTFORMAT_FLOAT4;
		attributes[2].offset = 6 * sizeof(float);
		attributes[3].location = 3;
		attributes[3].buffer_slot = 1;
		attributes[3].format = SDL_GPU_VERTEXELEMENTFORMAT_FLOAT4;

		SDL_GPUColorTargetDescription target;
		SDL_zero( target );
		target.format = SDL_GetGPUSwapchainTextureFormat( device, window );

		SDL_GPUGraphicsPipelineCreateInfo info;
		SDL_zero( info );
		info.vertex_shader = vs;
		info.fragment_shader = fs;
		info.vertex_input_state.vertex_buffer_descriptions = buffers;
		info.vertex_input_state.num_vertex_buffers = road ? 2 : 1;
		info.vertex_input_state.vertex_attributes = attributes;
		info.vertex_input_state.num_vertex_attributes = road ? 4 : 3;
		info.primitive_type = SDL_GPU_PRIMITIVETYPE_TRIANGLELIST;
		info.rasterizer_state.cull_mode = SDL_GPU_CULLMODE_NONE;
		info.multisample_state.sample_count = sampleCount;
		info.depth_stencil_state.enable_depth_test = depthTest;
		info.depth_stencil_state.enable_depth_write = depthWrite;
		info.depth_stencil_state.compare_op = SDL_GPU_COMPAREOP_GREATER_OR_EQUAL;	// reversed depth: nearer is larger
		info.target_info.color_target_descriptions = &target;
		info.target_info.num_color_targets = 1;
		info.target_info.has_depth_stencil_target = true;
		info.target_info.depth_stencil_format = depthFormat;
		return SDL_CreateGPUGraphicsPipeline( device, &info );
	}

	bool CreateSolidPipelines( void )
	{
		SDL_GPUShader *vs = CreateGpuShader( device, "solid_vert", SDL_GPU_SHADERSTAGE_VERTEX, 0, 1 );
		// the fragment shaders sample the two shadow maps
		SDL_GPUShader *fs = CreateGpuShader( device, "solid_frag", SDL_GPU_SHADERSTAGE_FRAGMENT, 2, 1 );
		SDL_GPUShader *groundFs = CreateGpuShader( device, "ground_frag", SDL_GPU_SHADERSTAGE_FRAGMENT, 2, 1 );
		SDL_GPUShader *trackVs = CreateGpuShader( device, "track_vert", SDL_GPU_SHADERSTAGE_VERTEX, 0, 1 );
		SDL_GPUShader *trackFs = CreateGpuShader( device, "track_frag", SDL_GPU_SHADERSTAGE_FRAGMENT, 2, 1 );
		SDL_GPUShader *skyVs = CreateGpuShader( device, "sky_vert", SDL_GPU_SHADERSTAGE_VERTEX, 0, 0 );
		SDL_GPUShader *skyFs = CreateGpuShader( device, "sky_frag", SDL_GPU_SHADERSTAGE_FRAGMENT, 0, 1 );
		if (vs && fs && groundFs && trackVs && trackFs && skyVs && skyFs)
		{
			trackPipeline = CreateSolidPipeline( trackVs, trackFs, true, true, true );
			skyPipeline = CreateSolidPipeline( skyVs, skyFs, false, false );
			groundPipeline = CreateSolidPipeline( vs, groundFs, true, false );
			solidPipeline = CreateSolidPipeline( vs, fs, true, true );
		}
		if (vs) SDL_ReleaseGPUShader( device, vs );
		if (fs) SDL_ReleaseGPUShader( device, fs );
		if (groundFs) SDL_ReleaseGPUShader( device, groundFs );
		if (trackVs) SDL_ReleaseGPUShader( device, trackVs );
		if (trackFs) SDL_ReleaseGPUShader( device, trackFs );
		if (skyVs) SDL_ReleaseGPUShader( device, skyVs );
		if (skyFs) SDL_ReleaseGPUShader( device, skyFs );
		return skyPipeline && groundPipeline && solidPipeline && trackPipeline;
	}

	SDL_GPUTexture *CreateShadowMap( Uint32 size )
	{
		SDL_GPUTextureCreateInfo info;
		SDL_zero( info );
		info.type = SDL_GPU_TEXTURETYPE_2D;
		info.format = shadowFormat;
		info.usage = SDL_GPU_TEXTUREUSAGE_DEPTH_STENCIL_TARGET | SDL_GPU_TEXTUREUSAGE_SAMPLER;
		info.width = info.height = size;
		info.layer_count_or_depth = 1;
		info.num_levels = 1;
		info.sample_count = SDL_GPU_SAMPLECOUNT_1;
		return SDL_CreateGPUTexture( device, &info );
	}

	// The shadow maps, a sampler that compares with them, and the pipeline that draws them
	bool CreateShadows( void )
	{
		shadowNearMap = CreateShadowMap( SHADOW_NEAR_SIZE );
		shadowFarMap = CreateShadowMap( SHADOW_FAR_SIZE );
		shadowCockpitMap = CreateShadowMap( SHADOW_COCKPIT_SIZE );

		SDL_GPUSamplerCreateInfo samplerInfo;
		SDL_zero( samplerInfo );
		samplerInfo.min_filter = samplerInfo.mag_filter = SDL_GPU_FILTER_LINEAR;	// blends four comparisons: softer edges
		samplerInfo.mipmap_mode = SDL_GPU_SAMPLERMIPMAPMODE_NEAREST;
		samplerInfo.address_mode_u = samplerInfo.address_mode_v = samplerInfo.address_mode_w = SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE;
		samplerInfo.enable_compare = true;
		samplerInfo.compare_op = SDL_GPU_COMPAREOP_LESS_OR_EQUAL;		// 1 (sunlit) where the point is no further from the sun than the map
		shadowSampler = SDL_CreateGPUSampler( device, &samplerInfo );

		SDL_GPUShader *vs = CreateGpuShader( device, "shadow_vert", SDL_GPU_SHADERSTAGE_VERTEX, 0, 1 );
		SDL_GPUShader *fs = CreateGpuShader( device, "shadow_frag", SDL_GPU_SHADERSTAGE_FRAGMENT, 0, 0 );
		if (vs && fs)
		{
			SDL_GPUVertexBufferDescription buffer;
			SDL_zero( buffer );
			buffer.pitch = sizeof(SolidVertex);
			buffer.input_rate = SDL_GPU_VERTEXINPUTRATE_VERTEX;
			SDL_GPUVertexAttribute position;
			SDL_zero( position );
			position.format = SDL_GPU_VERTEXELEMENTFORMAT_FLOAT3;

			SDL_GPUGraphicsPipelineCreateInfo info;
			SDL_zero( info );
			info.vertex_shader = vs;
			info.fragment_shader = fs;
			info.vertex_input_state.vertex_buffer_descriptions = &buffer;
			info.vertex_input_state.num_vertex_buffers = 1;
			info.vertex_input_state.vertex_attributes = &position;
			info.vertex_input_state.num_vertex_attributes = 1;
			info.primitive_type = SDL_GPU_PRIMITIVETYPE_TRIANGLELIST;
			info.rasterizer_state.cull_mode = SDL_GPU_CULLMODE_NONE;
			// pushed a little away from the sun, so surfaces don't shadow themselves
			info.rasterizer_state.enable_depth_bias = true;
			info.rasterizer_state.depth_bias_constant_factor = 2.0f;
			info.rasterizer_state.depth_bias_slope_factor = 2.0f;
			info.depth_stencil_state.enable_depth_test = true;
			info.depth_stencil_state.enable_depth_write = true;
			info.depth_stencil_state.compare_op = SDL_GPU_COMPAREOP_LESS_OR_EQUAL;
			info.target_info.num_color_targets = 0;
			info.target_info.has_depth_stencil_target = true;
			info.target_info.depth_stencil_format = shadowFormat;
			shadowPipeline = SDL_CreateGPUGraphicsPipeline( device, &info );
		}
		if (vs) SDL_ReleaseGPUShader( device, vs );
		if (fs) SDL_ReleaseGPUShader( device, fs );
		return shadowNearMap && shadowFarMap && shadowCockpitMap && shadowSampler && shadowPipeline;
	}

	Mesh UploadMesh( const SolidVertex *vertices, Uint32 count )
	{
		return UploadVertices( vertices, count, sizeof(SolidVertex) );
	}

	// The detailed models' pipelines: drawn with their materials, and into the shadow maps
	bool CreateModelPipelines( void )
	{
		SDL_GPUShader *vs = CreateGpuShader( device, "model_vert", SDL_GPU_SHADERSTAGE_VERTEX, 0, 1 );
		// the two shadow maps, the instruments and the cockpit's shadow map; the atmosphere and the model's own values
		SDL_GPUShader *fs = CreateGpuShader( device, "model_frag", SDL_GPU_SHADERSTAGE_FRAGMENT, 4, 2 );
		SDL_GPUShader *shadowVs = CreateGpuShader( device, "shadow_vert", SDL_GPU_SHADERSTAGE_VERTEX, 0, 1 );
		SDL_GPUShader *shadowFs = CreateGpuShader( device, "shadow_frag", SDL_GPU_SHADERSTAGE_FRAGMENT, 0, 0 );
		SDL_GPUShader *flameFs = CreateGpuShader( device, "flame_frag", SDL_GPU_SHADERSTAGE_FRAGMENT, 0, 2 );
		if (vs && fs && shadowVs && shadowFs && flameFs)
		{
			SDL_GPUVertexBufferDescription buffer;
			SDL_zero( buffer );
			buffer.pitch = sizeof(ModelVertex);
			buffer.input_rate = SDL_GPU_VERTEXINPUTRATE_VERTEX;
			SDL_GPUVertexAttribute attributes[5];
			SDL_zero( attributes );
			const SDL_GPUVertexElementFormat formats[5] = { SDL_GPU_VERTEXELEMENTFORMAT_FLOAT3, SDL_GPU_VERTEXELEMENTFORMAT_FLOAT3,
				SDL_GPU_VERTEXELEMENTFORMAT_FLOAT3, SDL_GPU_VERTEXELEMENTFORMAT_FLOAT3, SDL_GPU_VERTEXELEMENTFORMAT_FLOAT4 };
			for (Uint32 i = 0; i < 5; i++)
			{
				attributes[i].location = i;
				attributes[i].format = formats[i];
				attributes[i].offset = i * 3 * sizeof(float);
			}
			SDL_GPUColorTargetDescription target;
			SDL_zero( target );
			target.format = SDL_GetGPUSwapchainTextureFormat( device, window );

			SDL_GPUGraphicsPipelineCreateInfo info;
			SDL_zero( info );
			info.vertex_shader = vs;
			info.fragment_shader = fs;
			info.vertex_input_state.vertex_buffer_descriptions = &buffer;
			info.vertex_input_state.num_vertex_buffers = 1;
			info.vertex_input_state.vertex_attributes = attributes;
			info.vertex_input_state.num_vertex_attributes = 5;
			info.primitive_type = SDL_GPU_PRIMITIVETYPE_TRIANGLELIST;
			info.rasterizer_state.cull_mode = SDL_GPU_CULLMODE_NONE;
			info.multisample_state.sample_count = sampleCount;
			info.depth_stencil_state.enable_depth_test = true;
			info.depth_stencil_state.enable_depth_write = true;
			info.depth_stencil_state.compare_op = SDL_GPU_COMPAREOP_GREATER_OR_EQUAL;
			info.target_info.color_target_descriptions = &target;
			info.target_info.num_color_targets = 1;
			info.target_info.has_depth_stencil_target = true;
			info.target_info.depth_stencil_format = depthFormat;
			modelPipeline = SDL_CreateGPUGraphicsPipeline( device, &info );

			// The flames: added on, seen through each other (no depth written)
			SDL_GPUColorTargetDescription glow = target;
			glow.blend_state.enable_blend = true;
			glow.blend_state.src_color_blendfactor = SDL_GPU_BLENDFACTOR_ONE;
			glow.blend_state.dst_color_blendfactor = SDL_GPU_BLENDFACTOR_ONE;
			glow.blend_state.color_blend_op = SDL_GPU_BLENDOP_ADD;
			glow.blend_state.src_alpha_blendfactor = SDL_GPU_BLENDFACTOR_ZERO;
			glow.blend_state.dst_alpha_blendfactor = SDL_GPU_BLENDFACTOR_ONE;
			glow.blend_state.alpha_blend_op = SDL_GPU_BLENDOP_ADD;
			SDL_GPUGraphicsPipelineCreateInfo flame = info;
			flame.fragment_shader = flameFs;
			flame.depth_stencil_state.enable_depth_write = false;
			flame.target_info.color_target_descriptions = &glow;
			flamePipeline = SDL_CreateGPUGraphicsPipeline( device, &flame );

			// The shadows: positions only
			SDL_GPUGraphicsPipelineCreateInfo shadow;
			SDL_zero( shadow );
			shadow.vertex_shader = shadowVs;
			shadow.fragment_shader = shadowFs;
			shadow.vertex_input_state.vertex_buffer_descriptions = &buffer;
			shadow.vertex_input_state.num_vertex_buffers = 1;
			shadow.vertex_input_state.vertex_attributes = attributes;
			shadow.vertex_input_state.num_vertex_attributes = 1;
			shadow.primitive_type = SDL_GPU_PRIMITIVETYPE_TRIANGLELIST;
			shadow.rasterizer_state.cull_mode = SDL_GPU_CULLMODE_NONE;
			shadow.rasterizer_state.enable_depth_bias = true;
			shadow.rasterizer_state.depth_bias_constant_factor = 2.0f;
			shadow.rasterizer_state.depth_bias_slope_factor = 2.0f;
			shadow.depth_stencil_state.enable_depth_test = true;
			shadow.depth_stencil_state.enable_depth_write = true;
			shadow.depth_stencil_state.compare_op = SDL_GPU_COMPAREOP_LESS_OR_EQUAL;
			shadow.target_info.has_depth_stencil_target = true;
			shadow.target_info.depth_stencil_format = shadowFormat;
			modelShadowPipeline = SDL_CreateGPUGraphicsPipeline( device, &shadow );
		}
		if (vs) SDL_ReleaseGPUShader( device, vs );
		if (fs) SDL_ReleaseGPUShader( device, fs );
		if (shadowVs) SDL_ReleaseGPUShader( device, shadowVs );
		if (shadowFs) SDL_ReleaseGPUShader( device, shadowFs );
		if (flameFs) SDL_ReleaseGPUShader( device, flameFs );
		return modelPipeline && modelShadowPipeline && flamePipeline;
	}

	// A mesh in a GPU buffer of its own, copied there now
	Mesh UploadVertices( const void *vertices, Uint32 count, Uint32 stride )
	{
		Mesh mesh = { NULL, 0 };
		if (!count)
			return mesh;
		Uint32 size = count * stride;
		SDL_GPUBufferCreateInfo info;
		SDL_zero( info );
		info.usage = SDL_GPU_BUFFERUSAGE_VERTEX;
		info.size = size;
		mesh.buffer = SDL_CreateGPUBuffer( device, &info );
		SDL_GPUTransferBufferCreateInfo transferInfo;
		SDL_zero( transferInfo );
		transferInfo.usage = SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD;
		transferInfo.size = size;
		SDL_GPUTransferBuffer *upload = SDL_CreateGPUTransferBuffer( device, &transferInfo );
		if (!mesh.buffer || !upload)
		{
			if (upload) SDL_ReleaseGPUTransferBuffer( device, upload );
			return mesh;
		}
		memcpy( SDL_MapGPUTransferBuffer( device, upload, false ), vertices, size );
		SDL_UnmapGPUTransferBuffer( device, upload );
		SDL_GPUCommandBuffer *cmd = SDL_AcquireGPUCommandBuffer( device );
		SDL_GPUCopyPass *copy = SDL_BeginGPUCopyPass( cmd );
		SDL_GPUTransferBufferLocation from = { upload, 0 };
		SDL_GPUBufferRegion to = { mesh.buffer, 0, size };
		SDL_UploadToGPUBuffer( copy, &from, &to, false );
		SDL_EndGPUCopyPass( copy );
		SDL_SubmitGPUCommandBuffer( cmd );
		SDL_ReleaseGPUTransferBuffer( device, upload );
		mesh.vertices = count;
		return mesh;
	}

	Mesh UploadModel( const std::vector<ModelVertex> &vertices )
	{
		return UploadVertices( vertices.data(), static_cast<Uint32>(vertices.size()), sizeof(ModelVertex) );
	}

	void ReleaseMesh( Mesh &mesh )
	{
		if (mesh.buffer)
			SDL_ReleaseGPUBuffer( device, mesh.buffer );
		mesh.buffer = NULL;
		mesh.vertices = 0;
	}

	// The detailed car: its body and its two sizes of wheel, both cars alike. Without its file, or
	// with the setting off, the simple one.
	void UpdateCar( bool superLeague )
	{
		const bool models = GetSetting(SETTING_MODELS) != 0;
		if ((carBody.buffer || car.buffer) && superLeague == carBuiltSuperLeague && models == carBuiltModels)
			return;
		Mesh *parts[] = { &car, &carBody, &frontWheel, &rearWheel, &carFlame };
		for (size_t i = 0; i < sizeof(parts) / sizeof(parts[0]); i++)
			ReleaseMesh( *parts[i] );
		carBuiltSuperLeague = superLeague;
		carBuiltModels = models;
		if (!models || !LoadCarModel( CAR_MODEL_FILE, carModel, superLeague ))
		{
			BuildSimpleCar( superLeague );
			return;
		}
		carBody = UploadModel( carModel.body );
		frontWheel = UploadModel( carModel.frontWheel );
		rearWheel = UploadModel( carModel.rearWheel );
		carFlame = UploadModel( carModel.flame );
	}

	// Where a car's wheels are, turned by how far it has rolled: the left ones mirrored, so their
	// outsides face out
	glm::mat4 WheelMatrix( const glm::mat4 &car, int w, float distance )
	{
		glm::mat4 m = glm::translate( car, carModel.wheelCentre[w] );
		if (carModel.wheelCentre[w].x < 0.0f)
			m = glm::scale( m, glm::vec3( -1.0f, 1.0f, 1.0f ) );
		return glm::rotate( m, distance / carModel.wheelRadius[w], glm::vec3( 1.0f, 0.0f, 0.0f ) );
	}

	// How far a car has rolled since the last picture: along its own forward direction
	void Roll( WheelSpin &spin, const glm::mat4 &car )
	{
		if (!carBody.buffer)
			return;
		glm::vec3 at = glm::vec3( car[3] );
		glm::vec3 forward = glm::normalize( glm::mat3( car ) * glm::vec3( 0.0f, 0.0f, 1.0f ) );
		if (spin.known)
		{
			float moved = glm::dot( at - spin.last, forward );
			if (fabsf( moved ) < 400.0f)		// not when it's put back on the track
				// starting again after a whole number of turns of both sizes of wheel (whole cm), so they don't jump
				spin.distance = fmodf( spin.distance + moved, 2 * kPi * roundf( carModel.wheelRadius[0] ) * roundf( carModel.wheelRadius[2] ) );
		}
		spin.known = true;
		spin.last = at;
	}

	// The simple car, as the classic one (Car.cpp, CreateCarInVB): a wedge between its wheels, in the same
	// colours, both cars alike. The wheels are round here, where the classic draws them as squares:
	// tyres the size of those squares, centred on them, with a hub on the outside.
	void BuildSimpleCar( bool superLeague )
	{
		const float W = VCAR_WIDTH, H = VCAR_HEIGHT, L = VCAR_LENGTH;
		const float body[8][3] = {
			{ -W / 4, -H / 8, -L / 2 }, { -3 * W / 16, H / 4, -L / 2 }, { 3 * W / 16, H / 4, -L / 2 }, { W / 4, -H / 8, -L / 2 },	// rear
			{ -W / 4, -H / 8, L / 2 }, { -W / 4, 0, L / 2 }, { W / 4, 0, L / 2 }, { W / 4, -H / 8, L / 2 } };						// front
		unsigned sides = TrackColour( SCR_BASE + (superLeague ? 21 : 12) );
		unsigned ends = TrackColour( SCR_BASE + (superLeague ? 20 : 10) );
		unsigned top = TrackColour( SCR_BASE + 15 );
		unsigned bottom = TrackColour( SCR_BASE + (superLeague ? 19 : 9) );
		const unsigned TYRE = 0x1c1c1e, HUB = 0x8c8c90;

		const int SEGMENTS = 20;
		SolidVertex vertices[36 + 4 * SEGMENTS * 18], *out = vertices;	// body; per wheel segment: tread, inside, hub, ring
		SolidVertex b[8];
		for (int k = 0; k < 8; k++)
			b[k] = MakeVertex( body[k][0], body[k][1], body[k][2], 0 );
		AddQuad( out, Recolour( b[4], sides ), Recolour( b[5], sides ), Recolour( b[1], sides ), Recolour( b[0], sides ) );	// left
		AddQuad( out, Recolour( b[3], sides ), Recolour( b[2], sides ), Recolour( b[6], sides ), Recolour( b[7], sides ) );	// right
		AddQuad( out, Recolour( b[0], ends ), Recolour( b[1], ends ), Recolour( b[2], ends ), Recolour( b[3], ends ) );		// back
		AddQuad( out, Recolour( b[7], ends ), Recolour( b[6], ends ), Recolour( b[5], ends ), Recolour( b[4], ends ) );		// front
		AddQuad( out, Recolour( b[1], top ), Recolour( b[5], top ), Recolour( b[6], top ), Recolour( b[2], top ) );			// top
		AddQuad( out, Recolour( b[3], bottom ), Recolour( b[7], bottom ), Recolour( b[4], bottom ), Recolour( b[0], bottom ) );	// bottom

		// Wheels: across x from inner to outer, centred at height -H/8, radius H/8
		const float radius = H / 8, centreY = -H / 8;
		for (int w = 0; w < 4; w++)
		{
			float side = (w & 1) ? 1.0f : -1.0f;
			float inner = side * W / 4, outer = side * W / 2;
			float z = (w & 2) ? L / 2 : -L / 2;
			SolidVertex innerCentre = MakeVertex( inner, centreY, z, TYRE ), outerCentre = MakeVertex( outer, centreY, z, HUB );
			for (int s = 0; s < SEGMENTS; s++)
			{
				float a0 = 2 * kPi * s / SEGMENTS, a1 = 2 * kPi * (s + 1) / SEGMENTS;
				float y0 = centreY + radius * cosf( a0 ), z0 = z + radius * sinf( a0 );
				float y1 = centreY + radius * cosf( a1 ), z1 = z + radius * sinf( a1 );
				AddQuad( out, MakeVertex( inner, y0, z0, TYRE ), MakeVertex( outer, y0, z0, TYRE ),
						 MakeVertex( outer, y1, z1, TYRE ), MakeVertex( inner, y1, z1, TYRE ) );				// tread
				AddTriangle( out, innerCentre, MakeVertex( inner, y1, z1, TYRE ), MakeVertex( inner, y0, z0, TYRE ) );
				// the outside: the hub, and a ring of tyre round it
				float hy0 = centreY + 0.55f * radius * cosf( a0 ), hz0 = z + 0.55f * radius * sinf( a0 );
				float hy1 = centreY + 0.55f * radius * cosf( a1 ), hz1 = z + 0.55f * radius * sinf( a1 );
				AddTriangle( out, outerCentre, MakeVertex( outer, hy0, hz0, HUB ), MakeVertex( outer, hy1, hz1, HUB ) );
				AddQuad( out, MakeVertex( outer, hy0, hz0, TYRE ), MakeVertex( outer, y0, z0, TYRE ),
						 MakeVertex( outer, y1, z1, TYRE ), MakeVertex( outer, hy1, hz1, TYRE ) );
			}
		}
		car = UploadMesh( vertices, static_cast<Uint32>(out - vertices) );
	}

	void CreateStaticMeshes( void )
	{
		// The sky: the whole picture, in clip space (sky.frag colours it)
		SolidVertex s[6], *out = s;
		AddQuad( out, MakeVertex( -1, 1, 0, 0 ), MakeVertex( 1, 1, 0, 0 ), MakeVertex( 1, -1, 0, 0 ), MakeVertex( -1, -1, 0, 0 ) );
		sky = UploadMesh( s, 6 );

		SolidVertex gr[6];
		out = gr;
		AddQuad( out, MakeVertex( -WORLD_SIZE, 1.0f, -WORLD_SIZE, GROUND ), MakeVertex( WORLD_SIZE, 1.0f, -WORLD_SIZE, GROUND ),
				 MakeVertex( WORLD_SIZE, 1.0f, WORLD_SIZE, GROUND ), MakeVertex( -WORLD_SIZE, 1.0f, WORLD_SIZE, GROUND ) );
		ground = UploadMesh( gr, 6 );
	}

	// The track, from the game's track pieces: each piece has four corners per cross-section
	// (0 road left, 1 road right, 2 bottom left, 3 bottom right), in the game's colours
	void UpdateTrack( const GameState &state )
	{
		// The game raises and lowers the Draw Bridge as it runs (Track.cpp, MoveDrawBridge)
		const bool another = state.race.track != trackBuiltFor || state.race.super_league != trackBuiltSuperLeague;
		if (!another && state.race.track != DRAW_BRIDGE)
			return;

		long count = 0;
		const TRACK_PIECE *pieces = TrackPieces( &count );
		std::vector<RoadSection> road;
		size_t afterStart = 0;
		for (long p = 0; state.race.track >= 0 && p < count; p++)
			for (long s = 0; pieces[p].coords && s < pieces[p].numSegments; s++)
			{
				const COORD_3D *c = pieces[p].coords + s * 4;
				glm::vec3 at( static_cast<float>(pieces[p].x << PIECE_SHIFT), static_cast<float>(pieces[p].y << PIECE_SHIFT), static_cast<float>(pieces[p].z << PIECE_SHIFT) );
				RoadSection section = { at + glm::vec3( c[0].x, c[0].y / 4.0f, c[0].z ), at + glm::vec3( c[1].x, c[1].y / 4.0f, c[1].z ), 0.0f, 0.0f, 0.5f, 0.0f };
				road.push_back( section );
				if (p == state.race.start_piece && s == pieces[p].numSegments - 1)
					afterStart = road.size();
			}
		if (another)
		{
			// Where the racing line runs and how much rubber is on it
			LayRubber( road, road.empty() ? 0 : afterStart % road.size() );
			sections = road;
			highestRoad = 0.0f;		// kept while the bridge moves, so that the altimeter's scale stays put
		}
		else
		{
			// The same road at another height: the rubber stays where it was laid
			bool moved = false;
			for (size_t i = 0; i < sections.size() && i < road.size(); i++)
			{
				moved = moved || sections[i].left != road[i].left || sections[i].right != road[i].right;
				sections[i].left = road[i].left;
				sections[i].right = road[i].right;
			}
			if (!moved)
				return;
		}

		if (state.race.track != trackBuiltFor)
			BuildCountryside( state.race.track );
		ReleaseMesh( track );
		ReleaseMesh( trackRoad );
		trackBuiltFor = state.race.track;
		trackBuiltSuperLeague = state.race.super_league;
		if (sections.empty())
			return;
		std::vector<SolidVertex> vertices( sections.size() * ROAD_VERTICES );
		SolidVertex *out = vertices.data();
		std::vector<RoadPlace> places;
		places.reserve( vertices.size() );
		size_t segment = 0;

		for (long p = 0; p < count; p++)
		{
			const TRACK_PIECE &piece = pieces[p];
			if (!piece.coords)
				continue;
			float px = static_cast<float>(piece.x << PIECE_SHIFT);
			float py = static_cast<float>(piece.y << PIECE_SHIFT);
			float pz = static_cast<float>(piece.z << PIECE_SHIFT);
			for (long s = 0; s < piece.numSegments; s++)
			{
				const COORD_3D *c = piece.coords + s * 4;
				bool startLine = (p == state.race.start_piece) && (s == piece.numSegments - 1);
				const RoadSection &from = sections[segment], &to = sections[(segment + 1) % sections.size()];
				segment++;
				// (the width in plan: it's the same all round, where a banked road is wider along its slope)
				float width = glm::distance( glm::vec2( from.left.x, from.left.z ), glm::vec2( from.right.x, from.right.z ) );
				unsigned road = Asphalt( piece.roadColour[s] );
				unsigned sides = TrackColour( piece.sidesColour );
				SolidVertex v[8];
				for (int k = 0; k < 8; k++)		// heights are stored four times larger
					v[k] = MakeVertex( px + c[k].x, py + c[k].y / 4.0f, pz + c[k].z, road );
				for (int k = 0; k < 8; k += 4)
					highestRoad = std::max( highestRoad, std::max( v[k].y, v[k + 1].y ) - 1.0f );	// the ground is at 1

				// The road, with a line down each edge, except on the start line and on the black
				// (steep) segments (Track.cpp, CreateRoadTextureCoordinates). In strips, because where
				// the banking changes the road is a smooth twist, as the game drives on it
				// (Car_Behaviour.cpp, CalculateWorldRoadHeight), and two triangles would fold across it
				bool lines = !startLine && piece.roadColour[s] != SCR_BASE;
				for (int strip = 0; strip < ROAD_STRIPS + 2; strip++)
				{
					bool edge = strip == 0 || strip == ROAD_STRIPS + 1;		// under the lines
					float a = strip == 0 ? 0.0f : ROAD_LINE_WIDTH + (1.0f - 2.0f * ROAD_LINE_WIDTH) * (strip - 1) / ROAD_STRIPS;
					float b = strip == ROAD_STRIPS + 1 ? 1.0f : ROAD_LINE_WIDTH + (1.0f - 2.0f * ROAD_LINE_WIDTH) * strip / ROAD_STRIPS;
					SolidVertex q[4] = { Mix( v[0], v[1], a ), Mix( v[4], v[5], a ), Mix( v[4], v[5], b ), Mix( v[0], v[1], b ) };
					if (startLine || (lines && edge))
						for (int k = 0; k < 4; k++)
							q[k] = Recolour( q[k], startLine ? START_LINE : ROAD_LINES[(piece.initialColour + s) & 1], PAINT_GRAIN );
					AddQuad( out, q[0], q[1], q[2], q[3] );
					RoadPlace at[4] = { { (a - from.line) * width, from.along, from.rubber, a }, { (a - to.line) * width, from.along + from.length, to.rubber, a },
										{ (b - to.line) * width, from.along + from.length, to.rubber, b }, { (b - from.line) * width, from.along, from.rubber, b } };
					const RoadPlace corners[6] = { at[0], at[1], at[2], at[0], at[2], at[3] };		// AddQuad's order
					places.insert( places.end(), corners, corners + 6 );
				}
				AddQuad( out, Recolour( v[0], sides, SIDE_GRAIN ), Recolour( v[2], sides, SIDE_GRAIN ),
						 Recolour( v[6], sides, SIDE_GRAIN ), Recolour( v[4], sides, SIDE_GRAIN ) );
				AddQuad( out, Recolour( v[5], sides, SIDE_GRAIN ), Recolour( v[7], sides, SIDE_GRAIN ),
						 Recolour( v[3], sides, SIDE_GRAIN ), Recolour( v[1], sides, SIDE_GRAIN ) );
				places.resize( static_cast<size_t>(out - vertices.data()) );		// the sides: no rubber
			}
		}
		track = UploadMesh( vertices.data(), static_cast<Uint32>(out - vertices.data()) );
		trackRoad = UploadVertices( places.data(), static_cast<Uint32>(places.size()), sizeof(RoadPlace) );
	}

	// The scenery round the track (sections), the same each time for each track
	void BuildCountryside( long forTrack )
	{
		ReleaseMesh( scenery );
		std::vector<glm::vec2> edges;
		for (size_t i = 0; i < sections.size(); i++)
		{
			edges.push_back( glm::vec2( sections[i].left.x, sections[i].left.z ) );
			edges.push_back( glm::vec2( sections[i].right.x, sections[i].right.z ) );
		}
		std::vector<ModelVertex> vertices;
		BuildScenery( edges, static_cast<unsigned>(forTrack), vertices, sceneryTiles );
		if (!vertices.empty())
			scenery = UploadModel( vertices );
	}

	// The depth buffer and the multisampled picture, at the window's size
	void UpdateTargets( Uint32 w, Uint32 h )
	{
		if (depthTexture && w == targetWidth && h == targetHeight)
			return;
		if (depthTexture) SDL_ReleaseGPUTexture( device, depthTexture );
		if (msaaTexture) SDL_ReleaseGPUTexture( device, msaaTexture );
		msaaTexture = NULL;
		SDL_GPUTextureCreateInfo info;
		SDL_zero( info );
		info.type = SDL_GPU_TEXTURETYPE_2D;
		info.width = w;
		info.height = h;
		info.layer_count_or_depth = 1;
		info.num_levels = 1;
		info.sample_count = sampleCount;
		info.format = depthFormat;
		info.usage = SDL_GPU_TEXTUREUSAGE_DEPTH_STENCIL_TARGET;
		depthTexture = SDL_CreateGPUTexture( device, &info );
		if (sampleCount != SDL_GPU_SAMPLECOUNT_1)
		{
			info.format = SDL_GetGPUSwapchainTextureFormat( device, window );
			info.usage = SDL_GPU_TEXTUREUSAGE_COLOR_TARGET;
			msaaTexture = SDL_CreateGPUTexture( device, &info );
		}
		targetWidth = w;
		targetHeight = h;
	}

	// shadowed: the pipeline's fragment shader samples the shadow maps
	// more: a second buffer, if the pipeline has one, with as many vertices
	void DrawMesh( SDL_GPUCommandBuffer *cmd, SDL_GPURenderPass *pass, SDL_GPUGraphicsPipeline *pipeline,
				   const Mesh &mesh, const glm::mat4 &viewProjection, const glm::mat4 &model, bool shadowed, const Mesh *more = NULL )
	{
		if (!mesh.buffer || (more && !more->buffer))
			return;
		SolidUniforms u = { viewProjection, model };
		SDL_BindGPUGraphicsPipeline( pass, pipeline );
		SDL_PushGPUVertexUniformData( cmd, 0, &u, sizeof(u) );
		if (shadowed)
		{
			SDL_GPUTextureSamplerBinding maps[2] = { { shadowNearMap, shadowSampler }, { shadowFarMap, shadowSampler } };
			SDL_BindGPUFragmentSamplers( pass, 0, maps, 2 );
		}
		SDL_GPUBufferBinding bindings[2] = { { mesh.buffer, 0 }, { more ? more->buffer : NULL, 0 } };
		SDL_BindGPUVertexBuffers( pass, 0, bindings, more ? 2 : 1 );
		SDL_DrawGPUPrimitives( pass, mesh.vertices, 1, 0, 0 );
	}

	// What casts shadows: the track and the cars (the player's too when the camera is inside it)
	struct Caster
	{
		const Mesh *mesh;
		glm::mat4 model;
		bool detailed;			// a detailed model (ModelVertex)
	};

	// A car: the simple one, or the detailed one's body and wheels, turned by how far it has rolled
	void AddCarCasters( Caster *casters, int &count, const glm::mat4 &at, float distance )
	{
		Caster simple = { &car, at, false }, body = { &carBody, at, true };
		casters[count++] = carBody.buffer ? body : simple;
		for (int w = 0; w < 4 && carBody.buffer; w++)
		{
			Caster wheel = { w < 2 ? &frontWheel : &rearWheel, WheelMatrix( at, w, distance ), true };
			casters[count++] = wheel;
		}
	}

	// A detailed model, with its materials, ready to draw
	void BindModel( SDL_GPUCommandBuffer *cmd, SDL_GPURenderPass *pass, const Mesh &mesh, const glm::mat4 &viewProjection,
					const glm::mat4 &model, SDL_GPUTexture *instruments )
	{
		SolidUniforms u = { viewProjection, model };
		SDL_BindGPUGraphicsPipeline( pass, modelPipeline );
		SDL_PushGPUVertexUniformData( cmd, 0, &u, sizeof(u) );
		SDL_GPUTextureSamplerBinding maps[4] = { { shadowNearMap, shadowSampler }, { shadowFarMap, shadowSampler },
												 { instruments ? instruments : atlasTexture, sampler }, { shadowCockpitMap, shadowSampler } };
		SDL_BindGPUFragmentSamplers( pass, 0, maps, 4 );
		SDL_GPUBufferBinding binding = { mesh.buffer, 0 };
		SDL_BindGPUVertexBuffers( pass, 0, &binding, 1 );
	}

	void DrawModel( SDL_GPUCommandBuffer *cmd, SDL_GPURenderPass *pass, const Mesh &mesh, const glm::mat4 &viewProjection,
					const glm::mat4 &model, SDL_GPUTexture *instruments )
	{
		if (!mesh.buffer)
			return;
		BindModel( cmd, pass, mesh, viewProjection, model, instruments );
		SDL_DrawGPUPrimitives( pass, mesh.vertices, 1, 0, 0 );
	}

	// Flames, with the uniforms already pushed (ModelParams: boost and time)
	void DrawFlames( SDL_GPURenderPass *pass, SDL_GPUCommandBuffer *cmd, const Mesh &mesh, const glm::mat4 &viewProjection, const glm::mat4 &model )
	{
		if (!mesh.buffer)
			return;
		SolidUniforms u = { viewProjection, model };
		SDL_BindGPUGraphicsPipeline( pass, flamePipeline );
		SDL_PushGPUVertexUniformData( cmd, 0, &u, sizeof(u) );
		SDL_GPUBufferBinding binding = { mesh.buffer, 0 };
		SDL_BindGPUVertexBuffers( pass, 0, &binding, 1 );
		SDL_DrawGPUPrimitives( pass, mesh.vertices, 1, 0, 0 );
	}

	void DrawCar( SDL_GPUCommandBuffer *cmd, SDL_GPURenderPass *pass, const glm::mat4 &viewProjection, const glm::mat4 &at,
				  float distance, const ModelParams &params )
	{
		if (!carBody.buffer)
		{
			DrawMesh( cmd, pass, solidPipeline, car, viewProjection, at, true );
			return;
		}
		SDL_PushGPUFragmentUniformData( cmd, 1, &params, sizeof(params) );
		DrawModel( cmd, pass, carBody, viewProjection, at, NULL );
		for (int w = 0; w < 4; w++)
			DrawModel( cmd, pass, w < 2 ? frontWheel : rearWheel, viewProjection, WheelMatrix( at, w, distance ), NULL );
	}

	// Is any of the box lo to hi inside what matrix sees? (No, if all its corners are beyond the same edge.)
	static bool BoxInView( const glm::mat4 &matrix, const glm::vec3 &lo, const glm::vec3 &hi )
	{
		int outside[6] = { 0, 0, 0, 0, 0, 0 };
		for (int k = 0; k < 8; k++)
		{
			const glm::vec4 p = matrix * glm::vec4( (k & 1) ? hi.x : lo.x, (k & 2) ? hi.y : lo.y, (k & 4) ? hi.z : lo.z, 1.0f );
			outside[0] += p.x < -p.w;
			outside[1] += p.x > p.w;
			outside[2] += p.y < -p.w;
			outside[3] += p.y > p.w;
			outside[4] += p.z < 0.0f;
			outside[5] += p.z > p.w;
		}
		return std::count( outside, outside + 6, 8 ) == 0;
	}

	// The scenery's squares that matrix sees, with the pipeline and uniforms already set
	void DrawSceneryTiles( SDL_GPURenderPass *pass, const glm::mat4 &matrix )
	{
		for (size_t i = 0; i < sceneryTiles.size(); i++)
			if (BoxInView( matrix, sceneryTiles[i].lo, sceneryTiles[i].hi ))
				SDL_DrawGPUPrimitives( pass, sceneryTiles[i].count, 1, sceneryTiles[i].first, 0 );
	}

	// One shadow map: the casters' distance from the sun
	void DrawShadowMap( SDL_GPUCommandBuffer *cmd, SDL_GPUTexture *map, const glm::mat4 &sun, const Caster *casters, int count,
						bool withScenery )
	{
		SDL_GPUDepthStencilTargetInfo depth;
		SDL_zero( depth );
		depth.texture = map;
		depth.clear_depth = 1.0f;
		depth.load_op = SDL_GPU_LOADOP_CLEAR;
		depth.store_op = SDL_GPU_STOREOP_STORE;
		depth.stencil_load_op = SDL_GPU_LOADOP_DONT_CARE;
		depth.stencil_store_op = SDL_GPU_STOREOP_DONT_CARE;
		depth.cycle = true;
		SDL_GPURenderPass *pass = SDL_BeginGPURenderPass( cmd, NULL, 0, &depth );
		for (int i = 0; i < count; i++)
			DrawMesh( cmd, pass, casters[i].detailed ? modelShadowPipeline : shadowPipeline, *casters[i].mesh, sun, casters[i].model, false );
		if (withScenery && scenery.buffer)
		{
			SolidUniforms u = { sun, glm::mat4( 1.0f ) };
			SDL_BindGPUGraphicsPipeline( pass, modelShadowPipeline );
			SDL_PushGPUVertexUniformData( cmd, 0, &u, sizeof(u) );
			SDL_GPUBufferBinding binding = { scenery.buffer, 0 };
			SDL_BindGPUVertexBuffers( pass, 0, &binding, 1 );
			DrawSceneryTiles( pass, sun );
		}
		SDL_EndGPURenderPass( pass );
	}

	// The font at the size the classic text has for this window (15 points at 800 by 480)
	void CloseFont( FontLines &f )
	{
		for (int i = 0; i < MAX_FONT_LINES; i++)
			if (f.lines[i]) { TTF_DestroyText( f.lines[i] ); f.lines[i] = NULL; }
		if (f.font)
			TTF_CloseFont( f.font );
		f.font = NULL;
		f.size = 0;
	}

	void SetFontSize( FontLines &f, int size )
	{
		if (size < 1) size = 1;
		if (f.font && size == f.size)
			return;
		CloseFont( f );
		f.font = TTF_OpenFont( "DejaVuSans-Bold.ttf", static_cast<float>(size) );
		f.size = size;
	}

	// A line of text in a font, top left at x, y
	void AddText( FontLines &f, int x, int y, int colour, const char *format, ... )
	{
		if (!f.font || f.used >= MAX_FONT_LINES || textItemCount >= MAX_TEXT_ITEMS)
			return;
		char text[256];
		va_list args;
		va_start( args, format );
		vsnprintf( text, sizeof(text), format, args );
		va_end( args );
		if (!f.lines[f.used])
			f.lines[f.used] = TTF_CreateText( textEngine, f.font, "", 0 );
		TTF_Text *line = f.lines[f.used++];
		if (!line)
			return;
		TTF_SetTextString( line, text, 0 );
		TextItem item = { line, static_cast<float>(x), static_cast<float>(y), colour, textLayer };
		textItems[textItemCount++] = item;
	}

	// A line of text centred on x
	void AddTextCentred( FontLines &f, int x, int y, int colour, const char *format, ... )
	{
		if (!f.font)
			return;
		char text[256];
		va_list args;
		va_start( args, format );
		vsnprintf( text, sizeof(text), format, args );
		va_end( args );
		int w = 0, h = 0;
		TTF_GetStringSize( f.font, text, 0, &w, &h );
		AddText( f, x - w / 2, y, colour, "%s", text );
	}

	// Room in the GPU buffers for this many vertices and indices
	bool Reserve( Uint32 vertices, Uint32 indices )
	{
		if (vertices <= vertexCapacity && indices <= indexCapacity)
			return true;
		SDL_WaitForGPUIdle( device );
		if (vertexBuffer) SDL_ReleaseGPUBuffer( device, vertexBuffer );
		if (indexBuffer) SDL_ReleaseGPUBuffer( device, indexBuffer );
		if (transfer) SDL_ReleaseGPUTransferBuffer( device, transfer );
		vertexCapacity = (vertices > vertexCapacity * 2) ? vertices : vertexCapacity * 2;
		indexCapacity = (indices > indexCapacity * 2) ? indices : indexCapacity * 2;
		if (vertexCapacity < 1024) vertexCapacity = 1024;
		if (indexCapacity < 1536) indexCapacity = 1536;

		SDL_GPUBufferCreateInfo info;
		SDL_zero( info );
		info.usage = SDL_GPU_BUFFERUSAGE_VERTEX;
		info.size = vertexCapacity * sizeof(TextVertex);
		vertexBuffer = SDL_CreateGPUBuffer( device, &info );
		info.usage = SDL_GPU_BUFFERUSAGE_INDEX;
		info.size = indexCapacity * sizeof(Uint32);
		indexBuffer = SDL_CreateGPUBuffer( device, &info );
		SDL_GPUTransferBufferCreateInfo transferInfo;
		SDL_zero( transferInfo );
		transferInfo.usage = SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD;
		transferInfo.size = vertexCapacity * sizeof(TextVertex) + indexCapacity * sizeof(Uint32);
		transfer = SDL_CreateGPUTransferBuffer( device, &transferInfo );
		return vertexBuffer && indexBuffer && transfer;
	}

	// One piece of text to draw: where its vertices and indices start in the buffers
	struct TextDraw
	{
		int colour, layer;
		SDL_GPUTexture *atlas;
		Uint32 firstIndex, indices;
		Sint32 vertexOffset;
	};

	// Put the text lines' vertices into the GPU buffers, for DrawText. Returns how many draws.
	int UploadText( SDL_GPUCommandBuffer *cmd, TextDraw *draws, int maxDraws )
	{
		const TextItem *items = textItems;
		int count = textItemCount;
		Uint32 vertices = 0, indices = 0;
		for (int i = 0; i < count; i++)
			for (TTF_GPUAtlasDrawSequence *s = TTF_GetGPUTextDrawData( items[i].text ); s; s = s->next)
				vertices += s->num_vertices, indices += s->num_indices;
		if (!vertices || !Reserve( vertices, indices ))
			return 0;

		char *map = static_cast<char *>(SDL_MapGPUTransferBuffer( device, transfer, true ));
		TextVertex *v = reinterpret_cast<TextVertex *>(map);
		Uint32 *ix = reinterpret_cast<Uint32 *>(map + vertexCapacity * sizeof(TextVertex));
		Uint32 vertexAt = 0, indexAt = 0;
		int n = 0;
		for (int i = 0; i < count; i++)
			for (TTF_GPUAtlasDrawSequence *s = TTF_GetGPUTextDrawData( items[i].text ); s && n < maxDraws; s = s->next)
			{
				for (int k = 0; k < s->num_vertices; k++)
				{
					// SDL_ttf's y goes up from the top of the text
					v[vertexAt + k].x = items[i].x + s->xy[k].x;
					v[vertexAt + k].y = items[i].y - s->xy[k].y;
					v[vertexAt + k].u = s->uv[k].x;
					v[vertexAt + k].v = s->uv[k].y;
				}
				for (int k = 0; k < s->num_indices; k++)
					ix[indexAt + k] = static_cast<Uint32>(s->indices[k]);
				draws[n].colour = items[i].colour;
				draws[n].layer = items[i].layer;
				draws[n].atlas = s->atlas_texture;
				draws[n].firstIndex = indexAt;
				draws[n].indices = s->num_indices;
				draws[n].vertexOffset = static_cast<Sint32>(vertexAt);
				n++;
				vertexAt += s->num_vertices;
				indexAt += s->num_indices;
			}
		SDL_UnmapGPUTransferBuffer( device, transfer );

		SDL_GPUCopyPass *copy = SDL_BeginGPUCopyPass( cmd );
		SDL_GPUTransferBufferLocation from;
		SDL_GPUBufferRegion to;
		from.transfer_buffer = transfer;
		from.offset = 0;
		to.buffer = vertexBuffer;
		to.offset = 0;
		to.size = vertexAt * sizeof(TextVertex);
		SDL_UploadToGPUBuffer( copy, &from, &to, true );
		from.offset = vertexCapacity * sizeof(TextVertex);
		to.buffer = indexBuffer;
		to.size = indexAt * sizeof(Uint32);
		SDL_UploadToGPUBuffer( copy, &from, &to, true );
		SDL_EndGPUCopyPass( copy );
		return n;
	}

	// The text for one layer, on a target w by h pixels
	void DrawText( SDL_GPUCommandBuffer *cmd, SDL_GPURenderPass *pass, const TextDraw *draws, int count, int layer, int w, int h )
	{
		if (!count)
			return;
		float m[16];
		PixelsToClip( m, w, h );
		SDL_BindGPUGraphicsPipeline( pass, textPipeline );
		SDL_PushGPUVertexUniformData( cmd, 0, m, sizeof(m) );
		SDL_GPUBufferBinding vb = { vertexBuffer, 0 };
		SDL_GPUBufferBinding ib = { indexBuffer, 0 };
		SDL_BindGPUVertexBuffers( pass, 0, &vb, 1 );
		SDL_BindGPUIndexBuffer( pass, &ib, SDL_GPU_INDEXELEMENTSIZE_32BIT );
		int colour = -1;
		for (int i = 0; i < count; i++)
		{
			if (draws[i].layer != layer)
				continue;
			if (draws[i].colour != colour)
			{
				colour = draws[i].colour;
				SDL_PushGPUFragmentUniformData( cmd, 0, TEXT_COLOURS[colour], 4 * sizeof(float) );
			}
			SDL_GPUTextureSamplerBinding binding = { draws[i].atlas, sampler };
			SDL_BindGPUFragmentSamplers( pass, 0, &binding, 1 );
			SDL_DrawGPUIndexedPrimitives( pass, draws[i].indices, 1, draws[i].firstIndex, draws[i].vertexOffset, 0 );
		}
	}

	// The classic cockpit: the atlas, and the pipeline that draws its pieces
	bool CreateCockpit( void )
	{
		InitAtlasCoord();
		int w = 0, h = 0, n = 0;
		unsigned char *pixels = stbi_load( "Bitmap/atlas.png", &w, &h, &n, 4 );
		if (!pixels)
			return false;
		SDL_GPUTextureCreateInfo info;
		SDL_zero( info );
		info.type = SDL_GPU_TEXTURETYPE_2D;
		info.format = SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM;
		info.usage = SDL_GPU_TEXTUREUSAGE_SAMPLER;
		info.width = w;
		info.height = h;
		info.layer_count_or_depth = 1;
		info.num_levels = 1;
		atlasTexture = SDL_CreateGPUTexture( device, &info );
		SDL_GPUTransferBufferCreateInfo transferInfo;
		SDL_zero( transferInfo );
		transferInfo.usage = SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD;
		transferInfo.size = static_cast<Uint32>(w * h * 4);
		SDL_GPUTransferBuffer *upload = SDL_CreateGPUTransferBuffer( device, &transferInfo );
		if (atlasTexture && upload)
		{
			memcpy( SDL_MapGPUTransferBuffer( device, upload, false ), pixels, transferInfo.size );
			SDL_UnmapGPUTransferBuffer( device, upload );
			SDL_GPUCommandBuffer *cmd = SDL_AcquireGPUCommandBuffer( device );
			SDL_GPUCopyPass *copy = SDL_BeginGPUCopyPass( cmd );
			SDL_GPUTextureTransferInfo from;
			SDL_zero( from );
			from.transfer_buffer = upload;
			from.pixels_per_row = w;
			from.rows_per_layer = h;
			SDL_GPUTextureRegion to;
			SDL_zero( to );
			to.texture = atlasTexture;
			to.w = w;
			to.h = h;
			to.d = 1;
			SDL_UploadToGPUTexture( copy, &from, &to, false );
			SDL_EndGPUCopyPass( copy );
			SDL_SubmitGPUCommandBuffer( cmd );
		}
		if (upload)
			SDL_ReleaseGPUTransferBuffer( device, upload );
		stbi_image_free( pixels );

		SDL_GPUBufferCreateInfo bufferInfo;
		SDL_zero( bufferInfo );
		bufferInfo.usage = SDL_GPU_BUFFERUSAGE_VERTEX;
		bufferInfo.size = MAX_SPRITE_VERTICES * sizeof(SpriteVertex);
		spriteBuffer = SDL_CreateGPUBuffer( device, &bufferInfo );
		transferInfo.size = bufferInfo.size;
		spriteTransfer = SDL_CreateGPUTransferBuffer( device, &transferInfo );

		SDL_GPUShader *vs = CreateGpuShader( device, "sprite_vert", SDL_GPU_SHADERSTAGE_VERTEX, 0, 1 );
		SDL_GPUShader *fs = CreateGpuShader( device, "sprite_frag", SDL_GPU_SHADERSTAGE_FRAGMENT, 1, 0 );
		if (vs && fs)
		{
			SDL_GPUVertexBufferDescription buffer;
			SDL_zero( buffer );
			buffer.pitch = sizeof(SpriteVertex);
			buffer.input_rate = SDL_GPU_VERTEXINPUTRATE_VERTEX;
			SDL_GPUVertexAttribute attributes[3];
			SDL_zero( attributes );
			attributes[0].location = 0;
			attributes[0].format = SDL_GPU_VERTEXELEMENTFORMAT_FLOAT2;
			attributes[1].location = 1;
			attributes[1].format = SDL_GPU_VERTEXELEMENTFORMAT_FLOAT2;
			attributes[1].offset = 2 * sizeof(float);
			attributes[2].location = 2;
			attributes[2].format = SDL_GPU_VERTEXELEMENTFORMAT_FLOAT4;
			attributes[2].offset = 4 * sizeof(float);

			SDL_GPUColorTargetDescription target;
			SDL_zero( target );
			target.format = SDL_GetGPUSwapchainTextureFormat( device, window );
			target.blend_state.enable_blend = true;
			target.blend_state.src_color_blendfactor = SDL_GPU_BLENDFACTOR_SRC_ALPHA;
			target.blend_state.dst_color_blendfactor = SDL_GPU_BLENDFACTOR_ONE_MINUS_SRC_ALPHA;
			target.blend_state.color_blend_op = SDL_GPU_BLENDOP_ADD;
			target.blend_state.src_alpha_blendfactor = SDL_GPU_BLENDFACTOR_ONE;
			target.blend_state.dst_alpha_blendfactor = SDL_GPU_BLENDFACTOR_ONE_MINUS_SRC_ALPHA;
			target.blend_state.alpha_blend_op = SDL_GPU_BLENDOP_ADD;

			SDL_GPUGraphicsPipelineCreateInfo pipelineInfo;
			SDL_zero( pipelineInfo );
			pipelineInfo.vertex_shader = vs;
			pipelineInfo.fragment_shader = fs;
			pipelineInfo.vertex_input_state.vertex_buffer_descriptions = &buffer;
			pipelineInfo.vertex_input_state.num_vertex_buffers = 1;
			pipelineInfo.vertex_input_state.vertex_attributes = attributes;
			pipelineInfo.vertex_input_state.num_vertex_attributes = 3;
			pipelineInfo.primitive_type = SDL_GPU_PRIMITIVETYPE_TRIANGLELIST;
			pipelineInfo.rasterizer_state.cull_mode = SDL_GPU_CULLMODE_NONE;
			pipelineInfo.target_info.color_target_descriptions = &target;
			pipelineInfo.target_info.num_color_targets = 1;
			pipelineInfo.target_info.has_depth_stencil_target = true;
			pipelineInfo.target_info.depth_stencil_format = depthFormat;
			pipelineInfo.multisample_state.sample_count = sampleCount;
			spritePipeline = SDL_CreateGPUGraphicsPipeline( device, &pipelineInfo );
		}
		if (vs) SDL_ReleaseGPUShader( device, vs );
		if (fs) SDL_ReleaseGPUShader( device, fs );
		return atlasTexture && spriteBuffer && spriteTransfer && spritePipeline;
	}

	// A rectangle of the atlas, as Car.cpp's AddQuad: mirrored if revX, only the first part (w) of its width
	void AddSprite( float x1, float y1, float x2, float y2, int idx, int revX, float w )
	{
		float u1 = revX ? atlas_tx2[idx] : atlas_tx1[idx], u2 = revX ? atlas_tx1[idx] : atlas_tx2[idx];
		if (w != 1.0f)
			u2 = u1 + (u2 - u1) * w;
		// Atlas.cpp counts v up from the bottom, for OpenGL; GPU textures count down from the top
		AddRectangle( x1, y1, x2, y2, u1, 1.0f - atlas_ty1[idx], u2, 1.0f - atlas_ty2[idx], 0xffffff );
	}

	void AddRectangle( float x1, float y1, float x2, float y2, float u1, float v1, float u2, float v2, unsigned rgb )
	{
		if (spriteCount + 6 > MAX_SPRITE_VERTICES)
			return;
		float r = ((rgb >> 16) & 0xff) / 255.0f, g = ((rgb >> 8) & 0xff) / 255.0f, b = (rgb & 0xff) / 255.0f;
		SpriteVertex c[4] = { { x1, y1, u1, v1, r, g, b, 1 }, { x2, y1, u2, v1, r, g, b, 1 },
							  { x2, y2, u2, v2, r, g, b, 1 }, { x1, y2, u1, v2, r, g, b, 1 } };
		const int order[6] = { 0, 1, 2, 0, 2, 3 };
		for (int k = 0; k < 6; k++)
			sprites[spriteCount++] = c[order[k]];
	}

	// One of the crane's chains, as Car.cpp's AddChain: when it's partly out of the picture only its
	// lower end is drawn
	void AddChain( float x, float bottom, float scaleX, float scaleY )
	{
		const float chainHeight = bottom - COCKPIT_TOP_HEIGHT;
		const float v1 = 1.0f - atlas_ty1[eChain], v2 = 1.0f - atlas_ty2[eChain];
		AddRectangle( x * 2.0f * scaleX, COCKPIT_TOP_HEIGHT * 2.4f * scaleY, (x + COCKPIT_CHAIN_WIDTH) * 2.0f * scaleX, bottom * 2.4f * scaleY,
					  atlas_tx1[eChain], v2 - (v2 - v1) * chainHeight / COCKPIT_CHAIN_HEIGHT, atlas_tx2[eChain], v2, 0xffffff );
	}

	// The cockpit, as the classic draws it (Car.cpp, DrawCockpit), from the game state
	void AddCockpit( const GameState &state )
	{
		const DriverView &p = ShownDriver( state );
		const bool wide = (wideScreen != 0);
		bool league = state.race.super_league;
		float scaleX = width / (wide ? static_cast<float>(BASE_WIDTH_WIDESCREEN) : static_cast<float>(BASE_WIDTH_STANDARD));
		float scaleY = height / static_cast<float>(BASE_HEIGHT);
		float Wide = wide ? COCKPIT_WIDESCREEN_OFFSET : 0.0f;

		// The front wheels: turning, and moving up and down with the road
		float below = static_cast<float>(p.front_left_below_road >> 6);
		float X1 = (Wide + COCKPIT_WHEEL_LEFT_OFFSET) * 2 * scaleX, X2 = ((Wide + COCKPIT_WHEEL_LEFT_OFFSET) * 2 + 2 * COCKPIT_WHEEL_WIDTH) * scaleX;
		float Y1 = (480.0f - COCKPIT_WHEEL_HEIGHT * 2.4f - COCKPIT_WHEEL_BOTTOM_GAP * 2.4f) * scaleY - below * scaleY;
		float Y2 = (480.0f - COCKPIT_WHEEL_BOTTOM_GAP * 2.4f) * scaleY - below * scaleY;
		AddSprite( X1, Y1, X2, Y2, eWheel0 + (p.left_wheel_angle >> 16) % 6, 0, 1 );
		below = static_cast<float>(p.front_right_below_road >> 6);
		X1 = (Wide * 2.f + 640.f - COCKPIT_WHEEL_LEFT_OFFSET * 2.f - COCKPIT_WHEEL_WIDTH * 2) * scaleX;
		X2 = (Wide * 2.f + 640.f - COCKPIT_WHEEL_LEFT_OFFSET * 2.f) * scaleX;
		Y1 = (480.0f - COCKPIT_WHEEL_HEIGHT * 2.4f - COCKPIT_WHEEL_BOTTOM_GAP * 2.4f) * scaleY - below * scaleY;
		Y2 = (480.0f - COCKPIT_WHEEL_BOTTOM_GAP * 2.4f) * scaleY - below * scaleY;
		AddSprite( X1, Y1, X2, Y2, eWheel0 + (p.right_wheel_angle >> 16) % 6, 1, 1 );

		if (p.chains > 0)
		{
			AddChain( Wide + COCKPIT_CHAIN_LEFT_OFFSET, static_cast<float>(p.chains), scaleX, scaleY );
			AddChain( Wide + COCKPIT_CHAIN_RIGHT_OFFSET, static_cast<float>(p.chains), scaleX, scaleY );
		}

		// The engine, and its flames while the boost is on: a frame every two game ticks (50 a second)
		int engineFrame = eEngine;
		if (p.boost_on)
		{
			const int engineframes[8] = { 0, 0, 0, 1, 2, 2, 2, 1 };
			long frame = static_cast<long>(DXUTGetTime() * 50.0) % 16;
			engineFrame = eEngineFlames0 + engineframes[frame >> 1];
		}
		if (wide)
		{
			AddSprite( 0.0f, COCKPIT_WLEFT_Y_OFFSET * 2.4f * scaleY, COCKPIT_WLEFT_X_OFFSET * 2.f * scaleX, 480.0f * scaleY,
					   league ? eCockpitWL2 : eCockpitWL, 0, 1 );
			AddSprite( (800.f - COCKPIT_WRIGHT_X_OFFSET) * scaleX, COCKPIT_WRIGHT_Y_OFFSET * 2.4f * scaleY, 800.f * scaleX, 480.0f * scaleY,
					   league ? eCockpitWR2 : eCockpitWR, 0, 1 );
		}
		AddSprite( (Wide + COCKPIT_ENGINE_X_OFFSET) * 2.0f * scaleX, COCKPIT_ENGINE_Y_OFFSET * 2.4f * scaleY,
				   (Wide + COCKPIT_ENGINE_X_OFFSET + COCKPIT_ENGINE_WIDTH) * 2.0f * scaleX, (COCKPIT_ENGINE_Y_OFFSET + COCKPIT_ENGINE_HEIGHT) * 2.4f * scaleY,
				   engineFrame, 0, 1 );
		AddSprite( (Wide + COCKPIT_TOP_X_OFFSET) * 2.f * scaleX, 0.0f, (Wide + COCKPIT_TOP_X_OFFSET + COCKPIT_TOP_WIDTH) * 2.f * scaleX,
				   COCKPIT_TOP_HEIGHT * 2.4f * scaleY, league ? eCockpitTop2 : eCockpitTop, 0, 1 );
		AddSprite( Wide * 2.f * scaleX, 0.0f, (Wide + COCKPIT_TOP_X_OFFSET) * 2.f * scaleX, COCKPIT_SIDE_HEIGHT * 2.4f * scaleY,
				   league ? eCockpitLeft2 : eCockpitLeft, 0, 1 );
		AddSprite( (Wide + COCKPIT_RIGHT_X_OFFSET) * 2.f * scaleX, 0.0f, (640.0f + Wide * 2.f) * scaleX, COCKPIT_SIDE_HEIGHT * 2.4f * scaleY,
				   league ? eCockpitRight2 : eCockpitRight, 0, 1 );
		AddSprite( Wide * 2 * scaleX, COCKPIT_SIDE_HEIGHT * 2.4f * scaleY, (640.0f + Wide * 2.f) * scaleX, 480.0f * scaleY,
				   league ? eCockpitBottom2 : eCockpitBottom, 0, 1 );

		// Damage: the crack along the top, and the holes, the first at the right
		if (p.damage)
		{
			float damage = static_cast<float>(p.damage);
			if (damage > COCKPIT_TOP_WIDTH) damage = COCKPIT_TOP_WIDTH;
			AddSprite( (Wide + COCKPIT_TOP_X_OFFSET) * 2.0f * scaleX, 0.0f, (Wide + COCKPIT_TOP_X_OFFSET + damage) * 2.0f * scaleX,
					   COCKPIT_DAMAGE_HEIGHT * 2.4f * scaleY, league ? eCracking2 : eCracking, 0, damage / COCKPIT_TOP_WIDTH );
		}
		for (long i = 0; i < p.holes; i++)
		{
			float holeX1 = (Wide + COCKPIT_HOLE_X_OFFSET + COCKPIT_HOLE_SPACING * (MAX_HOLES - 1 - i)) * 2 * scaleX, holeX2 = holeX1 + COCKPIT_HOLE_WIDTH * 2.0f * scaleX;
			AddSprite( holeX1, 0.0f, holeX2, COCKPIT_DAMAGE_HEIGHT * 2.4f * scaleY, league ? eHole2 : eHole, 0, 1 );
		}

		// The speed bar: yellow, then orange from the top of the scale on
		long speed = p.speed;
		float filled = ((speed > COCKPIT_SPEEDBAR_MAX) ? (speed - COCKPIT_SPEEDBAR_MAX) : speed) / static_cast<float>(COCKPIT_SPEEDBAR_MAX) * COCKPIT_SPEEDBAR_WIDTH;
		float speedX1 = (Wide * 2.f + COCKPIT_SPEEDBAR_X_OFFSET) * scaleX, speedX2 = (Wide * 2.f + COCKPIT_SPEEDBAR_X_OFFSET + filled) * scaleX;
		float speedY1 = (480.0f - COCKPIT_SPEEDBAR_Y_OFFSET) * scaleY, speedY2 = (480.0f - COCKPIT_SPEEDBAR_Y_OFFSET + COCKPIT_SPEEDBAR_HEIGHT) * scaleY;
		AddRectangle( speedX1, speedY1, speedX2, speedY2, -1, 0, -1, 0, (speed > COCKPIT_SPEEDBAR_MAX) ? 0xffcc00 : 0xffff00 );
	}

	// The textures the cockpit's display is drawn into
	bool CreateDisplay( void )
	{
		SDL_GPUTextureCreateInfo info;
		SDL_zero( info );
		info.type = SDL_GPU_TEXTURETYPE_2D;
		info.format = SDL_GetGPUSwapchainTextureFormat( device, window );
		info.usage = SDL_GPU_TEXTUREUSAGE_COLOR_TARGET | SDL_GPU_TEXTUREUSAGE_SAMPLER;
		info.width = INSTRUMENTS_WIDTH;
		info.height = INSTRUMENTS_HEIGHT;
		info.layer_count_or_depth = 1;
		info.num_levels = 1;
		instruments = SDL_CreateGPUTexture( device, &info );
		if (sampleCount != SDL_GPU_SAMPLECOUNT_1)
		{
			info.usage = SDL_GPU_TEXTUREUSAGE_COLOR_TARGET;
			info.sample_count = sampleCount;
			instrumentsMsaa = SDL_CreateGPUTexture( device, &info );
		}
		info.format = depthFormat;
		info.usage = SDL_GPU_TEXTUREUSAGE_DEPTH_STENCIL_TARGET;
		info.sample_count = sampleCount;
		instrumentsDepth = SDL_CreateGPUTexture( device, &info );
		return instruments && instrumentsDepth;
	}

	// The 3D cockpit, for the league. Without its file, or with the setting off, the classic one is
	// drawn (AddCockpit).
	void UpdateCockpit( bool superLeague )
	{
		const bool models = GetSetting(SETTING_MODELS) != 0;
		if (cockpitLoaded && superLeague == cockpitBuiltSuperLeague && models == cockpitBuiltModels)
			return;
		Mesh *parts[] = { &cockpitBody, &cockpitWheel, &cockpitArms, &cockpitSteering, &cockpitFlame, &cockpitNeedle[NEEDLE_SPEED],
						  &cockpitNeedle[NEEDLE_REVS], &cockpitNeedle[NEEDLE_HEIGHT], &damageLights };
		for (size_t i = 0; i < sizeof(parts) / sizeof(parts[0]); i++)
			ReleaseMesh( *parts[i] );
		cockpitLoaded = true;
		cockpitBuiltSuperLeague = superLeague;
		cockpitBuiltModels = models;
		if (!models || !LoadCockpitModel( COCKPIT_MODEL_FILE, cockpitModel, superLeague ))
			return;
		cockpitBody = UploadModel( cockpitModel.body );
		cockpitWheel = UploadModel( cockpitModel.wheel );
		cockpitArms = UploadModel( cockpitModel.arms );
		cockpitSteering = UploadModel( cockpitModel.steering );
		cockpitFlame = UploadModel( cockpitModel.flame );
		for (int k = 0; k < COCKPIT_NEEDLES; k++)
			cockpitNeedle[k] = UploadModel( cockpitModel.needle[k] );
		std::vector<ModelVertex> lights;
		BuildDamageLights( lights );
		damageLights = UploadModel( lights );
	}

	// The cockpit's display, in its texture's pixels (INSTRUMENTS_WIDTH by INSTRUMENTS_HEIGHT): lap,
	// boost and the gap to the opponent on the left, as the classic dashboard has them; the speed
	// scale and bar across the rest; a boost light
	void BuildDisplay( const GameState &state )
	{
		const DriverView &p = ShownDriver( state );
		const CarView &car = state.cars[p.car];
		textLayer = ON_DISPLAY;
		SetFontSize( dialFont, 58 );
		SetFontSize( dialSmallFont, 26 );

		// panels behind the readouts, a little lighter than the glass
		AddRectangle( 16, 18, 318, 238, -1, 0, -1, 0, 0x0b1a1e );
		AddRectangle( 340, 18, 1008, 238, -1, 0, -1, 0, 0x0b1a1e );

		char lap[24] = "-";
		if (car.lap > 0)
			snprintf( lap, sizeof(lap), "%ld", car.lap );
		AddText( dialSmallFont, 34, 26, DIM, "LAP" );
		AddText( dialSmallFont, 176, 26, DIM, "BOOST" );
		AddText( dialFont, 34, 52, AMBER, "%s", lap );
		AddText( dialFont, 176, 52, AMBER, "%02ld", p.boost_left );
		AddText( dialSmallFont, 34, 142, DIM, "GAP" );
		SetFontSize( dialMidFont, 44 );
		AddTextCentred( dialMidFont, 167, 174, AMBER, "%+05ld", p.rival_distance );

		// The speed scale, 0 to 240 as the classic bar, numbered as the classic dashboard
		const float x0 = 380.0f, x1 = 980.0f;
		const float perUnit = (x1 - x0) / COCKPIT_SPEEDBAR_MAX;
		for (int v = 0; v <= COCKPIT_SPEEDBAR_MAX; v += 10)
		{
			float x = x0 + v * perUnit;
			bool major = (v - 50) % 30 == 0 && v >= 50;
			AddRectangle( x - 1.5f, major ? 92.0f : 104.0f, x + 1.5f, 120.0f, -1, 0, -1, 0, major ? 0x9fe6ff : 0x3d6670 );
			if (major)
				AddText( dialSmallFont, static_cast<int>(x - (v >= 100 ? 22.0f : 15.0f)), 52, PALE, "%d", v );
		}
		AddText( dialSmallFont, 360, 26, DIM, "SPEED" );
		long speed = p.speed;
		bool over = speed > COCKPIT_SPEEDBAR_MAX;
		float filled = (over ? speed - COCKPIT_SPEEDBAR_MAX : speed) * perUnit;
		if (filled > x1 - x0) filled = x1 - x0;
		AddRectangle( x0, 130.0f, x1, 166.0f, -1, 0, -1, 0, 0x10262c );
		if (filled > 0.0f)
			AddRectangle( x0, 130.0f, x0 + filled, 166.0f, -1, 0, -1, 0, over ? 0xffb400 : 0xffee30 );

		// The boost reserve: a block for each unit the race started with, emptying as it's used
		// (there's no more until the next race), red when it's nearly gone
		// (in the left panel under the number, where the steering wheel doesn't hide it)
		const float r0 = 34.0f, r1 = 302.0f, rTop = 116.0f, rBottom = 132.0f;
		long full = p.boost_full > 0 ? p.boost_full : 1, left = p.boost_left < 0 ? 0 : p.boost_left > full ? full : p.boost_left;
		bool low = left * 5 <= full;
		int lit = low ? 0xff3a20 : 0x30c8ff, unlit = 0x10262c;
		if (full <= 60)
		{
			float step = (r1 - r0) / full, gap = step > 6.0f ? 2.0f : 1.0f;
			for (long u = 0; u < full; u++)
				AddRectangle( r0 + u * step, rTop, r0 + (u + 1) * step - gap, rBottom, -1, 0, -1, 0, u < left ? lit : unlit );
		}
		else
		{
			AddRectangle( r0, rTop, r1, rBottom, -1, 0, -1, 0, unlit );
			AddRectangle( r0, rTop, r0 + (r1 - r0) * left / full, rBottom, -1, 0, -1, 0, lit );
		}

		// boost light
		AddRectangle( 860, 190, 1000, 228, -1, 0, -1, 0, p.boost_on ? 0xff5a10 : 0x1c1612 );
		AddText( dialSmallFont, 880, 194, p.boost_on ? WHITE : DIM, "BOOST" );

		// The lap times, on the LED display left of the rev counter (the texture's bottom half): this
		// lap's, counting, above; the last whole lap's below. Dashes when there isn't one
		const float lapTop = LAP_TEXTURE[1], lapBottom = LAP_TEXTURE[3];
		AddRectangle( 0.0f, lapTop, LAP_TEXTURE[2] + 8.0f, lapBottom, -1, 0, -1, 0, 0x080303 );
		float current = car.lap >= 1 ? state.race.clock - car.lap_started : 0.0f;
		bool counting = !state.race.finished;
		AddLapTime( lapTop + 24.0f, counting ? current : -1.0f );
		AddLapTime( lapTop + 140.0f, car.last_lap > 0.0f ? car.last_lap : -1.0f );
		textLayer = ON_SCREEN;
	}

	// A lap time on the LED display, as m:ss.hh in seven-segment digits, its top at y (pixels in the
	// instruments texture); below 0 for dashes. Centred in the glass
	void AddLapTime( float y, float seconds )
	{
		const float h = 92.0f, w = 46.0f, t = 11.0f, gap = 2.0f, space = 8.0f, dot = 16.0f;
		const unsigned LIT = 0xff2a10, UNLIT = 0x260806;
		// a, b, c, d, e, f, g, for 0 to 9; the last is a dash
		static const unsigned char SEGMENTS[11] = { 0x3f, 0x06, 0x5b, 0x4f, 0x66, 0x6d, 0x7d, 0x07, 0x7f, 0x6f, 0x40 };
		int digits[5] = { 10, 10, 10, 10, 10 };
		if (seconds >= 0.0f)
		{
			long hundredths = static_cast<long>( seconds * 100.0f );
			if (hundredths > 59999) hundredths = 59999;			// 9:59.99
			digits[0] = static_cast<int>( hundredths / 6000 );
			digits[1] = static_cast<int>( hundredths / 1000 % 6 );
			digits[2] = static_cast<int>( hundredths / 100 % 10 );
			digits[3] = static_cast<int>( hundredths / 10 % 10 );
			digits[4] = static_cast<int>( hundredths % 10 );
		}
		float middle = (LAP_TEXTURE[0] + LAP_TEXTURE[2]) * 0.5f;
		float x = middle - (5 * w + 2 * dot + 6 * space) * 0.5f;
		for (int i = 0; i < 5; i++)
		{
			unsigned on = SEGMENTS[digits[i]];
			const float l = x, r = x + w, m = y + h * 0.5f, b = y + h;
			const float edges[7][4] =
			{
				{ l + t * 0.5f + gap, y, r - t * 0.5f - gap, y + t },					// a
				{ r - t, y + t * 0.5f + gap, r, m - gap },								// b
				{ r - t, m + gap, r, b - t * 0.5f - gap },								// c
				{ l + t * 0.5f + gap, b - t, r - t * 0.5f - gap, b },					// d
				{ l, m + gap, l + t, b - t * 0.5f - gap },								// e
				{ l, y + t * 0.5f + gap, l + t, m - gap },								// f
				{ l + t * 0.5f + gap, m - t * 0.5f, r - t * 0.5f - gap, m + t * 0.5f }	// g
			};
			for (int k = 0; k < 7; k++)
				AddRectangle( edges[k][0], edges[k][1], edges[k][2], edges[k][3], -1, 0, -1, 0, (on >> k) & 1 ? LIT : UNLIT );
			x += w + space;
			if (i == 0 || i == 2)		// the colon after the minutes, the point after the seconds
			{
				float c = x + (dot - t) * 0.5f;
				if (i == 0)
				{
					AddRectangle( c, y + h * 0.28f, c + t, y + h * 0.28f + t, -1, 0, -1, 0, LIT );
					AddRectangle( c, y + h * 0.66f, c + t, y + h * 0.66f + t, -1, 0, -1, 0, LIT );
				}
				else
					AddRectangle( c, b - t, c + t, b, -1, 0, -1, 0, LIT );
				x += dot + space;
			}
		}
	}

	// The display drawn into its texture
	void DrawDisplay( SDL_GPUCommandBuffer *cmd, const TextDraw *draws, int textDraws )
	{
		SDL_GPUColorTargetInfo colour;
		SDL_zero( colour );
		colour.load_op = SDL_GPU_LOADOP_CLEAR;
		colour.clear_color.r = 0.012f;
		colour.clear_color.g = 0.026f;
		colour.clear_color.b = 0.032f;
		colour.clear_color.a = 1.0f;
		if (instrumentsMsaa)
		{
			colour.texture = instrumentsMsaa;
			colour.store_op = SDL_GPU_STOREOP_RESOLVE;
			colour.resolve_texture = instruments;
			colour.cycle = true;
		}
		else
		{
			colour.texture = instruments;
			colour.store_op = SDL_GPU_STOREOP_STORE;
			colour.cycle = true;
		}
		SDL_GPUDepthStencilTargetInfo depth;
		SDL_zero( depth );
		depth.texture = instrumentsDepth;
		depth.clear_depth = 0.0f;
		depth.load_op = SDL_GPU_LOADOP_CLEAR;
		depth.store_op = SDL_GPU_STOREOP_DONT_CARE;
		depth.stencil_load_op = SDL_GPU_LOADOP_DONT_CARE;
		depth.stencil_store_op = SDL_GPU_STOREOP_DONT_CARE;
		depth.cycle = true;
		SDL_GPURenderPass *pass = SDL_BeginGPURenderPass( cmd, &colour, 1, &depth );
		DrawSprites( cmd, pass, screenSprites, spriteCount - screenSprites, INSTRUMENTS_WIDTH, INSTRUMENTS_HEIGHT );
		DrawText( cmd, pass, draws, textDraws, ON_DISPLAY, INSTRUMENTS_WIDTH, INSTRUMENTS_HEIGHT );
		SDL_EndGPURenderPass( pass );
	}

	// A car's chains from the crane: on it, or on their way up after letting go of it. Call once a picture.
	void UpdateChains( Chains &chains, bool racing, bool hanging )
	{
		Uint64 now = SDL_GetTicksNS();
		if (racing && hanging)
		{
			chains.time = now;
			chains.up = 0.0f;
			if (!chain.buffer)
			{
				std::vector<ModelVertex> links;
				BuildChain( links, CHAIN_LENGTH );
				chain = UploadModel( links );
			}
		}
		else if (chains.time)
		{
			float seconds = static_cast<float>( static_cast<double>(now - chains.time) / 1e9 );
			chains.up = 0.5f * CHAIN_PULL * seconds * seconds;
			if (!racing || chains.up > CHAIN_LENGTH)
				chains.time = 0;
		}
	}

	// A chain on the left and one on the right of at, in car's or the cockpit's space
	void AddChains( Caster *parts, int &count, const Chains &chains, const glm::mat4 &car, const glm::vec3 &at )
	{
		if (!chains.time)
			return;
		for (int side = -1; side <= 1; side += 2)
		{
			Caster c = { &chain, glm::translate( car, glm::vec3( at.x * side, at.y + chains.up, at.z ) ), true };
			parts[count++] = c;
		}
	}

	// Where the cockpit's parts are this picture, for drawing them and for their shadows: the body
	// first, then the steering wheel, the dials' needles, and the front wheels and their arms. Call once a
	// picture (the steering wheel eases towards the steering). height: the car's tyres above the ground
	// eye: the driver's eye in the world (cockpit_model.h: +z ahead, +y up, +x right)
	int CockpitParts( const GameState &state, const glm::mat4 &eye, float height, Caster *parts )
	{
		const DriverView &p = ShownDriver( state );
		int count = 0;
		Caster body = { &cockpitBody, eye, true };
		parts[count++] = body;

		// The steering wheel, turned with the steering: eased, as hands would turn it, and a
		// twelfth of a turn at full lock (clockwise, as the driver sees it, to the right)
		Uint64 now = SDL_GetTicksNS();
		float seconds = steeringTime ? static_cast<float>( static_cast<double>(now - steeringTime) / 1e9 ) : 0.0f;
		steeringTime = now;
		if (cockpitSteering.buffer)
		{
			float target = static_cast<float>(p.steering) / COCKPIT_FULL_LOCK * COCKPIT_STEERING_TURN;
			steeringTurn += (target - steeringTurn) * (1.0f - expf( -seconds / COCKPIT_STEERING_EASE ));
			glm::mat4 s = glm::translate( eye, cockpitModel.steeringCentre );
			Caster steering = { &cockpitSteering, glm::rotate( s, steeringTurn, cockpitModel.steeringAxis ), true };
			parts[count++] = steering;
		}

		// The dials' needles, turned clockwise as the driver sees them. The game's speed: straight up
		// for the normal one, to the left when it's slower. The engine's revs. The car's height, from
		// the ground to the track's highest road and on into the red (not eased: it's already smooth)
		float top = std::max( highestRoad, ALTIMETER_LEAST );
		float climb = std::max( 0.0f, height ) / top;
		float altitude = climb <= 1.0f ? ALTIMETER_GROUND + climb * (ALTIMETER_TOP - ALTIMETER_GROUND)
									   : ALTIMETER_TOP + (climb - 1.0f) / (climb - 1.0f + ALTIMETER_JUMP) * (ALTIMETER_END - ALTIMETER_TOP);
		float targets[COCKPIT_NEEDLES] =
		{
			glm::clamp( log2f( state.race.speed ) * COCKPIT_SPEED_TURN, -COCKPIT_SPEED_END, COCKPIT_SPEED_END ),
			(glm::clamp( static_cast<float>(p.revs) / COCKPIT_REVS_FULL, 0.0f, 1.0f ) - 0.5f) * kPi * 1.5f,
			altitude
		};
		const float eases[COCKPIT_NEEDLES] = { COCKPIT_STEERING_EASE, COCKPIT_REVS_EASE, 0.0f };
		for (int k = 0; k < COCKPIT_NEEDLES; k++)
		{
			if (!cockpitNeedle[k].buffer)
				continue;
			if (eases[k] > 0.0f)
				needleTurn[k] += (targets[k] - needleTurn[k]) * (1.0f - expf( -seconds / eases[k] ));
			else
				needleTurn[k] = targets[k];
			glm::mat4 n = glm::translate( eye, cockpitModel.needleCentre[k] );
			Caster needle = { &cockpitNeedle[k], glm::rotate( n, needleTurn[k], cockpitModel.needleAxis[k] ), true };
			parts[count++] = needle;
		}

		// The front wheels, turning as the classic's pictures do, and pushed up when they're below
		// the road (as far up the screen as the classic moves them, at the wheels' distance)
		const long below[2] = { p.front_left_below_road >> 6, p.front_right_below_road >> 6 };
		const long turned[2] = { p.left_wheel_angle, p.right_wheel_angle };
		for (int w = 0; w < 2; w++)
		{
			glm::vec3 centre = cockpitModel.wheelCentre[w];
			float lift = static_cast<float>(below[w]) / (BASE_HEIGHT / 2.0f) * centre.z * tanf( kPi / 8 );
			float angle = static_cast<float>( fmod( static_cast<double>(turned[w]) / 65536.0, 48.0 ) ) * 2 * kPi / 48.0f;
			glm::mat4 m = glm::translate( eye, centre + glm::vec3( 0.0f, lift, 0.0f ) );
			if (w == 0)
				m = glm::scale( m, glm::vec3( -1.0f, 1.0f, 1.0f ) );
			Caster wheel = { &cockpitWheel, glm::rotate( m, angle, glm::vec3( 1.0f, 0.0f, 0.0f ) ), true };
			parts[count++] = wheel;

			glm::vec3 pivot = cockpitModel.armPivot[w];
			float reach = fabsf( centre.x - pivot.x ) - cockpitModel.hubInset;
			glm::mat4 a = glm::translate( eye, pivot );
			if (w == 0)
				a = glm::scale( a, glm::vec3( -1.0f, 1.0f, 1.0f ) );
			Caster arm = { &cockpitArms, glm::rotate( a, atan2f( lift, reach ), glm::vec3( 0.0f, 0.0f, 1.0f ) ), true };
			parts[count++] = arm;
		}
		AddChains( parts, count, playerChains, eye, CHAIN_COCKPIT );
		return count;
	}

	// The cockpit's parts (CockpitParts), lit with their own shadows (sunCockpit: the world to their shadow map)
	void DrawCockpit( SDL_GPUCommandBuffer *cmd, SDL_GPURenderPass *pass, const glm::mat4 &viewProjection, const glm::mat4 &eye,
					  const GameState &state, const Caster *parts, int count, const glm::mat4 &sunCockpit )
	{
		const DriverView &p = ShownDriver( state );
		ModelParams params;
		float damage = static_cast<float>(p.damage) / COCKPIT_TOP_WIDTH;
		params.state = glm::vec4( damage > 1.0f ? 1.0f : damage, static_cast<float>(p.holes), p.boost_on ? 1.0f : 0.0f,
								  static_cast<float>( SDL_GetTicks() % 3600000 ) / 1000.0f );
		params.options = glm::vec4( 1.0f, 0.0f, 0.0f, 0.0f );
		params.shadowCockpit = sunCockpit;
		SDL_PushGPUFragmentUniformData( cmd, 1, &params, sizeof(params) );
		for (int i = 0; i < count; i++)
			DrawModel( cmd, pass, *parts[i].mesh, viewProjection, parts[i].model, i == 0 ? instruments : NULL );
		if (damageLights.buffer)
			DrawModel( cmd, pass, damageLights, viewProjection, eye, NULL );
		if (p.boost_on)
			DrawFlames( pass, cmd, cockpitFlame, viewProjection, eye );
	}

	// Text over the picture of a race has a black shadow, that many pixels away
	void AddMenuText( FontLines &f, int x, int y, const WCHAR *wide, int colour, int shadow )
	{
		char text[MAX_MENU_TEXT];
		Narrow( wide, text, sizeof(text) );
		if (shadow > 0)
			AddText( f, x + shadow, y + shadow, BLACK, "%s", text );
		AddText( f, x, y, colour, "%s", text );
	}

	// The rows of the open menu page, with the bar's row in white (StuntCarRacer.cpp, DrawMenuRows)
	void AddMenuRows( FontLines &f, int x, int y, int lineHeight, int shadow )
	{
		const long bar = GetMenuBar(), rows = GetMenuRows();
		WCHAR text[MAX_MENU_TEXT];
		for (long row = 0; row < rows; row++, y += lineHeight)
		{
			const int colour = (row == bar) ? WHITE : YELLOW;
			GetMenuText( row, text );
			if (row == bar)
				AddMenuText( f, x, y, L">", colour, shadow );
			AddMenuText( f, x + lineHeight, y, text, colour, shadow );
			if (GetMenuValue( row, text ))
				AddMenuText( f, x + lineHeight * 15, y, text, colour, shadow );
		}
	}

	// The text, where the classic shows it (StuntCarRacer.cpp: RenderText, HandleTrackMenu,
	// HandleTrackPreview), and the cockpit
	void BuildOverlay( const GameState &state )
	{
		textItemCount = 0;
		spriteCount = 0;
		smallFont.used = largeFont.used = dialFont.used = dialMidFont.used = dialSmallFont.used = 0;

		const float textScale = width / (wideScreen ? static_cast<float>(BASE_WIDTH_WIDESCREEN) : static_cast<float>(BASE_WIDTH_STANDARD));
		const int line = static_cast<int>(15 * textScale), largeLine = static_cast<int>(25 * textScale);
		SetFontSize( smallFont, line );
		SetFontSize( largeFont, largeLine );
		// From the left (further in on a wide screen), and up from the bottom
		auto across = [&]( int x, int wide ) { return static_cast<int>((x + (wideScreen ? wide : 0)) * textScale); };
		auto up = [&]( float y ) { return static_cast<int>(height - y * textScale); };
		const int x = across( 2, 10 ), centre = across( 250, 80 );
		const MenuPageType page = GetMenuPage();
		char name[100];
		Narrow( state.race.track == NO_TRACK ? L"None" : GetTrackName( state.race.track ), name, sizeof(name) );

		if (bShowStats)
		{
			char text[200];
			Narrow( FrameStatsRates(), text, sizeof(text) );
			AddText( smallFont, x, 0, YELLOW, "%s", text );
			Narrow( FrameStatsDisplay(), text, sizeof(text) );
			AddText( smallFont, x, line, YELLOW, "%s", text );
		}

		if (state.race.mode == TRACK_MENU)
		{
			AddText( smallFont, x, static_cast<int>(15 * 7 * textScale), YELLOW,
					 (page == MENU_MAIN) ? "Stunt Car Racer" : (page == MENU_SETTINGS) ? "Settings :-" : "Choose track :-" );
			AddMenuRows( smallFont, x, static_cast<int>(15 * 8 * textScale), line, 0 );
			const int y = up( 15 * 8 );
			AddText( smallFont, x, y, YELLOW, "Current track - %s", name );
			if (page == MENU_SETTINGS)
				AddText( smallFont, x, y + line, YELLOW, "Up and down to move, left and right to change, Escape to go back" );
			else
			{
				AddText( smallFont, x, y + line, YELLOW, (page == MENU_MAIN) ? "Arrow keys to move, Enter or Space to choose"
						 : "Arrow keys to move, Enter or Space to choose, Escape to go back" );
				AddText( smallFont, x, y + 2 * line, YELLOW, "Or '1' to '8', then 'S' to select.  'L' to switch Super League On/Off" );
			}
			return;
		}
		if (state.race.mode == TRACK_PREVIEW)
		{
			AddMenuRows( smallFont, x, static_cast<int>(15 * 8 * textScale), line, 0 );
			int y = up( 15 * 9 );
			AddText( smallFont, x, y, YELLOW, "Selected track - %s.  Press 'S' to start game", name );
			AddText( smallFont, x, y + line, YELLOW, "'M' or Escape for track menu" );
			AddText( smallFont, x, y + 2 * line, YELLOW, "(Press F9 / F10 for game speed)" );
			y = up( 15 * 6 );
			AddText( smallFont, x, y, YELLOW, "Keyboard controls during game :-" );
			AddText( smallFont, x, y + line, YELLOW, "  Arrow left = Steer left, Arrow right = Steer right" );
			AddText( smallFont, x, y + 2 * line, YELLOW, "  Arrow up = Accelerate, Arrow down = Brake, Space = Boost" );
			AddText( smallFont, x, y + 3 * line, YELLOW, "  R = Point car in opposite direction, P = Pause, O = Unpause" );
			AddText( smallFont, x, y + 4 * line, YELLOW, "  M = Back to track menu, Escape = Pause menu" );
			return;
		}

		// A race
		const bool display = !Shown( state ).camera.outside && cockpitBody.buffer;		// the 3D cockpit has its own dashboard
		if (!Shown( state ).camera.outside && !display)
			AddCockpit( state );
		const DriverView &driver = ShownDriver( state );
		const bool menuOpen = (page != MENU_NONE);		// its rows are where the messages are
		const double now = DXUTGetTime();

		// The opponent's name for four seconds at the start
		const long opponent = driver.rival >= 0 ? state.cars[driver.rival].id : NO_OPPONENT;
		if ((now - state.race.start_time) < 4.0 && opponent != NO_OPPONENT && !menuOpen)
		{
			Narrow( opponentNames[opponent], name, sizeof(name) );
			AddText( smallFont, centre, up( 15 * 20 ), YELLOW, "Opponent: %s", name );
		}

		// The dashboard: lap, boost, and how far the opponent is ahead or behind
		const float scaleY = height / static_cast<float>(BASE_HEIGHT);
		const long laps = state.cars[driver.car].lap;
		char lap[24] = "  ";
		if (laps > 0)
			snprintf( lap, sizeof(lap), "%ld", laps );
		if (!display)
		{
			AddText( smallFont, across( 75, 80 ), static_cast<int>((BASE_HEIGHT - 52.0f) * scaleY), BLACK, "L%s        B%02ld", lap, driver.boost_left );
			AddText( smallFont, across( driver.rival_distance >= 0 ? 69 : 76, 80 ), static_cast<int>((BASE_HEIGHT - 29.0f) * scaleY), BLACK,
					 "         %+05ld", driver.rival_distance );
		}

		if (menuOpen)		// paused, or the game is over
		{
			const int menuX = across( 215, 80 ), shadow = static_cast<int>(textScale + 0.5f);
			AddMenuText( largeFont, menuX + largeLine, up( 25 * 14 ), (state.race.mode == GAME_OVER) ? L"GAME OVER" : L"PAUSED", WHITE, shadow );
			AddMenuRows( largeFont, menuX, up( 25 * 12.5f ), largeLine, shadow );
		}
		else if (state.race.finished)
		{
			// Flashing white and black, changing every half second
			const double since = (state.race.end_time == 0.0) ? 0.0 : now - state.race.end_time;
			AddText( largeFont, centre, up( 25 * 12 ), (since - floor( since )) < 0.5 ? WHITE : BLACK,
					 state.race.wrecked ? "WRECKED" : state.race.won ? "RACE WON" : "RACE LOST" );
		}
		else if (state.race.crane_prompt)
			AddText( largeFont, across( 236, 80 ), up( 25 * 12 ), WHITE, (state.race.crane_prompt == 1) ? "DROP START" : "PRESS BOOST" );
	}

	void UploadSprites( SDL_GPUCommandBuffer *cmd )
	{
		if (!spriteCount)
			return;
		Uint32 size = spriteCount * sizeof(SpriteVertex);
		memcpy( SDL_MapGPUTransferBuffer( device, spriteTransfer, true ), sprites, size );
		SDL_UnmapGPUTransferBuffer( device, spriteTransfer );
		SDL_GPUCopyPass *copy = SDL_BeginGPUCopyPass( cmd );
		SDL_GPUTransferBufferLocation from = { spriteTransfer, 0 };
		SDL_GPUBufferRegion to = { spriteBuffer, 0, size };
		SDL_UploadToGPUBuffer( copy, &from, &to, true );
		SDL_EndGPUCopyPass( copy );
	}

	// Sprites first to first + count, on a target w by h pixels
	void DrawSprites( SDL_GPUCommandBuffer *cmd, SDL_GPURenderPass *pass, Uint32 first, Uint32 count, int w, int h )
	{
		if (!count)
			return;
		float m[16];
		PixelsToClip( m, w, h );
		SDL_BindGPUGraphicsPipeline( pass, spritePipeline );
		SDL_PushGPUVertexUniformData( cmd, 0, m, sizeof(m) );
		SDL_GPUTextureSamplerBinding binding = { atlasTexture, sampler };
		SDL_BindGPUFragmentSamplers( pass, 0, &binding, 1 );
		SDL_GPUBufferBinding vb = { spriteBuffer, 0 };
		SDL_BindGPUVertexBuffers( pass, 0, &vb, 1 );
		SDL_DrawGPUPrimitives( pass, count, 1, first, 0 );
	}

	void DrawFrame( const GameState &state, double fraction )
	{
		ApplyGpuSwapInterval();
		UpdateTrack( state );
		UpdateCar( state.race.super_league );
		UpdateCockpit( state.race.super_league );
		const ViewOf &shown = Shown( state );
		const int rivalCar = ShownDriver( state ).rival;

		SDL_GPUCommandBuffer *cmd = SDL_AcquireGPUCommandBuffer( device );
		if (!cmd)
			return;
		SDL_GPUTexture *target = NULL;
		Uint32 w = 0, h = 0;
		if (!SDL_WaitAndAcquireGPUSwapchainTexture( cmd, window, &target, &w, &h ) || !target)
		{
			SDL_SubmitGPUCommandBuffer( cmd );		// the window is hidden or minimised
			return;
		}
		ChooseArea( static_cast<int>(w), static_cast<int>(h) );
		UpdateTargets( w, h );

		// The cockpit, dashboard and text: built, then copied to the GPU before the picture is drawn
		BuildOverlay( state );
		screenSprites = spriteCount;
		const bool inCockpit = (state.race.mode == GAME_IN_PROGRESS || state.race.mode == GAME_OVER) && !shown.camera.outside && cockpitBody.buffer;
		if (inCockpit)
			BuildDisplay( state );
		TextDraw draws[MAX_TEXT_DRAWS];
		int textDraws = UploadText( cmd, draws, MAX_TEXT_DRAWS );
		UploadSprites( cmd );
		if (inCockpit)
			DrawDisplay( cmd, draws, textDraws );

		ScenePoses poses = PosesFor( state, fraction );
		glm::mat4 projection = Projection( kPi / 4, static_cast<float>(width) / height, NEAR_Z, GPU_FAR_Z );
		glm::mat4 viewProjection = projection * poses.view;
		glm::mat4 turnOnly = projection * glm::mat4( glm::mat3( poses.view ) );	// the view without moving the camera
		glm::mat4 clipToDirection = glm::inverse( turnOnly );
		glm::vec3 camera = glm::vec3( glm::inverse( poses.view )[3] );

		const glm::mat4 identity( 1.0f );
		Caster casters[19];		// the track; a body, four wheels and four chains for each car
		int casterCount = 0;
		if (state.race.track >= 0 && track.buffer)
		{
			Caster c = { &track, identity, false };
			casters[casterCount++] = c;
		}
		bool showOpponent = rivalCar >= 0 && (poses.racing || state.race.mode == TRACK_PREVIEW);
		glm::mat4 opponentModel = CarMatrix( identity, poses.cars[showOpponent ? rivalCar : shown.car], OPPONENT_LIFT );
		glm::mat4 playerModel = CarMatrix( identity, poses.cars[shown.car], PLAYER_LIFT );
		Roll( opponentSpin, opponentModel );
		Roll( playerSpin, playerModel );
		if (showOpponent)
			AddCarCasters( casters, casterCount, opponentModel, opponentSpin.distance );
		if (poses.racing)
			AddCarCasters( casters, casterCount, playerModel, playerSpin.distance );
		UpdateChains( opponentChains, poses.racing && showOpponent, showOpponent && state.cars[rivalCar].on_chains );
		UpdateChains( playerChains, poses.racing, state.cars[shown.car].on_chains );
		const int opponentsChains = casterCount;
		AddChains( casters, casterCount, opponentChains, opponentModel, CHAIN_FRONT );
		AddChains( casters, casterCount, opponentChains, opponentModel, CHAIN_REAR );
		const int playersChains = casterCount;
		AddChains( casters, casterCount, playerChains, playerModel, CHAIN_FRONT );
		AddChains( casters, casterCount, playerChains, playerModel, CHAIN_REAR );

		// The shadow maps: the near one centred a little ahead of the camera, along the ground
		glm::vec4 ahead = clipToDirection * glm::vec4( 0.0f, 0.0f, 0.5f, 1.0f );
		glm::vec3 forward = glm::vec3( ahead ) / ahead.w;
		forward -= glm::vec3( UP ) * glm::dot( forward, glm::vec3( UP ) );
		float forwardLength = glm::length( forward );
		forward = forwardLength > 1e-4f ? forward / forwardLength : glm::vec3( 0.0f );
		glm::mat4 sunNear = SunMatrix( camera + forward * (SHADOW_NEAR_HALF * 0.6f), SHADOW_NEAR_HALF, SHADOW_NEAR_DEPTH, SHADOW_NEAR_SIZE );
		glm::mat4 sunFar = SunMatrix( TRACK_CENTRE, SHADOW_FAR_HALF, SHADOW_FAR_DEPTH, SHADOW_FAR_SIZE );
		DrawShadowMap( cmd, shadowNearMap, sunNear, casters, casterCount, true );
		DrawShadowMap( cmd, shadowFarMap, sunFar, casters, casterCount, true );

		// The cockpit, in front of the camera, and its own shadow map round the driver
		glm::mat4 eye = glm::inverse( poses.view ) * glm::scale( identity, glm::vec3( -1.0f, 1.0f, -1.0f ) );
		Caster cockpitParts[11];		// the body, the steering wheel, the needles, two wheels and their arms, two chains
		int cockpitCount = 0;
		glm::mat4 sunCockpit = SunMatrix( camera, SHADOW_COCKPIT_HALF, SHADOW_COCKPIT_DEPTH, SHADOW_COCKPIT_SIZE );
		if (inCockpit)
		{
			cockpitCount = CockpitParts( state, eye, poses.cars[shown.car].y + PLAYER_LIFT + CAR_GROUND - 1.0f, cockpitParts );	// the ground is at 1
			DrawShadowMap( cmd, shadowCockpitMap, sunCockpit, cockpitParts, cockpitCount, false );
		}

		SDL_GPUColorTargetInfo colour;
		SDL_zero( colour );
		colour.load_op = SDL_GPU_LOADOP_CLEAR;
		colour.clear_color.a = 1.0f;
		if (msaaTexture)
		{
			colour.texture = msaaTexture;
			colour.store_op = SDL_GPU_STOREOP_RESOLVE;
			colour.resolve_texture = target;
			colour.cycle = true;
		}
		else
		{
			colour.texture = target;
			colour.store_op = SDL_GPU_STOREOP_STORE;
		}
		SDL_GPUDepthStencilTargetInfo depth;
		SDL_zero( depth );
		depth.texture = depthTexture;
		depth.clear_depth = 0.0f;					// reversed depth: 0 is the far plane
		depth.load_op = SDL_GPU_LOADOP_CLEAR;
		depth.store_op = SDL_GPU_STOREOP_DONT_CARE;
		depth.stencil_load_op = SDL_GPU_LOADOP_DONT_CARE;
		depth.stencil_store_op = SDL_GPU_STOREOP_DONT_CARE;
		depth.cycle = true;
		SDL_GPURenderPass *pass = SDL_BeginGPURenderPass( cmd, &colour, 1, &depth );
		SDL_GPUViewport area = { static_cast<float>(left), static_cast<float>(top), static_cast<float>(width), static_cast<float>(height), 0.0f, COCKPIT_DEPTHS };
		SDL_SetGPUViewport( pass, &area );

		// The sky and the haze, for all the fragment shaders: pushed once, used by every draw after
		AtmosphereUniforms atmosphere;
		atmosphere.clipToDirection = clipToDirection;
		atmosphere.camera = glm::vec4( camera, 1.0f );
		atmosphere.up = UP;
		atmosphere.sun = SUN_DIRECTION;
		atmosphere.haze = glm::vec4( HAZE, HAZE_DISTANCE );
		// seconds, for the clouds' drift; wrapped (at a point where they're out of sight) to keep the float precise
		atmosphere.zenith = glm::vec4( ZENITH, static_cast<float>( SDL_GetTicks() % 3600000 ) / 1000.0f );
		atmosphere.shadowNear = sunNear;
		atmosphere.shadowFar = sunFar;
		atmosphere.light = LIGHT;
		SDL_PushGPUFragmentUniformData( cmd, 0, &atmosphere, sizeof(atmosphere) );

		DrawMesh( cmd, pass, skyPipeline, sky, identity, identity, false );
		DrawMesh( cmd, pass, groundPipeline, ground, viewProjection, identity, true );
		if (state.race.track >= 0)
			DrawMesh( cmd, pass, trackPipeline, track, viewProjection, identity, true, &trackRoad );
		ModelParams params;
		params.state = glm::vec4( 0.0f, 0.0f, 0.0f, static_cast<float>( SDL_GetTicks() % 3600000 ) / 1000.0f );
		params.options = glm::vec4( 0.0f );
		params.shadowCockpit = sunCockpit;
		SDL_PushGPUFragmentUniformData( cmd, 1, &params, sizeof(params) );
		if (scenery.buffer)
		{
			BindModel( cmd, pass, scenery, viewProjection, identity, NULL );
			DrawSceneryTiles( pass, viewProjection );
		}
		if (showOpponent)
			DrawCar( cmd, pass, viewProjection, opponentModel, opponentSpin.distance, params );
		for (int i = opponentsChains; i < playersChains; i++)
			DrawModel( cmd, pass, chain, viewProjection, casters[i].model, NULL );
		if (poses.racing && shown.camera.outside)
		{
			DrawCar( cmd, pass, viewProjection, playerModel, playerSpin.distance, params );
			for (int i = playersChains; i < casterCount; i++)
				DrawModel( cmd, pass, chain, viewProjection, casters[i].model, NULL );
			if (ShownDriver( state ).boost_on)
			{
				params.state.z = 1.0f;
				SDL_PushGPUFragmentUniformData( cmd, 1, &params, sizeof(params) );
				DrawFlames( pass, cmd, carFlame, viewProjection, playerModel );
			}
		}

		if (inCockpit)
		{
			// in front of everything else (reversed depth: 1 is nearest)
			area.min_depth = COCKPIT_DEPTHS;
			area.max_depth = 1.0f;
			SDL_SetGPUViewport( pass, &area );
			DrawCockpit( cmd, pass, viewProjection, eye, state, cockpitParts, cockpitCount, sunCockpit );
		}

		DrawSprites( cmd, pass, 0, screenSprites, width, height );
		DrawText( cmd, pass, draws, textDraws, ON_SCREEN, width, height );
		SDL_EndGPURenderPass( pass );
		SDL_SubmitGPUCommandBuffer( cmd );
	}
};

}

IRenderer *CreateGpuRenderer( void )
{
	return new GpuRenderer();
}
