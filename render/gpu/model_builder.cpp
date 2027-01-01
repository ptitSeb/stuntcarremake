#include <math.h>
#include <string.h>
#include <unordered_map>
#include "render/gpu/model_builder.h"

namespace {

const float PI = 3.14159265358979f;

glm::vec3 AnyPerpendicular( const glm::vec3 &d )
{
	glm::vec3 a = fabsf( d.y ) < 0.9f ? glm::vec3( 0, 1, 0 ) : glm::vec3( 1, 0, 0 );
	return glm::normalize( glm::cross( d, a ) );
}

}

Material MakeMaterial( unsigned rgb, float metal, float rough, int pattern, float extra )
{
	Material m;
	m.colour = glm::vec3( ((rgb >> 16) & 0xff) / 255.0f, ((rgb >> 8) & 0xff) / 255.0f, (rgb & 0xff) / 255.0f );
	m.metal = metal;
	m.rough = rough;
	m.pattern = pattern;
	m.extra = extra;
	return m;
}

void ModelBuilder::Surface( int nu, int nv, const std::function<glm::vec3( float, float )> &f, const Material &m,
							bool wrapU, float uScale, float vScale )
{
	int cols = nu + 1, rows = nv + 1;
	std::vector<glm::vec3> p( cols * rows ), n( cols * rows );
	for (int j = 0; j < rows; j++)
		for (int i = 0; i < cols; i++)
			p[j * cols + i] = f( static_cast<float>(i) / nu, static_cast<float>(j) / nv );

	// Normals from the neighbouring points. Where the grid closes to a point (a pole), the
	// neighbours in v are used instead.
	for (int j = 0; j < rows; j++)
		for (int i = 0; i < cols; i++)
		{
			int i0 = i - 1, i1 = i + 1;
			if (wrapU)
			{
				if (i0 < 0) i0 = nu - 1;
				if (i1 > nu) i1 = 1;
			}
			else
			{
				if (i0 < 0) i0 = 0;
				if (i1 > nu) i1 = nu;
			}
			int j0 = j > 0 ? j - 1 : 0, j1 = j < nv ? j + 1 : nv;
			glm::vec3 du = p[j * cols + i1] - p[j * cols + i0];
			glm::vec3 dv = p[j1 * cols + i] - p[j0 * cols + i];
			glm::vec3 c = glm::cross( du, dv );
			if (glm::length( c ) <= 1e-3f * glm::dot( dv, dv ))
			{
				// a pole (its points may be a rounding error apart): the average of the next ring's normals
				int jn = (j == 0) ? 1 : nv - 1;
				glm::vec3 sum( 0.0f );
				for (int k = 0; k < nu; k++)
				{
					glm::vec3 a = p[jn * cols + k + 1] - p[jn * cols + k];
					glm::vec3 b = p[jn * cols + k] - p[j * cols + k];
					sum += glm::cross( a, b ) * (j == 0 ? 1.0f : -1.0f);
				}
				c = sum;
			}
			float l = glm::length( c );
			n[j * cols + i] = l > 1e-12f ? c / l : glm::vec3( 0, 1, 0 );
		}

	auto vertex = [&]( int i, int j )
	{
		const glm::vec3 &q = p[j * cols + i], &nn = n[j * cols + i];
		ModelVertex v = { q.x, q.y, q.z, nn.x, nn.y, nn.z, m.colour.r, m.colour.g, m.colour.b,
						  m.metal, m.rough, static_cast<float>(m.pattern), 1.0f,
						  static_cast<float>(i) / nu * uScale, static_cast<float>(j) / nv * vScale, m.extra };
		return v;
	};
	for (int j = 0; j < nv; j++)
		for (int i = 0; i < nu; i++)
		{
			ModelVertex a = vertex( i, j ), b = vertex( i + 1, j ), c = vertex( i + 1, j + 1 ), d = vertex( i, j + 1 );
			vertices.push_back( a ); vertices.push_back( b ); vertices.push_back( c );
			vertices.push_back( a ); vertices.push_back( c ); vertices.push_back( d );
		}
}

void ModelBuilder::Tube( const std::vector<glm::vec3> &path, float radius, int sides, const Material &m )
{
	size_t n = path.size();
	if (n < 2)
		return;

	// Frames carried along the path (parallel transport), so the tube doesn't twist
	std::vector<glm::vec3> tangent( n ), side( n ), up( n );
	std::vector<float> along( n, 0.0f );
	for (size_t i = 0; i < n; i++)
	{
		glm::vec3 d = (i == 0) ? path[1] - path[0] : (i == n - 1) ? path[n - 1] - path[n - 2] : path[i + 1] - path[i - 1];
		tangent[i] = glm::normalize( d );
		if (i > 0)
			along[i] = along[i - 1] + glm::length( path[i] - path[i - 1] );
	}
	side[0] = AnyPerpendicular( tangent[0] );
	for (size_t i = 1; i < n; i++)
	{
		glm::vec3 s = side[i - 1] - tangent[i] * glm::dot( side[i - 1], tangent[i] );
		side[i] = glm::length( s ) > 1e-6f ? glm::normalize( s ) : AnyPerpendicular( tangent[i] );
	}
	for (size_t i = 0; i < n; i++)
		up[i] = glm::cross( tangent[i], side[i] );
	const float total = along[n - 1];

	Surface( sides, static_cast<int>(n) - 1, [&]( float u, float v )
	{
		size_t i = static_cast<size_t>( v * (n - 1) + 0.5f );
		float a = u * 2 * PI;
		return path[i] + (side[i] * cosf( a ) + up[i] * sinf( a )) * radius;
	}, m, true, 1.0f, total / 10.0f );
}

void ModelBuilder::Lathe( const std::vector<glm::vec2> &profile, const glm::vec3 &origin, const glm::vec3 &axis, int sides,
						  const Material &m, float uScale )
{
	glm::vec3 a = glm::normalize( axis ), s = AnyPerpendicular( a ), t = glm::cross( a, s );
	int count = static_cast<int>(profile.size());
	if (count < 2)
		return;
	Surface( sides, count - 1, [&]( float u, float v )
	{
		int i = static_cast<int>( v * (count - 1) + 0.5f );
		float angle = u * 2 * PI;
		return origin + a * profile[i].y + (s * cosf( angle ) + t * sinf( angle )) * profile[i].x;
	}, m, true, uScale, 1.0f );
}

void ModelBuilder::Ellipsoid( const glm::vec3 &centre, const glm::vec3 &radii, const Material &m, int nu, int nv )
{
	Surface( nu, nv, [&]( float u, float v )
	{
		float a = u * 2 * PI, b = (v - 0.5f) * PI;
		return centre + glm::vec3( cosf( b ) * cosf( a ) * radii.x, sinf( b ) * radii.y, cosf( b ) * sinf( a ) * radii.z );
	}, m, true );
}

void ModelBuilder::Polygon( const std::vector<glm::vec3> &points, const Material &m )
{
	const size_t n = points.size();
	if (n < 3)
		return;
	glm::vec3 centre( 0.0f ), normal( 0.0f );
	for (size_t i = 0; i < n; i++)
		centre += points[i] / static_cast<float>(n);
	for (size_t i = 0; i < n; i++)
		normal += glm::cross( points[i] - centre, points[(i + 1) % n] - centre );
	normal = glm::normalize( normal );
	auto vertex = [&]( const glm::vec3 &p )
	{
		ModelVertex v = { p.x, p.y, p.z, normal.x, normal.y, normal.z, m.colour.r, m.colour.g, m.colour.b,
						  m.metal, m.rough, static_cast<float>(m.pattern), 1.0f, p.x / 10.0f, p.y / 10.0f, m.extra };
		return v;
	};
	for (size_t i = 0; i < n; i++)
	{
		vertices.push_back( vertex( centre ) );
		vertices.push_back( vertex( points[i] ) );
		vertices.push_back( vertex( points[(i + 1) % n] ) );
	}
}

void BuildFlames( std::vector<ModelVertex> &out, const std::vector<glm::vec3> &at, const std::vector<glm::vec3> &direction,
				  float radius, float length )
{
	ModelBuilder b;
	for (size_t i = 0; i < at.size() && i < direction.size(); i++)
	{
		Material m = MakeMaterial( 0xffffff, 0.0f, 1.0f, PATTERN_GLOW, static_cast<float>(i) );
		b.Lathe( { glm::vec2( radius * 0.9f, 0.0f ), glm::vec2( radius * 1.25f, length * 0.12f ), glm::vec2( radius * 1.15f, length * 0.35f ),
				   glm::vec2( radius * 0.7f, length * 0.65f ), glm::vec2( radius * 0.25f, length * 0.9f ), glm::vec2( 0.0f, length ) },
				 at[i], direction[i], 16, m );
	}
	out.swap( b.vertices );
}

void ModelBuilder::BakeOcclusion( float reach )
{
	if (vertices.empty())
		return;

	// The model in a grid of small cubes: which ones have a surface in them
	glm::vec3 lo( 1e30f ), hi( -1e30f );
	for (size_t i = 0; i < vertices.size(); i++)
	{
		glm::vec3 p( vertices[i].x, vertices[i].y, vertices[i].z );
		lo = glm::min( lo, p );
		hi = glm::max( hi, p );
	}
	lo -= glm::vec3( reach );
	hi += glm::vec3( reach );
	glm::vec3 size = hi - lo;
	float cell = fmaxf( fmaxf( size.x, size.y ), size.z ) / 160.0f;
	int nx = static_cast<int>(size.x / cell) + 1, ny = static_cast<int>(size.y / cell) + 1, nz = static_cast<int>(size.z / cell) + 1;
	std::vector<unsigned char> grid( static_cast<size_t>(nx) * ny * nz, 0 );
	auto at = [&]( const glm::vec3 &p ) -> int
	{
		int x = static_cast<int>((p.x - lo.x) / cell), y = static_cast<int>((p.y - lo.y) / cell), z = static_cast<int>((p.z - lo.z) / cell);
		if (x < 0 || y < 0 || z < 0 || x >= nx || y >= ny || z >= nz)
			return -1;
		return (z * ny + y) * nx + x;
	};
	for (size_t t = 0; t + 2 < vertices.size(); t += 3)
	{
		glm::vec3 a( vertices[t].x, vertices[t].y, vertices[t].z ), b( vertices[t + 1].x, vertices[t + 1].y, vertices[t + 1].z ),
			c( vertices[t + 2].x, vertices[t + 2].y, vertices[t + 2].z );
		float longest = fmaxf( fmaxf( glm::length( b - a ), glm::length( c - b ) ), glm::length( a - c ) );
		int steps = static_cast<int>(longest / (cell * 0.5f)) + 1;
		for (int i = 0; i <= steps; i++)
			for (int j = 0; j <= steps - i; j++)
			{
				glm::vec3 p = a + (b - a) * (static_cast<float>(i) / steps) + (c - a) * (static_cast<float>(j) / steps);
				int k = at( p );
				if (k >= 0)
					grid[k] = 1;
			}
	}

	// Directions spread evenly over a sphere
	const int RAYS = 48;
	glm::vec3 directions[RAYS];
	for (int i = 0; i < RAYS; i++)
	{
		float y = 1.0f - 2.0f * (i + 0.5f) / RAYS, r = sqrtf( 1.0f - y * y ), a = i * 2.39996323f;
		directions[i] = glm::vec3( r * cosf( a ), y, r * sinf( a ) );
	}

	// For each point (once for all the vertices there), how open it is on its more open side: a
	// closed shape's inside is all blocked, so that also finds which side is out
	struct Key
	{
		int x, y, z;
		bool operator==( const Key &o ) const { return x == o.x && y == o.y && z == o.z; }
	};
	struct KeyHash
	{
		size_t operator()( const Key &k ) const { return (static_cast<size_t>(k.x) * 73856093u) ^ (static_cast<size_t>(k.y) * 19349663u) ^ (static_cast<size_t>(k.z) * 83492791u); }
	};
	std::unordered_map<Key, float, KeyHash> known;
	int steps = static_cast<int>(reach / cell) + 1;
	for (size_t i = 0; i < vertices.size(); i++)
	{
		ModelVertex &v = vertices[i];
		Key key = { static_cast<int>(floorf( v.x * 64.0f )), static_cast<int>(floorf( v.y * 64.0f )), static_cast<int>(floorf( v.z * 64.0f )) };
		key.x = key.x * 31 + static_cast<int>(v.nx * 8.0f);
		key.y = key.y * 31 + static_cast<int>(v.ny * 8.0f);
		key.z = key.z * 31 + static_cast<int>(v.nz * 8.0f);
		auto found = known.find( key );
		if (found != known.end())
		{
			v.ao = found->second;
			continue;
		}
		glm::vec3 p( v.x, v.y, v.z ), n( v.nx, v.ny, v.nz );
		float best = 0.0f;
		for (int side = 0; side < 2; side++)
		{
			glm::vec3 out = side ? -n : n;
			float open = 0.0f, total = 0.0f;
			for (int r = 0; r < RAYS; r++)
			{
				float facing = glm::dot( directions[r], out );
				if (facing <= 0.05f)
					continue;
				glm::vec3 start = p + out * (cell * 1.5f);
				float blocked = 0.0f;
				for (int s = 1; s <= steps; s++)
				{
					int k = at( start + directions[r] * (s * cell) );
					if (k >= 0 && grid[k])
					{
						blocked = 1.0f - static_cast<float>(s) / (steps + 1);
						break;
					}
				}
				open += facing * (1.0f - blocked);
				total += facing;
			}
			float value = total > 0.0f ? open / total : 1.0f;
			if (value > best)
				best = value;
		}
		best = fminf( 1.0f, best * 1.08f );
		known[key] = best;
		v.ao = best;
	}
}
