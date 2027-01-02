#include "vendor/doctest.h"

#include "Asset/LuaScript.h"
#include "Core/Application.h"
#include "Core/core.h"
#include "Physics/Contact2D.h"
#include "Physics/HitResult2D.h"
#include "Physics/PhysicsEngine2D.h"
#include "Physics/PhysicsRate.h"
#include "Physics/PhysicsHandle.h"
#include "Physics/PhysicsTable.h"
#include "Reflection/Reflection.h"
#include "Scene/Components.h"
#include "Scene/Components/BoxCollider2DComponent.h"
#include "Scene/Components/LuaScriptComponent.h"
#include "Scene/Components/RigidBody2DComponent.h"
#include "Scene/Components/TilemapComponent.h"
#include "Scene/Components/TransformComponent.h"
#include "Scene/Components/WeldJoint2DComponent.h"
#include "Scene/Entity.h"
#include "Scene/Scene.h"
#include "Scene/Systems/PhysicsSystem.h"
#include "Scripting/Lua/LuaManager.h"
#include "math/Vector2f.h"
#include "math/Vector3f.h"

#include "box2d/box2d.h"
#include "sol/sol.hpp"

#include <algorithm>
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

namespace PhysicsTests
{
	// Never looked up, only compared
	PhysicsBodyHandle FakeBody(uint32_t index = 7)
	{
		PhysicsBodyHandle handle;
		handle.index = index;
		handle.generation = 3;
		return handle;
	}

	Entity Box(Scene& scene, const std::string& name, Vector3f position, RigidBody2DComponent::BodyType type)
	{
		Entity entity = scene.CreateEntity(name);
		entity.AddComponent<TransformComponent>().SetPosition(position);
		entity.AddComponent<RigidBody2DComponent>().type = type;
		entity.AddComponent<BoxCollider2DComponent>();
		return entity;
	}

	PhysicsEngine2D* World(Scene& scene) { return scene.GetSystem<PhysicsSystem>().GetEngine(); }

	void Step(Scene& scene, int steps)
	{
		for (int i = 0; i < steps; ++i)
			scene.OnFixedUpdate();
	}

	ContactShape Shape(uint32_t id, entt::entity entity)
	{
		ContactShape shape;
		shape.id = id;
		shape.entity = entity;
		shape.reportsContacts = true;
		return shape;
	}

	std::string Name(entt::entity entity) { return std::to_string((uint32_t)entity); }

	Ref<LuaScript> Script(const std::string& name, const std::string& source)
	{
		return CreateRef<LuaScript>(name, std::vector<uint8_t>(source.begin(), source.end()));
	}

	float BodyX(PhysicsEngine2D& world, Entity entity)
	{
		Vector2f position;
		float angle = 0.0f;
		world.GetBodyTransform(entity.GetComponent<RigidBody2DComponent>().runtimeBody, position, angle);
		return position.x;
	}

	float DrawnX(Entity entity) { return entity.GetComponent<TransformComponent>().GetPosition().x; }

	struct Sent
	{
		std::vector<std::string> events;
		// Entities without a listening script
		std::vector<entt::entity> deaf;

		void Dispatch(ContactMap2D& contacts, entt::entity invalid = entt::null)
		{
			contacts.Dispatch([this](entt::entity entity) { return std::find(deaf.begin(), deaf.end(), entity) == deaf.end(); },
				[invalid](entt::entity other) { return other != invalid; },
				[this](entt::entity entity, entt::entity other, Vector2f normal, Vector2f) { events.push_back(Name(entity) + " begin " + Name(other) + " " + std::to_string((int)normal.x)); },
				[this](entt::entity entity, entt::entity other) { events.push_back(Name(entity) + " end " + Name(other)); });
		}
	};
}

using namespace PhysicsTests;

TEST_CASE("A component's handle is dropped by copy construction, kept by copy assignment and moved by moves")
{
	OwnedPhysicsHandle<PhysicsBodyHandle> source;
	source = FakeBody(1);

	OwnedPhysicsHandle<PhysicsBodyHandle> copy(source);
	CHECK_FALSE(copy);
	CHECK(source.Get() == FakeBody(1));

	OwnedPhysicsHandle<PhysicsBodyHandle> target;
	target = FakeBody(2);
	target = source;
	CHECK(target.Get() == FakeBody(2));

	OwnedPhysicsHandle<PhysicsBodyHandle> moved(std::move(source));
	CHECK(moved.Get() == FakeBody(1));
	CHECK_FALSE(source);

	OwnedPhysicsHandle<PhysicsBodyHandle> assigned;
	assigned = std::move(moved);
	CHECK(assigned.Get() == FakeBody(1));
	CHECK_FALSE(moved);
}

// EnTT moves components when others are removed, so a move must keep the body
TEST_CASE("Physics components keep their body when moved and drop it when copied")
{
	RigidBody2DComponent rigidBody;
	rigidBody.gravityScale = 2.0f;
	rigidBody.runtimeBody = FakeBody();

	RigidBody2DComponent copy(rigidBody);
	CHECK(copy.gravityScale == 2.0f);
	CHECK_FALSE(copy.runtimeBody);

	RigidBody2DComponent moved(std::move(rigidBody));
	CHECK(moved.runtimeBody.Get() == FakeBody());

	BoxCollider2DComponent box;
	box.runtimeBody = FakeBody();
	BoxCollider2DComponent movedBox;
	movedBox = std::move(box);
	CHECK(movedBox.runtimeBody.Get() == FakeBody());

	TilemapComponent tilemap;
	tilemap.runtimeBody = FakeBody();
	TilemapComponent tilemapCopy(tilemap);
	CHECK_FALSE(tilemapCopy.runtimeBody);
	TilemapComponent movedTilemap(std::move(tilemap));
	CHECK(movedTilemap.runtimeBody.Get() == FakeBody());
}

TEST_CASE("Assigning a stored copy onto a live component keeps the live body")
{
	RigidBody2DComponent live;
	live.runtimeBody = FakeBody();

	RigidBody2DComponent stored;
	stored = live;
	stored.gravityScale = 0.5f;
	CHECK_FALSE(stored.runtimeBody);

	live = stored;
	CHECK(live.gravityScale == 0.5f);
	CHECK(live.runtimeBody.Get() == FakeBody());
}

TEST_CASE("Weld joint copies don't carry the joint")
{
	WeldJoint2DComponent weld;
	CHECK_FALSE(weld.joint);

	PhysicsJointHandle joint;
	joint.index = 2;
	joint.generation = 5;
	weld.joint = joint;
	WeldJoint2DComponent copy(weld);
	CHECK_FALSE(copy.joint);
}

TEST_CASE("A stale handle is refused by the physics table")
{
	int first = 1;
	int second = 2;
	PhysicsTable<PhysicsBodyHandle, int> table;
	const PhysicsBodyHandle handle = table.Add(&first, entt::null);
	CHECK(table.Get(handle) == &first);
	CHECK(table.Get(PhysicsBodyHandle()) == nullptr);

	table.Remove(handle);
	CHECK(table.Get(handle) == nullptr);

	// The slot is reused with a new generation
	const PhysicsBodyHandle reused = table.Add(&second, entt::null);
	CHECK(reused.index == handle.index);
	CHECK(reused != handle);
	CHECK(table.Get(handle) == nullptr);
	CHECK(table.Get(reused) == &second);
	CHECK(table.Size() == 1);
}

TEST_CASE("The contact map sends begins in the order they were reported, then ends, in matched pairs")
{
	ContactMap2D contacts;
	const entt::entity self = (entt::entity)1, wall = (entt::entity)2, floor = (entt::entity)3, crate = (entt::entity)4;
	Sent sent;

	// Both sides of each, A first; the normal is turned round for B
	contacts.Begin(Shape(11, self), Shape(20, wall), false);
	contacts.Begin(Shape(10, self), Shape(30, floor), false);
	contacts.Update(10, 30, Vector2f(1.0f, 0.0f), Vector2f());
	sent.Dispatch(contacts);
	CHECK(sent.events == std::vector<std::string>{ "1 begin 2 0", "2 begin 1 0", "1 begin 3 1", "3 begin 1 -1" });

	// Nothing more until one ends
	sent.events.clear();
	sent.Dispatch(contacts);
	CHECK(sent.events.empty());

	// A step's ends come after its begins
	contacts.End(11, 20);
	contacts.Begin(Shape(12, self), Shape(40, crate), false);
	sent.Dispatch(contacts);
	CHECK(sent.events == std::vector<std::string>{ "1 begin 4 0", "4 begin 1 0", "1 end 2", "2 end 1" });
	// As each step does after the scripts
	contacts.RemoveEnded();

	// A body destroyed ends its contacts at once, sent to the other side
	sent.events.clear();
	contacts.OnBodyDestroyed(floor);
	sent.Dispatch(contacts);
	CHECK(sent.events == std::vector<std::string>{ "1 end 3" });
	contacts.RemoveEnded();

	sent.events.clear();
	contacts.OnBodyDestroyed(self);
	sent.Dispatch(contacts);
	CHECK(sent.events == std::vector<std::string>{ "4 end 1" });
	contacts.RemoveEnded();
	CHECK(contacts.Empty());
}

TEST_CASE("The contact map only begins for an entity that exists, and only ends what began")
{
	ContactMap2D contacts;
	const entt::entity self = (entt::entity)1, gone = (entt::entity)2;
	Sent sent;
	sent.deaf = { gone };

	contacts.Begin(Shape(1, self), Shape(2, gone), false);
	contacts.End(1, 2);
	sent.Dispatch(contacts, gone);
	CHECK(sent.events.empty());
	contacts.RemoveEnded();

	// A shape whose body was made before its script listened sends nothing
	ContactShape quiet = Shape(3, self);
	quiet.reportsContacts = false;
	contacts.Begin(quiet, Shape(4, gone), false);
	sent.Dispatch(contacts);
	CHECK(sent.events.empty());
}

TEST_CASE("The contact map begins a solid contact when it first collides, and only ends one that began")
{
	ContactMap2D contacts;
	const entt::entity self = (entt::entity)1, platform = (entt::entity)2, floor = (entt::entity)3;
	Sent sent;

	// Turned off by the step that found it, as passing up through a one-way tile is, then gone
	contacts.Begin(Shape(1, self), Shape(2, platform), true);
	contacts.SetEnabled(1, 2, false);
	sent.Dispatch(contacts);
	CHECK(sent.events.empty());
	contacts.End(1, 2);
	sent.Dispatch(contacts);
	CHECK(sent.events.empty());
	contacts.RemoveEnded();

	// Begins on the first step it collides
	contacts.Begin(Shape(1, self), Shape(3, floor), true);
	contacts.SetEnabled(1, 3, false);
	contacts.SetEnabled(1, 3, true);
	contacts.SetEnabled(1, 3, true);
	sent.Dispatch(contacts);
	CHECK(sent.events == std::vector<std::string>{ "1 begin 3 0", "3 begin 1 0" });
	sent.events.clear();
	contacts.End(1, 3);
	sent.Dispatch(contacts);
	CHECK(sent.events == std::vector<std::string>{ "1 end 3", "3 end 1" });
}

TEST_CASE("The contact map finds support under an entity from either side of a contact, while it collides")
{
	ContactMap2D contacts;
	const entt::entity body = (entt::entity)1, ground = (entt::entity)2, wall = (entt::entity)3, sensor = (entt::entity)4;
	const Vector2f up(0.0f, 1.0f);

	// The normal points from A to B: from the ground up into the body
	contacts.Begin(Shape(2, ground), Shape(1, body), true);
	contacts.Update(2, 1, Vector2f(0.0f, 1.0f), Vector2f());
	CHECK_FALSE(contacts.HasSupport(body, up, 0.7f));
	contacts.SetEnabled(2, 1, true);
	CHECK(contacts.HasSupport(body, up, 0.7f));
	// The ground is under nothing
	CHECK_FALSE(contacts.HasSupport(ground, up, 0.7f));
	// Turned off, as a one-way tile does
	contacts.SetEnabled(2, 1, false);
	CHECK_FALSE(contacts.HasSupport(body, up, 0.7f));
	contacts.End(2, 1);
	contacts.RemoveEnded();

	// The body as A, against a wall to its right
	contacts.Begin(Shape(1, body), Shape(3, wall), true);
	contacts.Update(1, 3, Vector2f(1.0f, 0.0f), Vector2f());
	contacts.SetEnabled(1, 3, true);
	CHECK_FALSE(contacts.HasSupport(body, up, 0.7f));

	// A sensor holds nothing up
	contacts.Begin(Shape(4, sensor), Shape(1, body), false);
	contacts.Update(4, 1, Vector2f(0.0f, 1.0f), Vector2f());
	CHECK_FALSE(contacts.HasSupport(body, up, 0.7f));
}

TEST_CASE("The contact map keeps distinct child edges of the same shape pair separate")
{
	ContactMap2D contacts;
	const entt::entity body = (entt::entity)1, tilemap = (entt::entity)2;
	const Vector2f up(0.0f, 1.0f);
	Sent sent;

	// Floor edge (child 0) and wall edge (child 1) on the same tilemap chain shape
	contacts.Begin(Shape(10, tilemap), Shape(1, body), true, 0, 0);
	contacts.Update(10, 1, Vector2f(0.0f, 1.0f), Vector2f(), 0, 0);
	contacts.SetEnabled(10, 1, true, 0, 0);
	CHECK(contacts.HasSupport(body, up, 0.7f));

	contacts.Begin(Shape(10, tilemap), Shape(1, body), true, 1, 0);
	contacts.Update(10, 1, Vector2f(-1.0f, 0.0f), Vector2f(), 1, 0);
	contacts.SetEnabled(10, 1, true, 1, 0);
	CHECK(contacts.HasSupport(body, up, 0.7f));

	sent.Dispatch(contacts);
	CHECK(sent.events.size() == 4);
	sent.events.clear();

	// Ending the wall edge leaves the floor edge active and supporting the body
	contacts.End(10, 1, 1, 0);
	sent.Dispatch(contacts);
	CHECK(sent.events == std::vector<std::string>{ "2 end 1", "1 end 2" });
	contacts.RemoveEnded();
	CHECK(contacts.HasSupport(body, up, 0.7f));

	// Subsequent updates to the floor edge still apply, and ending it drops support
	contacts.SetEnabled(10, 1, false, 0, 0);
	CHECK_FALSE(contacts.HasSupport(body, up, 0.7f));
	contacts.SetEnabled(10, 1, true, 0, 0);
	CHECK(contacts.HasSupport(body, up, 0.7f));
	contacts.End(10, 1, 0, 0);
	contacts.RemoveEnded();
	CHECK_FALSE(contacts.HasSupport(body, up, 0.7f));
}

TEST_CASE("A scene with no 2D physics components runs without a world, and its queries find nothing")
{
	Scene scene("");
	scene.CreateEntity("Plain").AddComponent<TransformComponent>();
	scene.OnRuntimeStart(false);

	CHECK(World(scene) == nullptr);
	Step(scene, 2);
	CHECK(World(scene) == nullptr);
	CHECK_FALSE(scene.RayCast2D(Vector2f(-10.0f, 0.0f), Vector2f(10.0f, 0.0f)));
	CHECK(scene.MultiRayCast2D(Vector2f(-10.0f, 0.0f), Vector2f(10.0f, 0.0f)).empty());
	CHECK(scene.QueryPoint(Vector2f(0.0f, 0.0f)).empty());

	scene.OnRuntimeStop();
}

TEST_CASE("Adding a collider while running creates the world and the body")
{
	Scene scene("");
	scene.CreateEntity("Plain").AddComponent<TransformComponent>();
	scene.OnRuntimeStart(false);
	REQUIRE(World(scene) == nullptr);

	Ref<Scene> prefab = CreateRef<Scene>("");
	Entity source = prefab->CreateEntity("Crate");
	source.AddComponent<TransformComponent>();
	source.AddComponent<BoxCollider2DComponent>();

	std::vector<Entity> copies = scene.InstantiateScene(prefab, Vector3f(2.0f, 0.0f, 0.0f));
	REQUIRE(copies.size() == 1);
	REQUIRE(World(scene) != nullptr);
	CHECK(World(scene)->IsValid(copies[0].GetComponent<BoxCollider2DComponent>().runtimeBody));
	const std::vector<Entity> found = scene.QueryPoint(Vector2f(2.0f, 0.0f));
	REQUIRE(found.size() == 1);
	CHECK(found[0] == copies[0]);

	scene.OnRuntimeStop();
	CHECK(World(scene) == nullptr);
}

TEST_CASE("Adding a rigid body while running creates the world, and the body follows on the next step")
{
	Scene scene("");
	scene.OnRuntimeStart(false);
	REQUIRE(World(scene) == nullptr);

	Entity crate = Box(scene, "Crate", Vector3f(0.0f, 5.0f, 0.0f), RigidBody2DComponent::BodyType::DYNAMIC);
	REQUIRE(World(scene) != nullptr);
	CHECK_FALSE(crate.GetComponent<RigidBody2DComponent>().runtimeBody);

	Step(scene, 1);
	CHECK(World(scene)->IsValid(crate.GetComponent<RigidBody2DComponent>().runtimeBody));
	scene.OnRuntimeStop();
}

TEST_CASE("A body falls and lands")
{
	Scene scene("");
	Box(scene, "Ground", Vector3f(0.0f, 0.0f, 0.0f), RigidBody2DComponent::BodyType::STATIC);
	Entity crate = Box(scene, "Crate", Vector3f(0.0f, 5.0f, 0.0f), RigidBody2DComponent::BodyType::DYNAMIC);
	scene.OnRuntimeStart(false);
	REQUIRE(World(scene) != nullptr);

	Step(scene, 20);
	const float falling = crate.GetComponent<TransformComponent>().GetPosition().y;
	CHECK(falling < 5.0f);

	Step(scene, 300);
	// Both boxes are a unit wide, so it rests a unit above the ground
	CHECK(crate.GetComponent<TransformComponent>().GetPosition().y == doctest::Approx(1.0f).epsilon(0.02));
	CHECK(World(scene)->GetLinearVelocity(crate.GetComponent<RigidBody2DComponent>().runtimeBody).y == doctest::Approx(0.0f).epsilon(0.01));
	scene.OnRuntimeStop();
}

TEST_CASE("Contacts begin and end in pairs, including when the other entity is destroyed while touching")
{
	LuaManager::Init();
	std::vector<std::string> calls;
	float normalY = 0.0f;
	LuaManager::GetState().set_function("ContactBegan", [&](const std::string& name, float y) { calls.push_back("begin " + name); normalY = y; });
	LuaManager::GetState().set_function("ContactEnded", [&](bool valid) { calls.push_back(valid ? "end" : "end destroyed"); });

	Scene scene("");
	Entity ground = Box(scene, "Ground", Vector3f(0.0f, 0.0f, 0.0f), RigidBody2DComponent::BodyType::STATIC);
	Entity crate = Box(scene, "Crate", Vector3f(0.0f, 3.0f, 0.0f), RigidBody2DComponent::BodyType::DYNAMIC);
	const std::string source = "function OnBeginContact(other, normal, point) ContactBegan(other:GetName(), normal.y) end\n"
		"function OnEndContact(other) ContactEnded(other:IsSceneValid()) end\n";
	crate.AddComponent<LuaScriptComponent>().script = CreateRef<LuaScript>("Crate.lua", std::vector<uint8_t>(source.begin(), source.end()));

	scene.OnRuntimeStart(false);
	Step(scene, 200);
	REQUIRE(calls == std::vector<std::string>{ "begin Ground" });
	// From the crate towards the ground
	CHECK(normalY < -0.9f);

	scene.RemoveEntity(ground);
	Step(scene, 1);
	CHECK(calls == std::vector<std::string>{ "begin Ground", "end destroyed" });

	Step(scene, 50);
	CHECK(calls.size() == 2);
	scene.OnRuntimeStop();
}

TEST_CASE("Ray casts and point queries hit the right entity")
{
	Scene scene("");
	scene.SetGravity(Vector2f(0.0f, 0.0f));
	Entity nearBox = Box(scene, "Near", Vector3f(0.0f, 0.0f, 0.0f), RigidBody2DComponent::BodyType::STATIC);
	Entity farBox = Box(scene, "Far", Vector3f(4.0f, 0.0f, 0.0f), RigidBody2DComponent::BodyType::STATIC);
	scene.OnRuntimeStart(false);

	const HitResult2D hit = scene.RayCast2D(Vector2f(-3.0f, 0.0f), Vector2f(8.0f, 0.0f));
	REQUIRE(hit);
	CHECK(hit.entity == nearBox);
	CHECK(hit.hitPoint.x == doctest::Approx(-0.5f));
	CHECK(hit.hitNormal.x == doctest::Approx(-1.0f));

	const std::vector<HitResult2D> hits = scene.MultiRayCast2D(Vector2f(8.0f, 0.0f), Vector2f(-3.0f, 0.0f));
	REQUIRE(hits.size() == 2);
	CHECK(hits[0].entity == farBox);
	CHECK(hits[1].entity == nearBox);

	const std::vector<Entity> found = scene.QueryPoint(Vector2f(4.2f, 0.3f));
	REQUIRE(found.size() == 1);
	CHECK(found[0] == farBox);
	CHECK(scene.QueryPoint(Vector2f(2.0f, 0.0f)).empty());
	scene.OnRuntimeStop();
}

TEST_CASE("A stale body handle is refused by the world")
{
	Scene scene("");
	scene.SetGravity(Vector2f(0.0f, 0.0f));
	Entity crate = Box(scene, "Crate", Vector3f(0.0f, 0.0f, 0.0f), RigidBody2DComponent::BodyType::DYNAMIC);
	scene.OnRuntimeStart(false);
	PhysicsEngine2D* world = World(scene);
	REQUIRE(world != nullptr);

	const PhysicsBodyHandle stale = crate.GetComponent<RigidBody2DComponent>().runtimeBody;
	REQUIRE(world->IsValid(stale));
	scene.RemoveEntity(crate);
	CHECK_FALSE(world->IsValid(stale));

	// A new body may take the same slot, but not the old handle's generation
	Entity next = Box(scene, "Next", Vector3f(0.0f, 0.0f, 0.0f), RigidBody2DComponent::BodyType::DYNAMIC);
	Step(scene, 1);
	const PhysicsBodyHandle current = next.GetComponent<RigidBody2DComponent>().runtimeBody;
	REQUIRE(world->IsValid(current));
	CHECK(current != stale);
	CHECK_FALSE(world->IsValid(stale));

	world->SetLinearVelocity(stale, Vector2f(5.0f, 0.0f));
	CHECK(world->GetLinearVelocity(current).x == 0.0f);
	CHECK(world->GetLinearVelocity(stale).x == 0.0f);
	scene.OnRuntimeStop();
}

TEST_CASE("A transform moved by C++ is pushed to its body once, and an unmoved body is left alone")
{
	Scene scene("");
	scene.SetGravity(Vector2f(0.0f, 0.0f));
	Entity moved = Box(scene, "Moved", Vector3f(0.0f, 0.0f, 0.0f), RigidBody2DComponent::BodyType::DYNAMIC);
	Entity still = Box(scene, "Still", Vector3f(3.0f, 0.0f, 0.0f), RigidBody2DComponent::BodyType::DYNAMIC);
	scene.OnRuntimeStart(false);
	PhysicsEngine2D* world = World(scene);
	REQUIRE(world != nullptr);
	b2Body* movedBody = world->GetBody(moved.GetComponent<RigidBody2DComponent>().runtimeBody);
	b2Body* stillBody = world->GetBody(still.GetComponent<RigidBody2DComponent>().runtimeBody);
	REQUIRE(movedBody != nullptr);
	REQUIRE(stillBody != nullptr);

	// A push wakes its body, so a sleeping body shows whether it was pushed
	movedBody->SetAwake(false);
	stillBody->SetAwake(false);
	Step(scene, 1);
	CHECK_FALSE(movedBody->IsAwake());
	CHECK_FALSE(stillBody->IsAwake());

	moved.GetComponent<TransformComponent>().SetPosition(Vector3f(0.0f, 2.0f, 0.0f));
	Step(scene, 1);
	CHECK(movedBody->IsAwake());
	CHECK(movedBody->GetPosition().y == doctest::Approx(2.0f));
	CHECK_FALSE(stillBody->IsAwake());

	movedBody->SetAwake(false);
	Step(scene, 1);
	CHECK_FALSE(movedBody->IsAwake());
	scene.OnRuntimeStop();
}

TEST_CASE("Rigid body settings reach the body when changed through reflection, not every step")
{
	RegisterComponents();
	Scene scene("");
	Entity crate = Box(scene, "Crate", Vector3f(0.0f, 0.0f, 0.0f), RigidBody2DComponent::BodyType::DYNAMIC);
	scene.OnRuntimeStart(false);
	REQUIRE(World(scene) != nullptr);
	const b2Body* body = World(scene)->GetBody(crate.GetComponent<RigidBody2DComponent>().runtimeBody);
	REQUIRE(body != nullptr);

	crate.GetComponent<RigidBody2DComponent>().gravityScale = 0.5f;
	Step(scene, 1);
	CHECK(body->GetGravityScale() == 1.0f);

	REQUIRE(Reflection::Set(crate, *Reflection::PropertyPath::Parse("RigidBody2D.GravityScale"), 0.25f, Reflection::ChangeSource::Lua));
	CHECK(body->GetGravityScale() == 0.25f);
	scene.OnRuntimeStop();
}

TEST_CASE("A body at rest falls asleep, is no longer written back, and wakes when hit")
{
	Scene scene("");
	Box(scene, "Ground", Vector3f(0.0f, 0.0f, 0.0f), RigidBody2DComponent::BodyType::STATIC);
	Entity crate = Box(scene, "Crate", Vector3f(0.0f, 1.0f, 0.0f), RigidBody2DComponent::BodyType::DYNAMIC);
	scene.OnRuntimeStart(false);
	REQUIRE(World(scene) != nullptr);
	const b2Body* body = World(scene)->GetBody(crate.GetComponent<RigidBody2DComponent>().runtimeBody);
	REQUIRE(body != nullptr);

	Step(scene, 300);
	REQUIRE_FALSE(body->IsAwake());
	const uint32_t version = crate.GetComponent<TransformComponent>().GetVersion();
	Step(scene, 10);
	CHECK(crate.GetComponent<TransformComponent>().GetVersion() == version);

	Box(scene, "Falling", Vector3f(0.0f, 4.0f, 0.0f), RigidBody2DComponent::BodyType::DYNAMIC);
	bool woke = false;
	for (int i = 0; i < 200 && !woke; ++i)
	{
		Step(scene, 1);
		woke = body->IsAwake();
	}
	CHECK(woke);
	scene.OnRuntimeStop();
}

TEST_CASE("Interpolation draws a body the fraction of the way through the last step, and the next step starts from the true pose")
{
	RegisterComponents();
	Scene scene("");
	scene.SetGravity(Vector2f(0.0f, 0.0f));
	Entity crate = Box(scene, "Crate", Vector3f(0.0f, 0.0f, 0.0f), RigidBody2DComponent::BodyType::DYNAMIC);
	scene.OnRuntimeStart(false);
	PhysicsEngine2D* world = World(scene);
	REQUIRE(world != nullptr);
	world->SetLinearVelocity(crate.GetComponent<RigidBody2DComponent>().runtimeBody, Vector2f(10.0f, 0.0f));

	Step(scene, 1);
	const float x1 = BodyX(*world, crate);
	REQUIRE(x1 > 0.0f);
	CHECK(DrawnX(crate) == x1);

	world->Interpolate(0.25f);
	CHECK(DrawnX(crate) == doctest::Approx(0.25f * x1));
	// Drawing between steps is no move, so nothing is pushed
	Step(scene, 1);
	CHECK(BodyX(*world, crate) == doctest::Approx(2.0f * x1));
	CHECK(DrawnX(crate) == BodyX(*world, crate));

	world->Interpolate(0.5f);
	CHECK(DrawnX(crate) == doctest::Approx(1.5f * x1));
	// Turning it off draws the true pose straight away
	REQUIRE(Reflection::Set(crate, *Reflection::PropertyPath::Parse("RigidBody2D.Interpolate"), false, Reflection::ChangeSource::Editor));
	CHECK(DrawnX(crate) == BodyX(*world, crate));
	scene.OnRuntimeStop();
}

TEST_CASE("With Interpolate off a body is drawn where physics last put it, and a static body never interpolates")
{
	Scene scene("");
	scene.SetGravity(Vector2f(0.0f, 0.0f));
	Entity crate = Box(scene, "Crate", Vector3f(0.0f, 0.0f, 0.0f), RigidBody2DComponent::BodyType::DYNAMIC);
	crate.GetComponent<RigidBody2DComponent>().interpolate = false;
	Entity wall = Box(scene, "Wall", Vector3f(5.0f, 0.0f, 0.0f), RigidBody2DComponent::BodyType::STATIC);
	scene.OnRuntimeStart(false);
	PhysicsEngine2D* world = World(scene);
	REQUIRE(world != nullptr);
	world->SetLinearVelocity(crate.GetComponent<RigidBody2DComponent>().runtimeBody, Vector2f(10.0f, 0.0f));

	Step(scene, 1);
	world->Interpolate(0.25f);
	CHECK(DrawnX(crate) == BodyX(*world, crate));

	const uint32_t version = wall.GetComponent<TransformComponent>().GetVersion();
	world->Interpolate(0.5f);
	CHECK(wall.GetComponent<TransformComponent>().GetVersion() == version);
	scene.OnRuntimeStop();
}

TEST_CASE("A teleport snaps an interpolated body instead of drawing it on the way there")
{
	Scene scene("");
	scene.SetGravity(Vector2f(0.0f, 0.0f));
	Entity crate = Box(scene, "Crate", Vector3f(0.0f, 0.0f, 0.0f), RigidBody2DComponent::BodyType::DYNAMIC);
	scene.OnRuntimeStart(false);
	PhysicsEngine2D* world = World(scene);
	REQUIRE(world != nullptr);
	const PhysicsBodyHandle body = crate.GetComponent<RigidBody2DComponent>().runtimeBody;
	world->SetLinearVelocity(body, Vector2f(10.0f, 0.0f));
	Step(scene, 1);

	world->TeleportBody(body, Vector2f(5.0f, 0.0f), 0.0f);
	Step(scene, 1);
	world->Interpolate(0.25f);
	CHECK(DrawnX(crate) == doctest::Approx(5.0f));

	// As the gizmo does in Simulate: the transform's rotation changes, then the body is teleported
	crate.GetComponent<TransformComponent>().SetAngle2D(0.5f);
	world->TeleportBody(body, Vector2f(8.0f, 0.0f), 0.5f);
	CHECK(DrawnX(crate) == 8.0f);
	Step(scene, 1);
	CHECK(BodyX(*world, crate) == doctest::Approx(8.0f));
	CHECK(DrawnX(crate) == doctest::Approx(8.0f));

	// A move from C++ snaps too: drawn from where it was put, not from where it was
	world->SetLinearVelocity(body, Vector2f(10.0f, 0.0f));
	crate.GetComponent<TransformComponent>().SetPosition(Vector3f(-5.0f, 0.0f, 0.0f));
	Step(scene, 1);
	world->Interpolate(0.25f);
	CHECK(DrawnX(crate) == doctest::Approx(-5.0f + 0.25f * (BodyX(*world, crate) + 5.0f)));
	scene.OnRuntimeStop();
}

TEST_CASE("Contacts are sent after every script's OnFixedUpdate in the step")
{
	LuaManager::Init();
	std::vector<std::string> calls;
	LuaManager::GetState().set_function("Log", [&](const std::string& call) { calls.push_back(call); });

	Scene scene("");
	Entity ground = Box(scene, "Ground", Vector3f(0.0f, 0.0f, 0.0f), RigidBody2DComponent::BodyType::STATIC);
	Entity crate = Box(scene, "Crate", Vector3f(0.0f, 3.0f, 0.0f), RigidBody2DComponent::BodyType::DYNAMIC);
	ground.AddComponent<LuaScriptComponent>().script = Script("Ground.lua",
		"function OnFixedUpdate() Log('fixed') end\nfunction OnBeginContact(other) Log('begin') end\n");
	crate.AddComponent<LuaScriptComponent>().script = Script("Crate.lua",
		"function OnFixedUpdate() Log('fixed') end\nfunction OnBeginContact(other) Log('begin') end\n");
	scene.OnRuntimeStart(false);

	for (int i = 0; i < 300 && std::find(calls.begin(), calls.end(), "begin") == calls.end(); ++i)
	{
		calls.clear();
		Step(scene, 1);
	}
	CHECK(calls == std::vector<std::string>{ "fixed", "fixed", "begin", "begin" });
	scene.OnRuntimeStop();
}

TEST_CASE("A long frame catches up at most a tenth of a second, whatever the rate, and drops the rest of its time")
{
	const double interval = (double)0.01f;
	double accumulator = 0.0;
	CHECK(Application::TakeFixedSteps(accumulator, 2.5 * interval, interval) == 2);
	CHECK(accumulator == doctest::Approx(0.5 * interval));

	CHECK(Application::TakeFixedSteps(accumulator, 5.0, interval) == 10);
	CHECK(accumulator == doctest::Approx(0.5 * interval));

	// The slowest and fastest rates a project can have
	double slow = 0.0;
	CHECK(Application::TakeFixedSteps(slow, 5.0, 1.0 / 30.0) == 3);
	double fast = 0.0;
	CHECK(Application::TakeFixedSteps(fast, 5.0, 1.0 / 240.0) == 24);

	// What --fixed-step adds each frame
	accumulator = 0.0;
	CHECK(Application::TakeFixedSteps(accumulator, interval, interval) == 1);
	CHECK(accumulator == 0.0);
}

TEST_CASE("A project's physics rate is 100 without one, kept from 30 to 240, and set from the next runtime start")
{
	auto read = [](const std::string& xml) { return PhysicsRate::ReadFromData(std::vector<uint8_t>(xml.begin(), xml.end())); };
	CHECK(read("") == 100);
	CHECK(read("<Project FormatVersion=\"2\"/>") == 100);
	CHECK(read("<Project><Physics StepsPerSecond=\"60\"/></Project>") == 60);
	CHECK(read("<Project><Physics StepsPerSecond=\"5\"/></Project>") == 30);
	CHECK(read("<Project><Physics StepsPerSecond=\"1000\"/></Project>") == 240);

	Application& app = Application::Get();
	const float before = app.GetFixedUpdateInterval();
	app.SetFixedUpdateRate(50);
	CHECK(app.GetFixedUpdateInterval() == before);
	Scene scene("");
	scene.OnRuntimeStart(false);
	CHECK(app.GetFixedUpdateInterval() == doctest::Approx(0.02f));
	scene.OnRuntimeStop();

	app.SetFixedUpdateRate(PhysicsRate::s_Default);
	app.ApplyFixedUpdateRate();
	CHECK(app.GetFixedUpdateInterval() == 0.01f);
}
