#include "vendor/doctest.h"
#include "TestHelpers.h"

#include "AI/Astar.h"
#include "Asset/Texture.h"
#include "Asset/Tileset.h"
#include "Core/Application.h"
#include "Core/core.h"
#include "Physics/TileOutlines.h"
#include "Platform/Null/NullTexture.h"
#include "Renderer/SubTexture2D.h"
#include "Scene/Components/TilemapComponent.h"
#include "math/Vector2f.h"

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <set>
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

	std::vector<uint8_t> Bytes(const std::string& text) { return std::vector<uint8_t>(text.begin(), text.end()); }

	// Loads a tileset of two 16 x 16 tiles, with the repository's Orthogonal_Tile.png in a temporary project
	bool LoadTileset(Tileset& tileset, const std::string& tiles, const std::string& rootAttributes = "")
	{
		const std::filesystem::path directory = std::filesystem::temp_directory_path() / "AttercopTilemapCellTests";
		std::filesystem::remove_all(directory);
		std::filesystem::create_directories(directory);
		std::ofstream(directory / "Level.scene") << "<Scene/>";
		std::filesystem::copy_file(RepositoryPath("Tests/Scenes/Sprites/Tiles/Orthogonal_Tile.png"), directory / "Tiles.png");

		const std::filesystem::path previous = Application::GetOpenDocument();
		Application::SetOpenDocument(directory / "Level.scene");
		const bool loaded = tileset.Load("Test.tileset", Bytes("<Tileset" + rootAttributes + R"( TileWidth="16" TileHeight="16"><Texture Filepath="Tiles.png"/>)" + tiles + "</Tileset>"));
		if (!previous.empty())
			Application::SetOpenDocument(previous);
		std::filesystem::remove_all(directory);
		return loaded;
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

	TEST_CASE("Tileset files: tiles with a missing or out-of-range Id are skipped, and Shape 0 has no collision")
	{
		SUBCASE("A missing Id")
		{
			Tileset tileset;
			WarningCapture warnings;
			REQUIRE(LoadTileset(tileset, R"(<Tile Probability="2" Shape="1"/>)"));
			CHECK(tileset.GetNumberOfTiles() == 2);
			CHECK_FALSE(tileset.HasCollision());
			CHECK(warnings.Text().find("no Id") != std::string::npos);
		}
		SUBCASE("An Id past the last tile, or below the first")
		{
			Tileset tileset;
			WarningCapture warnings;
			REQUIRE(LoadTileset(tileset, R"(<Tile Id="2" Shape="1"/><Tile Id="-1" Shape="1"/><Tile Id="1" Probability="3"/>)"));
			CHECK_FALSE(tileset.HasCollision());
			CHECK(tileset.GetTile(1).GetProbability() == 3.0);
			CHECK(warnings.Text().find("tile 2 isn't one of the tileset's 2 tiles") != std::string::npos);
		}
		SUBCASE("Shape 0 is no shape")
		{
			Tileset tileset;
			REQUIRE(LoadTileset(tileset, R"(<Tile Id="1" Probability="2" Shape="0"/>)"));
			CHECK_FALSE(tileset.HasCollision());
			CHECK(tileset.GetTile(1).GetProbability() == 2.0);
		}
		SUBCASE("Shape 1 has collision")
		{
			Tileset tileset;
			REQUIRE(LoadTileset(tileset, R"(<Tile Id="1" Shape="1"/>)"));
			CHECK(tileset.HasCollision());
			CHECK(tileset.GetTile(1).GetCollisionShape() == Tile::CollisionShape::Rect);
		}
	}

	TEST_CASE("Tileset files: a format 1 tileset loads with its shapes, and saves as format 2, which loads the same")
	{
		Tileset old;
		REQUIRE(LoadTileset(old, R"(<Tile Id="0" Probability="0.5" Shape="1" OneWay="true"/>)"
			R"(<Tile Id="1" Probability="1" Shape="2"><Vertex X="0" Y="1"/><Vertex X="1" Y="1"/><Vertex X="1" Y="0"/></Tile>)"));
		CHECK(old.HasCollision());
		CHECK(old.GetTile(0).GetCollisionShape() == Tile::CollisionShape::Rect);
		CHECK(old.GetTile(0).IsOneWay());
		CHECK(old.GetTile(0).GetProbability() == 0.5);
		CHECK(old.GetTile(1).GetCollisionShape() == Tile::CollisionShape::Polygon);
		CHECK(old.GetTile(1).GetVertices().size() == 3);
		CHECK_FALSE(old.GetTile(0).IsAnimated());
		CHECK_FALSE(old.GetTile(1).IsAnimated());

		const std::string saved = old.SaveToText();
		CHECK(saved.find(R"(<Tileset FormatVersion="2")") != std::string::npos);
		CHECK(saved.find(R"(<Rect OneWay="true"/>)") != std::string::npos);
		CHECK(saved.find("<Polygon>") != std::string::npos);
		CHECK(saved.find("Shape=") == std::string::npos);

		const size_t firstTile = saved.find("<Tile ");
		REQUIRE(firstTile != std::string::npos);
		Tileset current;
		WarningCapture warnings;
		REQUIRE(LoadTileset(current, saved.substr(firstTile, saved.find("</Tileset>") - firstTile), R"( FormatVersion="2")"));
		CHECK(warnings.Text().empty());
		CHECK(current.SaveToText() == saved);
	}

	TEST_CASE("Tileset files: one from a newer Attercop loads, but isn't saved over")
	{
		Tileset tileset;
		REQUIRE(LoadTileset(tileset, R"(<Tile Id="1"><Rect/></Tile>)", R"( FormatVersion="3")"));
		CHECK(tileset.IsNewerFormat());
		CHECK(tileset.GetTile(1).GetCollisionShape() == Tile::CollisionShape::Rect);
		CHECK_FALSE(tileset.SaveAs("Newer.tileset"));

		Tileset copy(tileset);
		CHECK(copy.IsNewerFormat());
	}

	TEST_CASE("Tileset files: a tile's animation frames are saved and load the same")
	{
		Tileset tileset;
		REQUIRE(LoadTileset(tileset, R"(<Tile Id="0" Probability="1"><Rect/><Animation><Frame Tile="0" Duration="0.25"/><Frame Tile="1" Duration="0.5"/></Animation></Tile>)", R"( FormatVersion="2")"));
		const Tile& tile = tileset.GetTile(0);
		CHECK(tile.GetCollisionShape() == Tile::CollisionShape::Rect);
		REQUIRE(tile.GetFrames().size() == 2);
		CHECK(tile.GetFrames()[0] == Tile::Frame{ 0, 0.25f });
		CHECK(tile.GetFrames()[1] == Tile::Frame{ 1, 0.5f });
		CHECK_FALSE(tileset.GetTile(1).IsAnimated());

		const std::string saved = tileset.SaveToText();
		CHECK(saved.find(R"(<Animation>)") != std::string::npos);
		CHECK(saved.find(R"(<Frame Tile="1" Duration="0.5"/>)") != std::string::npos);

		// A tile with only an animation is saved too
		tileset.SetTileFrames(1, { { 1, 0.1f } });
		const std::string both = tileset.SaveToText();
		const size_t firstTile = both.find("<Tile ");
		REQUIRE(firstTile != std::string::npos);
		Tileset reloaded;
		WarningCapture warnings;
		REQUIRE(LoadTileset(reloaded, both.substr(firstTile, both.find("</Tileset>") - firstTile), R"( FormatVersion="2")"));
		CHECK(warnings.Text().empty());
		CHECK(reloaded.GetTile(1).GetFrames() == std::vector<Tile::Frame>{ { 1, 0.1f } });
		CHECK(reloaded.SaveToText() == both);
	}

	TEST_CASE("Tileset files: animation frames outside the tileset or without a time are skipped with a warning")
	{
		Tileset tileset;
		WarningCapture warnings;
		REQUIRE(LoadTileset(tileset, R"(<Tile Id="0"><Animation><Frame Tile="1" Duration="0.2"/><Frame Tile="9" Duration="0.2"/><Frame Tile="0" Duration="0"/><Frame Tile="0"/><Wait/></Animation></Tile>)", R"( FormatVersion="2")"));
		CHECK(tileset.GetTile(0).GetFrames() == std::vector<Tile::Frame>{ { 1, 0.2f }, { 0, 0.1f } });
		CHECK(warnings.Text().find("tile 9") != std::string::npos);
		CHECK(warnings.Text().find("0 seconds") != std::string::npos);
		CHECK(warnings.Text().find("<Wait>") != std::string::npos);
		CHECK(warnings.Text().find("unknown <Animation>") == std::string::npos);
	}

	TEST_CASE("A copied tileset's bitmasks point into its own tiles")
	{
		Ref<Tileset> original = CreateRef<Tileset>();
		original->SetSubTexture(CreateRef<SubTexture2D>(CreateRef<NullTexture2D>(32, 16, Texture::Format::RGBA), 16, 16));
		original->AddBitmask(Tileset::Bitmask::TwoByTwo);
		original->SetTileBitmask(&original->GetTile(1, 0), 3);

		Tileset copy(*original);
		const std::set<Tile*>* tiles = copy.GetTilesForBitmask(3);
		REQUIRE(tiles);
		REQUIRE(tiles->size() == 1);
		CHECK(*tiles->begin() == &copy.GetTile(1, 0));

		Tileset assigned;
		assigned = *original;
		CHECK(*assigned.GetTilesForBitmask(3)->begin() == &assigned.GetTile(1, 0));
	}
}
