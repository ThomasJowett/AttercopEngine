#include "vendor/doctest.h"

#include "Asset/Texture.h"
#include "Asset/Tileset.h"
#include "Core/core.h"
#include "Platform/Null/NullTexture.h"
#include "Renderer/SubTexture2D.h"
#include "Scene/Components/TilemapComponent.h"
#include "math/Vector2f.h"

#include <chrono>
#include <cstdio>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace TilemapAnimationTests
{
	using Orientation = TilemapComponent::Orientation;
	constexpr uint32_t s_H = TilemapComponent::s_FlipHorizontal;
	constexpr uint32_t s_V = TilemapComponent::s_FlipVertical;
	constexpr uint32_t s_D = TilemapComponent::s_FlipDiagonal;
	const std::vector<uint32_t> s_AllFlips = { 0, s_H, s_V, s_H | s_V, s_D, s_H | s_D, s_V | s_D, s_H | s_V | s_D };

	// Four 16 x 16 tiles in a row: tile 0 shows tiles 2 then 3 for half a second each, tile 1 shows them for a quarter
	Ref<Tileset> AnimatedTiles()
	{
		Ref<Tileset> tileset = CreateRef<Tileset>();
		tileset->SetSubTexture(CreateRef<SubTexture2D>(CreateRef<NullTexture2D>(64, 16, Texture::Format::RGBA), 16, 16));
		tileset->SetTileFrames(0, { { 2, 0.5f }, { 3, 0.5f } });
		tileset->SetTileFrames(1, { { 2, 0.25f }, { 3, 0.25f } });
		return tileset;
	}

	TilemapComponent Map(Orientation orientation, const Ref<Tileset>& tileset, const std::vector<uint32_t>& cells)
	{
		TilemapComponent tilemap(orientation, (uint32_t)cells.size(), 1);
		tilemap.tileWidth = 16;
		tilemap.tileHeight = orientation == Orientation::isometric ? 8 : 16;
		tilemap.tileset = tileset;
		tilemap.tiles = { cells };
		return tilemap;
	}

	// Rebuilds and waits for the background build to land in the mesh
	void Build(TilemapComponent& tilemap)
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
	}

	// Each vertex's texture coordinates, in mesh order
	std::vector<Vector2f> Uvs(const TilemapComponent& tilemap)
	{
		const std::vector<float>& data = tilemap.mesh->GetVertexList();
		const size_t floatsPerVertex = tilemap.mesh->GetVertexLayout().GetStride() / sizeof(float);
		std::vector<Vector2f> uvs;
		for (size_t i = floatsPerVertex; i <= data.size(); i += floatsPerVertex)
			uvs.emplace_back(data[i - 2], data[i - 1]);
		return uvs;
	}

	bool Same(const std::vector<Vector2f>& a, const std::vector<Vector2f>& b)
	{
		if (a.size() != b.size())
			return false;
		for (size_t i = 0; i < a.size(); i++)
		{
			if (std::abs(a[i].x - b[i].x) > 1e-6f || std::abs(a[i].y - b[i].y) > 1e-6f)
				return false;
		}
		return true;
	}

	TEST_CASE("Tile animation: the frame shown at a time, looping past the end")
	{
		Tile tile;
		CHECK_FALSE(tile.IsAnimated());
		CHECK(tile.GetFrameAt(5.0) == 0);

		tile.SetFrames({ { 4, 0.25f }, { 5, 0.5f }, { 6, 0.25f } });
		CHECK(tile.IsAnimated());
		CHECK(tile.GetAnimationLength() == doctest::Approx(1.0));

		CHECK(tile.GetFrameAt(0.0) == 0);
		CHECK(tile.GetFrameAt(0.2) == 0);
		CHECK(tile.GetFrameAt(0.25) == 1);
		CHECK(tile.GetFrameAt(0.74) == 1);
		CHECK(tile.GetFrameAt(0.75) == 2);
		CHECK(tile.GetFrameAt(0.99) == 2);

		// Wraps back to the first frame
		CHECK(tile.GetFrameAt(1.0) == 0);
		CHECK(tile.GetFrameAt(1.3) == 1);
		CHECK(tile.GetFrameAt(10.8) == 2);
		CHECK(tile.GetFrameAt(1000000.1) == 0);
	}

	TEST_CASE("Tile animation: a flipped animated cell shows each frame flipped as the cell is, in each layout")
	{
		const Ref<Tileset> tileset = AnimatedTiles();
		for (Orientation orientation : { Orientation::orthogonal, Orientation::isometric, Orientation::hexagonal })
		{
			for (uint32_t flips : s_AllFlips)
			{
				CAPTURE((int)orientation);
				CAPTURE(flips);
				TilemapComponent animated = Map(orientation, tileset, { 1 | flips });
				TilemapComponent itself = Map(orientation, tileset, { 1 | flips });
				TilemapComponent firstFrame = Map(orientation, tileset, { 3 | flips });
				TilemapComponent secondFrame = Map(orientation, tileset, { 4 | flips });
				Build(animated);
				Build(itself);
				Build(firstFrame);
				Build(secondFrame);

				// Before it animates, the cell shows the tile itself
				CHECK(Same(Uvs(animated), Uvs(itself)));

				CHECK(animated.Animate(0.1f) == 1);
				CHECK(Same(Uvs(animated), Uvs(firstFrame)));

				CHECK(animated.Animate(0.5f) == 1);
				CHECK(Same(Uvs(animated), Uvs(secondFrame)));
			}
		}
	}

	TEST_CASE("Tile animation: only tiles whose frame changed are rewritten, every cell of a tile together")
	{
		const Ref<Tileset> tileset = AnimatedTiles();
		TilemapComponent tilemap = Map(Orientation::orthogonal, tileset, { 1, 2, 1, 1 | s_H, 2, 3 });
		Build(tilemap);
		const std::vector<Vector2f> before = Uvs(tilemap);

		// The first update shows both tiles' first frames: 3 cells of tile 0 and 2 of tile 1
		CHECK(tilemap.Animate(0.1f) == 5);
		// At 0.3s only tile 1 has moved on
		CHECK(tilemap.Animate(0.2f) == 2);
		CHECK(tilemap.Animate(0.1f) == 0);
		// At 0.5s both have
		CHECK(tilemap.Animate(0.1f) == 5);

		// The cell that isn't animated keeps its UVs; bottom-right first, so it's the first quad
		const std::vector<Vector2f> after = Uvs(tilemap);
		REQUIRE(after.size() == before.size());
		CHECK(Same(std::vector<Vector2f>(after.begin(), after.begin() + 4), std::vector<Vector2f>(before.begin(), before.begin() + 4)));
	}

	TEST_CASE("Tile animation: a hidden tilemap doesn't animate")
	{
		TilemapComponent tilemap = Map(Orientation::orthogonal, AnimatedTiles(), { 1 });
		Build(tilemap);
		const std::vector<Vector2f> before = Uvs(tilemap);
		tilemap.visible = false;
		CHECK(tilemap.Animate(0.6f) == 0);
		CHECK(tilemap.animationTime == 0.0);
		CHECK(Same(Uvs(tilemap), before));
	}

	TEST_CASE("Tile animation: a copy builds its own mesh before animating, leaving its original's alone")
	{
		TilemapComponent original = Map(Orientation::orthogonal, AnimatedTiles(), { 1 });
		Build(original);
		const std::vector<Vector2f> before = Uvs(original);

		TilemapComponent copy(original);
		CHECK(copy.mesh == original.mesh);
		CHECK(copy.Animate(0.6f) == 0);
		CHECK(copy.meshChanged);
		CHECK(Same(Uvs(original), before));

		// Until its mesh is built it waits, without asking again
		copy.meshChanged = false;
		CHECK(copy.Animate(0.1f) == 0);
		CHECK_FALSE(copy.meshChanged);

		Build(copy);
		CHECK(copy.mesh != original.mesh);
		CHECK(copy.Animate(0.1f) == 1);
		CHECK(Same(Uvs(original), before));
	}

	TEST_CASE("Tile animation: a mesh rebuilt while animating starts on the frames shown now")
	{
		const Ref<Tileset> tileset = AnimatedTiles();
		TilemapComponent tilemap = Map(Orientation::orthogonal, tileset, { 1, 0 });
		Build(tilemap);
		tilemap.Animate(0.6f);

		// As Lua's SetTile would: paint the animated tile into the empty cell
		tilemap.tiles[0][1] = 1;
		Build(tilemap);
		TilemapComponent secondFrame = Map(Orientation::orthogonal, tileset, { 4, 4 });
		Build(secondFrame);
		CHECK(Same(Uvs(tilemap), Uvs(secondFrame)));

		// Still on the second frame, so nothing is rewritten until the next
		CHECK(tilemap.Animate(0.1f) == 0);
		CHECK(tilemap.Animate(0.4f) == 2);
	}

	// Run by hand in a Release build: UnitTests --no-skip -tc="Tile animation: per-frame cost*"
	TEST_CASE("Tile animation: per-frame cost follows the animated cells, not the map size" * doctest::skip())
	{
		Ref<Tileset> tileset = CreateRef<Tileset>();
		tileset->SetSubTexture(CreateRef<SubTexture2D>(CreateRef<NullTexture2D>(64, 16, Texture::Format::RGBA), 16, 16));
		// Changes frame on every 1/100s update, so every animated cell is rewritten each time
		tileset->SetTileFrames(0, { { 2, 0.01f }, { 3, 0.01f } });

		const auto measure = [&](uint32_t size, uint32_t animatedCells)
			{
				TilemapComponent tilemap(Orientation::orthogonal, size, size);
				tilemap.tileWidth = 16;
				tilemap.tileHeight = 16;
				tilemap.tileset = tileset;
				uint32_t placed = 0;
				for (uint32_t row = 0; row < size; row++)
					for (uint32_t column = 0; column < size; column++)
						tilemap.tiles[row][column] = (placed < animatedCells && (row * size + column) % 7 == 0) ? (++placed, 1u) : 3u;
				Build(tilemap);

				const int updates = 2000;
				size_t written = 0;
				const auto start = std::chrono::steady_clock::now();
				for (int i = 0; i < updates; i++)
					written += tilemap.Animate(0.01f);
				const double microseconds = std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - start).count() / updates;
				std::printf("%ux%u map, %u animated cells: %.2f us per update, %zu quads per update\n",
					size, size, placed, microseconds, written / updates);
				CHECK(written == (size_t)placed * updates);
			};

		measure(64, 300);
		measure(256, 300);
		measure(256, 1200);
	}
}
