#include "PhysicsEngine2D.h"
#include "HitResult2D.h"

#include "Scene/Entity.h"
#include "Scene/SceneGraph.h"
#include "Scene/Components/RigidBody2DComponent.h"
#include "Scene/Components/BoxCollider2DComponent.h"
#include "Scene/Components/CircleCollider2DComponent.h"
#include "Scene/Components/PolygonCollider2DComponent.h"
#include "Scene/Components/CapsuleCollider2DComponent.h"
#include "Scene/Components/EdgeCollider2DComponent.h"
#include "Scene/Components/TilemapComponent.h"
#include "Scene/Components/LuaScriptComponent.h"
#include "Scene/Components/HierarchyComponent.h"
#include "Scene/Components/Rope2DComponent.h"
#include "Scene/Scene.h"
#include "box2d/box2d.h"
#include "Physics/Box2DDebugDraw.h"
#include "Physics/JointComponents.h"
#include "Physics/TileOutlines.h"
#include "Math/Triangulation.h"
#include "Logging/Instrumentor.h"
#include "Asset/PhysicsMaterial.h"
#include "Asset/Tileset.h"
#include "Logging/Logger.h"
#include "Scene/Components/TransformComponent.h"
#include "Core/Application.h"
#include "math/Matrix.h"
#include "math/Vector3f.h"

#include <algorithm>
#include <cfloat>
#include <cmath>
#include <cstddef>
#include <cstdlib>
#include <map>
#include <unordered_set>
#include <utility>
#include <vector>

#define COLLIDER_COMPONENTS	\
BoxCollider2DComponent,		\
CircleCollider2DComponent,	\
PolygonCollider2DComponent,	\
CapsuleCollider2DComponent,	\
EdgeCollider2DComponent,	\
TilemapComponent			\

uint32_t GetRigidBodyBox2DType(RigidBody2DComponent::BodyType type)
{
	PROFILE_FUNCTION();
	switch (type)
	{
	case RigidBody2DComponent::BodyType::STATIC:
		return b2BodyType::b2_staticBody;
	case RigidBody2DComponent::BodyType::KINEMATIC:
		return b2BodyType::b2_kinematicBody;
	case RigidBody2DComponent::BodyType::DYNAMIC:
		return b2BodyType::b2_dynamicBody;
	}
	return b2BodyType::b2_staticBody;
}

void SetPhysicsMaterial(b2FixtureDef& fixtureDef, Ref<PhysicsMaterial> physicsMaterial)
{
	PROFILE_FUNCTION();
	if (physicsMaterial)
	{
		fixtureDef.density = physicsMaterial->GetDensity();
		fixtureDef.friction = physicsMaterial->GetFriction();
		fixtureDef.restitution = physicsMaterial->GetRestitution();
	}
	else
	{
		Ref<PhysicsMaterial> defaultPhysicsMaterial = PhysicsMaterial::GetDefaultPhysicsMaterial();
		fixtureDef.density = defaultPhysicsMaterial->GetDensity();
		fixtureDef.friction = defaultPhysicsMaterial->GetFriction();
		fixtureDef.restitution = defaultPhysicsMaterial->GetRestitution();
	}
}

void SetCollisionFilter(b2FixtureDef& fixtureDef, uint16_t layer, uint16_t mask)
{
	fixtureDef.filter.categoryBits = layer;
	fixtureDef.filter.maskBits = mask;
}

// The handle of the body an entity's physics components share, or null if it has none yet
static PhysicsBodyHandle FindBodyHandle(entt::registry& registry, entt::entity entity)
{
	if (RigidBody2DComponent* comp = registry.try_get<RigidBody2DComponent>(entity); comp && comp->runtimeBody)
		return comp->runtimeBody;
	if (BoxCollider2DComponent* comp = registry.try_get<BoxCollider2DComponent>(entity); comp && comp->runtimeBody)
		return comp->runtimeBody;
	if (CircleCollider2DComponent* comp = registry.try_get<CircleCollider2DComponent>(entity); comp && comp->runtimeBody)
		return comp->runtimeBody;
	if (PolygonCollider2DComponent* comp = registry.try_get<PolygonCollider2DComponent>(entity); comp && comp->runtimeBody)
		return comp->runtimeBody;
	if (CapsuleCollider2DComponent* comp = registry.try_get<CapsuleCollider2DComponent>(entity); comp && comp->runtimeBody)
		return comp->runtimeBody;
	if (EdgeCollider2DComponent* comp = registry.try_get<EdgeCollider2DComponent>(entity); comp && comp->runtimeBody)
		return comp->runtimeBody;
	if (TilemapComponent* comp = registry.try_get<TilemapComponent>(entity); comp && comp->runtimeBody)
		return comp->runtimeBody;
	return PhysicsBodyHandle();
}

// The Box2D body an entity's physics components share, or null if it has none yet
static b2Body* FindBody(const PhysicsEngine2D& engine, entt::registry& registry, entt::entity entity)
{
	return engine.GetBody(FindBodyHandle(registry, entity));
}

struct Pose2D
{
	Vector3f position;
	float angle;
	Vector2f scale;
};

// A mirrored transform keeps its flip on x rather than turning half way
static Pose2D GetWorldPose(entt::registry& registry, entt::entity entity)
{
	SceneGraph::UpdateWorldTransform(registry, entity);
	const Matrix4x4& world = registry.get<TransformComponent>(entity).GetWorldMatrix();
	float a = world(0, 0), b = world(1, 0), c = world(0, 1), d = world(1, 1);
	float scaleX = std::sqrt(a * a + b * b);
	float scaleY = std::sqrt(c * c + d * d);
	float angle = std::atan2(b, a);
	if (a * d - b * c < 0.0f)
	{
		scaleX = -scaleX;
		angle = std::atan2(-b, -a);
	}
	return { world.ExtractTranslation(), angle, Vector2f(scaleX, scaleY) };
}

// Forget an entity's destroyed body
static void ClearBodyPointers(entt::registry& registry, entt::entity entity)
{
	if (RigidBody2DComponent* comp = registry.try_get<RigidBody2DComponent>(entity)) comp->runtimeBody = PhysicsBodyHandle();
	if (BoxCollider2DComponent* comp = registry.try_get<BoxCollider2DComponent>(entity)) comp->runtimeBody = PhysicsBodyHandle();
	if (CircleCollider2DComponent* comp = registry.try_get<CircleCollider2DComponent>(entity)) comp->runtimeBody = PhysicsBodyHandle();
	if (PolygonCollider2DComponent* comp = registry.try_get<PolygonCollider2DComponent>(entity)) comp->runtimeBody = PhysicsBodyHandle();
	if (CapsuleCollider2DComponent* comp = registry.try_get<CapsuleCollider2DComponent>(entity)) comp->runtimeBody = PhysicsBodyHandle();
	if (EdgeCollider2DComponent* comp = registry.try_get<EdgeCollider2DComponent>(entity)) comp->runtimeBody = PhysicsBodyHandle();
	if (TilemapComponent* comp = registry.try_get<TilemapComponent>(entity)) comp->runtimeBody = PhysicsBodyHandle();
}

#define PHYSICS_BODY_COMPONENTS RigidBody2DComponent, BoxCollider2DComponent, CircleCollider2DComponent, PolygonCollider2DComponent, CapsuleCollider2DComponent, EdgeCollider2DComponent, TilemapComponent

template<typename... Component>
static void ConnectRemoval(entt::registry& registry, PhysicsEngine2D& engine)
{
	(registry.on_destroy<Component>().template connect<&PhysicsEngine2D::OnPhysicsComponentRemoved>(engine), ...);
}

template<typename... Component>
static void DisconnectRemoval(entt::registry& registry, PhysicsEngine2D& engine)
{
	(registry.on_destroy<Component>().template disconnect<&PhysicsEngine2D::OnPhysicsComponentRemoved>(engine), ...);
}

template<typename... Joint>
static void ConnectJointRemoval(entt::registry& registry, PhysicsEngine2D& engine, bool connect)
{
	if (connect)
		(registry.on_destroy<Joint>().template connect<&PhysicsEngine2D::OnJointComponentRemoved<Joint>>(engine), ...);
	else
		(registry.on_destroy<Joint>().template disconnect<&PhysicsEngine2D::OnJointComponentRemoved<Joint>>(engine), ...);
}

// Calls function with each of the entity's joint components of the given types
template<typename... Joint, typename Function>
static void ForEachJoint(entt::registry& registry, entt::entity entity, Function&& function)
{
	auto visit = [&function](auto* jointComp)
		{
			if (jointComp)
				function(*jointComp);
		};
	(visit(registry.try_get<Joint>(entity)), ...);
}

// Keeps the contact map up to date as Box2D's contacts begin, touch and end
class ContactListener : public b2ContactListener
{
public:
	explicit ContactListener(PhysicsEngine2D& engine) : m_Engine(engine) {}

	void BeginContact(b2Contact* contact) override
	{
		const ContactShape a = m_Engine.GetShape(contact->GetFixtureA());
		const ContactShape b = m_Engine.GetShape(contact->GetFixtureB());
		m_Engine.m_Contacts.Begin(a, b);
		UpdatePoints(a.id, b.id, contact);
	}

	void EndContact(b2Contact* contact) override
	{
		m_Engine.m_PassingThrough.erase(contact);
		m_Engine.m_Contacts.End(m_Engine.GetShape(contact->GetFixtureA()).id, m_Engine.GetShape(contact->GetFixtureB()).id);
	}

	void PreSolve(b2Contact* contact, const b2Manifold* oldManifold) override
	{
		if (m_Engine.PassesThroughOneWay(contact))
			contact->SetEnabled(false);
		UpdatePoints(m_Engine.GetShape(contact->GetFixtureA()).id, m_Engine.GetShape(contact->GetFixtureB()).id, contact);
	}

private:
	void UpdatePoints(uint32_t shapeA, uint32_t shapeB, b2Contact* contact)
	{
		int32 pointCount = contact->GetManifold()->pointCount;
		if (pointCount == 0)
			return;

		b2WorldManifold worldManifold;
		contact->GetWorldManifold(&worldManifold);
		b2Vec2 point = worldManifold.points[0];
		if (pointCount > 1)
			point = 0.5f * (worldManifold.points[0] + worldManifold.points[1]);
		m_Engine.m_Contacts.Update(shapeA, shapeB, Vector2f(worldManifold.normal.x, worldManifold.normal.y), Vector2f(point.x, point.y));
	}

	PhysicsEngine2D& m_Engine;
};

// Keeps Box2D's filtering, and lets a rope pass through the bodies it's tied to
class RopeContactFilter : public b2ContactFilter
{
public:
	explicit RopeContactFilter(const PhysicsEngine2D& engine) : m_Engine(engine) {}

	bool ShouldCollide(b2Fixture* fixtureA, b2Fixture* fixtureB) override
	{
		return b2ContactFilter::ShouldCollide(fixtureA, fixtureB) && m_Engine.ShouldCollide(fixtureA, fixtureB);
	}

private:
	const PhysicsEngine2D& m_Engine;
};

// Box2D destroys a body's joints along with it
class JointDestructionListener : public b2DestructionListener
{
public:
	explicit JointDestructionListener(PhysicsEngine2D& engine) : m_Engine(engine) {}

	void SayGoodbye(b2Joint* joint) override { m_Engine.OnJointDestroyed(joint); }
	void SayGoodbye(b2Fixture* fixture) override {}

private:
	PhysicsEngine2D& m_Engine;
};

// A chain of small bodies joined end to end, which no entity owns
struct PhysicsEngine2D::Rope
{
	struct Pose
	{
		Vector2f position;
		float angle = 0.0f;
	};

	std::vector<PhysicsBodyHandle> segments;
	// links[i] joins segment i - 1 to segment i; the first joins the entity's body and the last the connected body
	std::vector<PhysicsJointHandle> links;
	std::vector<bool> cut;
	// Holds the ends no further apart than the rope's length, so a heavy weight doesn't stretch it
	PhysicsJointHandle limit;
	// The bodies its ends are tied to, and whether it collides with them
	PhysicsBodyHandle body;
	PhysicsBodyHandle connected;
	bool collideEnds = false;
	float length = 0.0f;
	float segmentLength = 0.0f;
	// Each segment's pose before and after the last step
	std::vector<Pose> previous;
	std::vector<Pose> current;
};

PhysicsEngine2D::PhysicsEngine2D(const Vector2f& gravity, Scene* scene)
	:m_Scene(scene)
{
	PROFILE_FUNCTION();
	m_Box2DWorld = CreateScope<b2World>(b2Vec2(gravity.x, gravity.y));
	m_DestructionListener = CreateScope<JointDestructionListener>(*this);
	m_Box2DWorld->SetDestructionListener(m_DestructionListener.get());
	ConnectRemoval<PHYSICS_BODY_COMPONENTS>(m_Scene->GetRegistry(), *this);
	ConnectJointRemoval<JOINT_COMPONENTS>(m_Scene->GetRegistry(), *this, true);
	m_Scene->GetRegistry().on_destroy<Rope2DComponent>().connect<&PhysicsEngine2D::OnRopeComponentRemoved>(*this);
	m_ContactListener = CreateScope<ContactListener>(*this);
	m_Box2DWorld->SetContactListener(m_ContactListener.get());
	m_ContactFilter = CreateScope<RopeContactFilter>(*this);
	m_Box2DWorld->SetContactFilter(m_ContactFilter.get());

	b2BodyDef worldBodyDef;
	worldBodyDef.position.Set(0.0f, 0.0f);
	worldBodyDef.type = b2_staticBody;

	m_WorldBody = m_Box2DWorld->CreateBody(&worldBodyDef);
	m_WorldBodyHandle = AddBody(m_WorldBody, entt::null);
}

void PhysicsEngine2D::InitializeScene()
{
	PROFILE_FUNCTION();
	auto& registry = m_Scene->GetRegistry();

	// Collected first, as initialising unparents rigid bodies
	std::vector<entt::entity> roots;
	for (auto entityHandle : registry.view<TransformComponent>())
	{
		const HierarchyComponent* hierarchyComp = registry.try_get<HierarchyComponent>(entityHandle);
		if (!hierarchyComp || hierarchyComp->parent == entt::null)
			roots.push_back(entityHandle);
	}

	std::vector<Entity> rootEntities;
	for (entt::entity root : roots)
		rootEntities.push_back({ root, m_Scene });
	InitializeEntities(rootEntities);
}

PhysicsEngine2D::~PhysicsEngine2D()
{
	DisconnectRemoval<PHYSICS_BODY_COMPONENTS>(m_Scene->GetRegistry(), *this);
	ConnectJointRemoval<JOINT_COMPONENTS>(m_Scene->GetRegistry(), *this, false);
	m_Scene->GetRegistry().on_destroy<Rope2DComponent>().disconnect<&PhysicsEngine2D::OnRopeComponentRemoved>(*this);
}

void PhysicsEngine2D::OnPhysicsComponentRemoved(entt::registry& registry, entt::entity entity)
{
	// A whole-entity destroy has already cleared these in DestroyEntity, so this only acts on a removed component
	b2Body* body = FindBody(*this, registry, entity);
	if (!body)
		return;

	// Others' joints to it go with it, and are made again once it's rebuilt
	const std::vector<entt::entity> owners = GetJointOwners(body);
	m_PendingJoints.insert(m_PendingJoints.end(), owners.begin(), owners.end());
	DestroyBody(body);
	ClearBodyPointers(registry, entity);
	m_PendingInitialize.push_back(entity);
}

template<typename T>
void PhysicsEngine2D::OnJointComponentRemoved(entt::registry& registry, entt::entity entity)
{
	T& jointComp = registry.get<T>(entity);
	if (jointComp.joint)
	{
		DestroyJoint(jointComp.joint);
		jointComp.joint = PhysicsJointHandle();
	}
}

void PhysicsEngine2D::QueueJoints(entt::entity entity)
{
	m_PendingJoints.push_back(entity);
}

void PhysicsEngine2D::OnFixedUpdate()
{
	PROFILE_FUNCTION();
	UpdateInterpolatedList();
	RestoreTruePoses();
	PushMovedTransforms();
	for (uint32_t index : m_Interpolated)
	{
		BodyState& state = m_BodyStates[index];
		state.previousPosition = state.position;
		state.previousAngle = state.angle;
	}
	for (const Scope<Rope>& rope : m_RopeStorage)
	{
		if (rope)
			rope->previous = rope->current;
	}
	for (auto [entity, tilemapComp] : m_Scene->GetRegistry().view<TilemapComponent>().each())
	{
		if (tilemapComp.collisionChanged && GetBody(tilemapComp.runtimeBody))
			RebuildBody({ entity, m_Scene });
	}
	m_Box2DWorld->Step(Application::Get().GetFixedUpdateInterval(), m_VelocityIterations, m_PositionIterations);
	for (const Scope<Rope>& rope : m_RopeStorage)
	{
		if (rope)
			ReadRopePoses(*rope);
	}
	// Ropes are drawn where they are, as bodies are, until the next Interpolate
	m_InterpolationFraction = 1.0f;

	// Rebuild bodies from whatever physics components remain after one was removed
	std::vector<entt::entity> pending;
	pending.swap(m_PendingInitialize);
	for (entt::entity entity : pending)
	{
		entt::registry& registry = m_Scene->GetRegistry();
		if (registry.valid(entity) && registry.all_of<TransformComponent>(entity) && !FindBody(*this, registry, entity))
			InitializeEntity({ entity, m_Scene });
	}

	m_Scene->GetRegistry().view<TransformComponent, RigidBody2DComponent>().each([=](auto entity, auto& transformComp, auto& rigidBodyComp)
		{
			if (!rigidBodyComp.runtimeBody)
			{
				Entity e(entity, m_Scene);
				InitializeEntity(e);
			}
			// A sleeping body hasn't moved
			const b2Body* body = GetBody(rigidBodyComp.runtimeBody);
			if (!body)
				return;
			BodyState& state = m_BodyStates[rigidBodyComp.runtimeBody.Get().index];
			if (!body->IsAwake() && !state.readBack)
				return;
			state.readBack = false;
			const b2Vec2& position = body->GetPosition();
			transformComp.SetPosition(Vector3f(position.x, position.y, transformComp.GetPosition().z));
			transformComp.SetAngle2D((float)body->GetAngle());
			RecordTransform(rigidBodyComp.runtimeBody, transformComp);
			if (state.interpolate)
			{
				state.position = Vector2f(position.x, position.y);
				state.angle = body->GetAngle();
			}
		});

	// Joints added since the last step, or lost with a body that's been rebuilt
	std::vector<entt::entity> pendingJoints;
	pendingJoints.swap(m_PendingJoints);
	for (entt::entity entity : pendingJoints)
	{
		if (m_Scene->GetRegistry().valid(entity))
			CreateJoints({ entity, m_Scene });
	}
}

void PhysicsEngine2D::Interpolate(float fraction)
{
	PROFILE_FUNCTION();
	m_InterpolationFraction = fraction;
	UpdateInterpolatedList();
	entt::registry& registry = m_Scene->GetRegistry();
	for (uint32_t index : m_Interpolated)
	{
		BodyState& state = m_BodyStates[index];
		// Didn't move in the last step, so already drawn at its true pose
		if (state.previousPosition == state.position && state.previousAngle == state.angle)
			continue;
		const TransformComponent* transformComp = registry.try_get<TransformComponent>(state.entity);
		// One moved since is pushed next step instead
		if (!transformComp || transformComp->GetVersion() != state.transformVersion)
			continue;
		WriteTransform(index, state.previousPosition + (state.position - state.previousPosition) * fraction,
			state.previousAngle + (state.angle - state.previousAngle) * fraction);
		state.drawn = true;
	}
}

void PhysicsEngine2D::UpdateInterpolatedList()
{
	if (!m_InterpolatedChanged)
		return;
	m_Interpolated.clear();
	for (uint32_t index = 0; index < (uint32_t)m_BodyStates.size(); ++index)
	{
		if (m_BodyStates[index].entity != entt::null && m_BodyStates[index].interpolate)
			m_Interpolated.push_back(index);
	}
	m_InterpolatedChanged = false;
}

void PhysicsEngine2D::RestoreTruePoses()
{
	PROFILE_FUNCTION();
	entt::registry& registry = m_Scene->GetRegistry();
	// Only interpolated bodies are drawn; one turned off or destroyed since has put its pose back already
	for (uint32_t index : m_Interpolated)
	{
		BodyState& state = m_BodyStates[index];
		if (!state.drawn)
			continue;
		state.drawn = false;
		const TransformComponent* transformComp = registry.try_get<TransformComponent>(state.entity);
		const b2Body* body = m_Bodies.Get(m_Bodies.At(index));
		if (transformComp && body && transformComp->GetVersion() == state.transformVersion)
			WriteTransform(index, Vector2f(body->GetPosition().x, body->GetPosition().y), body->GetAngle());
	}
}

void PhysicsEngine2D::WriteTransform(uint32_t index, Vector2f position, float angle)
{
	BodyState& state = m_BodyStates[index];
	TransformComponent& transformComp = m_Scene->GetRegistry().get<TransformComponent>(state.entity);
	transformComp.SetPosition(Vector3f(position.x, position.y, transformComp.GetPosition().z));
	transformComp.SetAngle2D(angle);
	state.transformVersion = transformComp.GetVersion();
}

void PhysicsEngine2D::SetInterpolated(const PhysicsBodyHandle& handle, const RigidBody2DComponent& rigidBodyComp)
{
	const b2Body* body = GetBody(handle);
	if (!body)
		return;
	BodyState& state = m_BodyStates[handle.index];
	const bool interpolate = rigidBodyComp.interpolate && rigidBodyComp.type != RigidBody2DComponent::BodyType::STATIC;
	if (interpolate == state.interpolate)
		return;
	state.interpolate = interpolate;
	m_InterpolatedChanged = true;
	Snap(handle);

	// Drawn from now on where physics last put it
	if (!interpolate && state.drawn)
	{
		state.drawn = false;
		const TransformComponent* transformComp = m_Scene->GetRegistry().try_get<TransformComponent>(state.entity);
		if (transformComp && transformComp->GetVersion() == state.transformVersion)
			WriteTransform(handle.index, state.position, state.angle);
	}
}

void PhysicsEngine2D::Snap(const PhysicsBodyHandle& handle)
{
	const b2Body* body = GetBody(handle);
	if (!body)
		return;
	BodyState& state = m_BodyStates[handle.index];
	state.position = state.previousPosition = Vector2f(body->GetPosition().x, body->GetPosition().y);
	state.angle = state.previousAngle = body->GetAngle();
}

void PhysicsEngine2D::PushMovedTransforms()
{
	PROFILE_FUNCTION();
	entt::registry& registry = m_Scene->GetRegistry();
	for (uint32_t index = 0; index < (uint32_t)m_BodyStates.size(); ++index)
	{
		BodyState& state = m_BodyStates[index];
		if (state.entity == entt::null)
			continue;
		const TransformComponent* transformComp = registry.try_get<TransformComponent>(state.entity);
		if (!transformComp || transformComp->GetVersion() == state.transformVersion)
			continue;
		state.transformVersion = transformComp->GetVersion();

		b2Body* body = m_Bodies.Get(m_Bodies.At(index));
		const b2Vec2 position(transformComp->GetPosition().x, transformComp->GetPosition().y);
		const float angle = transformComp->GetAngle2D();
		if (!body || (body->GetPosition() == position && body->GetAngle() == angle))
			continue;

		// Keeps its velocity
		body->SetTransform(position, angle);
		body->SetAwake(true);
		state.readBack = true;
		Snap(m_Bodies.At(index));
		for (b2ContactEdge* edge = body->GetContactList(); edge; edge = edge->next)
			edge->other->SetAwake(true);
	}
}

void PhysicsEngine2D::RecordTransform(const PhysicsBodyHandle& handle, const TransformComponent& transformComp)
{
	if (GetBody(handle))
		m_BodyStates[handle.index].transformVersion = transformComp.GetVersion();
}

void PhysicsEngine2D::ApplyRigidBodySettings(RigidBody2DComponent& rigidBodyComp)
{
	b2Body* body = GetBody(rigidBodyComp.runtimeBody);
	if (!body)
		return;

	// Change the existing body's type; re-initialising would leave the old body behind in the world
	b2BodyType bodyType = (b2BodyType)GetRigidBodyBox2DType(rigidBodyComp.type);
	if (body->GetType() != bodyType)
		body->SetType(bodyType);

	if (rigidBodyComp.type == RigidBody2DComponent::BodyType::DYNAMIC)
	{
		body->SetFixedRotation(rigidBodyComp.fixedRotation);
		body->SetAngularDamping(rigidBodyComp.angularDamping);
		body->SetLinearDamping(rigidBodyComp.linearDamping);
		body->SetGravityScale(rigidBodyComp.gravityScale);
	}
	SetInterpolated(rigidBodyComp.runtimeBody, rigidBodyComp);
}

void PhysicsEngine2D::RebuildBody(Entity entity)
{
	PROFILE_FUNCTION();
	entt::registry& registry = m_Scene->GetRegistry();
	b2Body* body = FindBody(*this, registry, entity.GetHandle());
	if (!body)
		return;

	const b2Vec2 linearVelocity = body->GetLinearVelocity();
	const float angularVelocity = body->GetAngularVelocity();
	// Box2D destroys every joint to the body with it, including other entities'
	const std::vector<entt::entity> owners = GetJointOwners(body);

	DestroyBody(body);
	ClearBodyPointers(registry, entity.GetHandle());
	InitializeBody(entity);
	CreateJoints(entity);
	for (entt::entity owner : owners)
	{
		if (registry.valid(owner))
			CreateJoints({ owner, m_Scene });
	}

	if (b2Body* rebuilt = FindBody(*this, registry, entity.GetHandle()))
	{
		rebuilt->SetLinearVelocity(linearVelocity);
		rebuilt->SetAngularVelocity(angularVelocity);
	}
}

void PhysicsEngine2D::OnRender()
{
	PROFILE_FUNCTION();
	if (m_Box2DDraw)
		m_Box2DWorld->DebugDraw();
}

void PhysicsEngine2D::RemoveOldContacts()
{
	PROFILE_FUNCTION();
	m_Contacts.RemoveEnded();
}

void PhysicsEngine2D::InitializeEntity(Entity root)
{
	InitializeEntities({ root });
}

void PhysicsEngine2D::InitializeEntities(const std::vector<Entity>& roots)
{
	PROFILE_FUNCTION();
	// Collected first, as initialising unparents rigid bodies
	std::vector<Entity> entities = roots;
	for (size_t i = 0; i < entities.size(); ++i)
	{
		std::vector<Entity> children = SceneGraph::GetChildren(entities[i]);
		entities.insert(entities.end(), children.begin(), children.end());
	}

	for (Entity& entity : entities)
		InitializeBody(entity);
	// After every body, so a joint finds its target's wherever it is
	for (Entity& entity : entities)
		CreateJoints(entity);
}

void PhysicsEngine2D::InitializeBody(Entity entity)
{
	PROFILE_FUNCTION();
	entt::registry& registry = m_Scene->GetRegistry();
	if (!entity.HasComponent<TransformComponent>() || FindBody(*this, registry, entity.GetHandle()))
		return;

	b2Body* body = nullptr;
	PhysicsBodyHandle bodyHandle;
	TransformComponent& transformComp = entity.GetComponent<TransformComponent>();

	HierarchyComponent* hierarchyComp = entity.TryGetComponent<HierarchyComponent>();
	const entt::entity parent = hierarchyComp ? hierarchyComp->parent : entt::null;

	// Rigid bodies leave the scene graph so physics can move them, keeping their place in the world
	if (parent != entt::null && entity.HasComponent<RigidBody2DComponent>())
	{
		Pose2D pose = GetWorldPose(registry, entity.GetHandle());
		SceneGraph::Unparent(entity);
		transformComp.SetPosition(pose.position);
		transformComp.SetAngle2D(pose.angle);
		transformComp.SetScale(Vector3f(pose.scale.x, pose.scale.y, transformComp.GetScale().z));
	}

	if (RigidBody2DComponent* rigidBodyComp = entity.TryGetComponent<RigidBody2DComponent>())
	{
		b2BodyDef bodyDef;
		bodyDef.type = (b2BodyType)GetRigidBodyBox2DType(rigidBodyComp->type);
		bodyDef.position = b2Vec2(transformComp.GetPosition().x, transformComp.GetPosition().y);
		bodyDef.angle = transformComp.GetAngle2D();

		if (rigidBodyComp->type == RigidBody2DComponent::BodyType::DYNAMIC)
		{
			bodyDef.fixedRotation = rigidBodyComp->fixedRotation;
			bodyDef.angularDamping = rigidBodyComp->angularDamping;
			bodyDef.linearDamping = rigidBodyComp->linearDamping;
			bodyDef.gravityScale = rigidBodyComp->gravityScale;
		}

		body = m_Box2DWorld->CreateBody(&bodyDef);
		bodyHandle = AddBody(body, entity.GetHandle());
		rigidBodyComp->runtimeBody = bodyHandle;
		SetInterpolated(bodyHandle, *rigidBodyComp);
	}
	else if (entity.HasComponent<COLLIDER_COMPONENTS>())
	{
		if (parent != entt::null)
		{
			ENGINE_WARN("{0} has a collider but no Rigid Body 2D, so it has no physics body while it has a parent", entity.GetName());
			return;
		}

		b2BodyDef bodyDef;
		bodyDef.type = b2BodyType::b2_kinematicBody;
		bodyDef.position = b2Vec2(transformComp.GetPosition().x, transformComp.GetPosition().y);
		bodyDef.angle = transformComp.GetAngle2D();
		body = m_Box2DWorld->CreateBody(&bodyDef);
		bodyHandle = AddBody(body, entity.GetHandle());
	}
	else
	{
		return;
	}

	// Its script is sent the contacts of shapes made while it listens for them
	LuaScriptComponent* luaScriptComponent = entity.TryGetComponent<LuaScriptComponent>();
	const bool reportsContacts = luaScriptComponent && luaScriptComponent->IsContactListener();
	auto createFixture = [&](b2FixtureDef& fixtureDef)
		{
			fixtureDef.userData.pointer = AddShape(entity.GetHandle(), reportsContacts);
			body->CreateFixture(&fixtureDef);
		};

	if (entity.HasComponent<BoxCollider2DComponent>())
	{
		auto& boxColliderComp = entity.GetComponent<BoxCollider2DComponent>();

		constexpr float MinBoxSize = 0.001f;

		if (std::abs(boxColliderComp.size.x) <= MinBoxSize)
			boxColliderComp.size.x = MinBoxSize;
		if (std::abs(boxColliderComp.size.y) <= MinBoxSize)
			boxColliderComp.size.y = MinBoxSize;

		b2PolygonShape boxShape;
		boxShape.SetAsBox(abs(boxColliderComp.size.x * transformComp.GetScale().x), abs(boxColliderComp.size.y * transformComp.GetScale().y),
			b2Vec2(boxColliderComp.offset.x, boxColliderComp.offset.y),
			0.0f);

		b2FixtureDef fixtureDef;
		fixtureDef.shape = &boxShape;
		fixtureDef.isSensor = boxColliderComp.isTrigger;
		SetCollisionFilter(fixtureDef, boxColliderComp.layer, boxColliderComp.mask);
		SetPhysicsMaterial(fixtureDef, boxColliderComp.physicsMaterial);

		createFixture(fixtureDef);

		boxColliderComp.runtimeBody = bodyHandle;
	}

	if (entity.HasComponent<CircleCollider2DComponent>())
	{
		auto& circleColliderComp = entity.GetComponent<CircleCollider2DComponent>();

		b2CircleShape circleShape;
		circleShape.m_radius = abs(circleColliderComp.radius * std::max(transformComp.GetScale().x, transformComp.GetScale().y));
		circleShape.m_p.Set(circleColliderComp.offset.x, circleColliderComp.offset.y);

		b2FixtureDef fixtureDef;
		fixtureDef.shape = &circleShape;
		fixtureDef.isSensor = circleColliderComp.isTrigger;
		SetCollisionFilter(fixtureDef, circleColliderComp.layer, circleColliderComp.mask);
		SetPhysicsMaterial(fixtureDef, circleColliderComp.physicsMaterial);

		createFixture(fixtureDef);
		circleColliderComp.runtimeBody = bodyHandle;
	}

	if (entity.HasComponent<PolygonCollider2DComponent>())
	{
		auto& polygonColliderComp = entity.GetComponent<PolygonCollider2DComponent>();

		std::vector<uint32_t> polygonIndices;
		if (Triangulation::Triangulate(polygonColliderComp.vertices, polygonIndices))
		{
			for (size_t i = 0; i < polygonIndices.size(); i += 3)
			{
				b2PolygonShape polygonShape;
				b2Vec2 vertices[3];

				for (size_t j = 0; j < 3; j++)
				{
					vertices[j] = b2Vec2(polygonColliderComp.vertices[polygonIndices[i + j]].x * transformComp.GetScale().x + polygonColliderComp.offset.x,
						polygonColliderComp.vertices[polygonIndices[i + j]].y * transformComp.GetScale().y + polygonColliderComp.offset.y);
				}
				polygonShape.Set(vertices, 3);

				b2FixtureDef fixtureDef;
				fixtureDef.shape = &polygonShape;
				fixtureDef.isSensor = polygonColliderComp.isTrigger;
				SetCollisionFilter(fixtureDef, polygonColliderComp.layer, polygonColliderComp.mask);
				SetPhysicsMaterial(fixtureDef, polygonColliderComp.physicsMaterial);


				createFixture(fixtureDef);

				polygonColliderComp.runtimeBody = bodyHandle;
			}
		}
	}

	if (entity.HasComponent<CapsuleCollider2DComponent>())
	{
		auto& capsuleColliderComp = entity.GetComponent<CapsuleCollider2DComponent>();
		capsuleColliderComp.runtimeBody = bodyHandle;
		if (capsuleColliderComp.direction == CapsuleCollider2DComponent::Direction::Vertical)
		{
			float scaledHeight = abs(capsuleColliderComp.height * transformComp.GetScale().y);
			float scaledRadius = abs(capsuleColliderComp.radius * transformComp.GetScale().x);
			float halfHeight = scaledHeight / 2.0f;
			float diameter = (2.0f * scaledRadius);
			if (scaledHeight < diameter)
				halfHeight = scaledRadius;
			b2CircleShape topShape;
			topShape.m_radius = scaledRadius;
			topShape.m_p.Set(capsuleColliderComp.offset.x, capsuleColliderComp.offset.y + halfHeight - scaledRadius);

			b2FixtureDef topCircleFixtureDef;
			topCircleFixtureDef.shape = &topShape;
			topCircleFixtureDef.isSensor = capsuleColliderComp.isTrigger;
			SetCollisionFilter(topCircleFixtureDef, capsuleColliderComp.layer, capsuleColliderComp.mask);

			SetPhysicsMaterial(topCircleFixtureDef, capsuleColliderComp.physicsMaterial);
			createFixture(topCircleFixtureDef);

			if (scaledHeight > diameter)
			{
				b2CircleShape bottomShape;
				bottomShape.m_radius = scaledRadius;
				bottomShape.m_p.Set(capsuleColliderComp.offset.x, capsuleColliderComp.offset.y - halfHeight + scaledRadius);

				b2FixtureDef bottomCircleFixtureDef;
				bottomCircleFixtureDef.shape = &bottomShape;
				bottomCircleFixtureDef.isSensor = capsuleColliderComp.isTrigger;
				SetCollisionFilter(bottomCircleFixtureDef, capsuleColliderComp.layer, capsuleColliderComp.mask);
				SetPhysicsMaterial(bottomCircleFixtureDef, capsuleColliderComp.physicsMaterial);
				createFixture(bottomCircleFixtureDef);

				b2PolygonShape rectShape;
				rectShape.SetAsBox(scaledRadius, halfHeight - scaledRadius,
					b2Vec2(capsuleColliderComp.offset.x, capsuleColliderComp.offset.y), 0.0f);

				b2FixtureDef rectFixtureDef;
				rectFixtureDef.shape = &rectShape;
				rectFixtureDef.isSensor = capsuleColliderComp.isTrigger;
				SetCollisionFilter(rectFixtureDef, capsuleColliderComp.layer, capsuleColliderComp.mask);
				SetPhysicsMaterial(rectFixtureDef, capsuleColliderComp.physicsMaterial);
				createFixture(rectFixtureDef);
			}
		}
		else
		{
			float scaledHeight = abs(capsuleColliderComp.height * transformComp.GetScale().x);
			float scaledRadius = abs(capsuleColliderComp.radius * transformComp.GetScale().y);
			float halfHeight = scaledHeight / 2.0f;
			float diameter = (2.0f * scaledRadius);
			if (scaledHeight < diameter)
				halfHeight = scaledRadius;
			b2CircleShape topShape;
			topShape.m_radius = scaledRadius;
			topShape.m_p.Set(capsuleColliderComp.offset.x + halfHeight - scaledRadius, capsuleColliderComp.offset.y);

			b2FixtureDef topCircleFixtureDef;
			topCircleFixtureDef.shape = &topShape;
			topCircleFixtureDef.isSensor = capsuleColliderComp.isTrigger;
			SetCollisionFilter(topCircleFixtureDef, capsuleColliderComp.layer, capsuleColliderComp.mask);

			SetPhysicsMaterial(topCircleFixtureDef, capsuleColliderComp.physicsMaterial);
			createFixture(topCircleFixtureDef);

			if (scaledHeight - diameter > 0)
			{
				b2CircleShape bottomShape;
				bottomShape.m_radius = scaledRadius;
				bottomShape.m_p.Set(capsuleColliderComp.offset.x - halfHeight + scaledRadius, capsuleColliderComp.offset.y);

				b2FixtureDef bottomCircleFixtureDef;
				bottomCircleFixtureDef.shape = &bottomShape;
				bottomCircleFixtureDef.isSensor = capsuleColliderComp.isTrigger;
				SetCollisionFilter(bottomCircleFixtureDef, capsuleColliderComp.layer, capsuleColliderComp.mask);
				SetPhysicsMaterial(bottomCircleFixtureDef, capsuleColliderComp.physicsMaterial);
				createFixture(bottomCircleFixtureDef);

				b2PolygonShape rectShape;
				rectShape.SetAsBox(halfHeight - scaledRadius, scaledRadius,
					b2Vec2(capsuleColliderComp.offset.x, capsuleColliderComp.offset.y), 0.0f);

				b2FixtureDef rectFixtureDef;
				rectFixtureDef.shape = &rectShape;
				rectFixtureDef.isSensor = capsuleColliderComp.isTrigger;
				SetCollisionFilter(rectFixtureDef, capsuleColliderComp.layer, capsuleColliderComp.mask);
				SetPhysicsMaterial(rectFixtureDef, capsuleColliderComp.physicsMaterial);
				createFixture(rectFixtureDef);
			}
		}
	}

	if (EdgeCollider2DComponent* edgeColliderComp = entity.TryGetComponent<EdgeCollider2DComponent>())
	{
		edgeColliderComp->runtimeBody = bodyHandle;
		const Vector3f& scale = transformComp.GetScale();
		std::vector<b2Vec2> points;
		for (const Vector2f& point : edgeColliderComp->points)
		{
			const b2Vec2 scaled(point.x * scale.x + edgeColliderComp->offset.x, point.y * scale.y + edgeColliderComp->offset.y);
			// Box2D asserts on points closer than this
			if (points.empty() || b2DistanceSquared(points.back(), scaled) > b2_linearSlop * b2_linearSlop)
				points.push_back(scaled);
		}
		if (edgeColliderComp->loop && points.size() > 1 && b2DistanceSquared(points.back(), points.front()) <= b2_linearSlop * b2_linearSlop)
			points.pop_back();

		const size_t needed = edgeColliderComp->loop ? 3 : 2;
		if (points.size() < needed)
		{
			ENGINE_WARN("{0}'s Edge Collider 2D needs at least {1} points apart from each other, so it has no edges", entity.GetName(), needed);
		}
		else
		{
			// Box2D's chains collide from the right; a mirrored entity's points already run the other way
			if (scale.x * scale.y >= 0.0f)
				std::reverse(points.begin(), points.end());

			b2ChainShape chainShape;
			if (edgeColliderComp->loop)
				chainShape.CreateLoop(points.data(), (int32)points.size());
			else
			{
				const b2Vec2 previous = points.front() + (points.front() - points[1]);
				const b2Vec2 next = points.back() + (points.back() - points[points.size() - 2]);
				chainShape.CreateChain(points.data(), (int32)points.size(), previous, next);
			}

			b2FixtureDef fixtureDef;
			fixtureDef.shape = &chainShape;
			fixtureDef.isSensor = edgeColliderComp->isTrigger;
			SetCollisionFilter(fixtureDef, edgeColliderComp->layer, edgeColliderComp->mask);
			SetPhysicsMaterial(fixtureDef, edgeColliderComp->physicsMaterial);
			createFixture(fixtureDef);
		}
	}

	if (TilemapComponent* tilemapComp = entity.TryGetComponent<TilemapComponent>();
		tilemapComp && tilemapComp->tileset && tilemapComp->tileset->HasCollision())
	{
		CreateTilemapShapes(entity, *tilemapComp, body, reportsContacts);
		tilemapComp->runtimeBody = bodyHandle;
		tilemapComp->collisionChanged = false;
	}

	// The parent before a rigid body is unparented; joints are made once every body exists
	ForEachJoint<JOINT_COMPONENTS, Rope2DComponent>(registry, entity.GetHandle(), [parent](Joint2D& jointComp) { jointComp.parent = parent; });
}

void PhysicsEngine2D::CreateTilemapShapes(Entity entity, TilemapComponent& tilemapComp, b2Body* body, bool reportsContacts)
{
	PROFILE_FUNCTION();
	if (tilemapComp.orientation == TilemapComponent::Orientation::staggered)
	{
		ENGINE_WARN("{0} is a staggered tilemap, which has no collision yet", entity.GetName());
		return;
	}

	const Vector3f& scale = entity.GetComponent<TransformComponent>().GetScale();
	const float scaleX = scale.x;
	const float scaleY = scale.y;
	// A mirrored tilemap turns its outlines inside out, so they're reversed
	const bool mirrored = scaleX * scaleY < 0.0f;
	const bool isometric = tilemapComp.orientation == TilemapComponent::Orientation::isometric;
	const bool hexagonal = tilemapComp.orientation == TilemapComponent::Orientation::hexagonal;
	const Vector2f hexSize = tilemapComp.GetHexSize();
	const Vector2f hexSpriteSize = tilemapComp.GetHexSpriteSize();
	Ref<PhysicsMaterial> defaultPhysicsMaterial = PhysicsMaterial::GetDefaultPhysicsMaterial();

	// Grid space (column, row; 1 unit per tile) to body space; isometric matches TilemapComponent::CellToLocal
	auto gridToBody = [&](float x, float y)
		{
			if (isometric)
				return b2Vec2((x - y) * 0.5f * scaleX, -(x + y) * 0.25f * scaleY);
			return b2Vec2(x * scaleX, -y * scaleY);
		};

	auto hexCentre = [&](uint32_t column, uint32_t row)
		{
			Vector2f centre = tilemapComp.HexToWorld(column, row);
			return b2Vec2(centre.x * scaleX, centre.y * scaleY);
		};

	// Tileset polygon vertices are 0-1 across the tile's sprite, y down from its top left
	auto spriteToBody = [&](uint32_t column, uint32_t row, const Vector2f& vertex)
		{
			if (hexagonal)
			{
				b2Vec2 spriteTopLeft = hexCentre(column, row) + b2Vec2(-0.5f * hexSpriteSize.x * scaleX, (hexSpriteSize.y - 0.5f * hexSize.y) * scaleY);
				return spriteTopLeft + b2Vec2(vertex.x * hexSpriteSize.x * scaleX, -vertex.y * hexSpriteSize.y * scaleY);
			}
			if (isometric)
			{
				b2Vec2 spriteTopLeft = gridToBody((float)column, (float)row) + b2Vec2(-0.5f * scaleX, 0.5f * scaleY);
				return spriteTopLeft + b2Vec2(vertex.x * scaleX, -vertex.y * scaleY);
			}
			return gridToBody(column + vertex.x, row + vertex.y);
		};

	// TileOutlines' lattice, which has y up, in body space
	auto latticeToBody = [&](const TileOutlines::Point& point)
		{
			if (hexagonal)
				return b2Vec2(point.x * 0.25f * hexSize.x * scaleX, point.y * 0.5f * hexSize.y * scaleY);
			return gridToBody((float)point.x, -(float)point.y);
		};

	auto addFixture = [&](const b2Shape& shape, bool oneWay)
		{
			b2FixtureDef fixtureDef;
			fixtureDef.shape = &shape;
			fixtureDef.isSensor = tilemapComp.isTrigger;
			SetCollisionFilter(fixtureDef, tilemapComp.layer, tilemapComp.mask);
			fixtureDef.density = defaultPhysicsMaterial->GetDensity();
			fixtureDef.friction = defaultPhysicsMaterial->GetFriction();
			fixtureDef.restitution = defaultPhysicsMaterial->GetRestitution();
			const uint32_t id = AddShape(entity.GetHandle(), reportsContacts);
			fixtureDef.userData.pointer = id;
			if (m_OneWayShapes.size() <= id)
				m_OneWayShapes.resize(id + 1, false);
			m_OneWayShapes[id] = oneWay;
			body->CreateFixture(&fixtureDef);
		};

	// The whole tile: its square, its ground diamond on isometric maps, or its hex
	auto addFilledTile = [&](uint32_t column, uint32_t row)
		{
			const TileOutlines::Cell cell = hexagonal ? TileOutlines::Hex((int32_t)column, (int32_t)row) : TileOutlines::Square((int32_t)column, (int32_t)row);
			std::vector<b2Vec2> corners;
			for (const TileOutlines::Point& point : cell)
				corners.push_back(latticeToBody(point));
			b2PolygonShape shape;
			shape.Set(corners.data(), (int32)corners.size());
			addFixture(shape, false);
		};

	// Bodies collide from the right of a Box2D chain's direction
	auto addOpenChain = [&](std::vector<b2Vec2> points)
		{
			if (mirrored)
				std::reverse(points.begin(), points.end());
			const b2Vec2 previous = points.front() + (points.front() - points[1]);
			const b2Vec2 next = points.back() + (points.back() - points[points.size() - 2]);
			b2ChainShape chain;
			chain.CreateChain(points.data(), (int32)points.size(), previous, next);
			addFixture(chain, true);
		};

	bool warnedOneWay = false;
	std::vector<TileOutlines::Cell> solidCells;
	for (uint32_t row = 0; row < tilemapComp.tiles.size(); row++)
	{
		// The start of the current run of one-way tiles in this row, or -1
		int32_t oneWayStart = -1;
		auto endOneWayRun = [&](int32_t end)
			{
				if (oneWayStart < 0)
					return;
				// Right to left, so bodies collide from above
				addOpenChain({ latticeToBody({ end, -(int32_t)row }), latticeToBody({ oneWayStart, -(int32_t)row }) });
				oneWayStart = -1;
			};

		for (uint32_t column = 0; column < tilemapComp.tiles[row].size(); column++)
		{
			uint32_t index = tilemapComp.tiles[row][column];
			const Tile* tile = (index == 0 || index - 1 >= tilemapComp.tileset->GetNumberOfTiles()) ? nullptr : &tilemapComp.tileset->GetTile(index - 1);
			const Tile::CollisionShape shape = tile ? tile->GetCollisionShape() : Tile::CollisionShape::None;
			bool oneWay = shape == Tile::CollisionShape::Rect && tile->IsOneWay() && !tilemapComp.isTrigger;
			if (oneWay && isometric)
			{
				if (!warnedOneWay)
					ENGINE_WARN("{0} is isometric, which has no up, so its one-way tiles are solid", entity.GetName());
				warnedOneWay = true;
				oneWay = false;
			}

			if (!(oneWay && !hexagonal))
				endOneWayRun((int32_t)column);

			if (shape == Tile::CollisionShape::Rect)
			{
				if (tilemapComp.isTrigger)
					addFilledTile(column, row);
				else if (oneWay && hexagonal)
				{
					// A hex's flat top, right to left
					const TileOutlines::Cell hex = TileOutlines::Hex((int32_t)column, (int32_t)row);
					addOpenChain({ latticeToBody(hex[1]), latticeToBody(hex[2]) });
				}
				else if (oneWay)
				{
					if (oneWayStart < 0)
						oneWayStart = (int32_t)column;
				}
				else
					solidCells.push_back(hexagonal ? TileOutlines::Hex((int32_t)column, (int32_t)row) : TileOutlines::Square((int32_t)column, (int32_t)row));
			}
			else if (shape == Tile::CollisionShape::Polygon)
			{
				const std::vector<Vector2f>& vertices = tile->GetVertices();
				std::vector<uint32_t> polygonIndices;
				if (Triangulation::Triangulate(vertices, polygonIndices))
				{
					for (size_t k = 0; k + 2 < polygonIndices.size(); k += 3)
					{
						b2Vec2 triangle[3];
						for (size_t l = 0; l < 3; l++)
							triangle[l] = spriteToBody(column, row, vertices[polygonIndices[k + l]]);

						b2PolygonShape polygonShape;
						polygonShape.Set(triangle, 3);
						addFixture(polygonShape, false);
					}
				}
			}
		}
		endOneWayRun((int32_t)tilemapComp.tiles[row].size());
	}

	// Each outline has the tiles on its left, so bodies outside it collide with it
	for (const TileOutlines::Outline& outline : TileOutlines::Build(solidCells))
	{
		std::vector<b2Vec2> points;
		points.reserve(outline.size());
		for (const TileOutlines::Point& point : outline)
			points.push_back(latticeToBody(point));
		if (mirrored)
			std::reverse(points.begin(), points.end());
		b2ChainShape chain;
		chain.CreateLoop(points.data(), (int32)points.size());
		addFixture(chain, false);
	}
}

bool PhysicsEngine2D::IsOneWay(const b2Fixture* fixture) const
{
	const uint32_t id = (uint32_t)fixture->GetUserData().pointer;
	return id < m_OneWayShapes.size() && m_OneWayShapes[id];
}

bool PhysicsEngine2D::PassesThroughOneWay(b2Contact* contact)
{
	b2Fixture* platform = contact->GetFixtureA();
	b2Fixture* other = contact->GetFixtureB();
	int32 edgeIndex = contact->GetChildIndexA();
	if (!IsOneWay(platform))
	{
		std::swap(platform, other);
		edgeIndex = contact->GetChildIndexB();
		if (!IsOneWay(platform))
			return false;
	}

	// Until it stops touching, so it isn't pushed back up out of the middle
	if (m_PassingThrough.count(contact))
		return true;

	b2EdgeShape edge;
	static_cast<const b2ChainShape*>(platform->GetShape())->GetChildEdge(&edge, edgeIndex);
	const b2Body* platformBody = platform->GetBody();
	const b2Body* otherBody = other->GetBody();
	const b2Vec2 along = edge.m_vertex2 - edge.m_vertex1;
	b2Vec2 up = platformBody->GetWorldVector(b2Vec2(along.y, -along.x));
	up.Normalize();
	const b2Vec2 top = platformBody->GetWorldPoint(edge.m_vertex1);

	const b2Vec2 centre = otherBody->GetWorldCenter();
	const b2Vec2 velocity = otherBody->GetLinearVelocityFromWorldPoint(centre) - platformBody->GetLinearVelocityFromWorldPoint(centre);
	// Faster than this is moving up through it, rather than resting on it
	const float risingSpeed = 0.01f;
	if (b2Dot(centre - top, up) < 0.0f || b2Dot(velocity, up) > risingSpeed)
	{
		m_PassingThrough.insert(contact);
		return true;
	}
	return false;
}

namespace
{
	const char* JointName(const WeldJoint2DComponent&) { return "Weld Joint 2D"; }
	const char* JointName(const DistanceJoint2DComponent&) { return "Distance Joint 2D"; }
	const char* JointName(const RevoluteJoint2DComponent&) { return "Revolute Joint 2D"; }
	const char* JointName(const PrismaticJoint2DComponent&) { return "Prismatic Joint 2D"; }
	const char* JointName(const WheelJoint2DComponent&) { return "Wheel Joint 2D"; }
	const char* JointName(const TargetJoint2DComponent&) { return "Target Joint 2D"; }

	// Lower first; a mirrored joint's range is turned the other way
	std::pair<float, float> Range(float lower, float upper, bool mirrored = false)
	{
		if (lower > upper)
			std::swap(lower, upper);
		if (mirrored)
			return { -upper, -lower };
		return { lower, upper };
	}

	void ApplySettings(b2Joint& joint, const WeldJoint2DComponent& jointComp)
	{
		b2WeldJoint& weld = static_cast<b2WeldJoint&>(joint);
		weld.SetStiffness(jointComp.stiffness);
		weld.SetDamping(jointComp.damping);
	}

	void ApplySettings(b2Joint& joint, const DistanceJoint2DComponent& jointComp)
	{
		b2DistanceJoint& distance = static_cast<b2DistanceJoint&>(joint);
		// Length 0 keeps the length taken when the joint was made
		if (jointComp.length > 0.0f)
			distance.SetLength(jointComp.length);
		// Box2D holds the length rigidly only when the limits meet; otherwise it's free between them
		const bool rigid = jointComp.frequency <= 0.0f && jointComp.minLength <= 0.0f && jointComp.maxLength <= 0.0f;
		const float minLength = rigid ? distance.GetLength() : jointComp.minLength;
		const float maxLength = rigid ? distance.GetLength() : (jointComp.maxLength > 0.0f ? jointComp.maxLength : FLT_MAX);
		// Each clamps to the other, so the minimum is lowered out of the way first
		distance.SetMinLength(0.0f);
		distance.SetMaxLength(maxLength);
		distance.SetMinLength(minLength);
		float stiffness = 0.0f;
		float damping = 0.0f;
		b2LinearStiffness(stiffness, damping, jointComp.frequency, jointComp.dampingRatio, joint.GetBodyA(), joint.GetBodyB());
		distance.SetStiffness(stiffness);
		distance.SetDamping(damping);
	}

	void ApplySettings(b2Joint& joint, const RevoluteJoint2DComponent& jointComp)
	{
		b2RevoluteJoint& revolute = static_cast<b2RevoluteJoint&>(joint);
		const auto [lower, upper] = Range(jointComp.lowerAngle, jointComp.upperAngle, jointComp.mirrored);
		revolute.SetLimits(lower, upper);
		revolute.EnableLimit(jointComp.enableLimit);
		revolute.SetMotorSpeed(jointComp.mirrored ? -jointComp.motorSpeed : jointComp.motorSpeed);
		revolute.SetMaxMotorTorque(jointComp.maxMotorTorque);
		revolute.EnableMotor(jointComp.enableMotor);
	}

	void ApplySettings(b2Joint& joint, const PrismaticJoint2DComponent& jointComp)
	{
		b2PrismaticJoint& prismatic = static_cast<b2PrismaticJoint&>(joint);
		const auto [lower, upper] = Range(jointComp.lowerTranslation, jointComp.upperTranslation);
		prismatic.SetLimits(lower, upper);
		prismatic.EnableLimit(jointComp.enableLimit);
		prismatic.SetMotorSpeed(jointComp.motorSpeed);
		prismatic.SetMaxMotorForce(jointComp.maxMotorForce);
		prismatic.EnableMotor(jointComp.enableMotor);
	}

	void ApplySettings(b2Joint& joint, const WheelJoint2DComponent& jointComp)
	{
		b2WheelJoint& wheel = static_cast<b2WheelJoint&>(joint);
		float stiffness = 0.0f;
		float damping = 0.0f;
		b2LinearStiffness(stiffness, damping, jointComp.frequency, jointComp.dampingRatio, joint.GetBodyA(), joint.GetBodyB());
		wheel.SetStiffness(stiffness);
		wheel.SetDamping(damping);
		const auto [lower, upper] = Range(jointComp.lowerTranslation, jointComp.upperTranslation);
		wheel.SetLimits(lower, upper);
		wheel.EnableLimit(jointComp.enableLimit);
		wheel.SetMotorSpeed(jointComp.mirrored ? -jointComp.motorSpeed : jointComp.motorSpeed);
		wheel.SetMaxMotorTorque(jointComp.maxMotorTorque);
		wheel.EnableMotor(jointComp.enableMotor);
	}

	void ApplySettings(b2Joint& joint, const TargetJoint2DComponent& jointComp)
	{
		b2MouseJoint& mouse = static_cast<b2MouseJoint&>(joint);
		mouse.SetTarget(b2Vec2(jointComp.target.x, jointComp.target.y));
		mouse.SetMaxForce(jointComp.maxForce);
		float stiffness = 0.0f;
		float damping = 0.0f;
		b2LinearStiffness(stiffness, damping, jointComp.frequency, jointComp.dampingRatio, joint.GetBodyA(), joint.GetBodyB());
		mouse.SetStiffness(stiffness);
		mouse.SetDamping(damping);
	}
}

// Where a joint goes, once both its bodies are known. Body A is the connected body and B this entity's, so
// angles, translations and motors are this body's relative to the connected one
struct PhysicsEngine2D::JointPlacement
{
	b2Body* body = nullptr;
	b2Body* connected = nullptr;
	// The static body for joints to the world
	b2Body* world = nullptr;
	// The anchor in the world
	b2Vec2 anchor;
	Vector2f scale = Vector2f(1.0f, 1.0f);
	// The world's is 1
	Vector2f connectedScale = Vector2f(1.0f, 1.0f);

	// A direction in this entity's local space, in the world
	b2Vec2 WorldAxis(const Vector2f& axis) const
	{
		b2Vec2 local(axis.x * scale.x, axis.y * scale.y);
		if (local.Normalize() < b2_epsilon)
			local.Set(1.0f, 0.0f);
		return body->GetWorldVector(local);
	}
};

namespace
{
	using JointPlacement = PhysicsEngine2D::JointPlacement;

	b2Joint* MakeJoint(b2World& world, const WeldJoint2DComponent& jointComp, const JointPlacement& placement)
	{
		b2WeldJointDef jointDef;
		jointDef.Initialize(placement.connected, placement.body, placement.anchor);
		jointDef.collideConnected = jointComp.collideConnected;
		return world.CreateJoint(&jointDef);
	}

	b2Joint* MakeJoint(b2World& world, const DistanceJoint2DComponent& jointComp, const JointPlacement& placement)
	{
		const b2Vec2 connectedAnchor = placement.connected->GetWorldPoint(
			b2Vec2(jointComp.connectedAnchor.x * placement.connectedScale.x, jointComp.connectedAnchor.y * placement.connectedScale.y));
		b2DistanceJointDef jointDef;
		jointDef.bodyA = placement.connected;
		jointDef.bodyB = placement.body;
		jointDef.localAnchorA = placement.connected->GetLocalPoint(connectedAnchor);
		jointDef.localAnchorB = placement.body->GetLocalPoint(placement.anchor);
		jointDef.length = jointComp.length > 0.0f ? jointComp.length : (placement.anchor - connectedAnchor).Length();
		jointDef.collideConnected = jointComp.collideConnected;
		return world.CreateJoint(&jointDef);
	}

	b2Joint* MakeJoint(b2World& world, const RevoluteJoint2DComponent& jointComp, const JointPlacement& placement)
	{
		b2RevoluteJointDef jointDef;
		jointDef.Initialize(placement.connected, placement.body, placement.anchor);
		jointDef.collideConnected = jointComp.collideConnected;
		return world.CreateJoint(&jointDef);
	}

	b2Joint* MakeJoint(b2World& world, const PrismaticJoint2DComponent& jointComp, const JointPlacement& placement)
	{
		b2PrismaticJointDef jointDef;
		jointDef.Initialize(placement.connected, placement.body, placement.anchor, placement.WorldAxis(jointComp.axis));
		jointDef.collideConnected = jointComp.collideConnected;
		return world.CreateJoint(&jointDef);
	}

	b2Joint* MakeJoint(b2World& world, const WheelJoint2DComponent& jointComp, const JointPlacement& placement)
	{
		b2WheelJointDef jointDef;
		jointDef.Initialize(placement.connected, placement.body, placement.anchor, placement.WorldAxis(jointComp.axis));
		jointDef.collideConnected = jointComp.collideConnected;
		return world.CreateJoint(&jointDef);
	}

	// Against the world's body, whatever the parent; Box2D holds the body where the target is when it's made
	b2Joint* MakeJoint(b2World& world, TargetJoint2DComponent& jointComp, const JointPlacement& placement)
	{
		b2MouseJointDef jointDef;
		jointDef.bodyA = placement.world;
		jointDef.bodyB = placement.body;
		jointDef.target = placement.anchor;
		if (jointComp.startAtAnchor && !jointComp.targetStarted)
			jointComp.target = Vector2f(placement.anchor.x, placement.anchor.y);
		jointComp.targetStarted = true;
		return world.CreateJoint(&jointDef);
	}
}

void PhysicsEngine2D::CreateJoints(Entity entity)
{
	ForEachJoint<JOINT_COMPONENTS>(m_Scene->GetRegistry(), entity.GetHandle(), [this, entity](auto& jointComp)
		{
			CreateJoint<std::decay_t<decltype(jointComp)>>(entity);
		});
	CreateRope(entity);
}

template<typename T>
void PhysicsEngine2D::CreateJoint(Entity entity)
{
	T* jointComp = entity.TryGetComponent<T>();
	if (!jointComp || jointComp->joint)
		return;
	JointPlacement placement;
	if (!PlaceJoint(entity, *jointComp, JointName(*jointComp), placement))
		return;

	b2Joint* joint = MakeJoint(*m_Box2DWorld, *jointComp, placement);
	jointComp->joint = AddJoint(joint, entity.GetHandle());
	ApplySettings(*joint, *jointComp);
}

bool PhysicsEngine2D::PlaceJoint(Entity entity, Joint2D& jointComp, const char* name, JointPlacement& placement)
{
	entt::registry& registry = m_Scene->GetRegistry();
	const PhysicsBodyHandle bodyHandle = FindBodyHandle(registry, entity.GetHandle());
	if (!GetBody(bodyHandle))
	{
		ENGINE_WARN("{0} has a {1} but no physics body, so it has no joint", entity.GetName(), name);
		return false;
	}

	jointComp.body = bodyHandle;
	jointComp.connectedBody = PhysicsBodyHandle();

	if (jointComp.connectedEntity.IsSet())
	{
		Entity target = jointComp.connectedEntity.Resolve(m_Scene);
		if (!target)
		{
			ENGINE_WARN("{0}'s {1} is connected to an entity that isn't in the scene, so it has no joint", entity.GetName(), name);
			return false;
		}
		if (target == entity)
		{
			ENGINE_WARN("{0}'s {1} is connected to {0} itself, so it has no joint", entity.GetName(), name);
			return false;
		}
		if (RigidBody2DComponent* rigidBodyComp = target.TryGetComponent<RigidBody2DComponent>())
			jointComp.connectedBody = rigidBodyComp->runtimeBody;
		else if (TilemapComponent* tilemapComp = target.TryGetComponent<TilemapComponent>())
			jointComp.connectedBody = tilemapComp->runtimeBody;
		if (!GetBody(jointComp.connectedBody))
		{
			ENGINE_WARN("{0}'s {1} is connected to {2}, which has no Rigid Body 2D or tilemap body, so it has no joint",
				entity.GetName(), name, target.GetName());
			return false;
		}
	}
	else if (jointComp.parent != entt::null && registry.valid(jointComp.parent))
	{
		if (RigidBody2DComponent* rigidBodyComp = registry.try_get<RigidBody2DComponent>(jointComp.parent))
			jointComp.connectedBody = rigidBodyComp->runtimeBody;
		else if (TilemapComponent* tilemapComp = registry.try_get<TilemapComponent>(jointComp.parent))
			jointComp.connectedBody = tilemapComp->runtimeBody;
	}
	if (!GetBody(jointComp.connectedBody))
		jointComp.connectedBody = m_WorldBodyHandle;

	// Bodies keep scale in their fixtures, so anchors and axes are scaled here
	placement.world = m_WorldBody;
	placement.body = GetBody(jointComp.body);
	placement.connected = GetBody(jointComp.connectedBody);
	const Vector3f& scale = entity.GetComponent<TransformComponent>().GetScale();
	placement.scale = Vector2f(scale.x, scale.y);
	placement.anchor = placement.body->GetWorldPoint(b2Vec2(jointComp.anchor.x * scale.x, jointComp.anchor.y * scale.y));
	const entt::entity connectedOwner = m_Bodies.GetOwner(jointComp.connectedBody);
	if (const TransformComponent* connectedTransform = connectedOwner != entt::null ? registry.try_get<TransformComponent>(connectedOwner) : nullptr)
		placement.connectedScale = Vector2f(connectedTransform->GetScale().x, connectedTransform->GetScale().y);
	jointComp.mirrored = scale.x * scale.y < 0.0f;
	return true;
}

template<typename T>
void PhysicsEngine2D::RebuildJoint(Entity entity)
{
	T* jointComp = entity.TryGetComponent<T>();
	if (!jointComp)
		return;
	if (jointComp->joint)
	{
		DestroyJoint(jointComp->joint);
		jointComp->joint = PhysicsJointHandle();
	}
	CreateJoint<T>(entity);
}

template<typename T>
void PhysicsEngine2D::ApplyJointSettings(T& jointComp)
{
	if (b2Joint* joint = GetJoint(jointComp.joint))
		ApplySettings(*joint, jointComp);
}

#define INSTANTIATE_JOINT(T) \
	template void PhysicsEngine2D::RebuildJoint<T>(Entity entity); \
	template void PhysicsEngine2D::ApplyJointSettings<T>(T& jointComp);
INSTANTIATE_JOINT(WeldJoint2DComponent)
INSTANTIATE_JOINT(DistanceJoint2DComponent)
INSTANTIATE_JOINT(RevoluteJoint2DComponent)
INSTANTIATE_JOINT(PrismaticJoint2DComponent)
INSTANTIATE_JOINT(WheelJoint2DComponent)
INSTANTIATE_JOINT(TargetJoint2DComponent)
#undef INSTANTIATE_JOINT

namespace
{
	// The rope's other end in the world
	b2Vec2 RopeEnd(const Rope2DComponent& ropeComp, const PhysicsEngine2D::JointPlacement& placement)
	{
		return placement.connected->GetWorldPoint(
			b2Vec2(ropeComp.connectedAnchor.x * placement.connectedScale.x, ropeComp.connectedAnchor.y * placement.connectedScale.y));
	}

	// Points evenly along a curve from start to end of the given length, sagging along gravity; straight if it's too
	// short to sag
	std::vector<b2Vec2> LayRope(const b2Vec2& start, const b2Vec2& end, float length, int segments, b2Vec2 down)
	{
		std::vector<b2Vec2> points(segments + 1);
		const b2Vec2 span = end - start;
		const float distance = span.Length();
		if (length <= distance + b2_linearSlop)
		{
			for (int i = 0; i <= segments; ++i)
				points[i] = start + ((float)i / segments) * span;
			return points;
		}

		// Sags across the span, so a rope hanging straight down bows to the side
		b2Vec2 along = distance > b2_epsilon ? (1.0f / distance) * span : b2Vec2(1.0f, 0.0f);
		if (down.Normalize() < b2_epsilon)
			down.Set(0.0f, -1.0f);
		b2Vec2 sag = down - b2Dot(down, along) * along;
		if (sag.Normalize() < 0.1f)
			sag = b2Vec2(-along.y, along.x);

		const int samples = std::max(64, segments * 4);
		auto pointAt = [&](float t, float depth) { return start + t * span + (4.0f * depth * t * (1.0f - t)) * sag; };
		auto curveLength = [&](float depth)
			{
				float total = 0.0f;
				for (int i = 0; i < samples; ++i)
					total += (pointAt((float)(i + 1) / samples, depth) - pointAt((float)i / samples, depth)).Length();
				return total;
			};

		float low = 0.0f;
		float high = length;
		for (int i = 0; i < 40; ++i)
		{
			const float middle = 0.5f * (low + high);
			if (curveLength(middle) < length)
				low = middle;
			else
				high = middle;
		}
		const float depth = 0.5f * (low + high);

		// Walks the curve, placing a point at every segment's length along it
		const float segmentLength = length / segments;
		points[0] = start;
		int placed = 1;
		float walked = 0.0f;
		b2Vec2 previous = start;
		for (int i = 1; i <= samples && placed < segments; ++i)
		{
			const b2Vec2 next = pointAt((float)i / samples, depth);
			const float step = (next - previous).Length();
			while (placed < segments && walked + step >= placed * segmentLength)
			{
				const float t = step > 0.0f ? (placed * segmentLength - walked) / step : 0.0f;
				points[placed++] = previous + t * (next - previous);
			}
			walked += step;
			previous = next;
		}
		for (; placed <= segments; ++placed)
			points[placed] = end;
		return points;
	}
}

void PhysicsEngine2D::CreateRope(Entity entity)
{
	Rope2DComponent* ropeComp = entity.TryGetComponent<Rope2DComponent>();
	if (!ropeComp)
		return;
	JointPlacement placement;
	if (Rope* rope = m_Ropes.Get(ropeComp->runtimeRope))
	{
		if (PlaceJoint(entity, *ropeComp, "Rope 2D", placement))
			JoinRopeEnds(*rope, *ropeComp, placement, entity.GetHandle());
		return;
	}
	if (!PlaceJoint(entity, *ropeComp, "Rope 2D", placement))
		return;

	const int segments = std::clamp(ropeComp->segments, 1, 1000);
	const b2Vec2 start = placement.anchor;
	b2Vec2 end = RopeEnd(*ropeComp, placement);
	const float length = ropeComp->length > 0.0f ? ropeComp->length : (end - start).Length();
	if (length <= b2_linearSlop)
	{
		ENGINE_WARN("{0}'s Rope 2D has no length, so it has no rope", entity.GetName());
		return;
	}
	// A free end is laid straight towards the other end, or down along gravity if that's at the anchor
	if (ropeComp->freeEnd)
	{
		b2Vec2 direction = end - start;
		if (direction.Normalize() < b2_epsilon)
		{
			direction = m_Box2DWorld->GetGravity();
			if (direction.Normalize() < b2_epsilon)
				direction.Set(0.0f, -1.0f);
		}
		end = start + length * direction;
	}

	// Stored first, so its segments' shapes know which rope they belong to
	Scope<Rope> owned = CreateScope<Rope>();
	Rope* rope = owned.get();
	const PhysicsRopeHandle handle = m_Ropes.Add(rope, entity.GetHandle());
	const uint32_t ropeIndex = handle.index;
	if (m_RopeStorage.size() <= ropeIndex)
		m_RopeStorage.resize(ropeIndex + 1);
	m_RopeStorage[ropeIndex] = std::move(owned);
	rope->length = length;
	rope->segmentLength = length / segments;
	const float halfLength = 0.5f * rope->segmentLength;
	const std::vector<b2Vec2> points = LayRope(start, end, length, segments, m_Box2DWorld->GetGravity());

	b2PolygonShape shape;
	shape.SetAsBox(halfLength, 0.5f * std::max(ropeComp->width, 0.001f));
	b2FixtureDef fixtureDef;
	fixtureDef.shape = &shape;
	SetPhysicsMaterial(fixtureDef, nullptr);
	fixtureDef.density = std::max(ropeComp->density, 0.0f);
	// Segments of every rope pass through each other
	fixtureDef.filter.groupIndex = -1;

	b2Body* previous = nullptr;
	for (int i = 0; i < segments; ++i)
	{
		const b2Vec2 delta = points[i + 1] - points[i];
		b2BodyDef bodyDef;
		bodyDef.type = b2_dynamicBody;
		bodyDef.position = 0.5f * (points[i] + points[i + 1]);
		bodyDef.angle = delta.LengthSquared() > 0.0f ? std::atan2(delta.y, delta.x) : 0.0f;
		b2Body* body = m_Box2DWorld->CreateBody(&bodyDef);
		const uint32_t shapeId = AddShape(entity.GetHandle(), false);
		fixtureDef.userData.pointer = shapeId;
		if (m_RopeShapes.size() <= shapeId)
			m_RopeShapes.resize(shapeId + 1, 0);
		m_RopeShapes[shapeId] = ropeIndex + 1;
		body->CreateFixture(&fixtureDef);
		rope->segments.push_back(AddBody(body, entt::null));
		rope->current.push_back({ Vector2f(bodyDef.position.x, bodyDef.position.y), bodyDef.angle });

		PhysicsJointHandle link;
		if (previous)
		{
			b2RevoluteJointDef jointDef;
			jointDef.bodyA = previous;
			jointDef.bodyB = body;
			jointDef.localAnchorA.Set(halfLength, 0.0f);
			jointDef.localAnchorB.Set(-halfLength, 0.0f);
			jointDef.referenceAngle = body->GetAngle() - previous->GetAngle();
			link = AddJoint(m_Box2DWorld->CreateJoint(&jointDef), entity.GetHandle());
		}
		rope->links.push_back(link);
		previous = body;
	}
	rope->links.emplace_back();
	rope->cut.assign(segments + 1, false);
	// Leaves the last link and the limit out
	rope->cut.back() = ropeComp->freeEnd;
	rope->previous = rope->current;

	JoinRopeEnds(*rope, *ropeComp, placement, entity.GetHandle());
	ropeComp->runtimeRope = handle;
}

void PhysicsEngine2D::JoinRopeEnds(Rope& rope, const Rope2DComponent& ropeComp, const JointPlacement& placement, entt::entity owner)
{
	const float halfLength = 0.5f * rope.segmentLength;
	const b2Vec2 end = RopeEnd(ropeComp, placement);
	rope.body = GetHandle(placement.body);
	rope.connected = ropeComp.freeEnd ? PhysicsBodyHandle() : GetHandle(placement.connected);
	rope.collideEnds = ropeComp.collideConnected;
	if (!rope.cut.front() && !GetJoint(rope.links.front()))
	{
		if (b2Body* first = GetBody(rope.segments.front()))
		{
			b2RevoluteJointDef jointDef;
			jointDef.bodyA = placement.body;
			jointDef.bodyB = first;
			jointDef.localAnchorA = placement.body->GetLocalPoint(placement.anchor);
			jointDef.localAnchorB.Set(-halfLength, 0.0f);
			jointDef.collideConnected = ropeComp.collideConnected;
			rope.links.front() = AddJoint(m_Box2DWorld->CreateJoint(&jointDef), owner);
		}
	}
	if (!rope.cut.back() && !GetJoint(rope.links.back()))
	{
		if (b2Body* last = GetBody(rope.segments.back()))
		{
			b2RevoluteJointDef jointDef;
			jointDef.bodyA = last;
			jointDef.bodyB = placement.connected;
			jointDef.localAnchorA.Set(halfLength, 0.0f);
			jointDef.localAnchorB = placement.connected->GetLocalPoint(end);
			jointDef.collideConnected = ropeComp.collideConnected;
			rope.links.back() = AddJoint(m_Box2DWorld->CreateJoint(&jointDef), owner);
		}
	}
	if (!GetJoint(rope.limit) && std::find(rope.cut.begin(), rope.cut.end(), true) == rope.cut.end())
	{
		b2DistanceJointDef jointDef;
		jointDef.bodyA = placement.body;
		jointDef.bodyB = placement.connected;
		jointDef.localAnchorA = placement.body->GetLocalPoint(placement.anchor);
		jointDef.localAnchorB = placement.connected->GetLocalPoint(end);
		jointDef.length = rope.length;
		jointDef.minLength = 0.0f;
		jointDef.maxLength = rope.length;
		// Changes nothing about whether the two bodies collide
		jointDef.collideConnected = true;
		rope.limit = AddJoint(m_Box2DWorld->CreateJoint(&jointDef), owner);
	}
}

void PhysicsEngine2D::ReadRopePoses(Rope& rope)
{
	for (size_t i = 0; i < rope.segments.size(); ++i)
	{
		if (const b2Body* body = GetBody(rope.segments[i]))
			rope.current[i] = { Vector2f(body->GetPosition().x, body->GetPosition().y), body->GetAngle() };
	}
}

bool PhysicsEngine2D::ShouldCollide(const b2Fixture* fixtureA, const b2Fixture* fixtureB) const
{
	auto tiedTo = [this](const b2Fixture* segment, const b2Fixture* other)
		{
			const uint32_t shape = (uint32_t)segment->GetUserData().pointer;
			if (shape >= m_RopeShapes.size() || m_RopeShapes[shape] == 0)
				return false;
			const Rope* rope = m_RopeStorage[m_RopeShapes[shape] - 1].get();
			if (!rope || rope->collideEnds)
				return false;
			const PhysicsBodyHandle body = GetHandle(other->GetBody());
			return body == rope->body || body == rope->connected;
		};
	return !tiedTo(fixtureA, fixtureB) && !tiedTo(fixtureB, fixtureA);
}

void PhysicsEngine2D::DestroyRope(Rope2DComponent& ropeComp)
{
	const PhysicsRopeHandle handle = ropeComp.runtimeRope;
	ropeComp.runtimeRope = PhysicsRopeHandle();
	Rope* rope = m_Ropes.Get(handle);
	if (!rope)
		return;
	DestroyJoint(rope->limit);
	// Their joints go with them
	for (const PhysicsBodyHandle& segment : rope->segments)
	{
		if (b2Body* body = GetBody(segment))
			DestroyBody(body);
	}
	m_Ropes.Remove(handle);
	m_RopeStorage[handle.index].reset();
}

void PhysicsEngine2D::RebuildRope(Entity entity)
{
	if (Rope2DComponent* ropeComp = entity.TryGetComponent<Rope2DComponent>())
	{
		DestroyRope(*ropeComp);
		CreateRope(entity);
	}
}

void PhysicsEngine2D::OnRopeComponentRemoved(entt::registry& registry, entt::entity entity)
{
	DestroyRope(registry.get<Rope2DComponent>(entity));
}

std::vector<std::vector<Vector2f>> PhysicsEngine2D::GetRopePoints(const PhysicsRopeHandle& handle) const
{
	std::vector<std::vector<Vector2f>> pieces;
	const Rope* rope = m_Ropes.Get(handle);
	if (!rope)
		return pieces;

	const float halfLength = 0.5f * rope->segmentLength;
	const size_t count = rope->segments.size();
	std::vector<Vector2f> starts(count);
	std::vector<Vector2f> ends(count);
	for (size_t i = 0; i < count; ++i)
	{
		const Rope::Pose& from = rope->previous[i];
		const Rope::Pose& to = rope->current[i];
		const Vector2f position = from.position + (to.position - from.position) * m_InterpolationFraction;
		const float angle = from.angle + (to.angle - from.angle) * m_InterpolationFraction;
		const Vector2f along(std::cos(angle) * halfLength, std::sin(angle) * halfLength);
		starts[i] = position - along;
		ends[i] = position + along;
	}

	std::vector<Vector2f> piece;
	for (size_t i = 0; i < count; ++i)
	{
		if (piece.empty())
			piece.push_back(starts[i]);
		// Joined segments meet half way between their ends
		if (i + 1 < count && !rope->cut[i + 1])
			piece.push_back((ends[i] + starts[i + 1]) * 0.5f);
		else
		{
			piece.push_back(ends[i]);
			pieces.push_back(std::move(piece));
			piece.clear();
		}
	}
	return pieces;
}

bool PhysicsEngine2D::CutRope(const PhysicsRopeHandle& handle, int segment)
{
	Rope* rope = m_Ropes.Get(handle);
	if (!rope || segment < 0 || segment >= (int)rope->cut.size() || rope->cut[segment])
		return false;
	rope->cut[segment] = true;
	DestroyJoint(rope->links[segment]);
	rope->links[segment] = PhysicsJointHandle();
	DestroyJoint(rope->limit);
	rope->limit = PhysicsJointHandle();
	for (const PhysicsBodyHandle& segmentBody : rope->segments)
	{
		if (b2Body* body = GetBody(segmentBody))
			body->SetAwake(true);
	}
	return true;
}

std::vector<entt::entity> PhysicsEngine2D::GetJointOwners(b2Body* body) const
{
	std::vector<entt::entity> owners;
	for (b2JointEdge* edge = body->GetJointList(); edge; edge = edge->next)
	{
		const entt::entity owner = m_Joints.GetOwner(GetHandle(edge->joint));
		if (owner != entt::null && std::find(owners.begin(), owners.end(), owner) == owners.end())
			owners.push_back(owner);
	}
	return owners;
}

Vector2f PhysicsEngine2D::GetJointReactionForce(const PhysicsJointHandle& handle) const
{
	const b2Joint* joint = GetJoint(handle);
	if (!joint)
		return Vector2f(0.0f, 0.0f);
	const b2Vec2 force = joint->GetReactionForce(1.0f / Application::Get().GetFixedUpdateInterval());
	return Vector2f(force.x, force.y);
}

float PhysicsEngine2D::GetJointAngle(const PhysicsJointHandle& handle) const
{
	const b2Joint* joint = GetJoint(handle);
	if (joint && joint->GetType() == e_revoluteJoint)
		return static_cast<const b2RevoluteJoint*>(joint)->GetJointAngle();
	return 0.0f;
}

float PhysicsEngine2D::GetJointSpeed(const PhysicsJointHandle& handle) const
{
	const b2Joint* joint = GetJoint(handle);
	if (!joint)
		return 0.0f;
	switch (joint->GetType())
	{
	case e_revoluteJoint:
		return static_cast<const b2RevoluteJoint*>(joint)->GetJointSpeed();
	case e_prismaticJoint:
		return static_cast<const b2PrismaticJoint*>(joint)->GetJointSpeed();
	case e_wheelJoint:
		return static_cast<const b2WheelJoint*>(joint)->GetJointLinearSpeed();
	default:
		return 0.0f;
	}
}

float PhysicsEngine2D::GetJointTranslation(const PhysicsJointHandle& handle) const
{
	const b2Joint* joint = GetJoint(handle);
	if (!joint)
		return 0.0f;
	switch (joint->GetType())
	{
	case e_prismaticJoint:
		return static_cast<const b2PrismaticJoint*>(joint)->GetJointTranslation();
	case e_wheelJoint:
		return static_cast<const b2WheelJoint*>(joint)->GetJointTranslation();
	default:
		return 0.0f;
	}
}

bool PhysicsEngine2D::GetJointAnchors(const PhysicsJointHandle& handle, Vector2f& anchor, Vector2f& connectedAnchor) const
{
	const b2Joint* joint = GetJoint(handle);
	if (!joint)
		return false;
	const b2Vec2 a = joint->GetAnchorB();
	const b2Vec2 b = joint->GetAnchorA();
	anchor = Vector2f(a.x, a.y);
	connectedAnchor = Vector2f(b.x, b.y);
	return true;
}

bool PhysicsEngine2D::GetJointAxis(const PhysicsJointHandle& handle, Vector2f& axis) const
{
	b2Joint* joint = GetJoint(handle);
	if (!joint)
		return false;
	b2Vec2 localAxis;
	if (joint->GetType() == e_prismaticJoint)
		localAxis = static_cast<const b2PrismaticJoint*>(joint)->GetLocalAxisA();
	else if (joint->GetType() == e_wheelJoint)
		localAxis = static_cast<const b2WheelJoint*>(joint)->GetLocalAxisA();
	else
		return false;
	const b2Vec2 worldAxis = joint->GetBodyA()->GetWorldVector(localAxis);
	axis = Vector2f(worldAxis.x, worldAxis.y);
	return true;
}

void PhysicsEngine2D::DestroyEntity(Entity entity)
{
	PROFILE_FUNCTION();
	entt::registry& registry = m_Scene->GetRegistry();
	if (b2Body* body = FindBody(*this, registry, entity.GetHandle()))
	{
		DestroyBody(body);
		// So the component removals that follow don't destroy it again
		ClearBodyPointers(registry, entity.GetHandle());
	}

	// Null if Box2D already destroyed it with one of its bodies
	ForEachJoint<JOINT_COMPONENTS>(registry, entity.GetHandle(), [this](Joint2D& jointComp)
		{
			if (jointComp.joint)
			{
				DestroyJoint(jointComp.joint);
				jointComp.joint = PhysicsJointHandle();
			}
		});
	if (Rope2DComponent* ropeComp = registry.try_get<Rope2DComponent>(entity.GetHandle()))
		DestroyRope(*ropeComp);
}

bool PhysicsEngine2D::HasPhysicsComponents(Entity entity)
{
	return m_Scene->GetRegistry().any_of<PHYSICS_BODY_COMPONENTS>(entity.GetHandle());
}

void PhysicsEngine2D::SetGravity(Vector2f gravity)
{
	PROFILE_FUNCTION();
	m_Box2DWorld->SetGravity(b2Vec2(gravity.x, gravity.y));
}

namespace
{
	// The nearest fixture whose entity still exists
	class RayCastClosestCallback : public b2RayCastCallback
	{
	public:
		RayCastClosestCallback(const PhysicsEngine2D& engine, Scene* scene) : m_Engine(engine), m_Scene(scene) {}

		float ReportFixture(b2Fixture* fixture, const b2Vec2& point, const b2Vec2& normal, float fraction) override
		{
			entt::entity handle = m_Engine.GetShapeEntity(fixture);
			// Ignore bodies whose entity no longer exists and keep casting
			if (!m_Scene->GetRegistry().valid(handle))
				return -1.0f;

			m_Result.hit = true;
			m_Result.entity = Entity(handle, m_Scene);
			m_Result.hitPoint = Vector2f(point.x, point.y);
			m_Result.hitNormal = Vector2f(normal.x, normal.y);
			return fraction;
		}

		const HitResult2D& GetResult() const { return m_Result; }

	private:
		const PhysicsEngine2D& m_Engine;
		Scene* m_Scene;
		HitResult2D m_Result;
	};

	// Every fixture on the ray whose entity still exists, nearest first
	class RayCastMultipleCallback : public b2RayCastCallback
	{
	public:
		RayCastMultipleCallback(const PhysicsEngine2D& engine, Scene* scene) : m_Engine(engine), m_Scene(scene) {}

		float ReportFixture(b2Fixture* fixture, const b2Vec2& point, const b2Vec2& normal, float fraction) override
		{
			RayCastClosestCallback single(m_Engine, m_Scene);
			single.ReportFixture(fixture, point, normal, fraction);
			if (!single.GetResult().hit)
				return -1.0f;

			m_Hits[fraction] = single.GetResult();
			return 1.0f;
		}

		std::vector<HitResult2D> GetHitResults() const
		{
			std::vector<HitResult2D> results;
			for (const auto& [_, result] : m_Hits)
				results.push_back(result);
			return results;
		}

	private:
		const PhysicsEngine2D& m_Engine;
		Scene* m_Scene;
		std::map<float, HitResult2D> m_Hits;
	};

	class QueryPointCallback : public b2QueryCallback
	{
	public:
		QueryPointCallback(const PhysicsEngine2D& engine, Scene* scene, const b2Vec2& point) : m_Engine(engine), m_Scene(scene), m_Point(point) {}

		// QueryAABB only narrows candidates by each fixture's (padded) broad-phase AABB - TestPoint
		// against the actual shape is what makes this an exact point-in-shape query.
		bool ReportFixture(b2Fixture* fixture) override
		{
			entt::entity entity = m_Engine.GetShapeEntity(fixture);
			// Skip bodies whose entity no longer exists
			if (fixture->TestPoint(m_Point) && m_Scene->GetRegistry().valid(entity))
				m_Entities.push_back(Entity(entity, m_Scene));
			return true;
		}

		std::vector<Entity>& GetEntities() { return m_Entities; }

	private:
		const PhysicsEngine2D& m_Engine;
		Scene* m_Scene;
		b2Vec2 m_Point;
		std::vector<Entity> m_Entities;
	};
}

HitResult2D PhysicsEngine2D::RayCast(Vector2f begin, Vector2f end)
{
	PROFILE_FUNCTION();
	RayCastClosestCallback callback(*this, m_Scene);
	m_Box2DWorld->RayCast(&callback, b2Vec2(begin.x, begin.y), b2Vec2(end.x, end.y));
	return callback.GetResult();
}

std::vector<HitResult2D> PhysicsEngine2D::MultiRayCast2D(Vector2f begin, Vector2f end)
{
	PROFILE_FUNCTION();
	RayCastMultipleCallback callback(*this, m_Scene);
	m_Box2DWorld->RayCast(&callback, b2Vec2(begin.x, begin.y), b2Vec2(end.x, end.y));
	return callback.GetHitResults();
}

std::vector<Entity> PhysicsEngine2D::QueryPoint(Vector2f point)
{
	PROFILE_FUNCTION();
	b2Vec2 b2Point(point.x, point.y);

	b2AABB aabb;
	aabb.lowerBound = b2Point;
	aabb.upperBound = b2Point;

	QueryPointCallback callback(*this, m_Scene, b2Point);
	m_Box2DWorld->QueryAABB(&callback, aabb);

	return callback.GetEntities();
}

namespace
{
	// The first dynamic body with a shape over a point
	class DynamicBodyAtPoint : public b2QueryCallback
	{
	public:
		explicit DynamicBodyAtPoint(const b2Vec2& point) : m_Point(point) {}

		bool ReportFixture(b2Fixture* fixture) override
		{
			if (fixture->GetBody()->GetType() != b2_dynamicBody || !fixture->TestPoint(m_Point))
				return true;
			m_Body = fixture->GetBody();
			return false;
		}

		b2Body* GetBody() const { return m_Body; }

	private:
		b2Vec2 m_Point;
		b2Body* m_Body = nullptr;
	};
}

PhysicsBodyHandle PhysicsEngine2D::FindDynamicBody(Vector2f point) const
{
	const b2Vec2 b2Point(point.x, point.y);
	b2AABB aabb;
	aabb.lowerBound = b2Point;
	aabb.upperBound = b2Point;
	DynamicBodyAtPoint callback(b2Point);
	m_Box2DWorld->QueryAABB(&callback, aabb);
	return callback.GetBody() ? GetHandle(callback.GetBody()) : PhysicsBodyHandle();
}

PhysicsJointHandle PhysicsEngine2D::CreateDragJoint(const PhysicsBodyHandle& handle, Vector2f point)
{
	b2Body* body = GetBody(handle);
	if (!body || body->GetType() != b2_dynamicBody)
		return PhysicsJointHandle();

	b2MouseJointDef jointDef;
	jointDef.bodyA = m_WorldBody;
	jointDef.bodyB = body;
	jointDef.target = b2Vec2(point.x, point.y);
	// Strong enough to lift the body many times over
	jointDef.maxForce = 1000.0f * body->GetMass();
	b2LinearStiffness(jointDef.stiffness, jointDef.damping, 5.0f, 0.7f, m_WorldBody, body);
	body->SetAwake(true);
	return AddJoint(m_Box2DWorld->CreateJoint(&jointDef), entt::null);
}

void PhysicsEngine2D::SetDragTarget(const PhysicsJointHandle& handle, Vector2f target)
{
	b2Joint* joint = GetJoint(handle);
	if (joint && joint->GetType() == e_mouseJoint && m_Joints.GetOwner(handle) == entt::null)
		static_cast<b2MouseJoint*>(joint)->SetTarget(b2Vec2(target.x, target.y));
}

void PhysicsEngine2D::DestroyDragJoint(const PhysicsJointHandle& handle)
{
	if (GetJoint(handle) && m_Joints.GetOwner(handle) == entt::null)
		DestroyJoint(handle);
}

void PhysicsEngine2D::ShowDebugDraw(bool show)
{
	PROFILE_FUNCTION();
	if (show) {
		m_Box2DDraw = CreateScope<Box2DDebugDraw>();
		m_Box2DDraw->SetFlags(b2Draw::e_shapeBit | b2Draw::e_jointBit);
		m_Box2DWorld->SetDebugDraw(m_Box2DDraw.get());
	}
	else
	{
		m_Box2DWorld->SetDebugDraw(nullptr);
		m_Box2DDraw.reset();
	}
}

PhysicsBodyHandle PhysicsEngine2D::AddBody(b2Body* body, entt::entity owner)
{
	PhysicsBodyHandle handle = m_Bodies.Add(body, owner);
	body->GetUserData().pointer = handle.index;

	if (m_BodyStates.size() <= handle.index)
		m_BodyStates.resize(handle.index + 1);
	BodyState& state = m_BodyStates[handle.index];
	state = BodyState();
	state.entity = owner;
	if (owner != entt::null)
		if (const TransformComponent* transformComp = m_Scene->GetRegistry().try_get<TransformComponent>(owner))
			state.transformVersion = transformComp->GetVersion();
	return handle;
}

PhysicsBodyHandle PhysicsEngine2D::GetHandle(const b2Body* body) const
{
	return m_Bodies.At((uint32_t)body->GetUserData().pointer);
}

void PhysicsEngine2D::DestroyBody(b2Body* body)
{
	const PhysicsBodyHandle handle = GetHandle(body);
	m_Contacts.OnBodyDestroyed(m_Bodies.GetOwner(handle));

	std::vector<uint32_t> shapes;
	for (const b2Fixture* fixture = body->GetFixtureList(); fixture; fixture = fixture->GetNext())
		shapes.push_back((uint32_t)fixture->GetUserData().pointer);
	m_Box2DWorld->DestroyBody(body);
	RemoveShapes(shapes);
	if (m_BodyStates[handle.index].interpolate)
		m_InterpolatedChanged = true;
	m_BodyStates[handle.index] = BodyState();
	m_Bodies.Remove(handle);
}

PhysicsJointHandle PhysicsEngine2D::AddJoint(b2Joint* joint, entt::entity owner)
{
	PhysicsJointHandle handle = m_Joints.Add(joint, owner);
	joint->GetUserData().pointer = handle.index;
	return handle;
}

PhysicsJointHandle PhysicsEngine2D::GetHandle(const b2Joint* joint) const
{
	return m_Joints.At((uint32_t)joint->GetUserData().pointer);
}

void PhysicsEngine2D::DestroyJoint(const PhysicsJointHandle& handle)
{
	if (b2Joint* joint = m_Joints.Get(handle))
	{
		m_Box2DWorld->DestroyJoint(joint);
		m_Joints.Remove(handle);
	}
}

void PhysicsEngine2D::OnJointDestroyed(b2Joint* joint)
{
	PhysicsJointHandle handle = GetHandle(joint);
	entt::registry& registry = m_Scene->GetRegistry();
	entt::entity owner = m_Joints.GetOwner(handle);
	m_Joints.Remove(handle);
	// So it isn't destroyed twice
	if (!registry.valid(owner))
		return;
	ForEachJoint<JOINT_COMPONENTS>(registry, owner, [&handle](Joint2D& jointComp)
		{
			if (jointComp.joint.Get() == handle)
				jointComp.joint = PhysicsJointHandle();
		});
}

void PhysicsEngine2D::ApplyImpulse(const PhysicsBodyHandle& handle, Vector2f impulse)
{
	if (b2Body* body = GetBody(handle))
		body->ApplyLinearImpulse(b2Vec2(impulse.x, impulse.y), body->GetWorldCenter(), true);
}

void PhysicsEngine2D::ApplyImpulse(const PhysicsBodyHandle& handle, Vector2f impulse, Vector2f point)
{
	if (b2Body* body = GetBody(handle))
		body->ApplyLinearImpulse(b2Vec2(impulse.x, impulse.y), b2Vec2(point.x, point.y), true);
}

void PhysicsEngine2D::ApplyForce(const PhysicsBodyHandle& handle, Vector2f force)
{
	if (b2Body* body = GetBody(handle))
		body->ApplyForce(b2Vec2(force.x, force.y), body->GetWorldCenter(), true);
}

void PhysicsEngine2D::ApplyForce(const PhysicsBodyHandle& handle, Vector2f force, Vector2f point)
{
	if (b2Body* body = GetBody(handle))
		body->ApplyForce(b2Vec2(force.x, force.y), b2Vec2(point.x, point.y), true);
}

void PhysicsEngine2D::ApplyTorque(const PhysicsBodyHandle& handle, float torque)
{
	if (b2Body* body = GetBody(handle))
		body->ApplyTorque(torque, true);
}

void PhysicsEngine2D::SetLinearVelocity(const PhysicsBodyHandle& handle, Vector2f velocity)
{
	if (b2Body* body = GetBody(handle))
		body->SetLinearVelocity(b2Vec2(velocity.x, velocity.y));
}

Vector2f PhysicsEngine2D::GetLinearVelocity(const PhysicsBodyHandle& handle) const
{
	const b2Body* body = GetBody(handle);
	if (!body)
		return Vector2f(0.0f, 0.0f);
	const b2Vec2& velocity = body->GetLinearVelocity();
	return Vector2f(velocity.x, velocity.y);
}

void PhysicsEngine2D::SetAngularVelocity(const PhysicsBodyHandle& handle, float velocity)
{
	if (b2Body* body = GetBody(handle))
		body->SetAngularVelocity(velocity);
}

float PhysicsEngine2D::GetAngularVelocity(const PhysicsBodyHandle& handle) const
{
	const b2Body* body = GetBody(handle);
	return body ? body->GetAngularVelocity() : 0.0f;
}

void PhysicsEngine2D::TeleportBody(const PhysicsBodyHandle& handle, Vector2f position, float angle)
{
	if (b2Body* body = GetBody(handle))
	{
		body->SetAwake(true);
		body->SetTransform(b2Vec2(position.x, position.y), angle);
		body->SetLinearVelocity(b2Vec2_zero);
		BodyState& state = m_BodyStates[handle.index];
		state.readBack = true;
		Snap(handle);
		// The transform goes there too, so a change made to it before this isn't pushed over the teleport
		if (state.entity != entt::null && m_Scene->GetRegistry().all_of<TransformComponent>(state.entity))
			WriteTransform(handle.index, position, angle);
	}
}

bool PhysicsEngine2D::GetBodyTransform(const PhysicsBodyHandle& handle, Vector2f& position, float& angle) const
{
	const b2Body* body = GetBody(handle);
	if (!body)
		return false;
	position = Vector2f(body->GetPosition().x, body->GetPosition().y);
	angle = body->GetAngle();
	return true;
}

uint32_t PhysicsEngine2D::AddShape(entt::entity entity, bool reportsContacts)
{
	uint32_t id;
	if (!m_FreeShapes.empty())
	{
		id = m_FreeShapes.back();
		m_FreeShapes.pop_back();
	}
	else
	{
		id = (uint32_t)m_Shapes.size();
		m_Shapes.emplace_back();
	}
	m_Shapes[id] = { id, entity, reportsContacts };
	return id;
}

ContactShape PhysicsEngine2D::GetShape(const b2Fixture* fixture) const
{
	return m_Shapes[(uint32_t)fixture->GetUserData().pointer];
}

entt::entity PhysicsEngine2D::GetShapeEntity(const b2Fixture* fixture) const
{
	return GetShape(fixture).entity;
}

void PhysicsEngine2D::RemoveShapes(const std::vector<uint32_t>& ids)
{
	for (uint32_t id : ids)
	{
		m_Shapes[id] = ContactShape();
		if (id < m_OneWayShapes.size())
			m_OneWayShapes[id] = false;
		if (id < m_RopeShapes.size())
			m_RopeShapes[id] = 0;
		m_FreeShapes.push_back(id);
	}
}
