#include "vendor/doctest.h"
#include "TestHelpers.h"

#include "AI/Astar.h"
#include "Asset/Texture.h"
#include "Asset/Tileset.h"
#include "Core/core.h"
#include "Physics/TileOutlines.h"
#include "Platform/Null/NullTexture.h"
#include "Renderer/SubTexture2D.h"
#include "Scene/Components/TilemapComponent.h"
#include "math/Vector2f.h"

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

namespace TilemapCellTests
{
	using Orientation = TilemapComponent::Orientation;

	TilemapComponent Map(Orientation orientation, uint32_t tileWidth, uint32_t tileHeight)
	{
		TilemapComponent tilemap(orientation, 5, 4);
		tilemap.tileWidth = tileWidth;
		tilemap.tileHeight = tileHeight;
		return tilemap;
	}

	// One tile image of the given size in pixels
	Ref<Tileset> OneTile(uint32_t width, uint32_t height)
	{
		Ref<Tileset> tileset = CreateRef<Tileset>();
		tileset->SetSubTexture(CreateRef<SubTexture2D>(CreateRef<NullTexture2D>(width, height, Texture::Format::RGBA), width, height));
		return tileset;
	}

	bool Near(Vector2f a, Vector2f b) { return std::abs(a.x - b.x) < 1e-5f && std::abs(a.y - b.y) < 1e-5f; }

	// Twice the signed area: positive anticlockwise
	float DoubleArea(const std::vector<Vector2f>& corners)
	{
		float area = 0.0f;
		for (size_t i = 0; i < corners.size(); ++i)
		{
			const Vector2f& a = corners[i];
			const Vector2f& b = corners[(i + 1) % corners.size()];
			area += a.x * b.y - b.x * a.y;
		}
		return area;
	}

	TEST_CASE("Tilemap cells: every cell maps to local space and back, in every layout and tile size")
	{
		for (Orientation orientation : { Orientation::orthogonal, Orientation::isometric, Orientation::hexagonal })
		{
			for (const std::pair<uint32_t, uint32_t>& size : { std::pair<uint32_t, uint32_t>{ 32, 32 }, { 32, 16 }, { 16, 24 }, { 32, 28 } })
			{
				const uint32_t tileWidth = size.first;
				const uint32_t tileHeight = size.second;
				const TilemapComponent tilemap = Map(orientation, tileWidth, tileHeight);
				CAPTURE((int)orientation);
				CAPTURE(tileWidth);
				CAPTURE(tileHeight);
				CHECK(Near(tilemap.GetCellSize(), Vector2f(1.0f, (float)tileHeight / (float)tileWidth)));
				for (int row = 0; row < 4; ++row)
				{
					for (int column = 0; column < 5; ++column)
					{
						Astar::GridCoord cell(-1, -1);
						CHECK(tilemap.LocalToCell(tilemap.CellToLocal(Astar::GridCoord(column, row)), cell));
						CHECK(cell == Astar::GridCoord(column, row));
						// Each corner is the cell's own, nudged towards its centre
						const Vector2f centre = tilemap.CellToLocal(Astar::GridCoord(column, row));
						for (const Vector2f& corner : tilemap.GetCellOutline(Astar::GridCoord(column, row)))
						{
							tilemap.LocalToCell(corner + (centre - corner) * 0.05f, cell);
							CHECK(cell == Astar::GridCoord(column, row));
						}
					}
				}
				Astar::GridCoord offMap;
				CHECK_FALSE(tilemap.LocalToCell(Vector2f(-100.0f, 100.0f), offMap));
			}
		}
	}

	TEST_CASE("Tilemap cells: centres and outlines follow the tile size")
	{
		SUBCASE("Orthogonal: a 1 x h rectangle, rows running down")
		{
			const TilemapComponent tilemap = Map(Orientation::orthogonal, 16, 8);
			CHECK(Near(tilemap.CellToLocal(Astar::GridCoord(2, 3)), Vector2f(2.5f, -1.75f)));
			const std::vector<Vector2f> outline = tilemap.GetCellOutline(Astar::GridCoord(1, 1));
			REQUIRE(outline.size() == 4);
			CHECK(Near(outline[0], Vector2f(1.0f, -1.0f)));
			CHECK(Near(outline[1], Vector2f(2.0f, -1.0f)));
			CHECK(Near(outline[2], Vector2f(2.0f, -0.5f)));
			CHECK(Near(outline[3], Vector2f(1.0f, -0.5f)));
		}
		SUBCASE("Isometric: a diamond 1 wide and h high, the first cell's top at the origin")
		{
			const TilemapComponent tilemap = Map(Orientation::isometric, 32, 16);
			CHECK(Near(tilemap.CellToLocal(Astar::GridCoord(0, 0)), Vector2f(0.0f, -0.25f)));
			CHECK(Near(tilemap.CellToLocal(Astar::GridCoord(1, 0)), Vector2f(0.5f, -0.5f)));
			CHECK(Near(tilemap.CellToLocal(Astar::GridCoord(0, 1)), Vector2f(-0.5f, -0.5f)));
			const std::vector<Vector2f> outline = tilemap.GetCellOutline(Astar::GridCoord(0, 0));
			REQUIRE(outline.size() == 4);
			CHECK(Near(outline[0], Vector2f(-0.5f, -0.25f)));
			CHECK(Near(outline[1], Vector2f(0.0f, -0.5f)));
			CHECK(Near(outline[2], Vector2f(0.5f, -0.25f)));
			CHECK(Near(outline[3], Vector2f(0.0f, 0.0f)));

			const TilemapComponent square = Map(Orientation::isometric, 32, 32);
			CHECK(Near(square.CellToLocal(Astar::GridCoord(1, 0)), Vector2f(0.5f, -1.0f)));
		}
		SUBCASE("Hexagonal: flat-top, odd columns half a hex lower")
		{
			const TilemapComponent tilemap = Map(Orientation::hexagonal, 32, 28);
			CHECK(Near(tilemap.CellToLocal(Astar::GridCoord(1, 0)), Vector2f(0.75f, -0.4375f)));
			const std::vector<Vector2f> outline = tilemap.GetCellOutline(Astar::GridCoord(0, 0));
			REQUIRE(outline.size() == 6);
			CHECK(Near(outline[0], Vector2f(0.5f, 0.0f)));
			CHECK(Near(outline[1], Vector2f(0.25f, 0.4375f)));
		}
		SUBCASE("Outlines are anticlockwise and the cell's size")
		{
			for (const std::pair<uint32_t, uint32_t>& size : { std::pair<uint32_t, uint32_t>{ 32, 32 }, { 32, 16 }, { 16, 24 } })
			{
				const uint32_t tileWidth = size.first;
				const uint32_t tileHeight = size.second;
				const float h = (float)tileHeight / (float)tileWidth;
				CHECK(DoubleArea(Map(Orientation::orthogonal, tileWidth, tileHeight).GetCellOutline(Astar::GridCoord(2, 1))) == doctest::Approx(2.0f * h));
				CHECK(DoubleArea(Map(Orientation::isometric, tileWidth, tileHeight).GetCellOutline(Astar::GridCoord(2, 1))) == doctest::Approx(h));
				// A flat-top hex is three quarters of its bounds
				CHECK(DoubleArea(Map(Orientation::hexagonal, tileWidth, tileHeight).GetCellOutline(Astar::GridCoord(2, 1))) == doctest::Approx(1.5f * h));
			}
		}
	}

	TEST_CASE("Tilemap cells: a tile image is its pixels / TileWidth, from the cell's bottom-left, overhanging upwards")
	{
		SUBCASE("Orthogonal")
		{
			TilemapComponent tilemap = Map(Orientation::orthogonal, 16, 8);
			tilemap.tileset = OneTile(16, 32);
			CHECK(Near(tilemap.GetTileImageSize(), Vector2f(1.0f, 2.0f)));
			CHECK(Near(tilemap.GetTileImageOrigin(Astar::GridCoord(1, 2)), Vector2f(1.0f, -1.5f)));
			// Points in the image are 0 to 1 across it, y down from its top left
			CHECK(Near(tilemap.TileImageToLocal(Astar::GridCoord(1, 2), Vector2f(0.0f, 0.0f)), Vector2f(1.0f, 0.5f)));
			CHECK(Near(tilemap.TileImageToLocal(Astar::GridCoord(1, 2), Vector2f(1.0f, 1.0f)), Vector2f(2.0f, -1.5f)));
		}
		SUBCASE("Isometric: from the bottom-left of the diamond's bounds")
		{
			TilemapComponent tilemap = Map(Orientation::isometric, 32, 16);
			tilemap.tileset = OneTile(32, 48);
			CHECK(Near(tilemap.GetTileImageSize(), Vector2f(1.0f, 1.5f)));
			CHECK(Near(tilemap.GetTileImageOrigin(Astar::GridCoord(0, 0)), Vector2f(-0.5f, -0.5f)));
			CHECK(Near(tilemap.TileImageToLocal(Astar::GridCoord(0, 0), Vector2f(0.5f, 0.0f)), Vector2f(0.0f, 1.0f)));
		}
		SUBCASE("Hexagonal")
		{
			TilemapComponent tilemap = Map(Orientation::hexagonal, 32, 28);
			tilemap.tileset = OneTile(32, 28);
			CHECK(Near(tilemap.GetTileImageSize(), tilemap.GetCellSize()));
			CHECK(Near(tilemap.GetTileImageOrigin(Astar::GridCoord(0, 0)), Vector2f(-0.5f, -0.4375f)));
		}
		SUBCASE("Without a tileset, the image is the cell")
		{
			const TilemapComponent tilemap = Map(Orientation::orthogonal, 32, 16);
			CHECK(Near(tilemap.GetTileImageSize(), Vector2f(1.0f, 0.5f)));
		}
	}
}
