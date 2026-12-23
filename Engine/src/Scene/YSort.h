#pragma once

#include "math/Matrix.h"

// Draws things at the same Z in order of their sort point: lower on screen is in front
namespace YSort
{
	// The furthest a Y-sorted thing's drawn depth moves from its Z, so layers 0.01 apart never cross
	static constexpr float s_Band = 0.004f;
	// A Y-sorted mesh stores minus its local sort Y times this in each vertex's z
	static constexpr float s_MeshScale = 1.0f / 65536.0f;

	// Sort points within halfHeight of centreY spread over the band; further ones clamp to its edges
	struct View
	{
		float centreY = 0.0f;
		float halfHeight = 1.0f;
	};

	// One view height either side of the camera's centre
	View ViewOf(const Matrix4x4& cameraTransform, const Matrix4x4& projection);

	// How far a sort point moves its depth along Z
	float Offset(const View& view, float sortY);

	// The world Y of a 1x1 quad's lowest corner
	float QuadSortY(const Matrix4x4& world);

	// A quad's world matrix, moved along Z by its sort point's offset
	Matrix4x4 SortQuad(const View& view, const Matrix4x4& world);

	// A mesh's world matrix that turns each vertex's stored sort Y into its depth offset
	Matrix4x4 SortMesh(const View& view, const Matrix4x4& world);
}
