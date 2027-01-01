// Loading Models/car.glb and Models/cockpit.glb (glTF 2.0, read by cgltf). The files are in
// metres with +Y up, the front along +Z and the right along +X, as Blender writes them; the game
// works in centimetres on the same axes. Objects are found by name; materials say which of the
// model shader's surfaces they are by the start of their names (paint_, chrome_, tyre_...); a
// few numbers come from Blender's custom properties (the glTF "extras").

#include "render/gpu/model_loader.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <string>
#include <vector>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/type_ptr.hpp>
#include "render/gpu/third_party/cgltf.h"

namespace
{

typedef glm::vec3 V;

const float UNITS = 100.0f;					// centimetres in a metre
const float VIEW = 0.41421356f;				// tan 22.5 degrees: the cockpit camera's half height at distance 1
const float FRAME_TOP_ON_SCREEN = 0.84f;	// where the frame's inner edge is in the classic cockpit
const float SUPER_LEAGUE_HUE = 230.0f;		// the super league's paint: the same shade, turned blue

// The parsed file, freed when this goes
struct Gltf
{
	cgltf_data *data;
	Gltf() : data( NULL ) {}
	~Gltf() { if (data) cgltf_free( data ); }
};

bool Open( const char *path, Gltf &file )
{
	FILE *f = fopen( path, "rb" );
	if (!f)
	{
		printf( "Models: no %s, so the simple one is drawn\n", path );
		return false;
	}
	fclose( f );
	cgltf_options options;
	memset( &options, 0, sizeof(options) );
	cgltf_result r = cgltf_parse_file( &options, path, &file.data );
	if (r == cgltf_result_success)
		r = cgltf_load_buffers( &options, file.data, path );
	if (r == cgltf_result_success)
		r = cgltf_validate( file.data );
	if (r != cgltf_result_success)
	{
		printf( "Models: %s isn't a glTF file that can be read (cgltf error %d), so the simple one is drawn\n", path, (int)r );
		return false;
	}
	return true;
}

// Blender's custom properties come in the extras as JSON: {"scr_radius":0.24}. These find a
// number or a string in them by its key (they're always small and simple).
const char *FindExtra( const cgltf_extras &extras, const char *key )
{
	if (!extras.data)
		return NULL;
	std::string quoted = std::string( "\"" ) + key + "\"";
	const char *at = strstr( extras.data, quoted.c_str() );
	if (!at)
		return NULL;
	at = strchr( at + quoted.size(), ':' );
	if (!at)
		return NULL;
	at++;
	while (*at == ' ')
		at++;
	return at;
}

bool ExtraNumber( const cgltf_extras &extras, const char *key, float &value )
{
	const char *at = FindExtra( extras, key );
	if (!at)
		return false;
	char *end;
	float v = strtof( at, &end );
	if (end == at)
		return false;
	value = v;
	return true;
}

std::string ExtraString( const cgltf_extras &extras, const char *key )
{
	const char *at = FindExtra( extras, key );
	if (!at || *at != '"')
		return std::string();
	const char *end = strchr( at + 1, '"' );
	return end ? std::string( at + 1, end ) : std::string();
}

// The surfaces, by the start of a material's name: "paint_body", "chrome.001" and so on
struct Kind
{
	const char *prefix;
	int pattern;
};
const Kind KINDS[] = {
	{ "frame_top", PATTERN_FRAME },		// the cockpit frame's top bar: chips, and the damage along it
	{ "frame", PATTERN_PAINT },
	{ "paint", PATTERN_PAINT },
	{ "plain", PATTERN_PLAIN },
	{ "chrome", PATTERN_CHROME },
	{ "exhaust", PATTERN_EXHAUST },
	{ "brushed", PATTERN_BRUSHED },
	{ "cast", PATTERN_CAST },
	{ "tyre", PATTERN_TYRE },
	{ "tire", PATTERN_TYRE },
	{ "carbon", PATTERN_CARBON },
	{ "padding", PATTERN_PADDING },
	{ "rubber", PATTERN_RUBBER },
	{ "glow", PATTERN_GLOW },
	{ "visor", PATTERN_VISOR },
	{ "display", PATTERN_DISPLAY },
};

int PatternFor( const std::string &name )
{
	for (size_t i = 0; i < sizeof(KINDS) / sizeof(KINDS[0]); i++)
	{
		size_t n = strlen( KINDS[i].prefix );
		if (name.compare( 0, n, KINDS[i].prefix ) == 0 && (name.size() == n || !isalpha( (unsigned char)name[n] )))
			return KINDS[i].pattern;
	}
	return PATTERN_PLAIN;
}

// glTF's colours are linear; the model shader takes them as they'd be written down (sRGB), as
// MakeMaterial's are
float Srgb( float c )
{
	c = c < 0.0f ? 0.0f : c > 1.0f ? 1.0f : c;
	return c <= 0.0031308f ? c * 12.92f : 1.055f * powf( c, 1.0f / 2.4f ) - 0.055f;
}

// The same shade turned to another hue; greys and whites stay as they are
V Rehue( const V &c, float hue )
{
	float top = fmaxf( c.r, fmaxf( c.g, c.b ) ), bottom = fminf( c.r, fminf( c.g, c.b ) );
	if (top <= 0.0f || (top - bottom) / top < 0.15f)
		return c;
	float s = (top - bottom) / top, h = hue / 60.0f;
	float f = h - floorf( h ), p = top * (1.0f - s), q = top * (1.0f - s * f), t = top * (1.0f - s * (1.0f - f));
	switch (static_cast<int>( floorf( h ) ) % 6)
	{
	case 0: return V( top, t, p );
	case 1: return V( q, top, p );
	case 2: return V( p, top, t );
	case 3: return V( p, q, top );
	case 4: return V( t, p, top );
	default: return V( top, p, q );
	}
}

Material MaterialFor( const cgltf_material *m, bool superLeague )
{
	Material out = MakeMaterial( 0xbfbfbf, 0.0f, 0.5f, PATTERN_PLAIN );
	if (!m)
		return out;
	std::string kind = ExtraString( m->extras, "scr_pattern" );
	out.pattern = PatternFor( kind.empty() ? std::string( m->name ? m->name : "" ) : kind );
	if (m->has_pbr_metallic_roughness)
	{
		const cgltf_pbr_metallic_roughness &pbr = m->pbr_metallic_roughness;
		out.colour = V( Srgb( pbr.base_color_factor[0] ), Srgb( pbr.base_color_factor[1] ), Srgb( pbr.base_color_factor[2] ) );
		out.metal = pbr.metallic_factor;
		out.rough = pbr.roughness_factor;
	}
	float fixed = 0.0f;
	ExtraNumber( m->extras, "scr_fixed_colour", fixed );
	if (superLeague && fixed == 0.0f && (out.pattern == PATTERN_PAINT || out.pattern == PATTERN_FRAME))
		out.colour = Rehue( out.colour, SUPER_LEAGUE_HUE );
	return out;
}

const cgltf_node *FindNode( const cgltf_data *data, const char *name )
{
	for (cgltf_size i = 0; i < data->nodes_count; i++)
		if (data->nodes[i].name && strcmp( data->nodes[i].name, name ) == 0)
			return &data->nodes[i];
	return NULL;
}

glm::mat4 WorldOf( const cgltf_node *node )
{
	float m[16];
	cgltf_node_transform_world( node, m );
	return glm::make_mat4( m );
}

// A mesh's triangles as the game's vertices, through the matrix (which takes them to game units)
void AddMesh( std::vector<ModelVertex> &out, const cgltf_mesh *mesh, const glm::mat4 &m, bool superLeague )
{
	glm::mat3 turn = glm::transpose( glm::inverse( glm::mat3( m ) ) );
	for (cgltf_size i = 0; i < mesh->primitives_count; i++)
	{
		const cgltf_primitive &p = mesh->primitives[i];
		const cgltf_accessor *position = cgltf_find_accessor( &p, cgltf_attribute_type_position, 0 );
		if (p.type != cgltf_primitive_type_triangles || !position)
			continue;
		const cgltf_accessor *normal = cgltf_find_accessor( &p, cgltf_attribute_type_normal, 0 );
		const cgltf_accessor *uv = cgltf_find_accessor( &p, cgltf_attribute_type_texcoord, 0 );
		Material look = MaterialFor( p.material, superLeague );
		cgltf_size count = p.indices ? p.indices->count : position->count;
		count -= count % 3;
		size_t first = out.size();
		for (cgltf_size k = 0; k < count; k++)
		{
			cgltf_size at = p.indices ? cgltf_accessor_read_index( p.indices, k ) : k;
			float xyz[3] = { 0.0f, 0.0f, 0.0f }, n[3] = { 0.0f, 1.0f, 0.0f }, t[2] = { 0.0f, 0.0f };
			cgltf_accessor_read_float( position, at, xyz, 3 );
			if (normal)
				cgltf_accessor_read_float( normal, at, n, 3 );
			if (uv)
				cgltf_accessor_read_float( uv, at, t, 2 );
			V place = V( m * glm::vec4( xyz[0], xyz[1], xyz[2], 1.0f ) );
			V facing = turn * V( n[0], n[1], n[2] );
			float length = glm::length( facing );
			facing = length > 1e-8f ? facing / length : V( 0.0f, 1.0f, 0.0f );
			ModelVertex v = { place.x, place.y, place.z, facing.x, facing.y, facing.z,
							  look.colour.r, look.colour.g, look.colour.b, look.metal, look.rough, static_cast<float>(look.pattern),
							  1.0f, t[0], t[1], look.extra };
			out.push_back( v );
		}
		if (!normal)		// flat, from each triangle
			for (size_t k = first; k + 2 < out.size(); k += 3)
			{
				V a( out[k].x, out[k].y, out[k].z ), b( out[k + 1].x, out[k + 1].y, out[k + 1].z ), c( out[k + 2].x, out[k + 2].y, out[k + 2].z );
				V f = glm::cross( b - a, c - a );
				f = glm::length( f ) > 1e-12f ? glm::normalize( f ) : V( 0.0f, 1.0f, 0.0f );
				for (int j = 0; j < 3; j++)
				{
					out[k + j].nx = f.x;
					out[k + j].ny = f.y;
					out[k + j].nz = f.z;
				}
			}
	}
}

// Everything with a mesh except the named parts, in place, as one body
void AddBody( std::vector<ModelVertex> &out, const cgltf_data *data, const std::vector<const cgltf_node *> &apart, bool superLeague )
{
	glm::mat4 units = glm::scale( glm::mat4( 1.0f ), V( UNITS ) );
	for (cgltf_size i = 0; i < data->nodes_count; i++)
	{
		const cgltf_node *node = &data->nodes[i];
		bool separate = false;
		for (size_t k = 0; k < apart.size(); k++)
			separate = separate || apart[k] == node;
		if (node->mesh && !separate)
			AddMesh( out, node->mesh, units * WorldOf( node ), superLeague );
	}
}

// A part drawn on its own (a wheel, the arms): its mesh about its own origin, and where that is
struct Part
{
	std::vector<ModelVertex> vertices;
	V centre;
	float radius, width;		// for a wheel: the furthest from its axle (along x), and across
};

Part LoadPart( const cgltf_node *node, bool superLeague )
{
	Part part;
	glm::mat4 world = WorldOf( node );
	part.centre = V( world[3] ) * UNITS;
	world[3] = glm::vec4( 0.0f, 0.0f, 0.0f, 1.0f );
	AddMesh( part.vertices, node->mesh, glm::scale( glm::mat4( 1.0f ), V( UNITS ) ) * world, superLeague );
	part.radius = part.width = 0.0f;
	for (size_t i = 0; i < part.vertices.size(); i++)
	{
		const ModelVertex &v = part.vertices[i];
		part.radius = fmaxf( part.radius, sqrtf( v.y * v.y + v.z * v.z ) );
		part.width = fmaxf( part.width, 2.0f * fabsf( v.x ) );
	}
	float radius;
	if (ExtraNumber( node->extras, "scr_radius", radius ) && radius > 0.0f)
		part.radius = radius * UNITS;
	return part;
}

// The Empties named flame_1, flame_2... : where the boost's flames come out, along their +Y
// (Blender's +Z before export)
void FindFlames( const cgltf_data *data, std::vector<V> &at, std::vector<V> &direction, float &radius )
{
	for (cgltf_size i = 0; i < data->nodes_count; i++)
	{
		const cgltf_node *node = &data->nodes[i];
		if (!node->name || strncmp( node->name, "flame", 5 ) != 0)
			continue;
		glm::mat4 world = WorldOf( node );
		at.push_back( V( world[3] ) * UNITS );
		direction.push_back( glm::normalize( glm::mat3( world ) * V( 0.0f, 1.0f, 0.0f ) ) );
		float r;
		if (ExtraNumber( node->extras, "scr_radius", r ) && r > 0.0f)
			radius = r * UNITS;
	}
}

// What the shader needs in each vertex's extra (shaders/model.frag): for the exhausts, V at the
// pipe's outlet (the heat runs back from there), found as the largest V near each flame; for the
// frame's top bar, V at its far end
void SetExtras( std::vector<ModelVertex> &vertices, const std::vector<V> &outlets )
{
	std::vector<float> outlet( outlets.size() + 1, 0.0f );
	std::vector<size_t> nearest( vertices.size(), 0 );
	float frameEnd = 0.0f;
	for (size_t i = 0; i < vertices.size(); i++)
	{
		const ModelVertex &v = vertices[i];
		if (v.pattern == PATTERN_FRAME)
			frameEnd = fmaxf( frameEnd, v.v );
		if (v.pattern != PATTERN_EXHAUST)
			continue;
		size_t best = outlets.size();
		float closest = 1e30f;
		for (size_t k = 0; k < outlets.size(); k++)
		{
			float d = glm::length( V( v.x, v.y, v.z ) - outlets[k] );
			if (d < closest)
			{
				closest = d;
				best = k;
			}
		}
		nearest[i] = best;
		outlet[best] = fmaxf( outlet[best], v.v );
	}
	for (size_t i = 0; i < vertices.size(); i++)
	{
		if (vertices[i].pattern == PATTERN_EXHAUST)
			vertices[i].extra = outlet[nearest[i]];
		else if (vertices[i].pattern == PATTERN_FRAME)
			vertices[i].extra = frameEnd > 0.0f ? frameEnd : 1.0f;
	}
}

// Light blocked by the model itself; the wheels (drawn on their own) block it too, where they are
// at rest, and are then taken out again
void Bake( std::vector<ModelVertex> &vertices, float reach, const std::vector<V> &wheels, float radius, float width )
{
	ModelBuilder b;
	b.vertices.swap( vertices );
	size_t own = b.vertices.size();
	const Material BLOCKER = MakeMaterial( 0x161618, 0.0f, 0.6f, PATTERN_RUBBER );
	for (size_t w = 0; w < wheels.size(); w++)
		b.Lathe( { glm::vec2( 0.0f, -width / 2 ), glm::vec2( radius, -width / 2 ), glm::vec2( radius, width / 2 ), glm::vec2( 0.0f, width / 2 ) },
				 wheels[w], V( 1.0f, 0.0f, 0.0f ), 24, BLOCKER );
	b.BakeOcclusion( reach );
	b.vertices.resize( own );
	vertices.swap( b.vertices );
}

void BakePart( std::vector<ModelVertex> &vertices, float reach )
{
	Bake( vertices, reach, std::vector<V>(), 0.0f, 0.0f );
}

size_t Triangles( size_t vertices )
{
	return vertices / 3;
}

// A warning when something the game relies on isn't where it should be
void Near( const char *path, const char *what, float is, float shouldBe, float within, const char *units )
{
	if (fabsf( is - shouldBe ) > within)
		printf( "Models: %s: %s is %.1f%s; it should be %.1f%s\n", path, what, is, units, shouldBe, units );
}

}	// namespace

bool LoadCarModel( const char *path, CarModel &car, bool superLeague )
{
	Gltf file;
	if (!Open( path, file ))
		return false;
	const cgltf_node *front = FindNode( file.data, "wheel_front" ), *rear = FindNode( file.data, "wheel_rear" );
	if (!front || !front->mesh || !rear || !rear->mesh)
	{
		printf( "Models: %s needs objects named wheel_front and wheel_rear, so the simple car is drawn\n", path );
		return false;
	}

	CarModel loaded;
	Part f = LoadPart( front, superLeague ), r = LoadPart( rear, superLeague );
	// the right-hand wheels as they are in the file, the left ones mirrored (as they're drawn)
	loaded.wheelCentre[1] = V( fabsf( f.centre.x ), f.centre.y, f.centre.z );
	loaded.wheelCentre[0] = V( -fabsf( f.centre.x ), f.centre.y, f.centre.z );
	loaded.wheelCentre[3] = V( fabsf( r.centre.x ), r.centre.y, r.centre.z );
	loaded.wheelCentre[2] = V( -fabsf( r.centre.x ), r.centre.y, r.centre.z );
	loaded.wheelRadius[0] = loaded.wheelRadius[1] = f.radius;
	loaded.wheelRadius[2] = loaded.wheelRadius[3] = r.radius;

	// The physics puts the wheels at the corners of the classic car's box, on the ground
	const char *names[2] = { "wheel_front", "wheel_rear" };
	const float SHOULD_X[2] = { 56.0f, 59.0f }, SHOULD_Z[2] = { 128.0f, -128.0f };
	for (int w = 0; w < 2; w++)
	{
		const V &is = loaded.wheelCentre[1 + 2 * w];
		std::string what = names[w];
		Near( path, (what + "'s centre across (x)").c_str(), is.x, SHOULD_X[w], 1.0f, " cm" );
		Near( path, (what + "'s centre along (z)").c_str(), is.z, SHOULD_Z[w], 1.0f, " cm" );
		Near( path, (what + "'s lowest point").c_str(), is.y - loaded.wheelRadius[1 + 2 * w], CAR_GROUND, 0.5f, " cm" );
	}

	std::vector<const cgltf_node *> apart;
	apart.push_back( front );
	apart.push_back( rear );
	AddBody( loaded.body, file.data, apart, superLeague );
	if (loaded.body.empty())
	{
		printf( "Models: %s has nothing besides its wheels, so the simple car is drawn\n", path );
		return false;
	}
	std::vector<V> flameAt, flameDirection;
	float flameRadius = 2.5f;
	FindFlames( file.data, flameAt, flameDirection, flameRadius );
	BuildFlames( loaded.flame, flameAt, flameDirection, flameRadius, 20.0f );
	SetExtras( loaded.body, flameAt );

	std::vector<V> wheels( loaded.wheelCentre, loaded.wheelCentre + 4 );
	Bake( loaded.body, 40.0f, wheels, r.radius, fmaxf( f.width, r.width ) );
	loaded.frontWheel.swap( f.vertices );
	loaded.rearWheel.swap( r.vertices );
	BakePart( loaded.frontWheel, 12.0f );
	BakePart( loaded.rearWheel, 12.0f );

	printf( "Models: %s: %zu triangles in the body, %zu and %zu in the wheels, %zu flames\n", path,
			Triangles( loaded.body.size() ), Triangles( loaded.frontWheel.size() ), Triangles( loaded.rearWheel.size() ), flameAt.size() );
	car = loaded;
	return true;
}

bool LoadCockpitModel( const char *path, CockpitModel &cockpit, bool superLeague )
{
	Gltf file;
	if (!Open( path, file ))
		return false;
	const char *needed[4] = { "cockpit_wheel", "cockpit_arms", "display", "frame_top" };
	const cgltf_node *nodes[4];
	std::string missing;
	for (int i = 0; i < 4; i++)
	{
		nodes[i] = FindNode( file.data, needed[i] );
		if (!nodes[i] || !nodes[i]->mesh)
			missing += std::string( missing.empty() ? "" : ", " ) + needed[i];
	}
	if (!missing.empty())
	{
		printf( "Models: %s has no %s, so the classic cockpit is drawn\n", path, missing.c_str() );
		return false;
	}

	CockpitModel loaded;
	Part wheel = LoadPart( nodes[0], superLeague ), arms = LoadPart( nodes[1], superLeague );
	loaded.wheelCentre[1] = V( fabsf( wheel.centre.x ), wheel.centre.y, wheel.centre.z );
	loaded.wheelCentre[0] = V( -fabsf( wheel.centre.x ), wheel.centre.y, wheel.centre.z );
	loaded.wheelRadius = wheel.radius;
	loaded.armPivot[1] = V( fabsf( arms.centre.x ), arms.centre.y, arms.centre.z );
	loaded.armPivot[0] = V( -fabsf( arms.centre.x ), arms.centre.y, arms.centre.z );
	loaded.hubInset = 8.0f;
	float inset;
	if (ExtraNumber( nodes[1]->extras, "scr_hub_inset", inset ))
		loaded.hubInset = inset * UNITS;

	std::vector<const cgltf_node *> apart;
	apart.push_back( nodes[0] );
	apart.push_back( nodes[1] );

	// The steering wheel, if it's on its own: it turns about its local +Y (Blender's +Z), which
	// points along the column towards the driver
	const cgltf_node *steering = FindNode( file.data, "steering_wheel" );
	if (steering && steering->mesh)
	{
		Part s = LoadPart( steering, superLeague );
		loaded.steering.swap( s.vertices );
		loaded.steeringCentre = s.centre;
		loaded.steeringAxis = glm::normalize( glm::mat3( WorldOf( steering ) ) * V( 0.0f, 1.0f, 0.0f ) );
		if (loaded.steeringAxis.z > 0.0f)
			printf( "Models: %s: steering_wheel's axis points away from the driver; it will turn the wrong way\n", path );
		apart.push_back( steering );
	}

	// And the dials' needles, the same way: the game's speed, the engine's revs and the car's height
	const char *needles[COCKPIT_NEEDLES] = { "speed_needle", "revs_needle", "height_needle" };
	for (int k = 0; k < COCKPIT_NEEDLES; k++)
	{
		const cgltf_node *needle = FindNode( file.data, needles[k] );
		if (needle && needle->mesh)
		{
			Part n = LoadPart( needle, superLeague );
			loaded.needle[k].swap( n.vertices );
			loaded.needleCentre[k] = n.centre;
			loaded.needleAxis[k] = glm::normalize( glm::mat3( WorldOf( needle ) ) * V( 0.0f, 1.0f, 0.0f ) );
			apart.push_back( needle );
		}
	}
	AddBody( loaded.body, file.data, apart, superLeague );

	// Checks: the frame where the classic one is on the screen, the display the instruments' shape
	float frameTop = 1e30f, displayArea = 0.0f, displayLeft = 1e30f, displayRight = -1e30f;
	for (size_t i = 0; i < loaded.body.size(); i++)
	{
		const ModelVertex &v = loaded.body[i];
		if (v.pattern == PATTERN_FRAME && v.z > 1.0f)
			frameTop = fminf( frameTop, v.y / (v.z * VIEW) );
		// (the main display: the top half of the instruments texture; the lap times have the bottom)
		if (v.pattern == PATTERN_DISPLAY && i % 3 == 2)
		{
			const ModelVertex &a = loaded.body[i - 2], &b = loaded.body[i - 1];
			if (a.v > 0.501f || b.v > 0.501f || v.v > 0.501f)
				continue;
			displayLeft = fminf( displayLeft, fminf( a.x, fminf( b.x, v.x ) ) );
			displayRight = fmaxf( displayRight, fmaxf( a.x, fmaxf( b.x, v.x ) ) );
			displayArea += 0.5f * glm::length( glm::cross( V( b.x - a.x, b.y - a.y, b.z - a.z ), V( v.x - a.x, v.y - a.y, v.z - a.z ) ) );
		}
	}
	Near( path, "the frame's top inner edge, on the screen,", frameTop, FRAME_TOP_ON_SCREEN, 0.03f, "" );
	if (displayArea > 0.0f)
	{
		float across = displayRight - displayLeft;
		Near( path, "the display's width for its height", across * across / displayArea, 4.0f, 0.1f, "" );
	}

	std::vector<V> flameAt, flameDirection;
	float flameRadius = 2.9f;
	FindFlames( file.data, flameAt, flameDirection, flameRadius );
	BuildFlames( loaded.flame, flameAt, flameDirection, flameRadius, 22.0f );
	SetExtras( loaded.body, flameAt );

	std::vector<V> wheels( loaded.wheelCentre, loaded.wheelCentre + 2 );
	Bake( loaded.body, 30.0f, wheels, wheel.radius, wheel.width );
	loaded.wheel.swap( wheel.vertices );
	loaded.arms.swap( arms.vertices );
	BakePart( loaded.wheel, 10.0f );
	BakePart( loaded.arms, 10.0f );
	BakePart( loaded.steering, 10.0f );

	printf( "Models: %s: %zu triangles in the body, %zu in the wheel, %zu in the arms, %zu in the steering wheel, %zu flames\n", path,
			Triangles( loaded.body.size() ), Triangles( loaded.wheel.size() ), Triangles( loaded.arms.size() ),
			Triangles( loaded.steering.size() ), flameAt.size() );
	cockpit = loaded;
	return true;
}
