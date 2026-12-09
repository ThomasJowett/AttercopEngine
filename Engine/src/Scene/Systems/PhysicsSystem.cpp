#include "PhysicsSystem.h"

#include "Logging/Instrumentor.h"
#include "Physics/Contact2D.h"
#include "Physics/PhysicsEngine2D.h"
#include "Scene/Components/LuaScriptComponent.h"
#include "Scene/Entity.h"
#include "Scene/Scene.h"

PhysicsSystem::PhysicsSystem(Scene& scene)
	: SceneSystem(scene)
{
}

PhysicsSystem::~PhysicsSystem() = default;

void PhysicsSystem::OnRuntimeStart()
{
	PROFILE_SCOPE("PhysicsSystem::OnRuntimeStart");
	m_Engine = CreateScope<PhysicsEngine2D>(m_Scene.GetGravity(), &m_Scene);

	if (m_ShowDebug)
		m_Engine->ShowDebugDraw(m_ShowDebug);
}

void PhysicsSystem::OnEntitiesAdded(const std::vector<Entity>& roots)
{
	PROFILE_SCOPE("PhysicsSystem::OnEntitiesAdded");
	m_Engine->InitializeEntities(roots);
}

void PhysicsSystem::OnRuntimeStop()
{
	PROFILE_SCOPE("PhysicsSystem::OnRuntimeStop");
	m_Engine.reset();
}

void PhysicsSystem::OnFixedUpdate()
{
	PROFILE_SCOPE("PhysicsSystem::OnFixedUpdate");
	if (m_Engine)
		m_Engine->OnFixedUpdate();
}

void PhysicsSystem::DispatchContacts(LuaScriptComponent& script)
{
	if (!m_Engine || !script.IsContactListener() || m_Engine->GetContactListener()->m_Contacts.empty())
		return;

	entt::registry& registry = m_Scene.GetRegistry();
	for (auto fixture : script.GetFixtures())
	{
		for (Contact2D& contact : m_Engine->GetContactListener()->m_Contacts)
		{
			if (contact.fixtureA != fixture && contact.fixtureB != fixture)
				continue;

			const bool ownsA = fixture == contact.fixtureA;
			const entt::entity other = ownsA ? contact.entityB : contact.entityA;
			bool& beginReported = ownsA ? contact.triggeredB : contact.triggeredA;

			// Only begin for an entity that still exists, and only end what began, so scripts get matched pairs
			if (!beginReported && registry.valid(other))
			{
				// The normal points from this entity towards the other
				Vector2f normal = ownsA ? contact.normal : contact.normal * -1.0f;
				script.OnBeginContact(Entity(other, &m_Scene), normal, contact.point);
				beginReported = true;
			}

			if (contact.old && beginReported)
				script.OnEndContact(registry.valid(other) ? Entity(other, &m_Scene) : Entity());
		}
	}
}

void PhysicsSystem::RebuildBody(Entity entity)
{
	if (m_Engine)
		m_Engine->RebuildBody(entity);
}

void PhysicsSystem::RebuildWeldJoint(Entity entity)
{
	if (m_Engine)
		m_Engine->RebuildWeldJoint(entity);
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
