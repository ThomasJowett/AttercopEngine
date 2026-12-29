#include "vendor/doctest.h"
#include "TestHelpers.h"

#include "Importers/TiledBuilder.h"
#include "Importers/TiledImporter.h"
#include "Importers/TiledMap.h"

#include "Asset/Tileset.h"
#include "Core/Application.h"
#include "Core/core.h"
#include "Scene/AssetManager.h"
#include "Scene/AutoTile.h"
#include "Scene/Entity.h"
#include "Scene/Scene.h"
#include "Scene/Components/BoxCollider2DComponent.h"
#include "Scene/Components/CircleCollider2DComponent.h"
#include "Scene/Components/EdgeCollider2DComponent.h"
#include "Scene/Components/PolygonCollider2DComponent.h"
#include "Scene/Components/RigidBody2DComponent.h"
#include "Scene/Components/SpriteComponent.h"
#include "Scene/Components/TilemapComponent.h"
#include "Scene/Components/TransformComponent.h"
#include "math/Vector2f.h"

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

namespace TiledImporterTests
{
	constexpr float s_Pi = 3.14159265f;
	constexpr uint32_t s_H = TilemapComponent::s_FlipHorizontal;
	constexpr uint32_t s_V = TilemapComponent::s_FlipVertical;
	constexpr uint32_t s_D = TilemapComponent::s_FlipDiagonal;

	// A project in a temporary folder; the Tiled files stay in the repository, outside it
	struct TiledProject
	{
		std::filesystem::path directory = std::filesystem::temp_directory_path() / "AttercopTiledImporterTests";
		std::filesystem::path previous = Application::GetOpenDocument();

		TiledProject()
		{
			std::filesystem::remove_all(directory);
			std::filesystem::create_directories(directory);
			std::ofstream(directory / "Level.scene") << "<Scene/>";
			Application::SetOpenDocument(directory / "Level.scene");
		}

		~TiledProject()
		{
			for (const char* path : { "Imported/Ground.tileset", "Imported/Props.tileset", "Imported/Corners.tileset", "Art/Ground.tileset",
				"Imported/Ground.png", "Imported/Props.png", "Imported/Corners.png", "Imported/Backdrop.png", "Art/Ground.png" })
				if (AssetManager::Exists(std::filesystem::path(path).make_preferred()))
					AssetManager::RemoveAsset(std::filesystem::path(path).make_preferred());
			if (!previous.empty())
				Application::SetOpenDocument(previous);
			std::filesystem::remove_all(directory);
		}
	};

	std::filesystem::path Data(const std::string& name)
	{
		return RepositoryPath("Tests/UnitTests/Data/Tiled") / name;
	}

	struct Imported
	{
		Tiled::Warnings warnings;
		std::string error;
		Entity root;

		bool Warned(const std::string& part) const
		{
			for (const std::string& message : warnings.messages)
				if (message.find(part) != std::string::npos)
					return true;
			return false;
		}
	};

	Imported Import(Scene& scene, const std::string& name)
	{
		Imported result;
		Tiled::Map map;
		if (!Tiled::ReadMap(Data(name), map, result.warnings, result.error))
			return result;
		result.error = Tiled::CheckMap(map, result.warnings);
		if (result.error.empty())
			result.root = Tiled::BuildMap(scene, map, "Imported", result.warnings);
		return result;
	}

	std::vector<Entity> Children(Entity parent)
	{
		std::vector<Entity> children;
		for (Entity child = parent.GetChild(); child; child = child.GetSibling())
			children.push_back(child);
		return children;
	}

	Entity Child(Entity parent, const std::string& name)
	{
		for (Entity child : Children(parent))
			if (child.GetName() == name)
				return child;
		return {};
	}

	std::vector<std::vector<uint32_t>> Cells(Entity entity)
	{
		return entity.GetComponent<TilemapComponent>().tiles;
	}

	bool Near(Vector2f a, Vector2f b, float tolerance = 1e-4f)
	{
		return std::abs(a.x - b.x) < tolerance && std::abs(a.y - b.y) < tolerance;
	}

	Vector2f Position(Entity entity)
	{
		const Vector3f position = entity.GetComponent<TransformComponent>().GetPosition();
		return Vector2f(position.x, position.y);
	}

	float Z(Entity entity)
	{
		return entity.GetComponent<TransformComponent>().GetPosition().z;
	}
}

using namespace TiledImporterTests;

TEST_SUITE("Tiled importer")
{
	TEST_CASE("Tile data reads as CSV, XML and Base64, uncompressed, zlib or gzip; zstd, infinite and short layers are empty")
	{
		TiledProject project;
		Scene scene("");
		Imported imported = Import(scene, "Encodings.tmx");
		REQUIRE(imported.error.empty());
		REQUIRE(imported.root);

		const std::vector<std::vector<uint32_t>> expected = { { 1, 2 }, { 3, 4 } };
		for (const char* name : { "CSV", "XML", "Base64", "Zlib", "Gzip" })
		{
			INFO(name);
			Entity layer = Child(imported.root, name);
			REQUIRE(layer);
			CHECK(Cells(layer) == expected);
			CHECK(layer.GetComponent<TilemapComponent>().tileWidth == 16);
			CHECK(layer.GetComponent<TilemapComponent>().tileHeight == 16);
		}
		for (const char* name : { "Zstd", "Infinite", "Short" })
		{
			INFO(name);
			Entity layer = Child(imported.root, name);
			REQUIRE(layer);
			CHECK(Cells(layer) == std::vector<std::vector<uint32_t>>{ { 0, 0 }, { 0, 0 } });
			// Ready to paint with the map's tileset
			CHECK(layer.GetComponent<TilemapComponent>().tileset);
		}
		CHECK(imported.Warned("zstd compression"));
		CHECK(imported.Warned("infinite map"));
		CHECK(imported.Warned("3 cells instead of 4"));
	}

	TEST_CASE("Base64 decodes with and without padding and whitespace")
	{
		CHECK(Tiled::DecodeBase64("AQID") == std::vector<uint8_t>{ 1, 2, 3 });
		CHECK(Tiled::DecodeBase64(" AQ==\n") == std::vector<uint8_t>{ 1 });
		CHECK(Tiled::DecodeBase64("AQI=") == std::vector<uint8_t>{ 1, 2 });
	}

	TEST_CASE("An external tileset is written where it's looked up, with its image copied into the project")
	{
		TiledProject project;
		Scene scene("");
		Imported imported = Import(scene, "Encodings.tmx");
		REQUIRE(imported.root);

		CHECK(std::filesystem::exists(project.directory / "Imported" / "Ground.tileset"));
		CHECK(std::filesystem::exists(project.directory / "Imported" / "Ground.png"));
		const Ref<Tileset> tileset = Child(imported.root, "CSV").GetComponent<TilemapComponent>().tileset;
		REQUIRE(tileset);
		CHECK(tileset->GetFilepath() == std::filesystem::path("Imported/Ground.tileset").make_preferred());
		CHECK(tileset == AssetManager::GetAsset<Tileset>(std::filesystem::path("Imported/Ground.tileset").make_preferred()));
		CHECK(tileset->GetNumberOfTiles() == 8);
		CHECK(tileset->GetSubTexture()->GetTexture()->GetFilepath() == std::filesystem::path("Imported/Ground.png").make_preferred());
	}

	TEST_CASE("An image already in the project isn't copied")
	{
		TiledProject project;
		std::filesystem::create_directories(project.directory / "Art");
		for (const char* name : { "Ground.tsx", "Ground.png" })
			std::filesystem::copy_file(Data(name), project.directory / "Art" / name);

		CHECK(TiledImporter::ImportTileset(project.directory / "Art" / "Ground.tsx", project.directory / "Art").empty());
		Ref<Tileset> tileset = AssetManager::GetAsset<Tileset>(std::filesystem::path("Art/Ground.tileset").make_preferred());
		REQUIRE(tileset);
		CHECK_FALSE(tileset->IsMissing());
		CHECK(tileset->GetSubTexture()->GetTexture()->GetFilepath() == std::filesystem::path("Art/Ground.png").make_preferred());
		CHECK_FALSE(std::filesystem::exists(project.directory / "Imported"));
	}

	TEST_CASE("Tiles keep their probability, collision, One Way and animation")
	{
		TiledProject project;
		Tiled::Warnings warnings;
		Tiled::Tileset tiled;
		std::string error;
		REQUIRE(Tiled::ReadTileset(Data("Ground.tsx"), tiled, warnings, error));
		Ref<Tileset> tileset = Tiled::WriteTileset(tiled, "Imported", false, warnings);
		REQUIRE(tileset);

		const Tileset& tiles = *tileset;
		CHECK(tiles.GetTile(0).GetProbability() == doctest::Approx(0.5));
		CHECK(tiles.GetTile(1).GetCollisionShape() == Tile::CollisionShape::Rect);
		CHECK(tiles.GetTile(1).IsOneWay());
		CHECK(tileset->HasCollision());

		// The polygon, as fractions of the tile, y down; the point after it is left out
		REQUIRE(tiles.GetTile(2).GetCollisionShape() == Tile::CollisionShape::Polygon);
		const std::vector<Vector2f>& vertices = tiles.GetTile(2).GetVertices();
		REQUIRE(vertices.size() == 4);
		CHECK(Near(vertices[0], Vector2f(0.0f, 0.5f)));
		CHECK(Near(vertices[2], Vector2f(1.0f, 1.0f)));
		CHECK(warnings.messages.size() > 0);
		bool pointWarned = false;
		for (const std::string& message : warnings.messages)
			pointWarned |= message.find("Collision on tile 2") != std::string::npos;
		CHECK(pointWarned);

		const std::vector<Tile::Frame>& frames = tiles.GetTile(6).GetFrames();
		REQUIRE(frames.size() == 2);
		CHECK(frames[0].tile == 6);
		CHECK(frames[0].duration == doctest::Approx(0.1f));
		CHECK(frames[1].tile == 7);
		CHECK(frames[1].duration == doctest::Approx(0.25f));
	}

	TEST_CASE("Wang sets become terrain sets: corner, mixed and edge, with the tileset's transformations")
	{
		TiledProject project;
		Tiled::Warnings warnings;
		Tiled::Tileset tiled;
		std::string error;
		REQUIRE(Tiled::ReadTileset(Data("Ground.tsx"), tiled, warnings, error));
		Ref<Tileset> tileset = Tiled::WriteTileset(tiled, "Imported", false, warnings);
		REQUIRE(tileset);
		const Tileset& tiles = *tileset;
		const int32_t none = TileTerrain::s_None;

		REQUIRE(tileset->GetTerrainSets().size() == 3);
		const TerrainSet& grass = tileset->GetTerrainSets()[0];
		CHECK(grass.name == "Grass");
		CHECK(grass.mode == TerrainSet::Mode::Corners);
		// One unnamed colour takes the set's name
		REQUIRE(grass.terrains.size() == 1);
		CHECK(grass.terrains[0].name == "Grass");
		CHECK(grass.flipHorizontally);
		CHECK_FALSE(grass.flipVertically);
		CHECK(grass.rotate);
		CHECK_FALSE(grass.preferDrawnTiles);

		CHECK(tiles.GetTile(0).GetTerrain().set == 0);
		CHECK(tiles.GetTile(0).GetTerrain().centre == 0);
		const TileTerrain corner = tiles.GetTile(1).GetTerrain();
		CHECK(corner.set == 0);
		CHECK(corner.slots == std::array<int32_t, 8>{ none, none, none, 0, none, none, none, none });

		const TerrainSet& path = tileset->GetTerrainSets()[1];
		CHECK(path.mode == TerrainSet::Mode::CornersAndSides);
		REQUIRE(path.terrains.size() == 2);
		CHECK(path.terrains[0].name == "Dirt");
		CHECK(path.terrains[1].name == "Stone");
		CHECK(tiles.GetTile(2).GetTerrain().centre == 0);
		// Three of its four sides are Stone
		const TileTerrain mixed = tiles.GetTile(3).GetTerrain();
		CHECK(mixed.set == 1);
		CHECK(mixed.centre == 1);
		CHECK(mixed.slots == std::array<int32_t, 8>{ 1, 1, 1, 0, 0, 0, 1, 1 });

		const TerrainSet& fence = tileset->GetTerrainSets()[2];
		CHECK(fence.mode == TerrainSet::Mode::CornersAndSides);
		// Sides High, Low, Low, High: each corner the lower of its two sides, the centre the later of the tie
		const TileTerrain edge = tiles.GetTile(4).GetTerrain();
		CHECK(edge.set == 2);
		CHECK(edge.slots == std::array<int32_t, 8>{ 1, 0, 0, 0, 0, 0, 1, 1 });
		CHECK(edge.centre == 1);
		CHECK(tiles.GetTile(5).GetTerrain().slots == std::array<int32_t, 8>{ 1, 1, 1, 1, 1, 1, 1, 1 });

		bool edgeNoted = false, duplicateWarned = false;
		for (const std::string& message : warnings.messages)
		{
			edgeNoted |= message.find("\"Fence\"") != std::string::npos && message.find("edge set") != std::string::npos;
			duplicateWarned |= message.find("Tile 0") != std::string::npos && message.find("more than one Wang set") != std::string::npos;
		}
		CHECK(edgeNoted);
		CHECK(duplicateWarned);
		// Tile 0 stays in the Grass set
		CHECK(tiles.GetTile(0).GetTerrain().set == 0);
	}

	TEST_CASE("Painting terrain over an imported map continues it")
	{
		TiledProject project;
		Scene scene("");
		Imported imported = Import(scene, "Terrain.tmx");
		REQUIRE(imported.root);
		Entity layer = Child(imported.root, "Sand");
		REQUIRE(layer);
		TilemapComponent& tilemap = layer.GetComponent<TilemapComponent>();

		// The square Tiled drew fits as it is
		CHECK(AutoTile::FindMismatches(tilemap).empty());
		CHECK(AutoTile::TerrainAt(tilemap, 0, { 2, 2 }) == 0);

		// Painting next to it joins it, changing the edge tiles beside the new cell
		const std::vector<std::vector<uint32_t>> before = tilemap.tiles;
		AutoTile::Result result = AutoTile::Paint(tilemap, 0, { Astar::GridCoord(5, 2) }, 0, 1);
		CHECK(result.missing.empty());
		for (const AutoTile::Change& change : result.changes)
			tilemap.tiles[(size_t)change.cell.y][(size_t)change.cell.x] = change.value;
		CHECK(AutoTile::FindMismatches(tilemap).empty());
		CHECK(AutoTile::TerrainAt(tilemap, 0, { 5, 2 }) == 0);
		CHECK(tilemap.tiles[2][4] != before[2][4]);
	}

	TEST_CASE("A layer using two tilesets splits; flips are kept; groups, offsets, visibility and tint carry down")
	{
		TiledProject project;
		Scene scene("");
		Imported imported = Import(scene, "Mixed.tmx");
		REQUIRE(imported.error.empty());
		REQUIRE(imported.root);
		CHECK(imported.root.GetName() == "Mixed");

		std::vector<std::string> names;
		for (Entity child : Children(imported.root))
			names.push_back(child.GetName());
		CHECK(names == std::vector<std::string>{ "Ground", "Ground (Props)", "Decor", "Sky" });

		Entity ground = Child(imported.root, "Ground");
		Entity props = Child(imported.root, "Ground (Props)");
		CHECK(Cells(ground) == std::vector<std::vector<uint32_t>>{ { 1, 2 | s_H, 0 }, { 3 | s_V | s_D, 0, 4 } });
		CHECK(Cells(props) == std::vector<std::vector<uint32_t>>{ { 0, 0, 1 }, { 0, 2, 0 } });
		CHECK(ground.GetComponent<TilemapComponent>().tileset->GetFilepath() == std::filesystem::path("Imported/Ground.tileset").make_preferred());
		// The embedded tileset is written as if Tiled had exported it
		CHECK(props.GetComponent<TilemapComponent>().tileset->GetFilepath() == std::filesystem::path("Imported/Props.tileset").make_preferred());
		CHECK(imported.Warned("rotated by 120 degrees"));

		// 8 and 16 pixels across and down, at 16 pixels a unit
		CHECK(Near(Position(ground), Vector2f(0.5f, -1.0f)));
		CHECK(Near(Position(props), Vector2f(0.5f, -1.0f)));
		CHECK(Z(ground) < Z(props));
		// The Ground tileset collides, so its tilemap needs a body under the root
		CHECK(ground.HasComponent<RigidBody2DComponent>());
		CHECK_FALSE(props.HasComponent<RigidBody2DComponent>());

		Entity decor = Child(imported.root, "Decor");
		CHECK(Near(Position(decor), Vector2f(1.0f, 2.0f)));
		Entity hidden = Child(decor, "Hidden");
		const TilemapComponent& hiddenMap = hidden.GetComponent<TilemapComponent>();
		CHECK_FALSE(hiddenMap.visible);
		// The group's orange at half opacity, then the layer's half-transparent white at half opacity
		CHECK(hiddenMap.tint.r == doctest::Approx(1.0f));
		CHECK(hiddenMap.tint.g == doctest::Approx(128.0f / 255.0f));
		CHECK(hiddenMap.tint.b == doctest::Approx(0.0f));
		CHECK(hiddenMap.tint.a == doctest::Approx(0.5f * 0.5f * 128.0f / 255.0f));
		CHECK(imported.Warned("parallax"));

		// Later layers draw above earlier ones, groups in place
		Entity things = Child(decor, "Things");
		Entity sky = Child(imported.root, "Sky");
		CHECK(Z(props) < Z(hidden));
		CHECK(Z(hidden) < Z(things));
		CHECK(Z(things) < Z(sky));

		CHECK(imported.Warned("Custom properties aren't imported; the first is on the map"));
	}

	TEST_CASE("Objects become entities with trigger colliders, and tile objects one-cell tilemaps")
	{
		TiledProject project;
		Scene scene("");
		Imported imported = Import(scene, "Mixed.tmx");
		REQUIRE(imported.root);
		Entity things = Child(Child(imported.root, "Decor"), "Things");
		REQUIRE(things);

		Entity spawn = Child(things, "Spawn");
		CHECK(Near(Position(spawn), Vector2f(1.0f, -1.0f)));
		CHECK_FALSE(spawn.HasComponent<BoxCollider2DComponent>());

		Entity area = Child(things, "Area");
		REQUIRE(area.HasComponent<BoxCollider2DComponent>());
		const BoxCollider2DComponent& box = area.GetComponent<BoxCollider2DComponent>();
		CHECK(Near(box.size, Vector2f(1.0f, 0.5f)));
		CHECK(Near(box.offset, Vector2f(1.0f, -0.5f)));
		CHECK(box.isTrigger);
		CHECK(area.GetComponent<RigidBody2DComponent>().type == RigidBody2DComponent::BodyType::STATIC);
		// 90 degrees clockwise
		CHECK(area.GetComponent<TransformComponent>().GetAngle2D() == doctest::Approx(-0.5f * s_Pi));

		Entity round = Child(things, "Round");
		REQUIRE(round.HasComponent<CircleCollider2DComponent>());
		CHECK(round.GetComponent<CircleCollider2DComponent>().radius == doctest::Approx(0.5f));
		CHECK(Near(round.GetComponent<CircleCollider2DComponent>().offset, Vector2f(0.5f, -0.5f)));

		Entity oval = Child(things, "Oval");
		REQUIRE(oval.HasComponent<PolygonCollider2DComponent>());
		CHECK(oval.GetComponent<PolygonCollider2DComponent>().vertices.size() == 16);
		CHECK(Near(oval.GetComponent<PolygonCollider2DComponent>().vertices[0], Vector2f(2.0f, -0.5f)));

		Entity shape = Child(things, "Shape");
		REQUIRE(shape.HasComponent<PolygonCollider2DComponent>());
		const std::vector<Vector2f>& vertices = shape.GetComponent<PolygonCollider2DComponent>().vertices;
		REQUIRE(vertices.size() == 3);
		CHECK(Near(vertices[1], Vector2f(1.0f, 0.0f)));
		CHECK(Near(vertices[2], Vector2f(0.0f, -1.0f)));
		CHECK(shape.GetComponent<PolygonCollider2DComponent>().isTrigger);

		Entity line = Child(things, "Line");
		REQUIRE(line.HasComponent<EdgeCollider2DComponent>());
		CHECK(Near(Position(line), Vector2f(0.0f, -2.0f)));
		const std::vector<Vector2f>& points = line.GetComponent<EdgeCollider2DComponent>().points;
		REQUIRE(points.size() == 3);
		CHECK(Near(points[2], Vector2f(1.0f, -1.0f)));

		// Its bottom left at (2, -2), drawn 2 by 2, so its top left is at (2, 0)
		Entity crate = Child(things, "Crate");
		REQUIRE(crate.HasComponent<TilemapComponent>());
		CHECK(Cells(crate) == std::vector<std::vector<uint32_t>>{ { 2 | s_H } });
		CHECK(Near(Position(crate), Vector2f(2.0f, 0.0f)));
		const Vector3f scale = crate.GetComponent<TransformComponent>().GetScale();
		CHECK(Near(Vector2f(scale.x, scale.y), Vector2f(2.0f, 2.0f)));

		CHECK(Child(things, "Sign"));
		CHECK(imported.Warned("Text objects aren't imported"));
	}

	TEST_CASE("An image layer is a sprite the image's size, at its offset, with the image copied into the project")
	{
		TiledProject project;
		Scene scene("");
		Imported imported = Import(scene, "Mixed.tmx");
		Entity sky = Child(imported.root, "Sky");
		REQUIRE(sky.HasComponent<SpriteComponent>());
		CHECK(sky.GetComponent<SpriteComponent>().texturePath == std::filesystem::path("Imported/Backdrop.png").make_preferred());
		CHECK(std::filesystem::exists(project.directory / "Imported" / "Backdrop.png"));
		// 64 x 32 pixels, its top left at (32, 16)
		const Vector3f scale = sky.GetComponent<TransformComponent>().GetScale();
		CHECK(Near(Vector2f(scale.x, scale.y), Vector2f(4.0f, 2.0f)));
		CHECK(Near(Position(sky), Vector2f(4.0f, -2.0f)));
	}

	TEST_CASE("Isometric objects are placed along the map's axes")
	{
		TiledProject project;
		Scene scene("");
		Imported imported = Import(scene, "Isometric.tmx");
		REQUIRE(imported.root);
		CHECK(Child(imported.root, "L").GetComponent<TilemapComponent>().orientation == TilemapComponent::Orientation::isometric);

		Entity objects = Child(imported.root, "Objects");
		// One tile height along the column axis: half a tile across and half a cell down
		CHECK(Near(Position(Child(objects, "Corner")), Vector2f(0.5f, -0.25f)));

		Entity area = Child(objects, "Area");
		REQUIRE(area.HasComponent<PolygonCollider2DComponent>());
		const std::vector<Vector2f>& vertices = area.GetComponent<PolygonCollider2DComponent>().vertices;
		REQUIRE(vertices.size() == 4);
		CHECK(Near(vertices[1], Vector2f(0.5f, -0.25f)));
		CHECK(Near(vertices[2], Vector2f(0.0f, -0.5f)));
		CHECK(Near(vertices[3], Vector2f(-0.5f, -0.25f)));
	}

	TEST_CASE("A flat-top hex map lines its cells up with Tiled's")
	{
		TiledProject project;
		Scene scene("");
		Imported imported = Import(scene, "FlatHex.tmx");
		REQUIRE(imported.error.empty());
		Entity layer = Child(imported.root, "L");
		CHECK(layer.GetComponent<TilemapComponent>().orientation == TilemapComponent::Orientation::hexagonal);
		CHECK(Near(Position(layer), Vector2f(0.5f, -0.5f * 14.0f / 16.0f)));
	}

	TEST_CASE("Staggered, pointy-top hex and Automapping rules maps aren't imported")
	{
		TiledProject project;
		Scene scene("");
		CHECK(Import(scene, "Staggered.tmx").error.find("Staggered maps") != std::string::npos);
		CHECK(Import(scene, "PointyHex.tmx").error.find("flat-top") != std::string::npos);
		CHECK(Import(scene, "Rules.tmx").error.find("Automapping rules map") != std::string::npos);
	}

	TEST_CASE("An image collection tileset warns, and its cells are empty")
	{
		TiledProject project;
		Scene scene("");
		Imported imported = Import(scene, "ImageCollection.tmx");
		REQUIRE(imported.root);
		CHECK(imported.Warned("collection of images"));
		CHECK(Cells(Child(imported.root, "L")) == std::vector<std::vector<uint32_t>>{ { 0, 0 }, { 0, 0 } });
	}

	TEST_CASE("Warnings are given once each")
	{
		Tiled::Warnings warnings;
		warnings.Add("a");
		warnings.Add("a");
		warnings.AddOnce("key", "first");
		warnings.AddOnce("key", "second");
		CHECK(warnings.messages == std::vector<std::string>{ "a", "first" });
	}
}
