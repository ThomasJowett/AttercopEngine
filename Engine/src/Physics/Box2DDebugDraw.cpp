#include "Box2DDebugDraw.h"
#include "Renderer/Renderer2D.h"
#include "math/Matrix.h"
#include "math/Vector3f.h"

#include <vector>

void Box2DDebugDraw::DrawPolygon(const b2Vec2* vertices, int32 vertexCount, const b2Color& color)
{
	std::vector<Vector3f> verticesVec;
	for (int32 i = 0; i < vertexCount; i++)
	{
		verticesVec.push_back(Vector3f(vertices[i].x, vertices[i].y, 1.0f));
	}
	Renderer2D::DrawHairLinePolygon(verticesVec, Colour(color.r, color.g, color.b, 1.0f));
}

void Box2DDebugDraw::DrawSolidPolygon(const b2Vec2* vertices, int32 vertexCount, const b2Color& color)
{
	std::vector<Vector3f> verticesVec;
	for (int32 i = 0; i < vertexCount; i++)
	{
		verticesVec.push_back(Vector3f(vertices[i].x, vertices[i].y, 1.0f));
	}
	Renderer2D::DrawHairLinePolygon(verticesVec, Colour(color.r, color.g, color.b, 1.0f));
}

void Box2DDebugDraw::DrawCircle(const b2Vec2& center, float radius, const b2Color& color)
{
	Matrix4x4 transform = Matrix4x4::Translate(Vector3f(center.x, center.y, 1.0f)) * Matrix4x4::Scale(Vector3f(radius, radius, 1.0f));
	Renderer2D::DrawHairLineCircle(transform, 60, Colour(color.r, color.g, color.b, 1.0f));
}

void Box2DDebugDraw::DrawSolidCircle(const b2Vec2& center, float radius, const b2Vec2& axis, const b2Color& color)
{
	Vector3f c = Vector3f(center.x, center.y, 1.0f);
	Vector3f p = c + radius * Vector3f(axis.x, axis.y, 0.0f);
	Colour col = Colour(color.r, color.g, color.b, 1.0f);
	Renderer2D::DrawHairLine(c, p, col);
	Matrix4x4 transform = Matrix4x4::Translate(c) * Matrix4x4::Scale(Vector3f(radius, radius, 1.0f));
	Renderer2D::DrawHairLineCircle(transform, 60, col);
}

void Box2DDebugDraw::DrawSegment(const b2Vec2& p1, const b2Vec2& p2, const b2Color& color)
{
	Renderer2D::DrawHairLine(Vector3f(p1.x, p1.y, 1.0f), Vector3f(p2.x, p2.y, 1.0f), Colour(color.r, color.g, color.b, 1.0f));
}

// Box2D gives the size in pixels; a line with no length draws a round dot that wide
void Box2DDebugDraw::DrawPoint(const b2Vec2& p, float size, const b2Color& color)
{
	const Vector3f point(p.x, p.y, 1.0f);
	Renderer2D::DrawLine(point, point, size, Colour(color.r, color.g, color.b, 1.0f), Renderer2D::LineWidth::Pixels);
}

void Box2DDebugDraw::DrawParticles(const b2Vec2* centers, float radius, const b2ParticleColor* colors, int32 count)
{
	for (int32 i = 0; i < count; i++)
	{
		Matrix4x4 transform = Matrix4x4::Translate(Vector3f(centers[i].x, centers[i].y, 1.0f));
		Renderer2D::DrawCircle(transform, Colour(colors[i].r, colors[i].g, colors[i].b, 1.0f));
	}
}
