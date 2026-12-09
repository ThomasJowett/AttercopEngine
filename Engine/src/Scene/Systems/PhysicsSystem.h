#pragma once

#include "Core/core.h"
#include "Scene/Systems/SceneSystem.h"
#include "math/Vector2f.h"

#include <vector>

class Entity;
class PhysicsEngine2D;
class Scene;
struct LuaScriptComponent;
struct RigidBody2DComponent;

// Owns the Box2D world while the scene runs, and steps it each fixed step
class PhysicsSystem : public SceneSystem
{
public:
	explicit PhysicsSystem(Scene& scene);
	~PhysicsSystem() override;

	// Creates the world, with a body for every entity that has physics components
	void OnRuntimeStart() override;
	void OnEntitiesAdded(const std::vector<Entity>& roots) override;
	void OnRuntimeStop() override;

	// Steps the world and reads the bodies' poses back into their transforms
	void OnFixedUpdate() override;

	// Null unless the scene is running
	PhysicsEngine2D* GetEngine() { return m_Engine.get(); }

	// Sends the entity's script its contacts: begins it hasn't had, and ends of those that began
	void DispatchContacts(Entity entity, LuaScriptComponent& script);

	// Recreates the entity's body from its components, if the world has one
	void RebuildBody(Entity entity);

	// Replaces the entity's weld joint with one made from its component, if the world has one
	void RebuildWeldJoint(Entity entity);

	// Copies the component's settings to its body, if the world has one
	void ApplyRigidBodySettings(RigidBody2DComponent& rigidBody);

	void SetGravity(const Vector2f& gravity);
	void SetShowDebug(bool show);
	void OnRender();
	void OnEntityDestroyed(Entity entity);

private:
	Scope<PhysicsEngine2D> m_Engine;
	bool m_ShowDebug = false;
};
