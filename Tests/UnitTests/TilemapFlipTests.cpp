#include "vendor/doctest.h"
#include "TestHelpers.h"

#include "AI/Astar.h"
#include "Asset/Texture.h"
#include "Asset/Tileset.h"
#include "Core/core.h"
#include "Migration/Migration.h"
#include "Physics/PhysicsEngine2D.h"
#include "Platform/Null/NullTexture.h"
#include "Renderer/SubTexture2D.h"
#include "Scene/Components/TilemapComponent.h"
#include "Scene/Components/TransformComponent.h"
#include "Scene/Entity.h"
#include "Scene/Scene.h"
#include "Scene/SceneSerializer.h"
#include "Scene/Systems/PhysicsSystem.h"
#include "math/Vector2f.h"

#include "TinyXml2/tinyxml2.h"
#include "box2d/box2d.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <mutex>
#include <set>
#include <string>
#include <thread>
#include <utility>
#include <vector>

namespace TilemapFlipTests
{
	using Orientation = TilemapComponent::Orientation;
	constexpr uint32_t s_H = TilemapComponent::s_FlipHorizontal;
	constexpr uint32_t s_V = TilemapComponent::s_FlipVertical;
	constexpr uint32_t s_D = TilemapComponent::s_FlipDiagonal;

	// The eight flips, in the order their letters count up
	const std::vector<std::pair<uint32_t, std::string>> s_AllFlips = {
		{ 0, "" }, { s_H, "h" }, { s_V, "v" }, { s_H | s_V, "hv" },
		{ s_D, "d" }, { s_H | s_D, "hd" }, { s_V | s_D, "vd" }, { s_H | s_V | s_D, "hvd" },
	};

	bool Near(Vector2f a, Vector2f b, float tolerance = 1e-5f) { return std::abs(a.x - b.x) < tolerance && std::abs(a.y - b.y) < tolerance; }

	// Tiles of the given size in pixels, in a row
	Ref<Tileset> Tiles(uint32_t width, uint32_t height, uint32_t count = 1)
	{
		Ref<Tileset> tileset = CreateRef<Tileset>();
		tileset->SetSubTexture(CreateRef<SubTexture2D>(CreateRef<NullTexture2D>(width * count, height, Texture::Format::RGBA), width, height));
		return tileset;
	}

	struct Bounds
	{
		Vector2f min = Vector2f(std::numeric_limits<float>::max(), std::numeric_limits<float>::max());
		Vector2f max = Vector2f(std::numeric_limits<float>::lowest(), std::numeric_limits<float>::lowest());

		void Add(Vector2f point)
		{
			min = Vector2f(std::min(min.x, point.x), std::min(min.y, point.y));
			max = Vector2f(std::max(max.x, point.x), std::max(max.y, point.y));
		}
	};

	TEST_CASE("Tilemap flips: every combination is saved as letters after the number and read back")
	{
		for (const auto& flip : s_AllFlips)
		{
			const uint32_t flips = flip.first;
			const std::string& letters = flip.second;
			INFO(letters);
			const uint32_t cell = 12 | flips;
			CHECK(TilemapComponent::CellToText(cell) == "12" + letters);
			CHECK(TilemapComponent::FlipsToText(flips) == letters);

			uint32_t read = 0;
			REQUIRE(TilemapComponent::CellFromText("12" + letters, read));
			CHECK(read == cell);
			CHECK(TilemapComponent::TileOf(read) == 12);
			CHECK(TilemapComponent::FlipsOf(read) == flips);
		}

		uint32_t cell = 0;
		// Any order, and the whitespace between rows
		CHECK(TilemapComponent::CellFromText("\n 12dvh ", cell));
		CHECK(cell == (12 | s_H | s_V | s_D));
		// Tiled's numbers keep their flip bits
		CHECK(TilemapComponent::CellFromText("2147483660", cell));
		CHECK(cell == (12 | s_H));
		// An empty cell has no flips
		CHECK(TilemapComponent::CellToText(0 | s_H) == "0");

		for (const char* text : { "", "h", "12x", "12 h", "-1", "4294967296" })
		{
			INFO(text);
			CHECK_FALSE(TilemapComponent::CellFromText(text, cell));
			CHECK(cell == 0);
		}
	}

	TEST_CASE("Tilemap flips: a scene keeps flipped cells and Visible, and an old scene loads unchanged")
	{
		Scene scene("");
		Entity entity = scene.CreateEntity("Map");
		entity.AddComponent<TransformComponent>();
		TilemapComponent& tilemap = entity.AddComponent<TilemapComponent>(Orientation::orthogonal, 4, 1);
		tilemap.tiles = { { 1, 2 | s_H, 3 | s_V | s_D, 0 } };
		tilemap.visible = false;

		const std::string saved = SceneSerializer::SerializeEntity(entity);
		CHECK(saved.find("1,2h,3vd,0") != std::string::npos);
		CHECK(saved.find(R"(Visible="false")") != std::string::npos);

		Scene loaded("");
		Entity reloadedEntity = SceneSerializer::DeserializeEntity(&loaded, saved);
		const TilemapComponent& reloaded = reloadedEntity.GetComponent<TilemapComponent>();
		CHECK(reloaded.tiles == tilemap.tiles);
		CHECK_FALSE(reloaded.visible);

		// From before flips and Visible
		const std::string old = R"(<Entity Name="Old" ID="77-78"><Tilemap TilesWide="3" TilesHigh="2" TileWidth="16" TileHeight="16" Orientation="Orthogonal">
1,2,0,
0,3,4
</Tilemap></Entity>)";
		Entity oldEntity = SceneSerializer::DeserializeEntity(&loaded, old);
		const TilemapComponent& oldMap = oldEntity.GetComponent<TilemapComponent>();
		CHECK(oldMap.tiles == std::vector<std::vector<uint32_t>>{ { 1, 2, 0 }, { 0, 3, 4 } });
		CHECK(oldMap.visible);
	}

	TEST_CASE("Tilemap flips: diagonal first, then horizontal, then vertical, and Z turns them a quarter")
	{
		const std::vector<Vector2f> points = { { 0.0f, 0.0f }, { 1.0f, 0.0f }, { 0.25f, 0.75f }, { 0.1f, 0.6f } };
		for (const auto& flip : s_AllFlips)
		{
			const uint32_t flips = flip.first;
			const std::string& letters = flip.second;
			INFO(letters);
			for (const Vector2f& point : points)
				CHECK(Near(TilemapComponent::UnflipImagePoint(TilemapComponent::FlipImagePoint(point, flips), flips), point));
		}

		// The top-left corner, y down, under each flip
		CHECK(Near(TilemapComponent::FlipImagePoint({ 0.0f, 0.0f }, s_H), { 1.0f, 0.0f }));
		CHECK(Near(TilemapComponent::FlipImagePoint({ 0.0f, 0.0f }, s_V), { 0.0f, 1.0f }));
		CHECK(Near(TilemapComponent::FlipImagePoint({ 1.0f, 0.0f }, s_D), { 0.0f, 1.0f }));
		// A quarter turn clockwise takes the top-left corner to the top-right
		CHECK(Near(TilemapComponent::FlipImagePoint({ 0.0f, 0.0f }, s_H | s_D), { 1.0f, 0.0f }));

		CHECK(TilemapComponent::RotateFlips(0, true) == (s_H | s_D));
		CHECK(TilemapComponent::RotateFlips(0, false) == (s_V | s_D));
		for (const auto& flip : s_AllFlips)
		{
			const uint32_t flips = flip.first;
			const std::string& letters = flip.second;
			INFO(letters);
			uint32_t turned = flips;
			for (int i = 0; i < 4; ++i)
				turned = TilemapComponent::RotateFlips(turned, true);
			CHECK(turned == flips);
			CHECK(TilemapComponent::RotateFlips(TilemapComponent::RotateFlips(flips, true), false) == flips);

			// Turning the flips turns what's shown clockwise: (x, y) to (1 - y, x), y down
			for (const Vector2f& point : points)
			{
				const Vector2f shown = TilemapComponent::FlipImagePoint(point, flips);
				CHECK(Near(TilemapComponent::FlipImagePoint(point, TilemapComponent::RotateFlips(flips, true)), { 1.0f - shown.y, shown.x }));
			}
		}
	}

	TEST_CASE("Tilemap flips: a flipped image covers the same corner of its cell, lying on its side when diagonal")
	{
		for (Orientation orientation : { Orientation::orthogonal, Orientation::isometric, Orientation::hexagonal })
		{
			TilemapComponent tilemap(orientation, 3, 3);
			tilemap.tileWidth = 16;
			tilemap.tileHeight = 16;
			tilemap.tileset = Tiles(16, 32);
			const Astar::GridCoord cell(1, 2);
			const Vector2f origin = tilemap.GetTileImageOrigin(cell);

			for (const auto& flip : s_AllFlips)
			{
				const uint32_t flips = flip.first;
				const std::string& letters = flip.second;
				INFO((int)orientation << " " << letters);
				const Vector2f size = tilemap.GetTileImageSize(flips);
				CHECK(Near(size, (flips & s_D) ? Vector2f(2.0f, 1.0f) : Vector2f(1.0f, 2.0f)));

				// The image's corners are the shown rectangle's, from the same bottom-left
				std::set<std::pair<float, float>> corners;
				for (const Vector2f& corner : { Vector2f(0.0f, 0.0f), Vector2f(1.0f, 0.0f), Vector2f(1.0f, 1.0f), Vector2f(0.0f, 1.0f) })
				{
					const Vector2f local = tilemap.TileImageToLocal(cell, corner, flips);
					corners.insert({ std::round((local.x - origin.x) * 1000.0f), std::round((local.y - origin.y) * 1000.0f) });
				}
				const std::set<std::pair<float, float>> expected = {
					{ 0.0f, 0.0f }, { size.x * 1000.0f, 0.0f }, { size.x * 1000.0f, size.y * 1000.0f }, { 0.0f, size.y * 1000.0f } };
				CHECK(corners == expected);
			}

			// The image's top-left, y down, shown top-right when flipped horizontally
			CHECK(Near(tilemap.TileImageToLocal(cell, { 0.0f, 0.0f }, s_H), origin + Vector2f(1.0f, 2.0f)));
			// and bottom-left when flipped diagonally, which lays it down
			CHECK(Near(tilemap.TileImageToLocal(cell, { 1.0f, 0.0f }, s_D), origin));
		}
	}

	TEST_CASE("Tilemap flips: the mesh's texture corners and size follow each cell's flips")
	{
		TilemapComponent tilemap(Orientation::orthogonal, 2, 1);
		tilemap.tileWidth = 16;
		tilemap.tileHeight = 16;
		tilemap.tileset = Tiles(16, 32, 2);
		tilemap.tiles = { { 2 | s_H, 1 | s_D } };

		tilemap.tileset->SetCurrentTile(1);
		const Vector2f* second = tilemap.tileset->GetSubTexture()->GetTextureCoordinates();
		const std::vector<Vector2f> secondCorners(second, second + 4);
		tilemap.tileset->SetCurrentTile(0);
		const Vector2f* first = tilemap.tileset->GetSubTexture()->GetTextureCoordinates();
		const std::vector<Vector2f> firstCorners(first, first + 4);

		tilemap.Rebuild();
		REQUIRE(tilemap.rebuildState);
		std::vector<Vertex> vertices;
		for (int wait = 0; wait < 500 && vertices.empty(); ++wait)
		{
			{
				std::lock_guard<std::mutex> lock(tilemap.rebuildState->mutex);
				if (tilemap.rebuildState->hasResult)
					vertices = tilemap.rebuildState->result.vertices;
			}
			if (vertices.empty())
				std::this_thread::sleep_for(std::chrono::milliseconds(10));
		}
		// Bottom-right first: the diagonal tile in column 1, then the horizontal one in column 0
		REQUIRE(vertices.size() == 8);

		// Corners bottom-left first and anticlockwise; the texture's corners in the same order
		const Vertex* lying = &vertices[0];
		CHECK(Near(Vector2f(lying[0].position.x, lying[0].position.y), { 1.0f, -1.0f }));
		CHECK(Near(Vector2f(lying[2].position.x, lying[2].position.y), { 3.0f, 0.0f }));
		// Diagonal: the shown bottom-left is the image's top-right, and the shown top-right its bottom-left
		CHECK(Near(lying[0].texcoord, firstCorners[2]));
		CHECK(Near(lying[1].texcoord, firstCorners[1]));
		CHECK(Near(lying[2].texcoord, firstCorners[0]));
		CHECK(Near(lying[3].texcoord, firstCorners[3]));

		const Vertex* mirrored = &vertices[4];
		CHECK(Near(Vector2f(mirrored[2].position.x, mirrored[2].position.y), { 1.0f, 1.0f }));
		CHECK(Near(mirrored[0].texcoord, secondCorners[1]));
		CHECK(Near(mirrored[1].texcoord, secondCorners[0]));
		CHECK(Near(mirrored[2].texcoord, secondCorners[3]));
		CHECK(Near(mirrored[3].texcoord, secondCorners[2]));
	}

	TEST_CASE("Tilemap flips: a flipped polygon tile collides where it's drawn, in each layout")
	{
		// A triangle in the image's left half, y down from its top left
		const std::vector<Vector2f> triangle = { { 0.0f, 0.0f }, { 0.5f, 1.0f }, { 0.0f, 1.0f } };

		for (Orientation orientation : { Orientation::orthogonal, Orientation::isometric, Orientation::hexagonal })
		{
			for (const auto& flip : s_AllFlips)
			{
				const uint32_t flips = flip.first;
				const std::string& letters = flip.second;
				INFO((int)orientation << " " << letters);
				Scene scene("");
				Ref<Tileset> tileset = Tiles(16, 32, 2);
				Tile& tile = tileset->GetTile(1, 0);
				tile.SetCollisionShape(Tile::CollisionShape::Polygon);
				tile.SetVertices(triangle);
				tileset->SetHasCollision(true);

				Entity entity = scene.CreateEntity("Map");
				entity.AddComponent<TransformComponent>();
				TilemapComponent& tilemap = entity.AddComponent<TilemapComponent>(orientation, 3, 3);
				tilemap.tileWidth = 16;
				tilemap.tileHeight = 16;
				tilemap.tileset = tileset;
				// Tile 1 has no shape, so only the polygon collides
				tilemap.tiles = { { 1 | flips, 0, 0 }, { 0, 2 | flips, 0 }, { 0, 0, 0 } };
				scene.OnRuntimeStart(false);

				Bounds expected;
				for (const Vector2f& vertex : triangle)
					expected.Add(tilemap.TileImageToLocal(Astar::GridCoord(1, 1), vertex, flips));

				Bounds actual;
				b2Body* body = scene.GetSystem<PhysicsSystem>().GetEngine()->GetBody(tilemap.runtimeBody);
				REQUIRE(body);
				for (b2Fixture* fixture = body->GetFixtureList(); fixture; fixture = fixture->GetNext())
				{
					REQUIRE(fixture->GetType() == b2Shape::e_polygon);
					const b2PolygonShape* polygon = static_cast<const b2PolygonShape*>(fixture->GetShape());
					for (int32 i = 0; i < polygon->m_count; ++i)
						actual.Add(Vector2f(polygon->m_vertices[i].x, polygon->m_vertices[i].y));
				}
				CHECK(Near(actual.min, expected.min, 1e-4f));
				CHECK(Near(actual.max, expected.max, 1e-4f));
				scene.OnRuntimeStop();
			}
		}

		// Flipped horizontally, the triangle moves from the left of the image to the right
		TilemapComponent tilemap(Orientation::orthogonal, 1, 1);
		tilemap.tileWidth = 16;
		tilemap.tileHeight = 16;
		tilemap.tileset = Tiles(16, 16);
		CHECK(tilemap.TileImageToLocal(Astar::GridCoord(0, 0), triangle[0], s_H).x == doctest::Approx(1.0f));
	}

	TEST_CASE("Tilemap flips: pathfinding reads the tile under the flips")
	{
		Ref<Tileset> tileset = Tiles(16, 16, 2);
		tileset->GetTile(1, 0).SetCollisionShape(Tile::CollisionShape::Rect);
		tileset->SetHasCollision(true);

		TilemapComponent tilemap(Orientation::orthogonal, 3, 1);
		tilemap.tileset = tileset;
		tilemap.tiles = { { 2 | s_H | s_V | s_D, 1 | s_D, 2 } };
		const Astar::AstarGrid& grid = tilemap.GetPathfindingGrid();
		CHECK(grid.DetectCollision({ 0, 0 }));
		CHECK_FALSE(grid.DetectCollision({ 1, 0 }));
		CHECK(grid.DetectCollision({ 2, 0 }));
	}

	TEST_CASE("Tilemap cells: neighbours are the 4 edge neighbours, or the hex's 6")
	{
		TilemapComponent square(Orientation::orthogonal, 4, 4);
		CHECK(square.GetCellNeighbours({ 1, 1 }).size() == 4);

		TilemapComponent hex(Orientation::hexagonal, 4, 4);
		hex.tileWidth = 32;
		hex.tileHeight = 28;
		for (const Astar::GridCoord& cell : { Astar::GridCoord(1, 1), Astar::GridCoord(2, 1) })
		{
			INFO(cell.x);
			const std::vector<Astar::GridCoord> neighbours = hex.GetCellNeighbours(cell);
			REQUIRE(neighbours.size() == 6);
			// Each shares an edge: its centre is one hex's height away from this one's
			const Vector2f centre = hex.CellToLocal(cell);
			for (const Astar::GridCoord& neighbour : neighbours)
			{
				const Vector2f offset = hex.CellToLocal(neighbour) - centre;
				CHECK(std::sqrt(offset.x * offset.x + offset.y * offset.y) == doctest::Approx(28.0f / 32.0f).epsilon(0.1));
			}
		}
	}

	const char* s_TilesetVersion1 = R"(<Tileset EngineVersion="1" TileWidth="16" TileHeight="16">
    <Texture Filepath="Tiles.png" FilterMethod="1" WrapMethod="2"/>
    <Tile Id="0" Probability="1" Shape="0"/>
    <Tile Id="1" Probability="0.5" Shape="1" OneWay="true"/>
    <Tile Id="2" Probability="1" Shape="2">
        <Vertex X="0" Y="1"/>
        <Vertex X="1" Y="1"/>
        <Vertex X="1" Y="0"/>
    </Tile>
    <Tile Id="3" Probability="1" Shape="2" OneWay="true">
        <Vertex X="0" Y="0"/>
        <Vertex X="1" Y="0"/>
        <Vertex X="0" Y="1"/>
    </Tile>
    <Tile Id="4" Probability="1" Shape="7"/>
    <Tile Id="5" Probability="1" Shape="1"/>
</Tileset>
)";

	const char* s_TilesetVersion2 = R"(<Tileset FormatVersion="2" TileWidth="16" TileHeight="16">
    <Texture Filepath="Tiles.png" FilterMethod="1" WrapMethod="2"/>
    <Tile Id="0" Probability="1"/>
    <Tile Id="1" Probability="0.5">
        <Rect OneWay="true"/>
    </Tile>
    <Tile Id="2" Probability="1">
        <Polygon>
            <Vertex X="0" Y="1"/>
            <Vertex X="1" Y="1"/>
            <Vertex X="1" Y="0"/>
        </Polygon>
    </Tile>
    <Tile Id="3" Probability="1">
        <Polygon>
            <Vertex X="0" Y="0"/>
            <Vertex X="1" Y="0"/>
            <Vertex X="0" Y="1"/>
        </Polygon>
    </Tile>
    <Tile Id="4" Probability="1"/>
    <Tile Id="5" Probability="1">
        <Rect/>
    </Tile>
</Tileset>
)";

	TEST_CASE("Tileset files: format 1 is upgraded to named shapes")
	{
		CHECK(Migration::CurrentVersion(Migration::FileType::Tileset) == 2);

		tinyxml2::XMLDocument document;
		REQUIRE(document.Parse(s_TilesetVersion1) == tinyxml2::XML_SUCCESS);
		Migration::Report report;
		REQUIRE(Migration::Upgrade(Migration::FileType::Tileset, document, "Old.tileset", report) == Migration::Result::Upgraded);
		CHECK(report.steps.size() == 1);
		REQUIRE(report.warnings.size() == 2);
		CHECK(report.warnings[0].find("Tile 3") != std::string::npos);
		CHECK(report.warnings[1].find("Shape 7") != std::string::npos);

		tinyxml2::XMLPrinter printer;
		document.Print(&printer);
		CHECK(std::string(printer.CStr()) == s_TilesetVersion2);

		// Already current
		Migration::Report again;
		CHECK(Migration::Upgrade(Migration::FileType::Tileset, document, "Old.tileset", again) == Migration::Result::UpToDate);
	}
}
