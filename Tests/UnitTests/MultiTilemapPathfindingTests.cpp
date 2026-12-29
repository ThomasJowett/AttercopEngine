#include "vendor/doctest.h"
#include "TestHelpers.h"

#include "AI/Astar.h"
#include "AI/Pathfinding.h"
#include "Asset/Texture.h"
#include "Asset/Tileset.h"
#include "Core/core.h"
#include "Logging/Logger.h"
#include "Platform/Null/NullTexture.h"
#include "Renderer/SubTexture2D.h"
#include "Scene/Components/TilemapComponent.h"
#include "Scene/Components/TransformComponent.h"
#include "Scene/Entity.h"
#include "Scene/Scene.h"
#include "math/Quaternion.h"
#include "math/Vector2f.h"
#include "math/Vector3f.h"

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace
{
	using Orientation = TilemapComponent::Orientation;

	constexpr float s_Pi = 3.14159265f;

	// Tile 1 is open ground, tile 2 a wall
	Ref<Tileset> Tiles()
	{
		Ref<Tileset> tileset = CreateRef<Tileset>();
		tileset->SetSubTexture(CreateRef<SubTexture2D>(CreateRef<NullTexture2D>(64, 32, Texture::Format::RGBA), 32, 32));
		tileset->GetTile(1, 0).SetCollisionShape(Tile::CollisionShape::Rect);
		tileset->SetHasCollision(true);
		return tileset;
	}

	// Rows of '.' for ground, '#' for a wall and ' ' for no tile
	Entity Map(Scene& scene, const Ref<Tileset>& tileset, const std::vector<std::string>& rows, Vector3f position = Vector3f(),
		Orientation orientation = Orientation::orthogonal, uint32_t tileHeight = 32)
	{
		Entity entity = scene.CreateEntity("Map");
		entity.AddComponent<TransformComponent>().SetPosition(position);
		TilemapComponent& tilemap = entity.AddComponent<TilemapComponent>(orientation, (uint32_t)rows.front().size(), (uint32_t)rows.size());
		tilemap.tileHeight = tileHeight;
		tilemap.tileset = tileset;
		for (size_t row = 0; row < rows.size(); ++row)
			for (size_t column = 0; column < rows[row].size(); ++column)
				tilemap.tiles[row][column] = rows[row][column] == '#' ? 2 : (rows[row][column] == '.' ? 1 : 0);
		return entity;
	}

	Vector2f Centre(Entity map, int column, int row) { return Pathfinding::GetTileCentre(map, column, row); }

	// Whether the first map's cell is blocked in the combined grid
	bool Blocked(const std::vector<Entity>& maps, int column, int row)
	{
		Ref<const Pathfinding::CombinedGrid> combined = Pathfinding::GetCombinedGrid(maps);
		REQUIRE(combined);
		return combined->grid.DetectCollision(Astar::GridCoord(column, row) - combined->origin);
	}

	bool Passes(const std::vector<Vector2f>& path, Vector2f point)
	{
		for (const Vector2f& p : path)
			if (std::abs(p.x - point.x) < 1e-3f && std::abs(p.y - point.y) < 1e-3f)
				return true;
		return false;
	}

	bool SamePath(const std::vector<Vector2f>& a, const std::vector<Vector2f>& b)
	{
		if (a.size() != b.size())
			return false;
		for (size_t i = 0; i < a.size(); ++i)
			if (std::abs(a[i].x - b[i].x) > 1e-4f || std::abs(a[i].y - b[i].y) > 1e-4f)
				return false;
		return true;
	}
}

TEST_SUITE("Multi-tilemap pathfinding")
{
	TEST_CASE("A decoration map's walls block a path on the ground map")
	{
		Scene scene("");
		Ref<Tileset> tiles = Tiles();
		Entity ground = Map(scene, tiles, {
			"...#...",
			"...#...",
			".......",
			"......." });
		Entity decoration = Map(scene, tiles, {
			"       ",
			"       ",
			"   #   ",
			"       " });

		const Vector2f start = Centre(ground, 0, 1);
		const Vector2f goal = Centre(ground, 6, 1);
		CHECK(Passes(Pathfinding::FindPath(start, goal, ground), Centre(ground, 3, 2)));

		const std::vector<Vector2f> path = Pathfinding::FindPath(start, goal, { ground, decoration });
		REQUIRE_FALSE(path.empty());
		CHECK_FALSE(Passes(path, Centre(ground, 3, 2)));
		CHECK(Passes(path, Centre(ground, 3, 3)));

		// The decoration map first gives the same lattice, so the same walls
		CHECK_FALSE(Pathfinding::FindPath(start, goal, { decoration, ground }).empty());
		CHECK(Blocked({ decoration, ground }, 3, 2));
		CHECK(Blocked({ decoration, ground }, 3, 0));
	}

	TEST_CASE("Chunks side by side join at the seam; a gap between them blocks")
	{
		Scene scene("");
		Ref<Tileset> tiles = Tiles();
		Entity left = Map(scene, tiles, { "....", "....", "...." });
		Entity right = Map(scene, tiles, { "....", "....", "...." }, Vector3f(4.0f, 0.0f, 0.0f));

		std::vector<Vector2f> path = Pathfinding::FindPath(Centre(left, 0, 1), Centre(right, 3, 1), { left, right });
		CHECK(path.size() == 8);

		// The right chunk first: the left chunk's cells are at negative columns
		path = Pathfinding::FindPath(Centre(left, 0, 1), Centre(right, 3, 1), { right, left });
		CHECK(path.size() == 8);
		Ref<const Pathfinding::CombinedGrid> combined = Pathfinding::GetCombinedGrid({ right, left });
		REQUIRE(combined);
		CHECK(combined->origin.x < -4);

		right.GetComponent<TransformComponent>().SetPosition(Vector3f(5.0f, 0.0f, 0.0f));
		CHECK(Pathfinding::FindPath(Centre(left, 0, 1), Centre(right, 3, 1), { left, right }).empty());
		CHECK(Blocked({ left, right }, 4, 1));
	}

	TEST_CASE("A small map over a larger one: its walls block and its empty cells don't")
	{
		Scene scene("");
		Ref<Tileset> tiles = Tiles();
		Entity world = Map(scene, tiles, std::vector<std::string>(9, "........."));
		Entity town = Map(scene, tiles, { ".# ", " # ", " #." }, Vector3f(3.0f, -3.0f, 0.0f));

		const std::vector<Entity> maps = { world, town };
		CHECK(Blocked(maps, 4, 3));
		CHECK(Blocked(maps, 4, 5));
		CHECK_FALSE(Blocked(maps, 3, 4));
		CHECK_FALSE(Blocked(maps, 5, 4));
		CHECK_FALSE(Blocked(maps, 4, 2));

		const std::vector<Vector2f> path = Pathfinding::FindPath(Centre(world, 1, 4), Centre(world, 7, 4), maps);
		REQUIRE_FALSE(path.empty());
		for (int row = 3; row <= 5; ++row)
			CHECK_FALSE(Passes(path, Centre(world, 4, row)));
	}

	TEST_CASE("A map offset by half a cell blocks the cells whose centres are over its walls")
	{
		Scene scene("");
		Ref<Tileset> tiles = Tiles();
		Entity ground = Map(scene, tiles, { "....." });
		Entity offset = Map(scene, tiles, { ".#." }, Vector3f(0.5f, 0.0f, 0.0f));

		const std::vector<Entity> maps = { ground, offset };
		CHECK_FALSE(Blocked(maps, 0, 0));
		CHECK(Blocked(maps, 1, 0));
		CHECK_FALSE(Blocked(maps, 2, 0));
		CHECK_FALSE(Blocked(maps, 3, 0));
	}

	TEST_CASE("A map with larger cells blocks several cells; one with smaller cells warns once")
	{
		Scene scene("");
		Ref<Tileset> tiles = Tiles();
		Entity ground = Map(scene, tiles, std::vector<std::string>(4, "...."));
		Entity coarse = Map(scene, tiles, { "#." });
		coarse.GetComponent<TransformComponent>().SetScale(Vector3f(2.0f, 2.0f, 1.0f));

		WarningCapture warnings(Logger::GetClientLogger());
		std::vector<Entity> maps = { ground, coarse };
		for (int row = 0; row < 2; ++row)
			for (int column = 0; column < 4; ++column)
				CHECK(Blocked(maps, column, row) == (column < 2));
		CHECK(warnings.Text().find("smaller cells") == std::string::npos);

		Entity fine = Map(scene, tiles, { "#." });
		fine.GetComponent<TransformComponent>().SetScale(Vector3f(0.5f, 0.5f, 1.0f));
		fine.GetComponent<TransformComponent>().SetPosition(Vector3f(0.25f, -0.25f, 0.0f));
		maps = { ground, fine };
		CHECK(Blocked(maps, 0, 0));
		// Off the cell centre, the small wall is missed
		fine.GetComponent<TransformComponent>().SetPosition(Vector3f(0.75f, -0.25f, 0.0f));
		CHECK_FALSE(Blocked(maps, 0, 0));

		const std::string text = warnings.Text();
		const size_t first = text.find("smaller cells");
		CHECK(first != std::string::npos);
		CHECK(text.find("smaller cells", first + 1) == std::string::npos);
	}

	TEST_CASE("A rotated map blocks the cells under its walls")
	{
		Scene scene("");
		Ref<Tileset> tiles = Tiles();
		Entity ground = Map(scene, tiles, std::vector<std::string>(5, "....."));
		// A quarter turn anticlockwise takes its row down the world's y
		Entity rotated = Map(scene, tiles, { "#.#" }, Vector3f(2.0f, -4.0f, 0.0f));
		rotated.GetComponent<TransformComponent>().SetRotation(Quaternion(Vector3f(0.0f, 0.0f, 0.5f * s_Pi)));

		const std::vector<Entity> maps = { ground, rotated };
		CHECK(Blocked(maps, 2, 3));
		CHECK_FALSE(Blocked(maps, 2, 2));
		CHECK(Blocked(maps, 2, 1));
		CHECK_FALSE(Blocked(maps, 1, 3));
		CHECK_FALSE(Blocked(maps, 3, 3));
	}

	TEST_CASE("An isometric first map is blocked by an orthogonal map's walls")
	{
		Scene scene("");
		Ref<Tileset> tiles = Tiles();
		Entity iso = Map(scene, tiles, std::vector<std::string>(6, "......"), Vector3f(), Orientation::isometric, 16);
		// One wall centred on the iso cell (2, 2)
		const Vector2f centre = Centre(iso, 2, 2);
		Entity wall = Map(scene, tiles, { "#" }, Vector3f(centre.x - 0.25f, centre.y + 0.25f, 0.0f));
		wall.GetComponent<TransformComponent>().SetScale(Vector3f(0.5f, 0.5f, 1.0f));

		const std::vector<Entity> maps = { iso, wall };
		CHECK(Blocked(maps, 2, 2));
		CHECK_FALSE(Blocked(maps, 2, 3));
		CHECK_FALSE(Blocked(maps, 3, 2));

		const std::vector<Vector2f> path = Pathfinding::FindPath(Centre(iso, 0, 0), Centre(iso, 5, 5), maps);
		REQUIRE_FALSE(path.empty());
		CHECK_FALSE(Passes(path, centre));
		CHECK(Passes(Pathfinding::FindPath(Centre(iso, 0, 0), Centre(iso, 5, 5), iso), centre));
	}

	TEST_CASE("Hex chunks join, with the grid starting on an even column")
	{
		Scene scene("");
		Ref<Tileset> tiles = Tiles();
		Entity first = Map(scene, tiles, std::vector<std::string>(4, "...."), Vector3f(), Orientation::hexagonal, 28);
		// Five columns to the left, an odd number, so half a hex down to line up; its last column is walls
		const float hexHeight = 28.0f / 32.0f;
		Entity left = Map(scene, tiles, std::vector<std::string>(4, "....#"), Vector3f(-3.75f, -0.5f * hexHeight, 0.0f), Orientation::hexagonal, 28);
		const std::vector<Entity> maps = { first, left };

		Ref<const Pathfinding::CombinedGrid> combined = Pathfinding::GetCombinedGrid(maps);
		REQUIRE(combined);
		CHECK(combined->grid.topology == Astar::Topology::Hex);
		CHECK((combined->origin.x & 1) == 0);
		for (int row = 0; row < 4; ++row)
			CHECK(Blocked(maps, -1, row));
		CHECK_FALSE(Blocked(maps, -2, 1));
		CHECK_FALSE(Blocked(maps, 0, 1));

		CHECK(Pathfinding::FindPath(Centre(left, 0, 1), Centre(first, 3, 1), maps).empty());
		TilemapComponent& tilemap = left.GetComponent<TilemapComponent>();
		tilemap.tiles[1][4] = 1;
		tilemap.TilesChanged();
		const std::vector<Vector2f> path = Pathfinding::FindPath(Centre(left, 0, 1), Centre(first, 3, 1), maps);
		REQUIRE_FALSE(path.empty());
		CHECK(Passes(path, Centre(first, -1, 1)));
	}

	TEST_CASE("The combined grid is kept until a map's tiles change or it moves")
	{
		Scene scene("");
		Ref<Tileset> tiles = Tiles();
		Entity ground = Map(scene, tiles, std::vector<std::string>(3, "...."));
		Entity decoration = Map(scene, tiles, std::vector<std::string>(3, "    "));
		const std::vector<Entity> maps = { ground, decoration };

		Ref<const Pathfinding::CombinedGrid> grid = Pathfinding::GetCombinedGrid(maps);
		CHECK(Pathfinding::GetCombinedGrid(maps) == grid);
		CHECK_FALSE(Blocked(maps, 1, 1));

		TilemapComponent& tilemap = decoration.GetComponent<TilemapComponent>();
		tilemap.tiles[1][1] = 2;
		tilemap.TilesChanged();
		CHECK(Pathfinding::GetCombinedGrid(maps) != grid);
		CHECK(Blocked(maps, 1, 1));

		grid = Pathfinding::GetCombinedGrid(maps);
		decoration.GetComponent<TransformComponent>().SetPosition(Vector3f(1.0f, 0.0f, 0.0f));
		CHECK(Pathfinding::GetCombinedGrid(maps) != grid);
		CHECK_FALSE(Blocked(maps, 1, 1));
		CHECK(Blocked(maps, 2, 1));

		// Moving it back gives the same grid as before, rebuilt
		grid = Pathfinding::GetCombinedGrid(maps);
		decoration.GetComponent<TransformComponent>().SetPosition(Vector3f());
		CHECK(Pathfinding::GetCombinedGrid(maps) != grid);
		CHECK(Blocked(maps, 1, 1));

		// Other lists don't evict it until there are more than a few
		grid = Pathfinding::GetCombinedGrid(maps);
		CHECK(Pathfinding::GetCombinedGrid({ decoration, ground }) != grid);
		CHECK(Pathfinding::GetCombinedGrid(maps) == grid);

		Pathfinding::ClearCache(&scene);
		CHECK(Pathfinding::GetCombinedGrid(maps) != grid);
	}

	TEST_CASE("A hidden map still blocks; a trigger map doesn't")
	{
		Scene scene("");
		Ref<Tileset> tiles = Tiles();
		Entity ground = Map(scene, tiles, std::vector<std::string>(3, "..."));
		Entity hidden = Map(scene, tiles, { "   ", " # ", "   " });
		hidden.GetComponent<TilemapComponent>().visible = false;
		Entity trigger = Map(scene, tiles, { "#  ", "   ", "   " });
		trigger.GetComponent<TilemapComponent>().isTrigger = true;

		const std::vector<Entity> maps = { ground, hidden, trigger };
		CHECK(Blocked(maps, 1, 1));
		CHECK_FALSE(Blocked(maps, 0, 0));
	}

	TEST_CASE("One map gives the same path whether passed alone, in a list or twice")
	{
		Scene scene("");
		Ref<Tileset> tiles = Tiles();
		Entity ground = Map(scene, tiles, {
			"..#....",
			"..#.##.",
			"..#..#.",
			"......." });

		const Vector2f start = Centre(ground, 0, 0);
		const Vector2f goal = Centre(ground, 6, 0);
		for (bool diagonal : { true, false })
		{
			const std::vector<Vector2f> alone = Pathfinding::FindPath(start, goal, ground, diagonal);
			REQUIRE_FALSE(alone.empty());
			CHECK(SamePath(alone, Pathfinding::FindPath(start, goal, std::vector<Entity>{ ground }, diagonal)));
			CHECK(SamePath(alone, Pathfinding::FindPath(start, goal, { ground, ground }, diagonal)));
		}
	}

	TEST_CASE("A start or goal on no map, or blocked, gives no path")
	{
		Scene scene("");
		Ref<Tileset> tiles = Tiles();
		Entity left = Map(scene, tiles, { "...", ".#." });
		Entity right = Map(scene, tiles, { "...", "...", "..." }, Vector3f(3.0f, 0.0f, 0.0f));
		const std::vector<Entity> maps = { left, right };

		CHECK_FALSE(Pathfinding::FindPath(Centre(left, 0, 0), Centre(right, 2, 1), maps).empty());
		// Inside the grid but on no map, then off the grid, then a wall
		CHECK(Pathfinding::FindPath(Centre(left, 0, 0), Vector2f(1.5f, -2.5f), maps).empty());
		CHECK(Pathfinding::FindPath(Centre(left, 0, 0), Vector2f(20.0f, 20.0f), maps).empty());
		CHECK(Pathfinding::FindPath(Vector2f(-20.0f, 0.0f), Centre(right, 2, 1), maps).empty());
		CHECK(Pathfinding::FindPath(Centre(left, 1, 1), Centre(right, 2, 1), maps).empty());
	}

	TEST_CASE("A staggered map after the first warns once and is left out; a staggered first map is an error")
	{
		Scene scene("");
		Ref<Tileset> tiles = Tiles();
		Entity ground = Map(scene, tiles, { "...", "..." });
		Entity staggered = Map(scene, tiles, { "###", "###" }, Vector3f(), Orientation::staggered);

		WarningCapture warnings(Logger::GetClientLogger());
		for (int i = 0; i < 3; ++i)
			CHECK_FALSE(Pathfinding::FindPath(Centre(ground, 0, 0), Centre(ground, 2, 1), { ground, staggered }).empty());
		std::string text = warnings.Text();
		const size_t first = text.find("left out");
		CHECK(first != std::string::npos);
		CHECK(text.find("left out", first + 1) == std::string::npos);

		CHECK(Pathfinding::FindPath(Centre(ground, 0, 0), Centre(ground, 2, 1), { staggered, ground }).empty());
		CHECK(warnings.Text().find("staggered tilemaps are not supported") != std::string::npos);
	}
}
