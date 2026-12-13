#pragma once

#include "Core/core.h"
#include "EnTT/entt.hpp"
#include "Scene/Systems/SceneSystem.h"
#include "math/Vector2f.h"

#include <vector>

class Entity;
class PhysicsEngine2D;
class Scene;
struct RigidBody2DComponent;

// Owns the Box2D world while the scene runs, and steps it each fixed step. The world is only made once the scene
// has a 2D physics component, and then stays until Stop
class PhysicsSystem : public SceneSystem
{
public:
	explicit PhysicsSystem(Scene& scene);
	~PhysicsSystem() override;

	// Creates the world if the scene has 2D physics, with a body for every entity that has physics components
	void OnRuntimeStart() override;
	void OnEntitiesAdded(const std::vector<Entity>& roots) override;
	void OnRuntimeStop() override;

	// Steps the world and reads the bodies' poses back into their transforms
	void OnFixedUpdate() override;
	// Draws the interpolated bodies between the last step and the next
	void OnUpdate(float deltaTime) override;

	// Null unless the scene is running and has had a 2D physics component
	PhysicsEngine2D* GetEngine() { return m_Engine.get(); }

	// Sends each listening script its contacts: the begins it hasn't had, then the ends of those that began
	void DispatchContacts();

	// Recreates the entity's body from its components, if the world has one
	void RebuildBody(Entity entity);

	// Copies the component's settings to its body, if the world has one
	void ApplyRigidBodySettings(RigidBody2DComponent& rigidBody);

	void SetGravity(const Vector2f& gravity);
	void SetShowDebug(bool show);
	void OnRender();
	void OnEntityDestroyed(Entity entity);

private:
	void CreateWorld();
	// Registry on_construct handler for the 2D physics components, while the scene runs
	void OnPhysicsComponentAdded(entt::registry& registry, entt::entity entity);
	void OnJointComponentAdded(entt::registry& registry, entt::entity entity);
	void ConnectAdded(bool connect);
	template<typename... Joint>
	void ConnectJointsAdded(bool connect);

	Scope<PhysicsEngine2D> m_Engine;
	bool m_ShowDebug = false;
	bool m_Connected = false;
};
