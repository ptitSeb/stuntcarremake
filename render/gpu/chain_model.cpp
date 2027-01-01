#include <math.h>
#include "render/gpu/chain_model.h"

void BuildChain( std::vector<ModelVertex> &out, float length )
{
	const Material STEEL = MakeMaterial( 0xa9b0b8, 1.0f, 0.34f, PATTERN_CHROME );
	const float WIRE = 0.85f, HALF_WIDTH = 2.5f, HALF_STRAIGHT = 2.7f;		// a link: two half rings and two straights
	const float PITCH = 2 * (HALF_STRAIGHT + HALF_WIDTH - WIRE);			// so that each link rests in the next
	const float PI = 3.14159265f;

	ModelBuilder b;
	const int count = static_cast<int>( length / PITCH );
	for (int i = 0; i < count; i++)
	{
		const float middle = (i + 0.5f) * PITCH;
		const glm::vec3 side = (i & 1) ? glm::vec3( 0.0f, 0.0f, 1.0f ) : glm::vec3( 1.0f, 0.0f, 0.0f );
		const int sides = 6, steps = 12;
		b.Surface( sides, steps, [=]( float u, float v )
		{
			// v goes round the link, u round its wire
			float a = 2 * PI * v, w = 2 * PI * u;
			glm::vec3 out = side * cosf( a ) + glm::vec3( 0.0f, sinf( a ), 0.0f );
			glm::vec3 centre = out * HALF_WIDTH + glm::vec3( 0.0f, middle + (sinf( a ) > 0.001f ? HALF_STRAIGHT : sinf( a ) < -0.001f ? -HALF_STRAIGHT : 0.0f), 0.0f );
			return centre + out * (WIRE * cosf( w )) + glm::cross( side, glm::vec3( 0.0f, 1.0f, 0.0f ) ) * (WIRE * sinf( w ));
		}, STEEL, true );
	}
	out = b.vertices;
}
