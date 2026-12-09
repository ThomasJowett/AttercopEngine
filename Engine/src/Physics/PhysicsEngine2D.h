#pragma once
#include "Core/core.h"
#include "EnTT/entt.hpp"
#include "Physics/Contact2D.h"
#include "Physics/PhysicsHandle.h"
#include "Physics/PhysicsTable.h"
#include "math/Vector2f.h"

#include <cstdint>
#include <vector>

class Entity;
struct RigidBody2DComponent;
class Scene;
class b2Body;
class b2ContactListener;
class b2Draw;
class b2DestructionListener;
class b2Fixture;
class b2Joint;
class b2World;
struct HitResult2D;

class PhysicsEngine2D
{
public:
	// An empty world
	PhysicsEngine2D(const Vector2f& gravity, Scene* scene);
	~PhysicsEngine2D();

	// Creates the bodies and joints for every entity in the scene
	void InitializeScene();
	b2World* GetWorld() { return m_Box2DWorld.get(); }

	void OnFixedUpdate();
	void OnRender();

	void RemoveOldContacts();
	ContactMap2D& GetContacts() { return m_Contacts; }

	// Creates the bodies and joints for an entity and everything below it
	void InitializeEntity(Entity root);
	// Creates the bodies for the entities and everything below them, then their joints
	void InitializeEntities(const std::vector<Entity>& roots);
	void DestroyEntity(Entity entity);
	bool HasPhysicsComponents(Entity entity);
	// Registry on_destroy handler for RigidBody2D, collider and tilemap components
	void OnPhysicsComponentRemoved(entt::registry& registry, entt::entity entity);

	// Copies a rigid body's type, damping and gravity scale to its Box2D body
	void ApplyRigidBodySettings(RigidBody2DComponent& rigidBodyComp);
	// Recreates an entity's body and fixtures from its components, keeping its velocity
	void RebuildBody(Entity entity);
	// Replaces an entity's weld joint with one made from its component as it is now
	void RebuildWeldJoint(Entity entity);

	void SetGravity(Vector2f gravity);

	HitResult2D RayCast(Vector2f begin, Vector2f end);
	std::vector<HitResult2D> MultiRayCast2D(Vector2f begin, Vector2f end);
	std::vector<Entity> QueryPoint(Vector2f point);
	void ShowDebugDraw(bool show);

	// Each does nothing, or gives zero, for a null or stale handle
	void ApplyImpulse(const PhysicsBodyHandle& handle, Vector2f impulse);
	void ApplyImpulse(const PhysicsBodyHandle& handle, Vector2f impulse, Vector2f point);
	void ApplyForce(const PhysicsBodyHandle& handle, Vector2f force);
	void ApplyForce(const PhysicsBodyHandle& handle, Vector2f force, Vector2f point);
	void ApplyTorque(const PhysicsBodyHandle& handle, float torque);
	void SetLinearVelocity(const PhysicsBodyHandle& handle, Vector2f velocity);
	Vector2f GetLinearVelocity(const PhysicsBodyHandle& handle) const;
	void SetAngularVelocity(const PhysicsBodyHandle& handle, float velocity);
	float GetAngularVelocity(const PhysicsBodyHandle& handle) const;
	// Wakes the body, moves it there and stops it
	void TeleportBody(const PhysicsBodyHandle& handle, Vector2f position, float angle);
	void SetBodyTransform(const PhysicsBodyHandle& handle, Vector2f position, float angle);
	// Leaves position and angle as they are, and returns false, without a body
	bool GetBodyTransform(const PhysicsBodyHandle& handle, Vector2f& position, float& angle) const;

	// Null for a null or stale handle
	b2Body* GetBody(const PhysicsBodyHandle& handle) const { return m_Bodies.Get(handle); }
	b2Joint* GetJoint(const PhysicsJointHandle& handle) const { return m_Joints.Get(handle); }
	bool IsValid(const PhysicsBodyHandle& handle) const { return GetBody(handle) != nullptr; }
	bool IsValid(const PhysicsJointHandle& handle) const { return GetJoint(handle) != nullptr; }
	// The entity a fixture belongs to
	entt::entity GetShapeEntity(const b2Fixture* fixture) const;

	// Live bodies and joints, counting the static body welds attach to when they have no target
	uint32_t GetBodyCount() const { return m_Bodies.Size(); }
	uint32_t GetJointCount() const { return m_Joints.Size(); }

private:
	PhysicsBodyHandle AddBody(b2Body* body, entt::entity owner);
	PhysicsBodyHandle GetHandle(const b2Body* body) const;
	// Ends the body's contacts, then destroys it along with its fixtures and joints
	void DestroyBody(b2Body* body);
	PhysicsJointHandle AddJoint(b2Joint* joint, entt::entity owner);
	PhysicsJointHandle GetHandle(const b2Joint* joint) const;
	void DestroyJoint(const PhysicsJointHandle& handle);
	// Box2D destroyed the joint with one of its bodies
	void OnJointDestroyed(b2Joint* joint);

	// Each fixture's user data is its index in the shape table
	uint32_t AddShape(entt::entity entity, uint32_t order, bool reportsContacts);
	ContactShape GetShape(const b2Fixture* fixture) const;
	void RemoveShapes(const std::vector<uint32_t>& ids);

	void InitializeBody(Entity entity);
	// Welds to the connected entity's body, or the parent's, or the world; warns and makes none if the connected entity
	// is missing, is the entity itself or has no body
	void CreateWeldJoint(Entity entity);

	// Declared before the world so they outlive it
	Scope<b2DestructionListener> m_DestructionListener = nullptr;
	Scope<b2ContactListener> m_ContactListener = nullptr;
	ContactMap2D m_Contacts;
	std::vector<ContactShape> m_Shapes;
	std::vector<uint32_t> m_FreeShapes;

	Scope<b2World> m_Box2DWorld = nullptr;
	Scope<b2Draw> m_Box2DDraw = nullptr;

	Scene* m_Scene;

	const int32_t m_VelocityIterations = 6;
	const int32_t m_PositionIterations = 2;

	b2Body* m_WorldBody = nullptr;
	PhysicsBodyHandle m_WorldBodyHandle;

	PhysicsTable<PhysicsBodyHandle, b2Body> m_Bodies;
	PhysicsTable<PhysicsJointHandle, b2Joint> m_Joints;

	friend class WeldJointDestructionListener;
	friend class ContactListener;

	// Entities whose body was destroyed because a physics component was removed; rebuilt next step
	std::vector<entt::entity> m_PendingInitialize;
};
