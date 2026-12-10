#include "PhysicsEngine2D.h"
#include "HitResult2D.h"

#include "Scene/Entity.h"
#include "Scene/SceneGraph.h"
#include "Scene/Components/RigidBody2DComponent.h"
#include "Scene/Components/BoxCollider2DComponent.h"
#include "Scene/Components/CircleCollider2DComponent.h"
#include "Scene/Components/PolygonCollider2DComponent.h"
#include "Scene/Components/CapsuleCollider2DComponent.h"
#include "Scene/Components/TilemapComponent.h"
#include "Scene/Components/LuaScriptComponent.h"
#include "Scene/Components/HierarchyComponent.h"
#include "Scene/Components/WeldJoint2DComponent.h"
#include "Scene/Scene.h"
#include "box2d/box2d.h"
#include "Physics/Box2DDebugDraw.h"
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
#include <cmath>
#include <cstddef>
#include <cstdlib>
#include <map>
#include <vector>

#define COLLIDER_COMPONENTS	\
BoxCollider2DComponent,		\
CircleCollider2DComponent,	\
PolygonCollider2DComponent,	\
CapsuleCollider2DComponent,	\
TilemapComponent			\

#define JOINT_COMPONENTS \
WeldJoint2DComponent	 \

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
	if (TilemapComponent* comp = registry.try_get<TilemapComponent>(entity)) comp->runtimeBody = PhysicsBodyHandle();
}

#define PHYSICS_BODY_COMPONENTS RigidBody2DComponent, BoxCollider2DComponent, CircleCollider2DComponent, PolygonCollider2DComponent, CapsuleCollider2DComponent, TilemapComponent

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
		m_Engine.m_Contacts.End(m_Engine.GetShape(contact->GetFixtureA()).id, m_Engine.GetShape(contact->GetFixtureB()).id);
	}

	void PreSolve(b2Contact* contact, const b2Manifold* oldManifold) override
	{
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

// Box2D destroys a body's joints along with it
class WeldJointDestructionListener : public b2DestructionListener
{
public:
	explicit WeldJointDestructionListener(PhysicsEngine2D& engine) : m_Engine(engine) {}

	void SayGoodbye(b2Joint* joint) override { m_Engine.OnJointDestroyed(joint); }
	void SayGoodbye(b2Fixture* fixture) override {}

private:
	PhysicsEngine2D& m_Engine;
};

PhysicsEngine2D::PhysicsEngine2D(const Vector2f& gravity, Scene* scene)
	:m_Scene(scene)
{
	PROFILE_FUNCTION();
	m_Box2DWorld = CreateScope<b2World>(b2Vec2(gravity.x, gravity.y));
	m_DestructionListener = CreateScope<WeldJointDestructionListener>(*this);
	m_Box2DWorld->SetDestructionListener(m_DestructionListener.get());
	ConnectRemoval<PHYSICS_BODY_COMPONENTS>(m_Scene->GetRegistry(), *this);
	m_ContactListener = CreateScope<ContactListener>(*this);
	m_Box2DWorld->SetContactListener(m_ContactListener.get());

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
}

void PhysicsEngine2D::OnPhysicsComponentRemoved(entt::registry& registry, entt::entity entity)
{
	// A whole-entity destroy has already cleared these in DestroyEntity, so this only acts on a removed component
	b2Body* body = FindBody(*this, registry, entity);
	if (!body)
		return;

	DestroyBody(body);
	ClearBodyPointers(registry, entity);
	m_PendingInitialize.push_back(entity);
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
	m_Box2DWorld->Step(Application::Get().GetFixedUpdateInterval(), m_VelocityIterations, m_PositionIterations);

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
}

void PhysicsEngine2D::Interpolate(float fraction)
{
	PROFILE_FUNCTION();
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

	DestroyBody(body);
	ClearBodyPointers(registry, entity.GetHandle());
	InitializeBody(entity);
	CreateWeldJoint(entity);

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
		CreateWeldJoint(entity);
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
				b2Vec2* vertices = new b2Vec2[3];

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

	if (TilemapComponent* tilemapComp = entity.TryGetComponent<TilemapComponent>();
		tilemapComp && tilemapComp->tileset && tilemapComp->tileset->HasCollision())
	{
		const float scaleX = transformComp.GetScale().x;
		const float scaleY = transformComp.GetScale().y;
		const bool isometric = tilemapComp->orientation == TilemapComponent::Orientation::isometric;
		const bool hexagonal = tilemapComp->orientation == TilemapComponent::Orientation::hexagonal;
		const Vector2f hexSize = tilemapComp->GetHexSize();
		const Vector2f hexSpriteSize = tilemapComp->GetHexSpriteSize();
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
			Vector2f centre = tilemapComp->HexToWorld(column, row);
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

		auto addFixture = [&](const b2PolygonShape& shape)
		{
			b2FixtureDef fixtureDef;
			fixtureDef.shape = &shape;
			fixtureDef.isSensor = tilemapComp->isTrigger;
			SetCollisionFilter(fixtureDef, tilemapComp->layer, tilemapComp->mask);
			fixtureDef.density = defaultPhysicsMaterial->GetDensity();
			fixtureDef.friction = defaultPhysicsMaterial->GetFriction();
			fixtureDef.restitution = defaultPhysicsMaterial->GetRestitution();
			createFixture(fixtureDef);
		};

		if (tilemapComp->orientation == TilemapComponent::Orientation::orthogonal || isometric || hexagonal)
		{
			for (uint32_t row = 0; row < tilemapComp->tiles.size(); row++)
			{
				for (uint32_t column = 0; column < tilemapComp->tiles[row].size(); column++)
				{
					uint32_t index = tilemapComp->tiles[row][column];
					if (index == 0 || index - 1 >= tilemapComp->tileset->GetNumberOfTiles())
						continue;

					const Tile& tile = tilemapComp->tileset->GetTile(index - 1);
					if (tile.GetCollisionShape() == Tile::CollisionShape::Rect && hexagonal)
					{
						// The ground hex, flat-top
						b2Vec2 centre = hexCentre(column, row);
						float halfWidth = 0.5f * hexSize.x * scaleX;
						float quarterWidth = 0.25f * hexSize.x * scaleX;
						float halfHeight = 0.5f * hexSize.y * scaleY;
						b2Vec2 corners[6] = {
							centre + b2Vec2(-halfWidth, 0.0f),
							centre + b2Vec2(-quarterWidth, -halfHeight),
							centre + b2Vec2(quarterWidth, -halfHeight),
							centre + b2Vec2(halfWidth, 0.0f),
							centre + b2Vec2(quarterWidth, halfHeight),
							centre + b2Vec2(-quarterWidth, halfHeight)
						};
						b2PolygonShape hexShape;
						hexShape.Set(corners, 6);
						addFixture(hexShape);
					}
					else if (tile.GetCollisionShape() == Tile::CollisionShape::Rect)
					{
						// The whole tile: a square, or the ground diamond on isometric maps
						b2Vec2 corners[4] = {
							gridToBody((float)column, (float)row),
							gridToBody((float)column + 1.0f, (float)row),
							gridToBody((float)column + 1.0f, (float)row + 1.0f),
							gridToBody((float)column, (float)row + 1.0f)
						};
						b2PolygonShape rectShape;
						rectShape.Set(corners, 4);
						addFixture(rectShape);
					}
					else if (tile.GetCollisionShape() == Tile::CollisionShape::Polygon)
					{
						const std::vector<Vector2f>& vertices = tile.GetVertices();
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
								addFixture(polygonShape);
							}
						}
					}
				}
			}
		}

		tilemapComp->runtimeBody = bodyHandle;
	}

	// The parent before a rigid body is unparented; the joint is made once every body exists
	if (WeldJoint2DComponent* weldJointComp = entity.TryGetComponent<WeldJoint2DComponent>())
		weldJointComp->entityB = parent;
}

void PhysicsEngine2D::CreateWeldJoint(Entity entity)
{
	WeldJoint2DComponent* weldJointComp = entity.TryGetComponent<WeldJoint2DComponent>();
	if (!weldJointComp || weldJointComp->joint)
		return;
	entt::registry& registry = m_Scene->GetRegistry();
	const PhysicsBodyHandle bodyHandle = FindBodyHandle(registry, entity.GetHandle());
	if (!GetBody(bodyHandle))
		return;

	weldJointComp->bodyA = bodyHandle;
	weldJointComp->entityA = entity.GetHandle();
	weldJointComp->bodyB = PhysicsBodyHandle();

	if (weldJointComp->connectedEntity.IsSet())
	{
		Entity target = weldJointComp->connectedEntity.Resolve(m_Scene);
		if (!target)
		{
			ENGINE_WARN("{0}'s Weld Joint 2D is connected to an entity that isn't in the scene, so it has no joint",
				entity.GetName());
			return;
		}
		if (target == entity)
		{
			ENGINE_WARN("{0}'s Weld Joint 2D is connected to {0} itself, so it has no joint", entity.GetName());
			return;
		}
		if (RigidBody2DComponent* rigidBodyComp = target.TryGetComponent<RigidBody2DComponent>())
			weldJointComp->bodyB = rigidBodyComp->runtimeBody;
		else if (TilemapComponent* tilemapComp = target.TryGetComponent<TilemapComponent>())
			weldJointComp->bodyB = tilemapComp->runtimeBody;
		if (!GetBody(weldJointComp->bodyB))
		{
			ENGINE_WARN("{0}'s Weld Joint 2D is connected to {1}, which has no Rigid Body 2D or tilemap body, so it has no joint",
				entity.GetName(), target.GetName());
			return;
		}
	}
	else if (weldJointComp->entityB != entt::null && registry.valid(weldJointComp->entityB))
	{
		if (RigidBody2DComponent* rigidBodyComp = registry.try_get<RigidBody2DComponent>(weldJointComp->entityB))
			weldJointComp->bodyB = rigidBodyComp->runtimeBody;
		else if (TilemapComponent* tilemapComp = registry.try_get<TilemapComponent>(weldJointComp->entityB))
			weldJointComp->bodyB = tilemapComp->runtimeBody;
	}
	if (!GetBody(weldJointComp->bodyB))
		weldJointComp->bodyB = m_WorldBodyHandle;

	b2Body* bodyA = GetBody(weldJointComp->bodyA);
	b2Body* bodyB = GetBody(weldJointComp->bodyB);
	b2Vec2 worldAnchor = bodyB->GetWorldCenter();

	b2WeldJointDef jointDef;
	jointDef.bodyA = bodyA;
	jointDef.bodyB = bodyB;
	jointDef.localAnchorA = bodyA->GetLocalPoint(worldAnchor);
	jointDef.localAnchorB = bodyB->GetLocalPoint(worldAnchor);
	jointDef.referenceAngle = jointDef.bodyB->GetAngle() - jointDef.bodyA->GetAngle();
	jointDef.collideConnected = weldJointComp->collideConnected;
	jointDef.damping = weldJointComp->damping;
	jointDef.stiffness = weldJointComp->stiffness;
	weldJointComp->joint = AddJoint(m_Box2DWorld->CreateJoint(&jointDef), entity.GetHandle());
}

void PhysicsEngine2D::RebuildWeldJoint(Entity entity)
{
	WeldJoint2DComponent* weldJointComp = entity.TryGetComponent<WeldJoint2DComponent>();
	if (!weldJointComp)
		return;
	if (weldJointComp->joint)
	{
		DestroyJoint(weldJointComp->joint);
		weldJointComp->joint = PhysicsJointHandle();
	}
	CreateWeldJoint(entity);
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
	if (WeldJoint2DComponent* weldJointComp = entity.TryGetComponent<WeldJoint2DComponent>(); weldJointComp && weldJointComp->joint)
	{
		DestroyJoint(weldJointComp->joint);
		weldJointComp->joint = PhysicsJointHandle();
	}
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

void PhysicsEngine2D::ShowDebugDraw(bool show)
{
	PROFILE_FUNCTION();
	if (show) {
		m_Box2DDraw = CreateScope<Box2DDebugDraw>();
		m_Box2DDraw->SetFlags(b2Draw::e_shapeBit);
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
	if (WeldJoint2DComponent* weldJointComp = registry.try_get<WeldJoint2DComponent>(owner); weldJointComp && weldJointComp->joint.Get() == handle)
		weldJointComp->joint = PhysicsJointHandle();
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
		m_FreeShapes.push_back(id);
	}
}
