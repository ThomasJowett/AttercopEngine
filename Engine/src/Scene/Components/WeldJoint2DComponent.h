#pragma once

#include "EnTT/entt.hpp"
#include "Physics/PhysicsHandle.h"
#include "Scene/EntityReference.h"
#include "Reflection/ReflectionFwd.h"

struct WeldJoint2DComponent
{
	// Unset welds to the parent, or to the world with no parent
	EntityReference connectedEntity;
	bool collideConnected = false;
	float damping = 0.0f;
	float stiffness = 0.0f;

	entt::entity entityA = entt::null;
	// The parent when Play started, welded to when no entity is connected
	entt::entity entityB = entt::null;

	PhysicsBodyHandle bodyA;
	PhysicsBodyHandle bodyB;

	// The joint in the scene's physics world, while the scene runs
	OwnedPhysicsHandle<PhysicsJointHandle> joint;
	static void Describe(Reflection::Builder<WeldJoint2DComponent>& c);
};
