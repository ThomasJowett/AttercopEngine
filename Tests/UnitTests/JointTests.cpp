#include "vendor/doctest.h"
#include "TestHelpers.h"

#include "Core/UUID.h"
#include "Physics/JointComponents.h"
#include "Physics/PhysicsEngine2D.h"
#include "Physics/PhysicsHandle.h"
#include "Reflection/Reflection.h"
#include "Scene/Components.h"
#include "Scene/Components/BoxCollider2DComponent.h"
#include "Scene/Components/RigidBody2DComponent.h"
#include "Scene/Components/TransformComponent.h"
#include "Scene/Entity.h"
#include "Scene/EntityReference.h"
#include "Scene/Scene.h"
#include "Scene/Systems/PhysicsSystem.h"
#include "math/Vector2f.h"
#include "math/Vector3f.h"

#include <algorithm>
#include <cmath>
#include <optional>
#include <string>
#include <type_traits>
#include <vector>

namespace JointTests
{
	Entity Body(Scene& scene, const std::string& name, Vector3f position, RigidBody2DComponent::BodyType type,
		Vector3f scale = Vector3f(1.0f, 1.0f, 1.0f), float angle = 0.0f)
	{
		Entity entity = scene.CreateEntity(name);
		TransformComponent& transformComp = entity.AddComponent<TransformComponent>();
		transformComp.SetPosition(position);
		transformComp.SetScale(scale);
		transformComp.SetAngle2D(angle);
		entity.AddComponent<RigidBody2DComponent>().type = type;
		entity.AddComponent<BoxCollider2DComponent>();
		return entity;
	}

	PhysicsEngine2D& World(Scene& scene) { return *scene.GetSystem<PhysicsSystem>().GetEngine(); }

	void Step(Scene& scene, int steps)
	{
		for (int i = 0; i < steps; ++i)
			scene.OnFixedUpdate();
	}

	template<typename T>
	T& Join(Entity entity, Entity target, Vector2f anchor = Vector2f())
	{
		T& jointComp = entity.AddComponent<T>();
		if (target)
			jointComp.connectedEntity = EntityReference{ target.GetID() };
		jointComp.anchor = anchor;
		return jointComp;
	}

	const PhysicsBodyHandle& BodyOf(Entity entity) { return entity.GetComponent<RigidBody2DComponent>().runtimeBody; }

	float Angle(Entity entity) { return entity.GetComponent<TransformComponent>().GetAngle2D(); }
	Vector2f Position(Entity entity) { return Vector2f(entity.GetComponent<TransformComponent>().GetPosition()); }

	Reflection::PropertyPath Path(const char* text)
	{
		RegisterComponents();
		std::optional<Reflection::PropertyPath> path = Reflection::PropertyPath::Parse(text);
		REQUIRE(path);
		return *path;
	}

	// A plank a unit long and a fifth high, its left end at x
	Entity Plank(Scene& scene, const std::string& name, float x, float y)
	{
		return Body(scene, name, Vector3f(x + 0.5f, y, 0.0f), RigidBody2DComponent::BodyType::DYNAMIC, Vector3f(1.0f, 0.2f, 1.0f));
	}
}

using namespace JointTests;

TEST_CASE_TEMPLATE("A joint joins this body to its target's at the anchor, and goes when either is destroyed or the component removed",
	T, WeldJoint2DComponent, DistanceJoint2DComponent, RevoluteJoint2DComponent, PrismaticJoint2DComponent, WheelJoint2DComponent)
{
	Scene scene("");
	// Rotated and stretched, so the anchor is scaled before it's turned
	Entity entity = Body(scene, "Entity", Vector3f(1.0f, 2.0f, 0.0f), RigidBody2DComponent::BodyType::DYNAMIC, Vector3f(2.0f, 1.0f, 1.0f), 0.5f);
	Entity target = Body(scene, "Target", Vector3f(4.0f, 2.0f, 0.0f), RigidBody2DComponent::BodyType::STATIC);
	T& jointComp = Join<T>(entity, target, Vector2f(0.5f, 0.25f));
	scene.OnRuntimeStart(false);

	REQUIRE(jointComp.joint);
	CHECK(World(scene).GetJointCount() == 1);
	CHECK(jointComp.body == BodyOf(entity));
	CHECK(jointComp.connectedBody == BodyOf(target));

	Vector2f anchor;
	Vector2f connectedAnchor;
	REQUIRE(World(scene).GetJointAnchors(jointComp.joint, anchor, connectedAnchor));
	const Vector2f expected(1.0f + std::cos(0.5f) * 1.0f - std::sin(0.5f) * 0.25f, 2.0f + std::sin(0.5f) * 1.0f + std::cos(0.5f) * 0.25f);
	CHECK(anchor.x == doctest::Approx(expected.x));
	CHECK(anchor.y == doctest::Approx(expected.y));
	// The distance joint has its own point on the target, its origin by default; the others share the anchor
	const Vector2f expectedConnected = std::is_same_v<T, DistanceJoint2DComponent> ? Vector2f(4.0f, 2.0f) : expected;
	CHECK(connectedAnchor.x == doctest::Approx(expectedConnected.x));
	CHECK(connectedAnchor.y == doctest::Approx(expectedConnected.y));

	SUBCASE("Destroying the target")
	{
		scene.RemoveEntity(target);
		Step(scene, 2);
		CHECK_FALSE(jointComp.joint);
		CHECK(World(scene).GetJointCount() == 0);
	}
	SUBCASE("Removing this entity's body")
	{
		WarningCapture warnings;
		entity.RemoveComponent<RigidBody2DComponent>();
		entity.RemoveComponent<BoxCollider2DComponent>();
		Step(scene, 2);
		CHECK_FALSE(entity.GetComponent<T>().joint);
		CHECK(World(scene).GetJointCount() == 0);
		CHECK(warnings.Text().find("Entity has a") != std::string::npos);
	}
	SUBCASE("Removing the joint component")
	{
		entity.RemoveComponent<T>();
		CHECK(World(scene).GetJointCount() == 0);
		Step(scene, 2);
		CHECK(World(scene).GetJointCount() == 0);
	}
	scene.OnRuntimeStop();
}

TEST_CASE_TEMPLATE("A joint added while running is made in the next step, and remade when its target's body is rebuilt",
	T, WeldJoint2DComponent, DistanceJoint2DComponent, RevoluteJoint2DComponent, PrismaticJoint2DComponent, WheelJoint2DComponent)
{
	Scene scene("");
	Entity entity = Body(scene, "Entity", Vector3f(0.0f, 2.0f, 0.0f), RigidBody2DComponent::BodyType::DYNAMIC);
	Entity target = Body(scene, "Target", Vector3f(0.0f, 0.0f, 0.0f), RigidBody2DComponent::BodyType::STATIC);
	scene.OnRuntimeStart(false);

	Join<T>(entity, target);
	CHECK_FALSE(entity.GetComponent<T>().joint);
	Step(scene, 1);
	REQUIRE(entity.GetComponent<T>().joint);

	scene.GetSystem<PhysicsSystem>().RebuildBody(target);
	REQUIRE(entity.GetComponent<T>().joint);
	CHECK(entity.GetComponent<T>().connectedBody == BodyOf(target));
	CHECK(World(scene).GetJointCount() == 1);
	scene.OnRuntimeStop();
}

TEST_CASE("A joint with no target joins to its parent's body, or to the world")
{
	Scene scene("");
	Entity parent = Body(scene, "Parent", Vector3f(0.0f, 0.0f, 0.0f), RigidBody2DComponent::BodyType::STATIC);
	Entity child = Body(scene, "Child", Vector3f(0.0f, 1.0f, 0.0f), RigidBody2DComponent::BodyType::DYNAMIC);
	parent.AddChild(child);
	Join<RevoluteJoint2DComponent>(child, Entity());
	Entity loose = Body(scene, "Loose", Vector3f(5.0f, 1.0f, 0.0f), RigidBody2DComponent::BodyType::DYNAMIC);
	Join<RevoluteJoint2DComponent>(loose, Entity());
	scene.OnRuntimeStart(false);

	CHECK(child.GetComponent<RevoluteJoint2DComponent>().connectedBody == BodyOf(parent));
	REQUIRE(loose.GetComponent<RevoluteJoint2DComponent>().joint);
	// Held at its origin, so it hangs there
	Step(scene, 60);
	CHECK(Position(loose).x == doctest::Approx(5.0f).epsilon(0.001));
	CHECK(Position(loose).y == doctest::Approx(1.0f).epsilon(0.001));
	scene.OnRuntimeStop();
}

TEST_CASE("A revolute joint's limits hold an arm up, and are mirrored for a flipped body")
{
	Scene scene("");
	// Two units long, pinned to the world at its end
	Entity arm = Body(scene, "Arm", Vector3f(1.0f, 0.0f, 0.0f), RigidBody2DComponent::BodyType::DYNAMIC, Vector3f(2.0f, 0.2f, 1.0f));
	RevoluteJoint2DComponent& limited = Join<RevoluteJoint2DComponent>(arm, Entity(), Vector2f(-0.5f, 0.0f));
	limited.enableLimit = true;
	limited.lowerAngle = -0.5f;
	limited.upperAngle = 0.5f;

	// Flipped, pointing left; the limits turn the other way, so gravity holds it at 0 rather than sagging to 0.5
	Entity flipped = Body(scene, "Flipped", Vector3f(9.0f, 0.0f, 0.0f), RigidBody2DComponent::BodyType::DYNAMIC, Vector3f(-2.0f, 0.2f, 1.0f));
	RevoluteJoint2DComponent& mirrored = Join<RevoluteJoint2DComponent>(flipped, Entity(), Vector2f(-0.5f, 0.0f));
	mirrored.enableLimit = true;
	mirrored.lowerAngle = 0.0f;
	mirrored.upperAngle = 0.5f;
	scene.OnRuntimeStart(false);

	Step(scene, 240);
	CHECK(limited.GetJointAngle(scene) == doctest::Approx(-0.5f).epsilon(0.05));
	CHECK(Angle(arm) == doctest::Approx(-0.5f).epsilon(0.05));
	CHECK(mirrored.mirrored);
	CHECK(std::abs(mirrored.GetJointAngle(scene)) < 0.03f);
	CHECK(std::abs(Angle(flipped)) < 0.03f);

	// Turned off while running, the arm swings down past it
	REQUIRE(Reflection::Set(arm, Path("RevoluteJoint2D.EnableLimit"), false, Reflection::ChangeSource::Lua));
	float lowest = 0.0f;
	for (int i = 0; i < 120; ++i)
	{
		Step(scene, 1);
		lowest = std::min(lowest, Angle(arm));
	}
	CHECK(lowest < -1.5f);
	scene.OnRuntimeStop();
}

TEST_CASE("A revolute motor turns its body, the other way for a flipped body, and changes speed without remaking the joint")
{
	Scene scene("");
	Entity wheel = Body(scene, "Wheel", Vector3f(0.0f, 0.0f, 0.0f), RigidBody2DComponent::BodyType::DYNAMIC);
	RevoluteJoint2DComponent& motor = Join<RevoluteJoint2DComponent>(wheel, Entity());
	motor.enableMotor = true;
	motor.motorSpeed = 2.0f;
	motor.maxMotorTorque = 1000.0f;
	Entity flipped = Body(scene, "Flipped", Vector3f(5.0f, 0.0f, 0.0f), RigidBody2DComponent::BodyType::DYNAMIC, Vector3f(-1.0f, 1.0f, 1.0f));
	RevoluteJoint2DComponent& flippedMotor = Join<RevoluteJoint2DComponent>(flipped, Entity());
	flippedMotor.enableMotor = true;
	flippedMotor.motorSpeed = 2.0f;
	flippedMotor.maxMotorTorque = 1000.0f;
	scene.OnRuntimeStart(false);

	Step(scene, 30);
	CHECK(motor.GetJointSpeed(scene) == doctest::Approx(2.0f).epsilon(0.01));
	CHECK(World(scene).GetAngularVelocity(BodyOf(wheel)) == doctest::Approx(2.0f).epsilon(0.01));
	CHECK(motor.GetJointAngle(scene) > 0.5f);
	CHECK(flippedMotor.GetJointSpeed(scene) == doctest::Approx(2.0f).epsilon(0.01));
	CHECK(World(scene).GetAngularVelocity(BodyOf(flipped)) == doctest::Approx(-2.0f).epsilon(0.01));

	const PhysicsJointHandle joint = motor.joint;
	REQUIRE(Reflection::Set(wheel, Path("RevoluteJoint2D.MotorSpeed"), -3.0f, Reflection::ChangeSource::Lua));
	Step(scene, 30);
	CHECK(motor.joint.Get() == joint);
	CHECK(motor.GetJointSpeed(scene) == doctest::Approx(-3.0f).epsilon(0.01));

	// The anchor is where the joint is, so changing it makes a new one
	REQUIRE(Reflection::Set(wheel, Path("RevoluteJoint2D.Anchor"), Vector2f(0.25f, 0.0f), Reflection::ChangeSource::Lua));
	CHECK(motor.joint);
	CHECK(motor.joint.Get() != joint);
	CHECK(World(scene).GetJointCount() == 2);
	scene.OnRuntimeStop();
}

TEST_CASE("A distance joint keeps its length, taken from the anchors when it's 0, and is free between its limits otherwise")
{
	Scene scene("");
	// A pendulum from the world's origin, swinging from out to the side
	Entity bob = Body(scene, "Bob", Vector3f(2.0f, 0.0f, 0.0f), RigidBody2DComponent::BodyType::DYNAMIC);
	DistanceJoint2DComponent& rod = Join<DistanceJoint2DComponent>(bob, Entity());
	// A rope: it can't stretch past its maximum but goes slack
	Entity weight = Body(scene, "Weight", Vector3f(10.0f, -1.0f, 0.0f), RigidBody2DComponent::BodyType::DYNAMIC);
	DistanceJoint2DComponent& rope = Join<DistanceJoint2DComponent>(weight, Entity());
	rope.connectedAnchor = Vector2f(10.0f, 0.0f);
	rope.maxLength = 3.0f;
	scene.OnRuntimeStart(false);

	float lowest = 0.0f;
	for (int i = 0; i < 120; ++i)
	{
		Step(scene, 1);
		lowest = std::min(lowest, Position(bob).y);
		CHECK(Position(bob).Magnitude() == doctest::Approx(2.0f).epsilon(0.01));
	}
	CHECK(lowest < -1.9f);
	CHECK(rod.GetReactionForce(scene).SqrMagnitude() > 0.0f);

	// Falls the extra two units, then hangs at the end of the rope
	CHECK(Position(weight).y == doctest::Approx(-3.0f).epsilon(0.02));
	scene.OnRuntimeStop();
}

TEST_CASE("A prismatic joint slides along its axis to its limit, and a wheel joint's spring holds its body up")
{
	Scene scene("");
	Entity slider = Body(scene, "Slider", Vector3f(0.0f, 0.0f, 0.0f), RigidBody2DComponent::BodyType::DYNAMIC);
	PrismaticJoint2DComponent& prismatic = Join<PrismaticJoint2DComponent>(slider, Entity());
	// Tilted, so gravity has it slide down and to the left
	prismatic.axis = Vector2f(1.0f, 1.0f);
	prismatic.enableLimit = true;
	prismatic.lowerTranslation = -1.0f;
	prismatic.upperTranslation = 1.0f;

	Entity wheel = Body(scene, "Wheel", Vector3f(5.0f, 0.0f, 0.0f), RigidBody2DComponent::BodyType::DYNAMIC);
	WheelJoint2DComponent& wheelComp = Join<WheelJoint2DComponent>(wheel, Entity());
	wheelComp.axis = Vector2f(0.0f, 1.0f);
	wheelComp.frequency = 4.0f;
	wheelComp.dampingRatio = 0.7f;
	wheelComp.enableMotor = true;
	wheelComp.motorSpeed = -5.0f;
	wheelComp.maxMotorTorque = 1000.0f;
	scene.OnRuntimeStart(false);

	Step(scene, 180);
	CHECK(prismatic.GetJointTranslation(scene) == doctest::Approx(-1.0f).epsilon(0.02));
	CHECK(Position(slider).x == doctest::Approx(-std::sqrt(0.5f)).epsilon(0.02));
	CHECK(Position(slider).y == doctest::Approx(-std::sqrt(0.5f)).epsilon(0.02));
	CHECK(std::abs(Angle(slider)) < 0.001f);

	// Sags by g / (2 pi f)^2 and settles there, turning at the motor's speed
	const float sag = 9.8f / std::pow(2.0f * 3.14159265f * 4.0f, 2.0f);
	CHECK(wheelComp.GetJointTranslation(scene) == doctest::Approx(-sag).epsilon(0.05));
	CHECK(std::abs(wheelComp.GetJointSpeed(scene)) < 0.01f);
	CHECK(World(scene).GetAngularVelocity(BodyOf(wheel)) == doctest::Approx(-5.0f).epsilon(0.01));
	CHECK(Position(wheel).x == doctest::Approx(5.0f).epsilon(0.001));
	scene.OnRuntimeStop();
}

TEST_CASE("Springy welds anchored where planks meet keep a chain joined, where anchors at the planks' centres pull it apart")
{
	// The widest gap between one plank's right end and the next one's left end over four seconds, with each weld
	// anchored at x along its plank
	auto widestGap = [](float anchorX)
		{
			Scene scene("");
			std::vector<Entity> planks;
			for (int i = 0; i < 8; ++i)
			{
				planks.push_back(Plank(scene, "Plank " + std::to_string(i), (float)i, 0.0f));
				// The first is welded to the world at its left end either way
				WeldJoint2DComponent& weld = Join<WeldJoint2DComponent>(planks.back(), i > 0 ? planks[i - 1] : Entity(),
					Vector2f(i > 0 ? anchorX : -0.5f, 0.0f));
				weld.stiffness = 50.0f;
				weld.damping = 0.5f;
			}
			scene.OnRuntimeStart(false);
			auto end = [](Entity plank, float side)
				{
					return Position(plank) + Vector2f(std::cos(Angle(plank)), std::sin(Angle(plank))) * (0.5f * side);
				};
			float gap = 0.0f;
			for (int step = 0; step < 240; ++step)
			{
				Step(scene, 1);
				for (size_t i = 1; i < planks.size(); ++i)
					gap = std::max(gap, (end(planks[i - 1], 1.0f) - end(planks[i], -1.0f)).Magnitude());
			}
			scene.OnRuntimeStop();
			return gap;
		};

	// Each plank's left end, where it meets the one before
	CHECK(widestGap(-0.5f) < 0.01f);
	// The plank before's centre, where welds were anchored before they had anchors
	CHECK(widestGap(-1.0f) > 0.2f);
}


TEST_CASE("A target joint holds its body where it starts, pulls it to a target set while running, and starts there when told to")
{
	Scene scene("");
	Entity held = Body(scene, "Held", Vector3f(0.0f, 5.0f, 0.0f), RigidBody2DComponent::BodyType::DYNAMIC);
	TargetJoint2DComponent& heldJoint = held.AddComponent<TargetJoint2DComponent>();
	Entity sent = Body(scene, "Sent", Vector3f(10.0f, 5.0f, 0.0f), RigidBody2DComponent::BodyType::DYNAMIC);
	TargetJoint2DComponent& sentJoint = sent.AddComponent<TargetJoint2DComponent>();
	sentJoint.startAtAnchor = false;
	sentJoint.target = Vector2f(12.0f, 7.0f);
	scene.OnRuntimeStart(false);

	REQUIRE(heldJoint.joint);
	CHECK(World(scene).GetJointCount() == 2);
	Step(scene, 60);
	// Sags under gravity by g / (2 pi f)^2
	CHECK(Position(held).x == doctest::Approx(0.0f));
	CHECK(Position(held).y == doctest::Approx(5.0f).epsilon(0.01));
	CHECK(Position(sent).x == doctest::Approx(12.0f).epsilon(0.01));
	CHECK(Position(sent).y == doctest::Approx(7.0f).epsilon(0.01));

	const PhysicsJointHandle joint = heldJoint.joint;
	REQUIRE(Reflection::Set(held, Path("TargetJoint2D.Target"), Vector2f(-3.0f, 4.0f), Reflection::ChangeSource::Lua));
	Step(scene, 120);
	CHECK(heldJoint.joint.Get() == joint);
	CHECK(Position(held).x == doctest::Approx(-3.0f).epsilon(0.01));
	CHECK(Position(held).y == doctest::Approx(4.0f).epsilon(0.01));
	scene.OnRuntimeStop();
}

TEST_CASE("A drag joint finds a dynamic body at a point, pulls it, and only drag joints can be moved or destroyed with it")
{
	Scene scene("");
	Entity ground = Body(scene, "Ground", Vector3f(0.0f, 0.0f, 0.0f), RigidBody2DComponent::BodyType::STATIC);
	Entity crate = Body(scene, "Crate", Vector3f(5.0f, 0.0f, 0.0f), RigidBody2DComponent::BodyType::DYNAMIC);
	WeldJoint2DComponent& weld = Join<WeldJoint2DComponent>(Body(scene, "Welded", Vector3f(-5.0f, 0.0f, 0.0f), RigidBody2DComponent::BodyType::DYNAMIC), Entity());
	scene.OnRuntimeStart(false);
	PhysicsEngine2D& world = World(scene);

	CHECK_FALSE(world.FindDynamicBody(Vector2f(0.0f, 0.0f)));
	CHECK_FALSE(world.FindDynamicBody(Vector2f(2.5f, 0.0f)));
	REQUIRE(world.FindDynamicBody(Vector2f(5.25f, 0.25f)) == BodyOf(crate));
	CHECK_FALSE(world.CreateDragJoint(BodyOf(ground), Vector2f(0.0f, 0.0f)));

	const PhysicsJointHandle drag = world.CreateDragJoint(BodyOf(crate), Vector2f(5.0f, 0.0f));
	REQUIRE(drag);
	CHECK(world.GetJointCount() == 2);
	world.SetDragTarget(drag, Vector2f(8.0f, 3.0f));
	Step(scene, 120);
	CHECK(Position(crate).x == doctest::Approx(8.0f).epsilon(0.02));
	CHECK(Position(crate).y == doctest::Approx(3.0f).epsilon(0.02));

	world.DestroyDragJoint(weld.joint);
	CHECK(world.IsValid(weld.joint.Get()));
	world.DestroyDragJoint(drag);
	CHECK_FALSE(world.IsValid(drag));
	CHECK(world.GetJointCount() == 1);
	scene.OnRuntimeStop();
}
