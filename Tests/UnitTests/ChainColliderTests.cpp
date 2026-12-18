#include "vendor/doctest.h"
#include "TestHelpers.h"

#include "Asset/Texture.h"
#include "Asset/Tileset.h"
#include "Core/core.h"
#include "Physics/PhysicsEngine2D.h"
#include "Physics/PhysicsHandle.h"
#include "Platform/Null/NullTexture.h"
#include "Renderer/SubTexture2D.h"
#include "Scene/Components.h"
#include "Scene/Components/BoxCollider2DComponent.h"
#include "Scene/Components/EdgeCollider2DComponent.h"
#include "Scene/Components/RigidBody2DComponent.h"
#include "Scene/Components/TilemapComponent.h"
#include "Scene/Components/TransformComponent.h"
#include "Scene/Entity.h"
#include "Scene/Scene.h"
#include "Scene/Systems/PhysicsSystem.h"
#include "math/Vector2f.h"
#include "math/Vector3f.h"

#include "box2d/box2d.h"

#include <cstdint>
#include <string>
#include <utility>
#include <vector>

namespace ChainColliderTests
{
	PhysicsEngine2D& World(Scene& scene) { return *scene.GetSystem<PhysicsSystem>().GetEngine(); }

	void Step(Scene& scene, int steps)
	{
		for (int i = 0; i < steps; ++i)
			scene.OnFixedUpdate();
	}

	Entity Crate(Scene& scene, const std::string& name, Vector3f position)
	{
		Entity entity = scene.CreateEntity(name);
		entity.AddComponent<TransformComponent>().SetPosition(position);
		entity.AddComponent<RigidBody2DComponent>().type = RigidBody2DComponent::BodyType::DYNAMIC;
		entity.AddComponent<BoxCollider2DComponent>();
		return entity;
	}

	Entity Edge(Scene& scene, std::vector<Vector2f> points, bool loop, Vector3f scale = Vector3f(1.0f, 1.0f, 1.0f))
	{
		Entity entity = scene.CreateEntity("Edge");
		entity.AddComponent<TransformComponent>().SetScale(scale);
		EdgeCollider2DComponent& edgeComp = entity.AddComponent<EdgeCollider2DComponent>();
		edgeComp.points = std::move(points);
		edgeComp.loop = loop;
		return entity;
	}

	float Height(Entity entity) { return entity.GetComponent<TransformComponent>().GetPosition().y; }

	// Tile 1 is empty and tile 2 is a solid Rect, or a one-way one
	Ref<Tileset> TwoTiles(bool oneWay = false)
	{
		Ref<Tileset> tileset = CreateRef<Tileset>();
		tileset->SetSubTexture(CreateRef<SubTexture2D>(CreateRef<NullTexture2D>(32, 16, Texture::Format::RGBA), 16, 16));
		Tile& tile = tileset->GetTile(1, 0);
		tile.SetCollisionShape(Tile::CollisionShape::Rect);
		tile.SetOneWay(oneWay);
		tileset->SetHasCollision(true);
		return tileset;
	}

	Entity Tilemap(Scene& scene, Ref<Tileset> tileset, std::vector<std::vector<uint32_t>> tiles)
	{
		Entity entity = scene.CreateEntity("Tilemap");
		entity.AddComponent<TransformComponent>();
		TilemapComponent& tilemapComp = entity.AddComponent<TilemapComponent>();
		tilemapComp.tileset = tileset;
		tilemapComp.tilesHigh = static_cast<uint32_t>(tiles.size());
		tilemapComp.tilesWide = static_cast<uint32_t>(tiles.front().size());
		tilemapComp.tiles = std::move(tiles);
		return entity;
	}

	// The vertex count of each chain on the tilemap's body, and -1 for each other shape
	std::vector<int> Shapes(Scene& scene, Entity tilemap)
	{
		std::vector<int> shapes;
		b2Body* body = World(scene).GetBody(tilemap.GetComponent<TilemapComponent>().runtimeBody);
		REQUIRE(body);
		for (b2Fixture* fixture = body->GetFixtureList(); fixture; fixture = fixture->GetNext())
		{
			if (fixture->GetType() == b2Shape::e_chain)
				shapes.push_back(static_cast<const b2ChainShape*>(fixture->GetShape())->m_count);
			else
				shapes.push_back(-1);
		}
		return shapes;
	}
}

using namespace ChainColliderTests;

TEST_CASE("An edge line is solid from its left walking first to last point, and a mirrored one keeps that side in its own space")
{
	Scene scene("");
	Edge(scene, { Vector2f(-5.0f, 0.0f), Vector2f(5.0f, 0.0f) }, false);
	Entity above = Crate(scene, "Above", Vector3f(0.0f, 2.0f, 0.0f));
	Entity below = Crate(scene, "Below", Vector3f(3.0f, -2.0f, 0.0f));
	Edge(scene, { Vector2f(-25.0f, 0.0f), Vector2f(-15.0f, 0.0f) }, false, Vector3f(-1.0f, 1.0f, 1.0f));
	Entity mirrored = Crate(scene, "Mirrored", Vector3f(20.0f, 2.0f, 0.0f));
	// Flipped upside down, so solid from below
	Edge(scene, { Vector2f(35.0f, 0.0f), Vector2f(45.0f, 0.0f) }, false, Vector3f(1.0f, -1.0f, 1.0f));
	Entity flipped = Crate(scene, "Flipped", Vector3f(40.0f, 2.0f, 0.0f));
	scene.OnRuntimeStart(false);

	World(scene).SetLinearVelocity(below.GetComponent<RigidBody2DComponent>().runtimeBody, Vector2f(0.0f, 10.0f));
	Step(scene, 300);
	CHECK(Height(above) == doctest::Approx(0.5f).epsilon(0.05));
	// Rises through the back of the line and lands on top
	CHECK(Height(below) == doctest::Approx(0.5f).epsilon(0.05));
	CHECK(Height(mirrored) == doctest::Approx(0.5f).epsilon(0.05));
	CHECK(Height(flipped) < -5.0f);
	scene.OnRuntimeStop();
}

TEST_CASE("An anticlockwise edge loop keeps a body inside it, and an edge with too few points has none")
{
	Scene scene("");
	Edge(scene, { Vector2f(-2.0f, -2.0f), Vector2f(2.0f, -2.0f), Vector2f(2.0f, 2.0f), Vector2f(-2.0f, 2.0f) }, true);
	Entity inside = Crate(scene, "Inside", Vector3f(0.0f, 0.0f, 0.0f));
	// The last point is the first again, so the loop has only two
	Entity tooFew = Edge(scene, { Vector2f(0.0f, 0.0f), Vector2f(1.0f, 0.0f), Vector2f(0.0f, 0.0f) }, true);

	WarningCapture warnings;
	scene.OnRuntimeStart(false);
	Step(scene, 120);
	CHECK(Height(inside) == doctest::Approx(-1.5f).epsilon(0.05));
	CHECK(warnings.Text().find("needs at least 3 points") != std::string::npos);
	CHECK(World(scene).GetBody(tooFew.GetComponent<EdgeCollider2DComponent>().runtimeBody)->GetFixtureList() == nullptr);
	scene.OnRuntimeStop();
}

TEST_CASE("Solid tiles become one outline per shape, with holes and one-way tops kept apart")
{
	Scene scene("");
	SUBCASE("A block of tiles is one four-cornered loop")
	{
		Entity tilemap = Tilemap(scene, TwoTiles(), { { 2, 2, 2 }, { 2, 2, 2 } });
		scene.OnRuntimeStart(false);
		// A loop repeats its first point
		CHECK(Shapes(scene, tilemap) == std::vector<int>{ 5 });
	}
	SUBCASE("A ring is an outline and a hole")
	{
		Entity tilemap = Tilemap(scene, TwoTiles(), { { 2, 2, 2 }, { 2, 1, 2 }, { 2, 2, 2 } });
		scene.OnRuntimeStart(false);
		CHECK(Shapes(scene, tilemap) == std::vector<int>{ 5, 5 });
	}
	SUBCASE("A one-way row is one open chain along its top, with a ghost point at each end")
	{
		Entity tilemap = Tilemap(scene, TwoTiles(true), { { 2, 2, 2 }, { 1, 2, 1 } });
		scene.OnRuntimeStart(false);
		CHECK(Shapes(scene, tilemap) == std::vector<int>{ 2, 2 });
	}
	SUBCASE("A trigger tilemap keeps one box per tile")
	{
		Entity tilemap = Tilemap(scene, TwoTiles(), { { 2, 2, 2 } });
		tilemap.GetComponent<TilemapComponent>().isTrigger = true;
		scene.OnRuntimeStart(false);
		CHECK(Shapes(scene, tilemap) == std::vector<int>{ -1, -1, -1 });
	}
	SUBCASE("A staggered tilemap warns and has no collision")
	{
		Entity tilemap = Tilemap(scene, TwoTiles(), { { 2, 2, 2 } });
		tilemap.GetComponent<TilemapComponent>().orientation = TilemapComponent::Orientation::staggered;
		WarningCapture warnings;
		scene.OnRuntimeStart(false);
		CHECK(Shapes(scene, tilemap).empty());
		CHECK(warnings.Text().find("staggered") != std::string::npos);
	}
	scene.OnRuntimeStop();
}

TEST_CASE("A body rests on the drawn top of a tile row on a non-square tilemap")
{
	// The crate is 1 x 1, so its centre rests half a unit above the row's top
	for (const std::pair<uint32_t, bool>& map : { std::pair<uint32_t, bool>{ 8, false }, { 32, false }, { 8, true }, { 32, true } })
	{
		const uint32_t tileHeight = map.first;
		const bool oneWay = map.second;
		CAPTURE(tileHeight);
		CAPTURE(oneWay);
		Scene scene("");
		Entity tilemap = Tilemap(scene, TwoTiles(oneWay), { { 1, 1, 1, 1, 1 }, { 2, 2, 2, 2, 2 } });
		TilemapComponent& tilemapComp = tilemap.GetComponent<TilemapComponent>();
		tilemapComp.tileWidth = 16;
		tilemapComp.tileHeight = tileHeight;
		const float rowTop = -(float)tileHeight / 16.0f;
		Entity crate = Crate(scene, "Crate", Vector3f(2.5f, rowTop + 2.0f, 0.0f));
		scene.OnRuntimeStart(false);
		Step(scene, 300);
		CHECK(Height(crate) == doctest::Approx(rowTop + 0.5f).epsilon(0.02));
		scene.OnRuntimeStop();
	}
}

TEST_CASE("Changed tiles rebuild the tilemap's collision before the next step")
{
	Scene scene("");
	Entity tilemap = Tilemap(scene, TwoTiles(), { { 2, 1, 2 } });
	scene.OnRuntimeStart(false);
	CHECK(Shapes(scene, tilemap) == std::vector<int>{ 5, 5 });

	TilemapComponent& tilemapComp = tilemap.GetComponent<TilemapComponent>();
	tilemapComp.tiles[0][1] = 2;
	tilemapComp.TilesChanged();
	CHECK(tilemapComp.collisionChanged);
	Step(scene, 1);
	CHECK_FALSE(tilemapComp.collisionChanged);
	CHECK(Shapes(scene, tilemap) == std::vector<int>{ 5 });
	scene.OnRuntimeStop();
}

TEST_CASE("A one-way tile is saved in the tileset")
{
	Ref<Tileset> tileset = TwoTiles(true);
	CHECK(tileset->SaveToText().find(R"(Shape="1" OneWay="true")") != std::string::npos);
	tileset->GetTile(1, 0).SetOneWay(false);
	CHECK(tileset->SaveToText().find("OneWay") == std::string::npos);
}
