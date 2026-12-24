#include "vendor/doctest.h"

#include "Core/UUID.h"
#include "Physics/PhysicsEngine2D.h"
#include "Reflection/Reflection.h"
#include "Scene/Components.h"
#include "Scene/Components/BoxCollider2DComponent.h"
#include "Scene/Components/RigidBody2DComponent.h"
#include "Scene/Components/Rope2DComponent.h"
#include "Scene/Components/TransformComponent.h"
#include "Scene/Entity.h"
#include "Scene/EntityReference.h"
#include "Scene/Scene.h"
#include "Scene/Systems/PhysicsSystem.h"
#include "math/Vector2f.h"
#include "math/Vector3f.h"

#include <cmath>
#include <optional>
#include <string>
#include <vector>

namespace RopeTests
{
	PhysicsEngine2D& RopeWorld(Scene& scene) { return *scene.GetSystem<PhysicsSystem>().GetEngine(); }

	void StepRope(Scene& scene, int steps)
	{
		for (int i = 0; i < steps; ++i)
			scene.OnFixedUpdate();
	}

	Entity RopeBox(Scene& scene, const std::string& name, Vector3f position, RigidBody2DComponent::BodyType type, float halfSize = 0.5f)
	{
		Entity entity = scene.CreateEntity(name);
		entity.AddComponent<TransformComponent>().SetPosition(position);
		entity.AddComponent<RigidBody2DComponent>().type = type;
		entity.AddComponent<BoxCollider2DComponent>().size = Vector2f(halfSize, halfSize);
		return entity;
	}

	Rope2DComponent& Tie(Entity from, Entity to, float length, int segments)
	{
		Rope2DComponent& ropeComp = from.AddComponent<Rope2DComponent>();
		if (to)
			ropeComp.connectedEntity = EntityReference{ to.GetID() };
		ropeComp.length = length;
		ropeComp.segments = segments;
		return ropeComp;
	}

	Vector2f Position(Entity entity)
	{
		const Vector3f& position = entity.GetComponent<TransformComponent>().GetPosition();
		return Vector2f(position.x, position.y);
	}

	float PieceLength(const std::vector<Vector2f>& piece)
	{
		float length = 0.0f;
		for (size_t i = 1; i < piece.size(); ++i)
			length += (piece[i] - piece[i - 1]).Magnitude();
		return length;
	}
}

using namespace RopeTests;

TEST_CASE("A rope hangs a weight from a ceiling at its length, made of bodies that aren't entities")
{
	Scene scene("");
	Entity ceiling = RopeBox(scene, "Ceiling", Vector3f(0.0f, 10.0f, 0.0f), RigidBody2DComponent::BodyType::STATIC);
	// Starts off to the side, so it swings down
	Entity weight = RopeBox(scene, "Weight", Vector3f(3.0f, 10.0f, 0.0f), RigidBody2DComponent::BodyType::DYNAMIC);
	Rope2DComponent& ropeComp = Tie(ceiling, weight, 4.0f, 20);
	const size_t entities = scene.GetRegistry().view<TransformComponent>().size();
	scene.OnRuntimeStart(false);

	CHECK(RopeWorld(scene).GetRopeCount() == 1);
	CHECK(RopeWorld(scene).GetBodyCount() == 1 + 2 + 20);
	CHECK(scene.GetRegistry().view<TransformComponent>().size() == entities);

	// Still swinging, but held at the rope's length below the ceiling
	StepRope(scene, 1200);
	const Vector2f hanging = Position(weight);
	CHECK(hanging.y < 7.0f);
	CHECK((hanging - Vector2f(0.0f, 10.0f)).Magnitude() == doctest::Approx(4.0f).epsilon(0.03));

	const std::vector<std::vector<Vector2f>> pieces = ropeComp.GetPoints(scene);
	REQUIRE(pieces.size() == 1);
	REQUIRE(pieces[0].size() == 21);
	CHECK((pieces[0].front() - Vector2f(0.0f, 10.0f)).Magnitude() < 0.05f);
	CHECK((pieces[0].back() - hanging).Magnitude() < 0.05f);
	scene.OnRuntimeStop();
}

TEST_CASE("A rope between two posts holds a box dropped on it, and stays within its length under a heavy weight")
{
	Scene scene("");
	Entity left = RopeBox(scene, "Left", Vector3f(-4.0f, 0.0f, 0.0f), RigidBody2DComponent::BodyType::STATIC);
	Entity right = RopeBox(scene, "Right", Vector3f(4.0f, 0.0f, 0.0f), RigidBody2DComponent::BodyType::STATIC);
	Rope2DComponent& ropeComp = Tie(left, right, 10.0f, 30);
	ropeComp.width = 0.2f;
	Entity box = RopeBox(scene, "Box", Vector3f(0.0f, 3.0f, 0.0f), RigidBody2DComponent::BodyType::DYNAMIC, 0.4f);
	box.GetComponent<BoxCollider2DComponent>().physicsMaterial = nullptr;

	// Ten times heavier than the rope's whole length
	Entity ceiling = RopeBox(scene, "Ceiling", Vector3f(20.0f, 10.0f, 0.0f), RigidBody2DComponent::BodyType::STATIC);
	Entity heavy = RopeBox(scene, "Heavy", Vector3f(20.0f, 6.0f, 0.0f), RigidBody2DComponent::BodyType::DYNAMIC, 1.0f);
	Rope2DComponent& heavyRope = Tie(ceiling, heavy, 5.0f, 25);
	scene.OnRuntimeStart(false);

	StepRope(scene, 1200);
	// Rests on the sagging rope, between the posts and above where the rope can reach
	const Vector2f resting = Position(box);
	CHECK(std::abs(resting.x) < 1.0f);
	CHECK(resting.y < 0.0f);
	CHECK(resting.y > -3.5f);

	const std::vector<std::vector<Vector2f>> pieces = ropeComp.GetPoints(scene);
	REQUIRE(pieces.size() == 1);
	CHECK(PieceLength(pieces[0]) == doctest::Approx(10.0f).epsilon(0.03));

	const std::vector<std::vector<Vector2f>> heavyPieces = heavyRope.GetPoints(scene);
	REQUIRE(heavyPieces.size() == 1);
	CHECK(PieceLength(heavyPieces[0]) == doctest::Approx(5.0f).epsilon(0.03));
	CHECK((Position(heavy) - Vector2f(20.0f, 10.0f)).Magnitude() <= 5.0f + 1.0f + 0.05f);
	scene.OnRuntimeStop();
}

TEST_CASE("Cutting a rope leaves two ends, and the weight falls")
{
	Scene scene("");
	Entity ceiling = RopeBox(scene, "Ceiling", Vector3f(0.0f, 10.0f, 0.0f), RigidBody2DComponent::BodyType::STATIC);
	Entity weight = RopeBox(scene, "Weight", Vector3f(0.0f, 6.0f, 0.0f), RigidBody2DComponent::BodyType::DYNAMIC);
	Rope2DComponent& ropeComp = Tie(ceiling, weight, 4.0f, 10);
	scene.OnRuntimeStart(false);
	StepRope(scene, 120);

	CHECK_FALSE(ropeComp.Cut(scene, -1));
	CHECK_FALSE(ropeComp.Cut(scene, 11));
	CHECK(ropeComp.Cut(scene, 4));
	CHECK_FALSE(ropeComp.Cut(scene, 4));

	const std::vector<std::vector<Vector2f>> pieces = ropeComp.GetPoints(scene);
	REQUIRE(pieces.size() == 2);
	CHECK(pieces[0].size() == 5);
	CHECK(pieces[1].size() == 7);

	StepRope(scene, 120);
	CHECK(Position(weight).y < 0.0f);
	// The top piece still hangs from the ceiling
	CHECK((ropeComp.GetPoints(scene)[0].front() - Vector2f(0.0f, 10.0f)).Magnitude() < 0.05f);

	// Freed from both ends, it's three pieces
	CHECK(ropeComp.Cut(scene, 0));
	CHECK(ropeComp.Cut(scene, 8));
	CHECK(ropeComp.GetPoints(scene).size() == 3);
	scene.OnRuntimeStop();
}

TEST_CASE("A rope with a free end is laid towards its point and hangs loose, whatever its connected entity")
{
	Scene scene("");
	Entity ceiling = RopeBox(scene, "Ceiling", Vector3f(0.0f, 10.0f, 0.0f), RigidBody2DComponent::BodyType::STATIC);
	// Laid out to the right, towards a point in the ceiling's space
	Rope2DComponent& ropeComp = Tie(ceiling, Entity(), 4.0f, 16);
	ropeComp.connectedAnchor = Vector2f(1.0f, 0.0f);
	ropeComp.freeEnd = true;
	// Not tied to the weight, so it falls
	Entity weight = RopeBox(scene, "Weight", Vector3f(-3.0f, 6.0f, 0.0f), RigidBody2DComponent::BodyType::DYNAMIC);
	Entity hook = RopeBox(scene, "Hook", Vector3f(-3.0f, 10.0f, 0.0f), RigidBody2DComponent::BodyType::STATIC);
	Rope2DComponent& weightRope = Tie(hook, weight, 3.0f, 10);
	weightRope.connectedAnchor = Vector2f(0.0f, -1.0f);
	weightRope.freeEnd = true;
	// Its connected entity isn't in the scene, which doesn't matter to a free end
	Entity post = RopeBox(scene, "Post", Vector3f(6.0f, 10.0f, 0.0f), RigidBody2DComponent::BodyType::STATIC);
	Rope2DComponent& lostRope = post.AddComponent<Rope2DComponent>();
	lostRope.connectedEntity = EntityReference{ Uuid() };
	lostRope.freeEnd = true;
	lostRope.length = 2.0f;
	lostRope.segments = 4;
	scene.OnRuntimeStart(false);

	std::vector<std::vector<Vector2f>> pieces = ropeComp.GetPoints(scene);
	REQUIRE(pieces.size() == 1);
	REQUIRE(pieces[0].size() == 17);
	CHECK((pieces[0].back() - Vector2f(4.0f, 10.0f)).Magnitude() < 0.05f);
	// Already free there
	CHECK_FALSE(ropeComp.Cut(scene, 16));
	// With its point at the anchor, it's laid straight down
	REQUIRE(lostRope.GetPoints(scene).size() == 1);
	CHECK((lostRope.GetPoints(scene)[0].back() - Vector2f(6.0f, 8.0f)).Magnitude() < 0.05f);

	StepRope(scene, 600);
	pieces = ropeComp.GetPoints(scene);
	REQUIRE(pieces.size() == 1);
	CHECK((pieces[0].front() - Vector2f(0.0f, 10.0f)).Magnitude() < 0.05f);
	CHECK(pieces[0].back().y < 9.0f);
	CHECK((pieces[0].back() - Vector2f(0.0f, 10.0f)).Magnitude() <= 4.0f * 1.03f);
	CHECK(PieceLength(pieces[0]) == doctest::Approx(4.0f).epsilon(0.03));
	CHECK(Position(weight).y < -20.0f);
	scene.OnRuntimeStop();
}

TEST_CASE("A script ties a free rope end to its connected entity, and frees it again")
{
	Scene scene("");
	Entity ceiling = RopeBox(scene, "Ceiling", Vector3f(0.0f, 10.0f, 0.0f), RigidBody2DComponent::BodyType::STATIC);
	Entity weight = RopeBox(scene, "Weight", Vector3f(0.0f, 7.0f, 0.0f), RigidBody2DComponent::BodyType::DYNAMIC);
	Rope2DComponent& ropeComp = Tie(ceiling, Entity(), 3.0f, 12);
	ropeComp.connectedAnchor = Vector2f(0.0f, 0.5f);
	ropeComp.freeEnd = true;
	scene.OnRuntimeStart(false);
	StepRope(scene, 1);

	// Set as a script sets them, which makes the rope again
	const Reflection::PropertyPath connectedEntity = *Reflection::PropertyPath::Parse("Rope2D.ConnectedEntity");
	const Reflection::PropertyPath freeEnd = *Reflection::PropertyPath::Parse("Rope2D.FreeEnd");
	REQUIRE(Reflection::Set(ceiling, connectedEntity, EntityReference{ weight.GetID() }, Reflection::ChangeSource::Lua));
	REQUIRE(Reflection::Set(ceiling, freeEnd, false, Reflection::ChangeSource::Lua));
	StepRope(scene, 600);
	CHECK(Position(weight).y > 5.0f);
	CHECK((ropeComp.GetPoints(scene)[0].back() - Position(weight)).Magnitude() < 0.6f);

	REQUIRE(Reflection::Set(ceiling, freeEnd, true, Reflection::ChangeSource::Lua));
	StepRope(scene, 120);
	CHECK(Position(weight).y < 0.0f);
	scene.OnRuntimeStop();
}

TEST_CASE("A rope shorter than its ends' distance is laid at its length, and pulls the connected body in")
{
	Scene scene("");
	Entity ceiling = RopeBox(scene, "Ceiling", Vector3f(0.0f, 10.0f, 0.0f), RigidBody2DComponent::BodyType::STATIC);
	// Ten units away on a four unit rope
	Entity weight = RopeBox(scene, "Weight", Vector3f(10.0f, 10.0f, 0.0f), RigidBody2DComponent::BodyType::DYNAMIC);
	Rope2DComponent& ropeComp = Tie(ceiling, weight, 4.0f, 16);
	scene.OnRuntimeStart(false);

	std::vector<std::vector<Vector2f>> pieces = ropeComp.GetPoints(scene);
	REQUIRE(pieces.size() == 1);
	CHECK(PieceLength(pieces[0]) == doctest::Approx(4.0f).epsilon(0.03));
	CHECK((pieces[0].back() - Vector2f(4.0f, 10.0f)).Magnitude() < 0.05f);

	StepRope(scene, 600);
	pieces = ropeComp.GetPoints(scene);
	CHECK(PieceLength(pieces[0]) == doctest::Approx(4.0f).epsilon(0.03));
	CHECK((Position(weight) - Vector2f(0.0f, 10.0f)).Magnitude() <= 4.0f + 0.5f + 0.05f);
	scene.OnRuntimeStop();
}

TEST_CASE("Laying a rope out sags it when it's longer than the span, and stops it short when it's shorter")
{
	const Vector2f down(0.0f, -9.81f);
	auto length = [](const std::vector<Vector2f>& points) { return PieceLength(points); };

	const std::vector<Vector2f> sagging = Rope2DComponent::Lay(Vector2f(0.0f, 0.0f), Vector2f(4.0f, 0.0f), 6.0f, 30, down);
	REQUIRE(sagging.size() == 31);
	CHECK(length(sagging) == doctest::Approx(6.0f).epsilon(0.02));
	CHECK((sagging.back() - Vector2f(4.0f, 0.0f)).Magnitude() < 0.01f);
	CHECK(sagging[15].y < -1.0f);

	const std::vector<Vector2f> tooShort = Rope2DComponent::Lay(Vector2f(0.0f, 0.0f), Vector2f(10.0f, 0.0f), 4.0f, 8, down);
	REQUIRE(tooShort.size() == 9);
	CHECK((tooShort.back() - Vector2f(4.0f, 0.0f)).Magnitude() < 0.001f);
	CHECK(length(tooShort) == doctest::Approx(4.0f));
}

TEST_CASE("A rope stays tied to a body that's rebuilt, and goes with its component or entity")
{
	Scene scene("");
	Entity ceiling = RopeBox(scene, "Ceiling", Vector3f(0.0f, 10.0f, 0.0f), RigidBody2DComponent::BodyType::STATIC);
	Entity weight = RopeBox(scene, "Weight", Vector3f(0.0f, 7.0f, 0.0f), RigidBody2DComponent::BodyType::DYNAMIC);
	Tie(ceiling, weight, 3.0f, 10);
	Entity other = RopeBox(scene, "Other", Vector3f(10.0f, 10.0f, 0.0f), RigidBody2DComponent::BodyType::STATIC);
	// Tied to a fixed point in the world
	Rope2DComponent& toWorld = Tie(other, Entity(), 2.0f, 5);
	toWorld.connectedAnchor = Vector2f(12.0f, 10.0f);
	scene.OnRuntimeStart(false);
	const uint32_t bodies = RopeWorld(scene).GetBodyCount();
	CHECK(RopeWorld(scene).GetRopeCount() == 2);

	RopeWorld(scene).RebuildBody(weight);
	RopeWorld(scene).RebuildBody(ceiling);
	StepRope(scene, 600);
	CHECK(Position(weight).y == doctest::Approx(7.0f).epsilon(0.03));
	CHECK(RopeWorld(scene).GetBodyCount() == bodies);

	other.RemoveComponent<Rope2DComponent>();
	CHECK(RopeWorld(scene).GetRopeCount() == 1);
	CHECK(RopeWorld(scene).GetBodyCount() == bodies - 5);

	ceiling.Destroy();
	CHECK(RopeWorld(scene).GetRopeCount() == 0);
	CHECK(RopeWorld(scene).GetBodyCount() == bodies - 5 - 10 - 1);
	scene.OnRuntimeStop();
}
