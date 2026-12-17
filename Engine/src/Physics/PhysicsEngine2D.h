#pragma once
#include "Core/core.h"
#include "EnTT/entt.hpp"
#include "Physics/Contact2D.h"
#include "Physics/PhysicsHandle.h"
#include "Physics/PhysicsTable.h"
#include "math/Vector2f.h"

#include <cstdint>
#include <unordered_set>
#include <vector>

class Entity;
struct Joint2D;
struct Rope2DComponent;
struct RigidBody2DComponent;
struct TilemapComponent;
struct TransformComponent;
class Scene;
class b2Body;
class b2Contact;
class b2ContactFilter;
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
	// The bodies and anchor a joint is made with
	struct JointPlacement;

	// An empty world
	PhysicsEngine2D(const Vector2f& gravity, Scene* scene);
	~PhysicsEngine2D();

	// Creates the bodies and joints for every entity in the scene
	void InitializeScene();
	b2World* GetWorld() { return m_Box2DWorld.get(); }

	void OnFixedUpdate();
	// Moves each interpolated body's transform the fraction of the way from its pose before the last step to its
	// pose after it; the true pose is put back before the next step
	void Interpolate(float fraction);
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
	// Makes the entity's missing joints in the next step, such as for a joint component added while running
	void QueueJoints(entt::entity entity);
	// Registry on_destroy handler for a joint component: destroys its joint
	template<typename T>
	void OnJointComponentRemoved(entt::registry& registry, entt::entity entity);

	// Copies a rigid body's type, damping and gravity scale to its Box2D body
	void ApplyRigidBodySettings(RigidBody2DComponent& rigidBodyComp);
	// Recreates an entity's body and fixtures from its components, keeping its velocity
	void RebuildBody(Entity entity);
	// Replaces the entity's joint of this type with one made from its component as it is now
	template<typename T>
	void RebuildJoint(Entity entity);
	// Copies the settings Box2D can change on a live joint, such as limits and motors
	template<typename T>
	void ApplyJointSettings(T& jointComp);
	// Replaces the entity's rope with one made from its component as it is now
	void RebuildRope(Entity entity);
	// Registry on_destroy handler for a rope component: destroys its rope
	void OnRopeComponentRemoved(entt::registry& registry, entt::entity entity);

	// Each piece of the rope from its entity's end, as the points between its segments drawn between steps
	std::vector<std::vector<Vector2f>> GetRopePoints(const PhysicsRopeHandle& handle) const;
	// Cuts the rope after the segment, 0 being its entity's body and the segment count its connected end
	bool CutRope(const PhysicsRopeHandle& handle, int segment);
	uint32_t GetRopeCount() const { return m_Ropes.Size(); }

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
	// Whether a contact holds the body up: one that collides, with its normal within maxSlope radians of up, against
	// the gravity the body feels. False without gravity
	bool IsGrounded(const PhysicsBodyHandle& handle, float maxSlope) const;
	void SetAngularVelocity(const PhysicsBodyHandle& handle, float velocity);
	float GetAngularVelocity(const PhysicsBodyHandle& handle) const;
	// Wakes the body, moves it and its transform there, and stops it
	void TeleportBody(const PhysicsBodyHandle& handle, Vector2f position, float angle);
	// Leaves position and angle as they are, and returns false, without a body
	bool GetBodyTransform(const PhysicsBodyHandle& handle, Vector2f& position, float& angle) const;

	// The dynamic body with a shape over the point, or null
	PhysicsBodyHandle FindDynamicBody(Vector2f point) const;
	// A joint owned by no entity that pulls the point on the dynamic body towards a target, for dragging it;
	// null for any other body
	PhysicsJointHandle CreateDragJoint(const PhysicsBodyHandle& handle, Vector2f point);
	// Each does nothing for a null or stale handle, or a joint that isn't a drag joint
	void SetDragTarget(const PhysicsJointHandle& handle, Vector2f target);
	void DestroyDragJoint(const PhysicsJointHandle& handle);

	// The force the joint applied to its entity's body in the last step
	Vector2f GetJointReactionForce(const PhysicsJointHandle& handle) const;
	// A revolute joint's angle, in radians
	float GetJointAngle(const PhysicsJointHandle& handle) const;
	// A revolute joint's turning speed, or a prismatic or wheel joint's speed along its axis
	float GetJointSpeed(const PhysicsJointHandle& handle) const;
	// A prismatic or wheel joint's distance along its axis
	float GetJointTranslation(const PhysicsJointHandle& handle) const;
	// Where the joint holds its entity's body and the connected body, in the world
	bool GetJointAnchors(const PhysicsJointHandle& handle, Vector2f& anchor, Vector2f& connectedAnchor) const;
	// A prismatic or wheel joint's axis in the world, which turns with the connected body
	bool GetJointAxis(const PhysicsJointHandle& handle, Vector2f& axis) const;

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
	// What the world knows about each body, by its handle's index
	struct BodyState
	{
		entt::entity entity = entt::null;
		// The transform's version when the world last wrote it or pushed it to the body
		uint32_t transformVersion = 0;
		// Moved since the last step, so read back even if it's asleep
		bool readBack = false;
		// Drawn between its poses before and after the last step
		bool interpolate = false;
		// Its transform holds a pose between steps rather than its true pose
		bool drawn = false;
		Vector2f previousPosition;
		float previousAngle = 0.0f;
		Vector2f position;
		float angle = 0.0f;
	};

	void UpdateInterpolatedList();
	// Puts the true pose back in each transform the last Interpolate drew that nothing has moved since
	void RestoreTruePoses();
	// Moves each body whose transform changed since the world last wrote or pushed it, waking it and what it touches
	void PushMovedTransforms();
	// Whether the body is drawn between steps, from its rigid body's settings
	void SetInterpolated(const PhysicsBodyHandle& handle, const RigidBody2DComponent& rigidBodyComp);
	// Its poses before and after the last step become where it is now, so it doesn't slide there
	void Snap(const PhysicsBodyHandle& handle);
	// Writes the body's pose into its entity's transform and records it
	void WriteTransform(uint32_t index, Vector2f position, float angle);
	// Remembers the transform's version, so the world's own write isn't taken as a move
	void RecordTransform(const PhysicsBodyHandle& handle, const TransformComponent& transformComp);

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
	uint32_t AddShape(entt::entity entity, bool reportsContacts);
	ContactShape GetShape(const b2Fixture* fixture) const;
	void RemoveShapes(const std::vector<uint32_t>& ids);

	void InitializeBody(Entity entity);
	// Solid tiles as outlines, one-way tiles as chains along their tops, polygon tiles as triangles, and every tile
	// filled on a trigger tilemap
	void CreateTilemapShapes(Entity entity, TilemapComponent& tilemapComp, b2Body* body, bool reportsContacts);
	bool IsOneWay(const b2Fixture* fixture) const;
	// Whether the contact is with a one-way tile the other body is below or moving up through
	bool PassesThroughOneWay(b2Contact* contact);
	// Makes each joint the entity's components ask for that it doesn't have yet
	void CreateJoints(Entity entity);
	// Joins to the connected entity's body, or the parent's, or the world; warns and makes none if the connected entity
	// is missing, is the entity itself or has no body
	template<typename T>
	void CreateJoint(Entity entity);
	// The entities whose joints are attached to the body, so they can be made again once it's rebuilt
	std::vector<entt::entity> GetJointOwners(b2Body* body) const;

	// Finds the joint's bodies, warning and returning false if it can't be made; without connect, it joins the world
	bool PlaceJoint(Entity entity, Joint2D& jointComp, const char* name, JointPlacement& placement, bool connect = true);

	struct Rope;
	// Makes the entity's rope, or joins the ends of the one it has again to bodies that were rebuilt
	void CreateRope(Entity entity);
	// Joins the rope's uncut ends to its bodies wherever they've lost their joints
	void JoinRopeEnds(Rope& rope, const Rope2DComponent& ropeComp, const JointPlacement& placement, entt::entity owner);
	// Records each segment's pose after a step
	void ReadRopePoses(Rope& rope);
	// False for a rope's segment and a body it's tied to, unless the rope collides with them
	bool ShouldCollide(const b2Fixture* fixtureA, const b2Fixture* fixtureB) const;
	void DestroyRope(Rope2DComponent& ropeComp);

	// Declared before the world so they outlive it
	Scope<b2DestructionListener> m_DestructionListener;
	Scope<b2ContactListener> m_ContactListener;
	Scope<b2ContactFilter> m_ContactFilter;
	ContactMap2D m_Contacts;
	std::vector<ContactShape> m_Shapes;
	std::vector<uint32_t> m_FreeShapes;
	// By shape id, the shapes along one-way tiles' tops
	std::vector<bool> m_OneWayShapes;
	// Contacts with one-way tiles that the other body is passing through
	std::unordered_set<b2Contact*> m_PassingThrough;

	Scope<b2World> m_Box2DWorld;
	Scope<b2Draw> m_Box2DDraw;

	Scene* m_Scene;

	const int32_t m_VelocityIterations = 6;
	const int32_t m_PositionIterations = 2;

	b2Body* m_WorldBody = nullptr;
	PhysicsBodyHandle m_WorldBodyHandle;

	PhysicsTable<PhysicsBodyHandle, b2Body> m_Bodies;
	PhysicsTable<PhysicsJointHandle, b2Joint> m_Joints;
	PhysicsTable<PhysicsRopeHandle, Rope> m_Ropes;
	// By handle index
	std::vector<Scope<Rope>> m_RopeStorage;
	// By shape id, one more than the index of the rope a segment belongs to, or 0
	std::vector<uint32_t> m_RopeShapes;
	// How far the last Interpolate drew between the last step and the next
	float m_InterpolationFraction = 1.0f;
	std::vector<BodyState> m_BodyStates;
	// The indices of the interpolated bodies, rebuilt when one changes
	std::vector<uint32_t> m_Interpolated;
	bool m_InterpolatedChanged = false;

	friend class JointDestructionListener;
	friend class ContactListener;
	friend class RopeContactFilter;

	// Entities whose body was destroyed because a physics component was removed; rebuilt next step
	std::vector<entt::entity> m_PendingInitialize;
	// Entities whose joints went with a body that's rebuilt next step, made again after it
	std::vector<entt::entity> m_PendingJoints;
};
