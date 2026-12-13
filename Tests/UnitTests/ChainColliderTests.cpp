#include "vendor/doctest.h"
#include "TestHelpers.h"

#include "Physics/PhysicsEngine2D.h"
#include "Physics/PhysicsHandle.h"
#include "Scene/Components.h"
#include "Scene/Components/BoxCollider2DComponent.h"
#include "Scene/Components/EdgeCollider2DComponent.h"
#include "Scene/Components/RigidBody2DComponent.h"
#include "Scene/Components/TransformComponent.h"
#include "Scene/Entity.h"
#include "Scene/Scene.h"
#include "Scene/Systems/PhysicsSystem.h"
#include "math/Vector2f.h"
#include "math/Vector3f.h"

#include "box2d/box2d.h"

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
