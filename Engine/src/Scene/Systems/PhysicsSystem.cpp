#include "PhysicsSystem.h"

#include "Core/Application.h"
#include "Logging/Instrumentor.h"
#include "Physics/Contact2D.h"
#include "Physics/JointComponents.h"
#include "Physics/PhysicsEngine2D.h"
#include "Asset/Tileset.h"
#include "Scene/Components/BoxCollider2DComponent.h"
#include "Scene/Components/CapsuleCollider2DComponent.h"
#include "Scene/Components/CircleCollider2DComponent.h"
#include "Scene/Components/EdgeCollider2DComponent.h"
#include "Scene/Components/LuaScriptComponent.h"
#include "Scene/Components/PolygonCollider2DComponent.h"
#include "Scene/Components/RigidBody2DComponent.h"
#include "Scene/Components/Rope2DComponent.h"
#include "Scene/Components/TilemapComponent.h"
#include "Scene/Entity.h"
#include "Scene/Scene.h"

PhysicsSystem::PhysicsSystem(Scene& scene)
	: SceneSystem(scene)
{
}

PhysicsSystem::~PhysicsSystem()
{
	ConnectAdded(false);
}

namespace
{
	template<typename T>
	struct ComponentTag { using Type = T; };

	template<typename... Component>
	bool AnyOf(entt::registry& registry)
	{
		return (... || !registry.view<Component>().empty());
	}

	// A rigid body, a collider, a joint, a rope or a tilemap with collision
	bool UsesPhysics(entt::registry& registry)
	{
		if (AnyOf<RigidBody2DComponent, BoxCollider2DComponent, CircleCollider2DComponent, PolygonCollider2DComponent,
			CapsuleCollider2DComponent, EdgeCollider2DComponent, JOINT_COMPONENTS, Rope2DComponent>(registry))
			return true;
		for (auto [entity, tilemap] : registry.view<TilemapComponent>().each())
		{
			if (tilemap.tileset && tilemap.tileset->HasCollision())
				return true;
		}
		return false;
	}
}

void PhysicsSystem::OnRuntimeStart()
{
	PROFILE_SCOPE("PhysicsSystem::OnRuntimeStart");
	ConnectAdded(true);
	if (UsesPhysics(m_Scene.GetRegistry()))
	{
		CreateWorld();
		m_Engine->InitializeScene();
	}
}

void PhysicsSystem::OnEntitiesAdded(const std::vector<Entity>& roots)
{
	PROFILE_SCOPE("PhysicsSystem::OnEntitiesAdded");
	if (m_Engine)
		m_Engine->InitializeEntities(roots);
}

void PhysicsSystem::OnRuntimeStop()
{
	PROFILE_SCOPE("PhysicsSystem::OnRuntimeStop");
	ConnectAdded(false);
	m_Engine.reset();
}

void PhysicsSystem::CreateWorld()
{
	PROFILE_SCOPE("PhysicsSystem::CreateWorld");
	m_Engine = CreateScope<PhysicsEngine2D>(m_Scene.GetGravity(), &m_Scene);
	if (m_ShowDebug)
		m_Engine->ShowDebugDraw(m_ShowDebug);
}

void PhysicsSystem::OnPhysicsComponentAdded(entt::registry& registry, entt::entity entity)
{
	// Empty: bodies are made as they would be in a world made at start
	if (!m_Engine)
		CreateWorld();
}

void PhysicsSystem::OnJointComponentAdded(entt::registry& registry, entt::entity entity)
{
	if (!m_Engine)
		CreateWorld();
	// Made next step, once its fields are set and its bodies exist
	m_Engine->QueueJoints(entity);
}

void PhysicsSystem::ConnectAdded(bool connect)
{
	if (connect == m_Connected)
		return;
	m_Connected = connect;
	entt::registry& registry = m_Scene.GetRegistry();
	auto connectOne = [this, &registry, connect](auto tag)
		{
			using Component = typename decltype(tag)::Type;
			if (connect)
				registry.on_construct<Component>().template connect<&PhysicsSystem::OnPhysicsComponentAdded>(*this);
			else
				registry.on_construct<Component>().template disconnect<&PhysicsSystem::OnPhysicsComponentAdded>(*this);
		};
	connectOne(ComponentTag<RigidBody2DComponent>{});
	connectOne(ComponentTag<BoxCollider2DComponent>{});
	connectOne(ComponentTag<CircleCollider2DComponent>{});
	connectOne(ComponentTag<PolygonCollider2DComponent>{});
	connectOne(ComponentTag<CapsuleCollider2DComponent>{});
	connectOne(ComponentTag<EdgeCollider2DComponent>{});
	connectOne(ComponentTag<TilemapComponent>{});
	ConnectJointsAdded<JOINT_COMPONENTS, Rope2DComponent>(connect);
}

template<typename... Joint>
void PhysicsSystem::ConnectJointsAdded(bool connect)
{
	entt::registry& registry = m_Scene.GetRegistry();
	if (connect)
		(registry.on_construct<Joint>().template connect<&PhysicsSystem::OnJointComponentAdded>(*this), ...);
	else
		(registry.on_construct<Joint>().template disconnect<&PhysicsSystem::OnJointComponentAdded>(*this), ...);
}

void PhysicsSystem::OnFixedUpdate()
{
	PROFILE_SCOPE("PhysicsSystem::OnFixedUpdate");
	if (m_Engine)
		m_Engine->OnFixedUpdate();
}

void PhysicsSystem::OnUpdate(float deltaTime)
{
	PROFILE_SCOPE("PhysicsSystem::OnUpdate");
	if (m_Engine)
		m_Engine->Interpolate(Application::GetFixedUpdateFraction());
}

void PhysicsSystem::DispatchContacts()
{
	if (!m_Engine || m_Engine->GetContacts().Empty())
		return;

	entt::registry& registry = m_Scene.GetRegistry();
	// Looked up for each call, as a script may add components
	auto listener = [&registry](entt::entity entity) -> LuaScriptComponent*
		{
			if (!registry.valid(entity) || registry.all_of<DestroyMarker>(entity))
				return nullptr;
			LuaScriptComponent* script = registry.try_get<LuaScriptComponent>(entity);
			return script && script->IsContactListener() ? script : nullptr;
		};
	// Only begin for an entity that still exists, and only end what began, so scripts get matched pairs
	m_Engine->GetContacts().Dispatch(
		[&listener](entt::entity entity) { return listener(entity) != nullptr; },
		[&registry](entt::entity other) { return registry.valid(other); },
		[this, &listener](entt::entity entity, entt::entity other, Vector2f normal, Vector2f point)
		{
			listener(entity)->OnBeginContact(Entity(other, &m_Scene), normal, point);
		},
		[this, &listener, &registry](entt::entity entity, entt::entity other)
		{
			listener(entity)->OnEndContact(registry.valid(other) ? Entity(other, &m_Scene) : Entity());
		});
}

void PhysicsSystem::RebuildBody(Entity entity)
{
	if (m_Engine)
		m_Engine->RebuildBody(entity);
}

void PhysicsSystem::ApplyRigidBodySettings(RigidBody2DComponent& rigidBody)
{
	if (m_Engine)
		m_Engine->ApplyRigidBodySettings(rigidBody);
}

void PhysicsSystem::SetGravity(const Vector2f& gravity)
{
	if (m_Engine)
		m_Engine->SetGravity(gravity);
}

void PhysicsSystem::SetShowDebug(bool show)
{
	if (m_Engine)
		m_Engine->ShowDebugDraw(show);
	m_ShowDebug = show;
}

void PhysicsSystem::OnRender()
{
	if (m_Engine)
		m_Engine->OnRender();
}

void PhysicsSystem::OnEntityDestroyed(Entity entity)
{
	if (m_Engine)
		m_Engine->DestroyEntity(entity);
}
