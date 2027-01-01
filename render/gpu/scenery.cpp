// The countryside round a track (see scenery.h). A unit is about a centimetre.
//
// A few trees of each kind are built and shaded once, then copied all over the place, each turned,
// sized and tinted its own way. Far from the track, where a car never goes, they are simpler copies.
//
// Random numbers are drawn one to a statement: a compiler may work out a function's arguments in any
// order, which would make the countryside differ from one compiler to another.

#include <math.h>
#include <algorithm>
#include "render/gpu/scenery.h"

namespace {

const float PI = 3.14159265f;
const float CELL = 1024.0f;					// the keep-clear map's squares
const float REACH = 300000.0f;				// how far out it covers, each way from the track's middle
const float CLEAR_OF_TREES = 6500.0f;		// nothing this close to the track (cars do leave it)
const float CLEAR_OF_BUILDINGS = 16000.0f;	// and no buildings this close
const float FURTHEST = 190000.0f;			// from the track's middle: the haze hides anything beyond
const float FAR_AWAY = 40000.0f;			// this far outside the track, the simpler copies do
const float TILE = 16384.0f;				// how far across a SceneryTile is

// Random numbers of its own, so that the game's rand() isn't touched
class Random
{
public:
	explicit Random( unsigned seed ) : state( seed * 2654435761u + 12345u ) { Next(); Next(); }
	unsigned Next( void )
	{
		state ^= state << 13;
		state ^= state >> 17;
		state ^= state << 5;
		return state;
	}
	float Unit( void ) { return (Next() & 0xffffff) / 16777216.0f; }		// 0 to 1
	float Range( float lo, float hi ) { return lo + (hi - lo) * Unit(); }

private:
	unsigned state;
};

// How near the track each square of the ground is
class ClearMap
{
public:
	enum { CLEAR, NO_BUILDINGS, NOTHING };

	ClearMap( const std::vector<glm::vec2> &track, const glm::vec2 &centre )
		: corner( centre - glm::vec2( REACH ) ), size( static_cast<int>(2.0f * REACH / CELL) ), level( size * size, CLEAR )
	{
		for (size_t i = 0; i < track.size(); i++)
			Mark( track[i] );
	}

	int At( const glm::vec2 &p ) const
	{
		const int x = Square( p.x - corner.x ), z = Square( p.y - corner.y );
		return Inside( x, z ) ? level[z * size + x] : CLEAR;
	}

private:
	glm::vec2 corner;
	int size;
	std::vector<unsigned char> level;

	static int Square( float distance ) { return static_cast<int>(floorf( distance / CELL )); }
	bool Inside( int x, int z ) const { return x >= 0 && z >= 0 && x < size && z < size; }

	void Mark( const glm::vec2 &p )
	{
		const int cx = Square( p.x - corner.x ), cz = Square( p.y - corner.y );
		const int r = static_cast<int>(ceilf( CLEAR_OF_BUILDINGS / CELL )) + 1;
		for (int z = cz - r; z <= cz + r; z++)
			for (int x = cx - r; x <= cx + r; x++)
			{
				if (!Inside( x, z ))
					continue;
				const glm::vec2 middle = corner + glm::vec2( x + 0.5f, z + 0.5f ) * CELL;
				const float d = glm::length( middle - p ) - CELL * 0.71f;		// to the square's nearest part
				unsigned char &l = level[z * size + x];
				if (d < CLEAR_OF_TREES)
					l = NOTHING;
				else if (d < CLEAR_OF_BUILDINGS && l == CLEAR)
					l = NO_BUILDINGS;
			}
	}
};

typedef std::vector<ModelVertex> Shape;		// a tree or a farm about its foot, ready to be copied

// A trunk or a branch, narrowing from one end to the other
void Trunk( ModelBuilder &b, const glm::vec3 &from, const glm::vec3 &to, float radius, float radiusEnd, int sides, const Material &m )
{
	b.Lathe( { glm::vec2( radius, 0.0f ), glm::vec2( radiusEnd, glm::distance( from, to ) ) }, from, to - from, sides, m );
}

// A conifer: a trunk, and tiers of drooping needles that narrow to the top. simple: for far away
Shape Conifer( Random &random, bool simple )
{
	ModelBuilder b;
	const Material bark = MakeMaterial( 0x4a3a2c, 0.0f, 0.9f );
	const Material needles = MakeMaterial( 0x2c4a2c, 0.0f, 0.85f, PATTERN_FOLIAGE );
	const float height = 2000.0f, radius = random.Range( 380.0f, 520.0f );
	Trunk( b, glm::vec3( 0.0f, -40.0f, 0.0f ), glm::vec3( 0.0f, height * 0.5f, 0.0f ), 45.0f, 25.0f, 6, bark );
	const int TIERS = 4;
	for (int t = 0; t < TIERS; t++)
	{
		const float f = static_cast<float>(t) / TIERS;
		const float r = radius * (1.0f - 0.62f * f) * random.Range( 0.9f, 1.08f );
		const float h = height * (0.42f - 0.07f * f);
		// from just above the axis underneath, out and down to the drooping edge, then up to the tip
		std::vector<glm::vec2> profile = { glm::vec2( 0.0f, h * 0.25f ), glm::vec2( r * 0.75f, h * 0.02f ), glm::vec2( r, 0.0f ),
										   glm::vec2( r * 0.82f, h * 0.18f ), glm::vec2( r * 0.4f, h * 0.62f ), glm::vec2( 0.0f, h ) };
		if (simple)
			profile = { glm::vec2( r, 0.0f ), glm::vec2( r * 0.4f, h * 0.62f ), glm::vec2( 0.0f, h ) };
		b.Lathe( profile, glm::vec3( 0.0f, height * (0.12f + 0.2f * f), 0.0f ), glm::vec3( 0.0f, 1.0f, 0.0f ), simple ? 6 : 9, needles );
	}
	b.BakeOcclusion( 260.0f );
	return b.vertices;
}

// A broadleaf tree: a trunk that forks, and a crown of rounded clumps
Shape Broadleaf( Random &random, bool simple )
{
	ModelBuilder b;
	const Material bark = MakeMaterial( 0x5a4a3a, 0.0f, 0.9f );
	const Material leaves = MakeMaterial( 0x4c6c30, 0.0f, 0.85f, PATTERN_FOLIAGE );
	const float height = 1200.0f, crown = random.Range( 480.0f, 620.0f );
	glm::vec3 fork( 0.0f, height * 0.38f, 0.0f );
	fork.x = random.Range( -40.0f, 40.0f );
	fork.z = random.Range( -40.0f, 40.0f );
	Trunk( b, glm::vec3( 0.0f, -40.0f, 0.0f ), fork, 55.0f, 42.0f, 6, bark );
	for (int k = 0; k < 3; k++)
	{
		const float a = k * 2.0f * PI / 3.0f + random.Range( -0.4f, 0.4f );
		Trunk( b, fork, fork + glm::vec3( cosf( a ) * crown * 0.45f, height * 0.25f, sinf( a ) * crown * 0.45f ), 30.0f, 14.0f, 5, bark );
	}
	// The crown: a big clump in the middle and smaller ones round it
	b.Ellipsoid( glm::vec3( 0.0f, height * 0.7f, 0.0f ), glm::vec3( crown * 0.85f, crown * 0.62f, crown * 0.85f ), leaves,
				 simple ? 7 : 10, simple ? 4 : 7 );
	const int clumps = 4 + static_cast<int>(random.Unit() * 3.0f);
	for (int k = 0; k < clumps; k++)
	{
		const float a = k * 2.0f * PI / clumps + random.Range( -0.3f, 0.3f );
		const float r = crown * random.Range( 0.45f, 0.62f );
		const float y = height * random.Range( 0.55f, 0.8f );
		b.Ellipsoid( glm::vec3( cosf( a ) * crown * 0.55f, y, sinf( a ) * crown * 0.55f ), glm::vec3( r, r * 0.8f, r ), leaves,
					 simple ? 6 : 8, simple ? 4 : 6 );
	}
	b.BakeOcclusion( 320.0f );
	return b.vertices;
}

// A leaf colour for one tree: summer greens, some yellower in the heat, a few darker
glm::vec3 LeafTint( Random &random )
{
	const float kind = random.Unit();
	if (kind < 0.15f)
		return glm::vec3( 1.25f, 1.12f, 0.8f );		// yellowing
	if (kind < 0.3f)
		return glm::vec3( 0.8f, 0.85f, 0.9f );		// dark
	const float light = random.Range( 0.9f, 1.1f );
	const float red = random.Range( 0.92f, 1.08f );
	const float blue = random.Range( 0.9f, 1.05f );
	return light * glm::vec3( red, 1.0f, blue );
}

// A copy of a shape standing at foot (x, z), turned and sized; its leaves tinted, and varied by extra
void Place( const Shape &shape, std::vector<ModelVertex> &out, const glm::vec2 &foot, float turn, const glm::vec3 &scale,
			const glm::vec3 &tint, float extra )
{
	const float c = cosf( turn ), s = sinf( turn );
	for (size_t i = 0; i < shape.size(); i++)
	{
		ModelVertex v = shape[i];
		const glm::vec3 at = glm::vec3( v.x, v.y, v.z ) * scale;
		v.x = foot.x + c * at.x + s * at.z;
		v.y = at.y;
		v.z = foot.y - s * at.x + c * at.z;
		const glm::vec3 n = glm::normalize( glm::vec3( v.nx, v.ny, v.nz ) / scale );
		v.nx = c * n.x + s * n.z;
		v.ny = n.y;
		v.nz = -s * n.x + c * n.z;
		if (v.pattern == PATTERN_FOLIAGE)
		{
			v.r *= tint.r;
			v.g *= tint.g;
			v.b *= tint.b;
			v.extra = extra;
		}
		out.push_back( v );
	}
}

// A box, without its underside. foot: the middle of it
void Box( ModelBuilder &b, const glm::vec3 &foot, const glm::vec3 &half, const Material &m )
{
	const glm::vec3 x( half.x, 0.0f, 0.0f ), z( 0.0f, 0.0f, half.z ), up( 0.0f, 2.0f * half.y, 0.0f );
	const glm::vec3 corner[4] = { foot - x - z, foot + x - z, foot + x + z, foot - x + z };
	for (int k = 0; k < 4; k++)
		b.Polygon( { corner[k], corner[(k + 1) % 4], corner[(k + 1) % 4] + up, corner[k] + up }, m );
	b.Polygon( { corner[0] + up, corner[1] + up, corner[2] + up, corner[3] + up }, m );
}

// A building along x: its walls, the gables at their ends, and a pitched roof that hangs over them
void Building( ModelBuilder &b, const glm::vec3 &foot, const glm::vec3 &half, float rise, float overhang, const Material &wall, const Material &roof )
{
	Box( b, foot, half, wall );
	const float eaves = 2.0f * half.y;
	for (int side = -1; side <= 1; side += 2)
	{
		const float x = side * half.x;
		b.Polygon( { foot + glm::vec3( x, eaves, -half.z ), foot + glm::vec3( x, eaves + rise, 0.0f ), foot + glm::vec3( x, eaves, half.z ) }, wall );
		const float end = half.x + overhang, edge = side * (half.z + overhang);
		b.Polygon( { foot + glm::vec3( -end, eaves, edge ), foot + glm::vec3( end, eaves, edge ),
					 foot + glm::vec3( end, eaves + rise, 0.0f ), foot + glm::vec3( -end, eaves + rise, 0.0f ) }, roof );
	}
}

// A farm: a house, a barn across the yard, and perhaps a silo
Shape Farm( Random &random )
{
	ModelBuilder b;
	const Material render = MakeMaterial( random.Unit() < 0.5f ? 0xe8e0cc : 0xd8cbb0, 0.0f, 0.9f );
	const Material barnWall = MakeMaterial( random.Unit() < 0.6f ? 0x8c2e24 : 0x6c7064, 0.0f, 0.8f );
	const Material slate = MakeMaterial( 0x4a4e56, 0.0f, 0.6f ), tiles = MakeMaterial( 0x8a4632, 0.0f, 0.75f );
	const Material tin = MakeMaterial( 0x8a8e90, 0.7f, 0.45f, PATTERN_BRUSHED );
	const Material window = MakeMaterial( 0x22282e, 0.0f, 0.15f ), door = MakeMaterial( 0x3a2a20, 0.0f, 0.7f );

	const glm::vec3 house( 550.0f, 280.0f, 400.0f );		// half its size
	const float front = -house.z - 2.0f;
	Building( b, glm::vec3( 0.0f ), house, 330.0f, 40.0f, render, random.Unit() < 0.5f ? slate : tiles );
	Box( b, glm::vec3( 300.0f, 665.0f, 100.0f ), glm::vec3( 45.0f, 140.0f, 45.0f ), render );		// the chimney
	for (int k = 0; k < 4; k++)
		Box( b, glm::vec3( (k & 1) ? 275.0f : -275.0f, (k & 2) ? 320.0f : 90.0f, front ), glm::vec3( 70.0f, 60.0f, 3.0f ), window );
	Box( b, glm::vec3( 0.0f, 0.0f, front ), glm::vec3( 50.0f, 110.0f, 3.0f ), door );

	glm::vec3 at( 0.0f );
	at.x = random.Range( -300.0f, 300.0f );
	at.z = random.Range( 1500.0f, 2000.0f );
	const glm::vec3 barn( random.Range( 1000.0f, 1400.0f ), 300.0f, 650.0f );
	Building( b, at, barn, 420.0f, 30.0f, barnWall, tin );
	Box( b, at + glm::vec3( 0.0f, 0.0f, -barn.z - 2.0f ), glm::vec3( 260.0f, 230.0f, 3.0f ), door );

	if (random.Unit() < 0.6f)
	{
		at += glm::vec3( barn.x + 450.0f, 0.0f, random.Range( -200.0f, 200.0f ) );
		const float r = 280.0f, h = random.Range( 1300.0f, 1700.0f );
		b.Lathe( { glm::vec2( r, 0.0f ), glm::vec2( r, h ), glm::vec2( r * 0.7f, h + r * 0.55f ), glm::vec2( 0.0f, h + r * 0.75f ) },
				 at, glm::vec3( 0.0f, 1.0f, 0.0f ), 14, tin, 6.0f );
	}
	b.BakeOcclusion( 600.0f );
	return b.vertices;
}

// The triangles sorted into squares, each with the box round it, without those that have no area
// (at the tops of the trees, where the grid closes to a point)
void SortIntoTiles( std::vector<ModelVertex> &vertices, std::vector<SceneryTile> &tiles )
{
	struct Triangle { int square; size_t at; };
	std::vector<Triangle> order;
	auto Same = [&]( size_t a, size_t b ) { return vertices[a].x == vertices[b].x && vertices[a].y == vertices[b].y && vertices[a].z == vertices[b].z; };
	for (size_t t = 0; t + 2 < vertices.size(); t += 3)
	{
		if (Same( t, t + 1 ) || Same( t + 1, t + 2 ) || Same( t, t + 2 ))
			continue;
		const float x = (vertices[t].x + vertices[t + 1].x + vertices[t + 2].x) / 3.0f;
		const float z = (vertices[t].z + vertices[t + 1].z + vertices[t + 2].z) / 3.0f;
		const Triangle triangle = { static_cast<int>(floorf( z / TILE )) * 1000 + static_cast<int>(floorf( x / TILE )), t };
		order.push_back( triangle );
	}
	std::stable_sort( order.begin(), order.end(), []( const Triangle &a, const Triangle &b ) { return a.square < b.square; } );

	std::vector<ModelVertex> sorted;
	sorted.reserve( vertices.size() );
	for (size_t i = 0; i < order.size(); i++)
	{
		if (i == 0 || order[i].square != order[i - 1].square)
		{
			SceneryTile tile = { static_cast<unsigned>(sorted.size()), 0, glm::vec3( 1e30f ), glm::vec3( -1e30f ) };
			tiles.push_back( tile );
		}
		SceneryTile &tile = tiles.back();
		for (int k = 0; k < 3; k++)
		{
			const ModelVertex &v = vertices[order[i].at + k];
			sorted.push_back( v );
			tile.lo = glm::min( tile.lo, glm::vec3( v.x, v.y, v.z ) );
			tile.hi = glm::max( tile.hi, glm::vec3( v.x, v.y, v.z ) );
		}
		tile.count += 3;
	}
	vertices.swap( sorted );
}

}

void BuildScenery( const std::vector<glm::vec2> &track, unsigned seed, std::vector<ModelVertex> &out,
				   std::vector<SceneryTile> &tiles )
{
	out.clear();
	tiles.clear();
	if (track.empty())
		return;
	glm::vec2 lo( 1e30f ), hi( -1e30f );
	for (size_t i = 0; i < track.size(); i++)
	{
		lo = glm::min( lo, track[i] );
		hi = glm::max( hi, track[i] );
	}
	const glm::vec2 centre = (lo + hi) * 0.5f;
	const ClearMap clear( track, centre );
	Random random( seed + 1 );

	const int KINDS = 4;		// of each
	Shape conifers[2][KINDS], broadleaves[2][KINDS];		// [1]: the same ones, simpler
	for (int k = 0; k < KINDS; k++)
	{
		Random same = random;
		conifers[0][k] = Conifer( random, false );
		conifers[1][k] = Conifer( same, true );
		broadleaves[0][k] = Broadleaf( random, false );
		broadleaves[1][k] = Broadleaf( same, true );
	}
	const float farOut = glm::length( hi - lo ) * 0.5f + FAR_AWAY;

	// Somewhere at random, more often near the track than far out
	auto Somewhere = [&]( float nearest )
	{
		const float a = random.Range( 0.0f, 2.0f * PI );
		const float r = nearest + (FURTHEST - nearest) * powf( random.Unit(), 0.8f );
		return centre + glm::vec2( cosf( a ), sinf( a ) ) * r;
	};
	auto Tree = [&]( const glm::vec2 &p, float coniferShare )
	{
		if (clear.At( p ) == ClearMap::NOTHING)
			return;
		const bool conifer = random.Unit() < coniferShare;
		const int distant = glm::distance( p, centre ) > farOut;
		const Shape &shape = (conifer ? conifers : broadleaves)[distant][random.Next() % KINDS];
		const float size = random.Range( 0.75f, 1.3f ) * (conifer ? 1.0f : 1.1f);
		const float turn = random.Range( 0.0f, 2.0f * PI );
		const float tall = random.Range( 0.88f, 1.15f );
		const glm::vec3 tint = LeafTint( random );
		Place( shape, out, p, turn, glm::vec3( size, size * tall, size ), tint, random.Unit() );
	};

	// Woods: some mostly conifers (plantations), some mixed
	for (int w = 0; w < 55; w++)
	{
		const glm::vec2 middle = Somewhere( 9000.0f );
		const float radius = random.Range( 2500.0f, 11000.0f );
		const float coniferShare = random.Unit() < 0.35f ? 0.9f : 0.25f;
		const int trees = static_cast<int>(radius * radius / 2.2e6f) + 5;
		for (int t = 0; t < trees; t++)
		{
			const float a = random.Range( 0.0f, 2.0f * PI );
			const float r = radius * sqrtf( random.Unit() );
			Tree( middle + glm::vec2( cosf( a ), sinf( a ) ) * r, coniferShare );
		}
	}

	// Hedges between the fields, with a tree now and then
	const Material hedge = MakeMaterial( 0x3e5c2c, 0.0f, 0.85f, PATTERN_FOLIAGE );
	ModelBuilder hedges;
	for (int h = 0; h < 32; h++)
	{
		const glm::vec2 start = Somewhere( 9000.0f );
		const float a = random.Range( 0.0f, PI );
		const glm::vec2 along( cosf( a ), sinf( a ) ), across( -along.y, along.x );
		const float length = random.Range( 9000.0f, 30000.0f );
		for (float d = 0.0f; d < length; d += 460.0f)
		{
			const glm::vec2 p = start + along * d + across * random.Range( -60.0f, 60.0f );
			if (clear.At( p ) == ClearMap::NOTHING)
				continue;
			const float r = random.Range( 250.0f, 330.0f );
			const float y = random.Range( 90.0f, 140.0f );
			const float height = random.Range( 150.0f, 210.0f );
			hedges.Ellipsoid( glm::vec3( p.x, y, p.y ), glm::vec3( r, height, r * 0.7f ), hedge, 7, glm::distance( p, centre ) > farOut ? 2 : 4 );
			if (random.Unit() < 0.08f)
				Tree( p, 0.1f );
		}
	}
	out.insert( out.end(), hedges.vertices.begin(), hedges.vertices.end() );

	// Lone trees in the fields
	for (int t = 0; t < 140; t++)
		Tree( Somewhere( 8000.0f ), 0.2f );

	// Farms, with trees round them
	for (int farms = 0, tries = 0; farms < 6 && tries < 200; tries++)
	{
		const glm::vec2 p = Somewhere( 30000.0f );
		bool room = true;
		for (int k = 0; k < 9; k++)
			room = room && clear.At( p + glm::vec2( k % 3 - 1, k / 3 - 1 ) * 2500.0f ) == ClearMap::CLEAR;
		if (!room)
			continue;
		const float turn = random.Range( 0.0f, 2.0f * PI );
		Place( Farm( random ), out, p, turn, glm::vec3( 1.0f ), glm::vec3( 1.0f ), 0.0f );
		for (int t = 0; t < 6; t++)
		{
			const float x = random.Range( -2600.0f, 2600.0f );
			const float z = random.Range( -3200.0f, -1300.0f );
			Tree( p + glm::vec2( x, z ), 0.3f );
		}
		farms++;
	}
	SortIntoTiles( out, tiles );
}
