#include "YSort.h"

#include <algorithm>
#include <cmath>

namespace YSort
{
	View ViewOf(const Matrix4x4& cameraTransform, const Matrix4x4& projection)
	{
		View view;
		view.centreY = cameraTransform(1, 3);
		const float scaleY = std::abs(projection(1, 1));
		if (scaleY <= 0.0f)
			return view;
		// A perspective view's height is taken where it meets Z = 0
		const bool perspective = projection(3, 3) == 0.0f;
		const float distance = perspective ? std::max(std::abs(cameraTransform(2, 3)), 1.0f) : 1.0f;
		view.halfHeight = 2.0f * distance / scaleY;
		return view;
	}

	float Offset(const View& view, float sortY)
	{
		return std::clamp((view.centreY - sortY) / view.halfHeight, -1.0f, 1.0f) * s_Band;
	}

	float QuadSortY(const Matrix4x4& world)
	{
		return world(1, 3) - 0.5f * (std::abs(world(1, 0)) + std::abs(world(1, 1)));
	}

	Matrix4x4 SortQuad(const View& view, const Matrix4x4& world)
	{
		Matrix4x4 sorted = world;
		sorted[2][3] += Offset(view, QuadSortY(world));
		return sorted;
	}

	Matrix4x4 SortMesh(const View& view, const Matrix4x4& world)
	{
		// z' = Z + (centreY - worldSortY) * k, with worldSortY from the vertex's x and its stored sort Y
		const float k = s_Band / view.halfHeight;
		Matrix4x4 sorted = world;
		sorted[0][2] = 0.0f;
		sorted[1][2] = 0.0f;
		sorted[2][0] = world(2, 0) - k * world(1, 0);
		sorted[2][2] = k * world(1, 1) / s_MeshScale;
		sorted[2][3] = world(2, 3) + k * (view.centreY - world(1, 3));
		return sorted;
	}
}
