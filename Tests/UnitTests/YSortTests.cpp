#include "vendor/doctest.h"

#include "Asset/Texture.h"
#include "Asset/Tileset.h"
#include "Core/core.h"
#include "Platform/Null/NullTexture.h"
#include "Renderer/SubTexture2D.h"
#include "Scene/Components/TilemapComponent.h"
#include "Scene/SceneCamera.h"
#include "Scene/YSort.h"
#include "math/Matrix.h"
#include "math/Vector3f.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <mutex>
#include <thread>
#include <vector>

namespace YSortTests
{
	Matrix4x4 Camera2D(float x, float y)
	{
		return Matrix4x4::Translate(Vector3f(x, y, 0.0f));
	}

	Matrix4x4 Projection(float orthoSize)
	{
		SceneCamera camera;
		camera.SetAspectRatio(16.0f / 9.0f);
		camera.SetOrthographic(orthoSize, -1.0f, 1.0f);
		return camera.GetProjectionMatrix();
	}

	Matrix4x4 World(Vector3f position, float angle, Vector3f scale)
	{
		return Matrix4x4::Translate(position) * Matrix4x4::RotateZ(angle) * Matrix4x4::Scale(scale);
	}

	// The 24-bit depth a world Z is stored at, with the default near and far of -1 and 1
	uint32_t Depth24(float z)
	{
		const float depth = (1.0f - z) * 0.5f;
		return (uint32_t)std::lround((double)depth * 16777215.0);
	}

	TEST_CASE("Y sort: the view spans one view height either side of the camera")
	{
		const YSort::View view = YSort::ViewOf(Camera2D(3.0f, -2.0f), Projection(18.0f));
		CHECK(view.centreY == doctest::Approx(-2.0f));
		CHECK(view.halfHeight == doctest::Approx(18.0f));
	}

	TEST_CASE("Y sort: lower sort points are in front, and clamp to the band")
	{
		const YSort::View view{ 10.0f, 8.0f };
		CHECK(YSort::Offset(view, 10.0f) == doctest::Approx(0.0f));
		CHECK(YSort::Offset(view, 9.0f) > YSort::Offset(view, 9.5f));
		CHECK(YSort::Offset(view, 2.0f) == doctest::Approx(YSort::s_Band));
		CHECK(YSort::Offset(view, 18.0f) == doctest::Approx(-YSort::s_Band));
		CHECK(YSort::Offset(view, -5000.0f) == doctest::Approx(YSort::s_Band));
		CHECK(YSort::Offset(view, 5000.0f) == doctest::Approx(-YSort::s_Band));
	}

	TEST_CASE("Y sort: a sprite's sort point is its quad's lowest corner")
	{
		SUBCASE("Scaled")
		{
			CHECK(YSort::QuadSortY(World(Vector3f(2.0f, 3.0f, 0.0f), 0.0f, Vector3f(1.6f, 3.2f, 1.0f))) == doctest::Approx(1.4f));
		}
		SUBCASE("Turned a quarter, so its width is now its height")
		{
			CHECK(YSort::QuadSortY(World(Vector3f(2.0f, 3.0f, 0.0f), 1.5707964f, Vector3f(1.6f, 3.2f, 1.0f))) == doctest::Approx(2.2f));
		}
		SUBCASE("Turned an eighth, standing on a corner")
		{
			CHECK(YSort::QuadSortY(World(Vector3f(0.0f, 0.0f, 0.0f), 0.7853982f, Vector3f(1.0f, 1.0f, 1.0f))) == doctest::Approx(-0.70710677f));
		}
		SUBCASE("Flipped by a negative scale")
		{
			CHECK(YSort::QuadSortY(World(Vector3f(0.0f, 0.0f, 0.0f), 0.0f, Vector3f(-1.0f, -2.0f, 1.0f))) == doctest::Approx(-1.0f));
		}
	}

	TEST_CASE("Y sort: a sorted quad only moves along Z")
	{
		const YSort::View view{ 0.0f, 8.0f };
		const Matrix4x4 world = World(Vector3f(2.0f, -3.0f, 0.5f), 0.3f, Vector3f(1.6f, 3.2f, 1.0f));
		const Matrix4x4 sorted = YSort::SortQuad(view, world);
		for (int row = 0; row < 4; row++)
			for (int column = 0; column < 4; column++)
			{
				const float expected = row == 2 && column == 3 ? 0.5f + YSort::Offset(view, YSort::QuadSortY(world)) : world(row, column);
				CHECK(sorted(row, column) == doctest::Approx(expected));
			}
	}

	TEST_CASE("Y sort: a sorted mesh's depth follows each vertex's stored sort Y")
	{
		const YSort::View view{ 8.0f, 8.0f };
		const Matrix4x4 world = World(Vector3f(-10.0f, 6.0f, 0.2f), 0.0f, Vector3f(1.6f, 3.2f, 1.0f));
		const Matrix4x4 sorted = YSort::SortMesh(view, world);
		// A vertex at local (3, 2) whose cell's bottom is at local y 1.5
		const Vector3f vertex(3.0f, 2.0f, -1.5f * YSort::s_MeshScale);
		const Vector3f placed = sorted * vertex;
		const Vector3f expected = world * Vector3f(3.0f, 2.0f, 0.0f);
		CHECK(placed.x == doctest::Approx(expected.x));
		CHECK(placed.y == doctest::Approx(expected.y));
		CHECK(placed.z == doctest::Approx(0.2f + YSort::Offset(view, 6.0f + 1.5f * 3.2f)));
	}

	TEST_CASE("Y sort: one screen pixel apart stays apart in a 24-bit depth buffer, even at the world's edge")
	{
		// OrthoSize 8 on a 1080 pixel high screen, the camera thousands of units from the origin
		const float orthoSize = 8.0f;
		const float pixel = orthoSize / 1080.0f;
		for (float cameraY : { 0.0f, 3000.0f, -4000.0f })
		{
			const YSort::View view = YSort::ViewOf(Camera2D(5000.0f, cameraY), Projection(orthoSize));
			for (float screenY : { -0.5f, -0.25f, 0.0f, 0.25f, 0.5f })
			{
				const float sortY = cameraY + screenY * orthoSize;
				for (float layerZ : { 0.0f, 0.5f, -0.5f })
				{
					const uint32_t lower = Depth24(layerZ + YSort::Offset(view, sortY));
					const uint32_t higher = Depth24(layerZ + YSort::Offset(view, sortY + pixel));
					CHECK(lower < higher);
				}
			}
			// Never past the next layer 0.01 away, however far off screen
			CHECK(std::abs(YSort::Offset(view, cameraY - 100000.0f)) < 0.005f);
			CHECK(std::abs(YSort::Offset(view, cameraY + 100000.0f)) < 0.005f);
		}
	}

	using Orientation = TilemapComponent::Orientation;

	// A tile's quad: its lowest corner and the z its four vertices share, or NaN if they differ
	struct Quad
	{
		Vector2f bottomLeft;
		float z = 0.0f;
	};

	// Rebuilds and waits for the background build to land in the mesh
	std::vector<Quad> Build(TilemapComponent& tilemap)
	{
		tilemap.Rebuild();
		REQUIRE(tilemap.rebuildState);
		for (int wait = 0; wait < 500; ++wait)
		{
			{
				std::lock_guard<std::mutex> lock(tilemap.rebuildState->mutex);
				if (tilemap.rebuildState->hasResult)
					break;
			}
			std::this_thread::sleep_for(std::chrono::milliseconds(10));
		}
		tilemap.UpdateRebuild();
		REQUIRE(tilemap.mesh);

		const std::vector<float>& data = tilemap.mesh->GetVertexList();
		const size_t floatsPerVertex = tilemap.mesh->GetVertexLayout().GetStride() / sizeof(float);
		std::vector<Quad> quads;
		for (size_t first = 0; first + 4 * floatsPerVertex <= data.size(); first += 4 * floatsPerVertex)
		{
			Quad quad{ Vector2f(data[first], data[first + 1]), data[first + 2] };
			for (size_t v = 1; v < 4; v++)
			{
				const float* vertex = &data[first + v * floatsPerVertex];
				quad.bottomLeft = Vector2f(std::min(quad.bottomLeft.x, vertex[0]), std::min(quad.bottomLeft.y, vertex[1]));
				if (vertex[2] != quad.z)
					quad.z = std::nanf("");
			}
			quads.push_back(quad);
		}
		return quads;
	}

	// 16 x 16 pixel tiles; the second sorts a cell lower
	Ref<Tileset> Tiles(uint32_t height = 16)
	{
		Ref<Tileset> tileset = CreateRef<Tileset>();
		tileset->SetSubTexture(CreateRef<SubTexture2D>(CreateRef<NullTexture2D>(32, height, Texture::Format::RGBA), 16, height));
		tileset->SetTileSortOffset(1, 16);
		return tileset;
	}

	TilemapComponent Map(Orientation orientation, const Ref<Tileset>& tileset, uint32_t cellHeight, uint32_t size = 4)
	{
		TilemapComponent tilemap(orientation, size, size);
		tilemap.tileWidth = 16;
		tilemap.tileHeight = cellHeight;
		tilemap.tileset = tileset;
		for (auto& row : tilemap.tiles)
			row.assign(size, 1);
		return tilemap;
	}

	TEST_CASE("Y sort: a tilemap cell's sort point is its own bottom, in every layout")
	{
		for (Orientation orientation : { Orientation::orthogonal, Orientation::isometric, Orientation::hexagonal })
			for (uint32_t imageHeight : { 16u, 32u })
			{
				CAPTURE(orientation);
				CAPTURE(imageHeight);
				TilemapComponent tilemap = Map(orientation, Tiles(imageHeight), orientation == Orientation::isometric ? 8 : 16);
				tilemap.ySort = true;
				const std::vector<Quad> quads = Build(tilemap);
				CHECK(tilemap.meshYSorted);
				REQUIRE(quads.size() == 16);
				for (const Quad& quad : quads)
					CHECK(quad.z == doctest::Approx(-quad.bottomLeft.y * YSort::s_MeshScale));
			}
	}

	TEST_CASE("Y sort: a tile's sort offset moves its cells' sort point down, in its pixels")
	{
		TilemapComponent tilemap = Map(Orientation::orthogonal, Tiles(), 16, 1);
		tilemap.ySort = true;
		tilemap.tiles[0][0] = 2;
		const std::vector<Quad> quads = Build(tilemap);
		REQUIRE(quads.size() == 1);
		CHECK(quads[0].z == doctest::Approx(-(quads[0].bottomLeft.y - 1.0f) * YSort::s_MeshScale));
	}

	TEST_CASE("Y sort: unsorted isometric and hex maps keep their order, inside the band")
	{
		for (Orientation orientation : { Orientation::isometric, Orientation::hexagonal })
		{
			CAPTURE(orientation);
			TilemapComponent tilemap = Map(orientation, Tiles(), orientation == Orientation::isometric ? 8 : 16, 100);
			std::vector<Quad> quads = Build(tilemap);
			CHECK_FALSE(tilemap.meshYSorted);
			REQUIRE(quads.size() == 10000);
			// Cells lower down are never further back
			std::sort(quads.begin(), quads.end(), [](const Quad& a, const Quad& b) { return a.bottomLeft.y > b.bottomLeft.y; });
			for (size_t i = 0; i < quads.size(); i++)
			{
				CHECK(quads[i].z >= 0.0f);
				CHECK(quads[i].z < YSort::s_Band);
				if (i > 0)
					CHECK(quads[i].z >= quads[i - 1].z);
			}
			CHECK(quads.back().z > quads.front().z);
		}
	}
}
