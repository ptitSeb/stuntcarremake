// The vertices of the hi-res picture's detailed models, and the shapes made in code to go with the
// ones loaded from files (model_loader.h): flames, damage lights, the crane's chains and the scenery
// (scenery.h). Each vertex has a material (shaders/model.frag). Also the light that a model blocks
// from itself (ambient occlusion), worked out once when it's made.

#ifndef _RENDER_MODEL_BUILDER_H_
#define _RENDER_MODEL_BUILDER_H_

#include <functional>
#include <vector>
#include <glm/glm.hpp>

// The surface patterns shaders/model.frag knows (Material::pattern)
enum ModelPattern
{
	PATTERN_PLAIN = 0,		// just the colour, metalness and roughness
	PATTERN_PAINT,			// metallic paint under a clear coat
	PATTERN_CHROME,			// polished metal
	PATTERN_BRUSHED,		// brushed metal: fine streaks along u
	PATTERN_CAST,			// cast metal: speckled and dull
	PATTERN_TYRE,			// rubber: tread across the middle of v, sidewalls at its ends; u goes round
	PATTERN_CARBON,			// carbon fibre weave, in u and v
	PATTERN_PADDING,		// padded vinyl
	PATTERN_DISPLAY,		// the dashboard's display (the instruments texture), in u and v
	PATTERN_EXHAUST,		// chrome turning gold and blue with heat towards v = 0
	PATTERN_FRAME,			// paint, with the damage (crack and holes) along u
	PATTERN_RUBBER,			// dull rubber and plastic: hoses, grips
	PATTERN_GLOW,			// lights: the colour as it is, not lit
	PATTERN_VISOR,			// a tinted visor: dark glossy glass
	PATTERN_FOLIAGE,		// leaves and needles: clumps of light and shade (extra: varies it from tree to tree)
	PATTERN_LED,			// a damage light (extra: 0 to 1 along the crack's row, 2 and up the holes' row)
};

struct ModelVertex
{
	float x, y, z;
	float nx, ny, nz;
	float r, g, b;
	float metal, rough, pattern;
	float ao;				// 1 open, 0 blocked
	float u, v;
	float extra;			// for the pattern (e.g. how worn)
};

struct Material
{
	glm::vec3 colour;
	float metal, rough;
	int pattern;
	float extra;
};
Material MakeMaterial( unsigned rgb, float metal, float rough, int pattern = PATTERN_PLAIN, float extra = 0.0f );

class ModelBuilder
{
public:
	std::vector<ModelVertex> vertices;

	// A surface from a grid of points: f(u, v) for u and v from 0 to 1, nu by nv quads. Normals come
	// from the grid, so it is smooth. wrapU: u = 1 meets u = 0 (a closed ring). The texture
	// coordinates are u * uScale and v * vScale.
	void Surface( int nu, int nv, const std::function<glm::vec3( float, float )> &f, const Material &m,
				  bool wrapU, float uScale = 1.0f, float vScale = 1.0f );

	// A tube along a path, round in cross-section. u goes round, v along (in units of length / 10).
	void Tube( const std::vector<glm::vec3> &path, float radius, int sides, const Material &m );

	// A shape turned round an axis: the profile is (distance from the axis, distance along it),
	// from one end to the other. u goes round, v along the profile (0 to 1).
	void Lathe( const std::vector<glm::vec2> &profile, const glm::vec3 &origin, const glm::vec3 &axis, int sides,
				const Material &m, float uScale = 1.0f );

	void Ellipsoid( const glm::vec3 &centre, const glm::vec3 &radii, const Material &m, int nu = 24, int nv = 14 );

	// A flat shape: its corners in order, each to be seen from its middle
	void Polygon( const std::vector<glm::vec3> &points, const Material &m );

	// Light blocked by the model itself, for every vertex: rays out into the model's own shapes.
	// reach: how far (model units) something still darkens a point.
	void BakeOcclusion( float reach );
};

// Flames (shaders/flame.frag) coming out of pipes: at each point, along each direction; radius
// at the pipe, length. Each flame's number is in the vertices' extra, so they flicker apart.
void BuildFlames( std::vector<ModelVertex> &out, const std::vector<glm::vec3> &at, const std::vector<glm::vec3> &direction,
				  float radius, float length );

#endif
