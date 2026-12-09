#include "vendor/doctest.h"

#include "Physics/PhysicsHandle.h"
#include "Scene/Components/BoxCollider2DComponent.h"
#include "Scene/Components/RigidBody2DComponent.h"
#include "Scene/Components/TilemapComponent.h"
#include "Scene/Components/WeldJoint2DComponent.h"

#include <cstdint>
#include <utility>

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
