#include "vendor/doctest.h"

#include "Asset/Texture.h"
#include "Asset/Tileset.h"
#include "Core/core.h"
#include "Physics/PhysicsEngine2D.h"
#include "Platform/Null/NullTexture.h"
#include "Renderer/SubTexture2D.h"
#include "Scene/Components.h"
#include "Scene/Components/BoxCollider2DComponent.h"
#include "Scene/Components/CapsuleCollider2DComponent.h"
#include "Scene/Components/RigidBody2DComponent.h"
#include "Scene/Components/TilemapComponent.h"
#include "Scene/Components/TransformComponent.h"
#include "Scene/Entity.h"
#include "Scene/Scene.h"
#include "Scene/Systems/PhysicsSystem.h"
#include "math/Quaternion.h"
#include "math/Vector2f.h"
#include "math/Vector3f.h"

#include "box2d/box2d.h"

#include <cstdint>
#include <string>
#include <utility>
#include <vector>

namespace GroundedTests
{
	constexpr float s_Pi = 3.14159265f;

	void Step(Scene& scene, int steps)
	{
		for (int i = 0; i < steps; ++i)
			scene.OnFixedUpdate();
	}

	Entity Crate(Scene& scene, Vector3f position)
	{
		Entity entity = scene.CreateEntity("Crate");
		entity.AddComponent<TransformComponent>().SetPosition(position);
		RigidBody2DComponent& rigidBodyComp = entity.AddComponent<RigidBody2DComponent>();
		rigidBodyComp.type = RigidBody2DComponent::BodyType::DYNAMIC;
		rigidBodyComp.fixedRotation = true;
		entity.AddComponent<BoxCollider2DComponent>();
		return entity;
	}

	// A static box, turned by angle radians
	Entity Block(Scene& scene, Vector3f position, Vector3f scale, float angle = 0.0f)
	{
		Entity entity = scene.CreateEntity("Block");
		TransformComponent& transformComp = entity.AddComponent<TransformComponent>();
		transformComp.SetPosition(position);
		transformComp.SetScale(scale);
		transformComp.SetRotation(Quaternion(Vector3f(0.0f, 0.0f, angle)));
		entity.AddComponent<BoxCollider2DComponent>();
		return entity;
	}

	// One row of one-way tiles, whose tops are at the entity's height
	Entity OneWayRow(Scene& scene, Vector3f position, uint32_t tiles)
	{
		Ref<Tileset> tileset = CreateRef<Tileset>();
		tileset->SetSubTexture(CreateRef<SubTexture2D>(CreateRef<NullTexture2D>(32, 16, Texture::Format::RGBA), 16, 16));
		Tile& tile = tileset->GetTile(1, 0);
		tile.SetCollisionShape(Tile::CollisionShape::Rect);
		tile.SetOneWay(true);
		tileset->SetHasCollision(true);

		Entity entity = scene.CreateEntity("Platform");
		entity.AddComponent<TransformComponent>().SetPosition(position);
		TilemapComponent& tilemapComp = entity.AddComponent<TilemapComponent>();
		tilemapComp.tileset = tileset;
		tilemapComp.tilesHigh = 1;
		tilemapComp.tilesWide = tiles;
		tilemapComp.tiles = { std::vector<uint32_t>(tiles, 2) };
		return entity;
	}

	bool Grounded(Scene& scene, Entity entity, float maxSlope = RigidBody2DComponent::s_DefaultMaxSlope)
	{
		return entity.GetComponent<RigidBody2DComponent>().IsGrounded(scene, maxSlope);
	}

	// Whether Box2D has the body touching anything, whether or not the contact collides
	bool Touching(Scene& scene, Entity entity)
	{
		b2Body* body = scene.GetSystem<PhysicsSystem>().GetEngine()->GetBody(entity.GetComponent<RigidBody2DComponent>().runtimeBody);
		for (b2ContactEdge* edge = body ? body->GetContactList() : nullptr; edge; edge = edge->next)
		{
			if (edge->contact->IsTouching())
				return true;
		}
		return false;
	}

	float Height(Entity entity) { return entity.GetComponent<TransformComponent>().GetPosition().y; }

	TEST_CASE("A body is grounded on flat ground, and not before the world exists, in the air or without gravity")
	{
		Scene scene("");
		Block(scene, Vector3f(0.0f, -0.5f, 0.0f), Vector3f(20.0f, 1.0f, 1.0f));
		Entity crate = Crate(scene, Vector3f(0.0f, 2.0f, 0.0f));
		CHECK_FALSE(Grounded(scene, crate));

		scene.OnRuntimeStart(false);
		Step(scene, 1);
		CHECK_FALSE(Grounded(scene, crate));
		Step(scene, 60);
		CHECK(Height(crate) == doctest::Approx(0.5f).epsilon(0.05));
		CHECK(Grounded(scene, crate));

		scene.SetGravity(Vector2f(0.0f, 0.0f));
		CHECK_FALSE(Grounded(scene, crate));
		scene.OnRuntimeStop();
	}

	TEST_CASE("A body on a slope is grounded only while the slope is within the angle")
	{
		Scene scene("");
		Block(scene, Vector3f(-20.0f, 0.0f, 0.0f), Vector3f(40.0f, 1.0f, 1.0f), 30.0f * s_Pi / 180.0f);
		Block(scene, Vector3f(20.0f, 0.0f, 0.0f), Vector3f(40.0f, 1.0f, 1.0f), 60.0f * s_Pi / 180.0f);
		Entity gentle = Crate(scene, Vector3f(-20.0f, 2.0f, 0.0f));
		Entity steep = Crate(scene, Vector3f(20.0f, 3.0f, 0.0f));
		scene.OnRuntimeStart(false);
		Step(scene, 40);

		REQUIRE(Touching(scene, gentle));
		CHECK(Grounded(scene, gentle));
		CHECK_FALSE(Grounded(scene, gentle, 20.0f * s_Pi / 180.0f));

		REQUIRE(Touching(scene, steep));
		CHECK_FALSE(Grounded(scene, steep));
		CHECK(Grounded(scene, steep, 70.0f * s_Pi / 180.0f));
		scene.OnRuntimeStop();
	}

	TEST_CASE("A body against a wall isn't grounded, unless gravity pulls it into the wall")
	{
		Scene scene("");
		Block(scene, Vector3f(1.5f, 0.0f, 0.0f), Vector3f(1.0f, 40.0f, 1.0f));
		Entity crate = Crate(scene, Vector3f(0.0f, 0.0f, 0.0f));
		scene.OnRuntimeStart(false);

		// Pushed into the wall while it falls
		for (int i = 0; i < 10; ++i)
		{
			crate.GetComponent<RigidBody2DComponent>().SetLinearVelocity(scene, Vector2f(5.0f, 0.0f));
			Step(scene, 1);
		}
		REQUIRE(Touching(scene, crate));
		CHECK_FALSE(Grounded(scene, crate));

		scene.SetGravity(Vector2f(9.8f, 0.0f));
		Step(scene, 10);
		REQUIRE(Touching(scene, crate));
		CHECK(Grounded(scene, crate));
		scene.OnRuntimeStop();
	}

	TEST_CASE("A body resting on a one-way tile is grounded, and one passing up through it is not")
	{
		Scene scene("");
		OneWayRow(scene, Vector3f(-2.0f, 0.0f, 0.0f), 4);
		Entity crate = Crate(scene, Vector3f(0.0f, -3.0f, 0.0f));
		scene.OnRuntimeStart(false);

		crate.GetComponent<RigidBody2DComponent>().SetLinearVelocity(scene, Vector2f(0.0f, 12.0f));
		int touchingSteps = 0;
		bool groundedPassingUp = false;
		while (Height(crate) < 0.4f && touchingSteps < 200)
		{
			Step(scene, 1);
			if (Touching(scene, crate))
			{
				++touchingSteps;
				groundedPassingUp |= Grounded(scene, crate);
			}
		}
		CHECK(touchingSteps > 0);
		CHECK_FALSE(groundedPassingUp);

		Step(scene, 300);
		CHECK(Height(crate) == doctest::Approx(0.5f).epsilon(0.05));
		CHECK(Grounded(scene, crate));
		scene.OnRuntimeStop();
	}

	TEST_CASE("A capsule on a tilemap stays grounded when touching and leaving a wall of the same outline")
	{
		Ref<Tileset> tileset = CreateRef<Tileset>();
		tileset->SetSubTexture(CreateRef<SubTexture2D>(CreateRef<NullTexture2D>(32, 16, Texture::Format::RGBA), 16, 16));
		tileset->GetTile(1, 0).SetCollisionShape(Tile::CollisionShape::Rect);
		tileset->SetHasCollision(true);

		Scene scene("");
		Entity map = scene.CreateEntity("FloorAndWall");
		map.AddComponent<TransformComponent>().SetPosition(Vector3f(0.0f, 0.0f, 0.0f));
		TilemapComponent& tilemapComp = map.AddComponent<TilemapComponent>();
		tilemapComp.tileset = tileset;
		tilemapComp.tilesWide = 6;
		tilemapComp.tilesHigh = 4;
		// L-shaped connected region so the floor and wall share one b2ChainShape fixture
		tilemapComp.tiles = {
			{ 0, 0, 0, 0, 0, 2 },
			{ 0, 0, 0, 0, 0, 2 },
			{ 0, 0, 0, 0, 0, 2 },
			{ 2, 2, 2, 2, 2, 2 },
		};

		Entity player = scene.CreateEntity("Player");
		player.AddComponent<TransformComponent>().SetPosition(Vector3f(2.5f, -1.5f, 0.0f));
		RigidBody2DComponent& rigidBody = player.AddComponent<RigidBody2DComponent>();
		rigidBody.type = RigidBody2DComponent::BodyType::DYNAMIC;
		rigidBody.fixedRotation = true;
		CapsuleCollider2DComponent& capsule = player.AddComponent<CapsuleCollider2DComponent>();
		capsule.direction = CapsuleCollider2DComponent::Direction::Vertical;
		capsule.radius = 0.5f;
		capsule.height = 2.0f;

		scene.OnRuntimeStart(false);
		Step(scene, 60);
		REQUIRE(Grounded(scene, player));

		// Slide right into the wall so the capsule touches both the floor and wall edges of the chain
		for (int i = 0; i < 80; ++i)
		{
			rigidBody.SetLinearVelocity(scene, Vector2f(5.0f, rigidBody.GetLinearVelocity(scene).y));
			Step(scene, 1);
			CHECK(Grounded(scene, player));
		}

		// Slide back left so the wall contact ends while the floor contact remains active
		for (int i = 0; i < 80; ++i)
		{
			rigidBody.SetLinearVelocity(scene, Vector2f(-5.0f, rigidBody.GetLinearVelocity(scene).y));
			Step(scene, 1);
			CHECK(Grounded(scene, player));
		}

		rigidBody.SetLinearVelocity(scene, Vector2f(0.0f, rigidBody.GetLinearVelocity(scene).y));
		Step(scene, 20);
		CHECK(Grounded(scene, player));
		scene.OnRuntimeStop();
	}
}
