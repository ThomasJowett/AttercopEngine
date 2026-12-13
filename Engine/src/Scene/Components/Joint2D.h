#pragma once

#include "EnTT/entt.hpp"
#include "Physics/PhysicsHandle.h"
#include "Scene/EntityReference.h"
#include "math/Vector2f.h"

// The fields every 2D joint component shares. The joint holds this entity's body to the connected entity's, or
// to the parent's if none is set, or to the world if it has no parent
struct Joint2D
{
	EntityReference connectedEntity;
	bool collideConnected = false;
	// In this entity's local space; the connected body's anchor is wherever this is when the joint is made
	Vector2f anchor;

	// The parent when Play started, joined to when no entity is connected
	entt::entity parent = entt::null;
	PhysicsBodyHandle body;
	PhysicsBodyHandle connectedBody;
	// This entity was flipped when the joint was made, so its angles and spin are mirrored
	bool mirrored = false;

	// The joint in the scene's physics world, while the scene runs
	OwnedPhysicsHandle<PhysicsJointHandle> joint;
};
