#pragma once

#include "Physics/PhysicsEngine2D.h"
#include "Reflection/Describe.h"
#include "Scene/Components/Joint2D.h"
#include "Scene/Components/RigidBody2DComponent.h"
#include "Scene/Components/TilemapComponent.h"
#include "Scene/Entity.h"
#include "Scene/Scene.h"
#include "Scene/Systems/PhysicsSystem.h"
#include "math/Vector2f.h"

// Shared by the joint components' descriptions; included only by their .cpp files
namespace Joint2DReflection
{
	// Null while the scene has no physics world
	inline PhysicsEngine2D* Physics(Scene& scene) { return scene.GetSystem<PhysicsSystem>().GetEngine(); }

	// Replaces the joint with one made as the component is now
	template<typename T>
	void Rebuild(Entity entity, T&)
	{
		if (PhysicsEngine2D* physics = Physics(*entity.GetScene()))
			physics->RebuildJoint<T>(entity);
	}

	// Copies the settings Box2D can change on a live joint
	template<typename T>
	void Apply(Entity entity, T& joint)
	{
		if (PhysicsEngine2D* physics = Physics(*entity.GetScene()))
			physics->ApplyJointSettings(joint);
	}

	inline Vector2f ReactionForce(Scene& scene, const Joint2D& joint)
	{
		PhysicsEngine2D* physics = Physics(scene);
		return physics ? physics->GetJointReactionForce(joint.joint) : Vector2f(0.0f, 0.0f);
	}

	// ConnectedEntity, Anchor and CollideConnected, each of which remakes the joint when changed
	template<typename T>
	void DescribeShared(Reflection::Builder<T>& c, const char* connectedDescription)
	{
		c.template Field<&T::connectedEntity>("ConnectedEntity", connectedDescription)
			.template RequiresAny<RigidBody2DComponent, TilemapComponent>().OnChanged(&Rebuild<T>);
		c.template Field<&T::anchor>("Anchor", "Where the joint holds this body, in this entity's local space")
			.Speed(0.01f).OnChanged(&Rebuild<T>);
		c.template Field<&T::collideConnected>("CollideConnected", "Whether the two joined bodies can still collide with each other")
			.OnChanged(&Rebuild<T>);
	}
}
