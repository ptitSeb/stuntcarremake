#include <math.h>
#include "render/gpu/cockpit_model.h"

typedef glm::vec3 V;

const float VIEW = 0.41421356f;								// tan 22.5 degrees: the camera's half height at distance 1
const float DASH_TOP = 1.0f - 2.0f * 153.0f / 200.0f;		// where the classic cockpit's dashboard starts (COCKPIT_SIDE_HEIGHT of 200)

void BuildDamageLights( std::vector<ModelVertex> &out )
{
	// Wrapped round the front of the frame's bottom bar (along the dashboard's top), so it hides nothing of the view: a dark band a little proud of the bar,
	// with the lights following its curve
	const float dz = 62.0f - 4.0f, dTop = DASH_TOP * VIEW * dz;
	const V bar( 0.0f, dTop + 0.6f, dz + 1.2f );
	const float radius = 2.4f * 0.9f + 0.12f;		// the bar's, and a little more
	const float halfWidth = 12.6f, halfAngle = 0.75f;	// across, and round the bar (radians from the front)
	// a point on the band: x across, a from the front round towards the top
	auto onBand = [&]( float x, float a, float lift ) { return bar + V( x, (radius + lift) * sinf( a ), -(radius + lift) * cosf( a ) ); };

	ModelBuilder b;
	const Material HOUSING = MakeMaterial( 0x121214, 0.0f, 0.5f, PATTERN_RUBBER );
	b.Surface( 24, 8, [&]( float u, float v ) { return onBand( (u * 2.0f - 1.0f) * halfWidth, (1.0f - v * 2.0f) * halfAngle, 0.0f ); },
			   HOUSING, false );
	// a rim round its edges, so it looks set in rather than painted on
	std::vector<V> rim;
	for (int k = 0; k <= 8; k++)
		rim.push_back( onBand( -halfWidth, halfAngle - 2.0f * halfAngle * k / 8, 0.0f ) );
	for (int k = 0; k <= 8; k++)
		rim.push_back( onBand( halfWidth, -halfAngle + 2.0f * halfAngle * k / 8, 0.0f ) );
	rim.push_back( rim.front() );
	b.Tube( rim, 0.18f, 6, HOUSING );

	// the lights: domes on the band, the crack's row above the middle, the holes' row below it
	const float crackRow = 0.27f, holeRow = -0.33f;
	for (int i = 0; i < DAMAGE_LIGHTS; i++)
	{
		float x = -11.0f + 22.0f * i / (DAMAGE_LIGHTS - 1);
		Material led = MakeMaterial( 0x202020, 0.0f, 0.1f, PATTERN_LED, static_cast<float>(i) / (DAMAGE_LIGHTS - 1) );
		b.Ellipsoid( onBand( x, crackRow, 0.0f ), V( 0.58f, 0.58f, 0.58f ) * 0.95f, led, 10, 6 );
	}
	for (int j = 0; j < HOLE_LIGHTS; j++)
	{
		float x = 7.2f - 14.4f * j / (HOLE_LIGHTS - 1);		// from the right, as the holes
		Material led = MakeMaterial( 0x202020, 0.0f, 0.1f, PATTERN_LED, 2.0f + j );
		b.Ellipsoid( onBand( x, holeRow, 0.0f ), V( 0.36f ), led, 8, 5 );
	}
	out = b.vertices;
}
