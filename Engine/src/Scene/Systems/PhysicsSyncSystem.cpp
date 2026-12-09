#include "PhysicsSyncSystem.h"

#include "Logging/Instrumentor.h"
#include "Physics/PhysicsEngine2D.h"
#include "Scene/Components/BoxCollider2DComponent.h"
#include "Scene/Components/CapsuleCollider2DComponent.h"
#include "Scene/Components/CircleCollider2DComponent.h"
#include "Scene/Components/PolygonCollider2DComponent.h"
#include "Scene/Components/RigidBody2DComponent.h"
#include "Scene/Components/TilemapComponent.h"
#include "Scene/Components/TransformComponent.h"
#include "Scene/Scene.h"
#include "Scene/Systems/PhysicsSystem.h"

#include "box2d/box2d.h"

void PhysicsSyncSystem::OnFixedUpdate()
{
	PROFILE_SCOPE("PhysicsSyncSystem::OnFixedUpdate");
	PhysicsEngine2D* physics = m_Scene.GetSystem<PhysicsSystem>().GetEngine();
	if (!physics)
		return;

	entt::registry& registry = m_Scene.GetRegistry();
	physics->RemoveOldContacts();
	registry.view<TransformComponent, RigidBody2DComponent>().each([=](auto entity, auto& transformComp, auto& rigidBodyComp)
		{
			// Bodies added this step get their Box2D body at the start of the next one
			if (rigidBodyComp.runtimeBody)
				rigidBodyComp.runtimeBody->SetTransform(b2Vec2(transformComp.GetPosition().x, transformComp.GetPosition().y), transformComp.GetAngle2D());
		});

	registry.view<TransformComponent, BoxCollider2DComponent>(entt::exclude<RigidBody2DComponent>).each([=](auto entity, auto& transformComp, auto& colliderComp)
		{
			if (colliderComp.runtimeBody)
				colliderComp.runtimeBody->SetTransform(b2Vec2(transformComp.GetPosition().x, transformComp.GetPosition().y), transformComp.GetAngle2D());
		});

	registry.view<TransformComponent, CircleCollider2DComponent>(entt::exclude<RigidBody2DComponent>).each([=](auto entity, auto& transformComp, auto& colliderComp)
		{
			if (colliderComp.runtimeBody)
				colliderComp.runtimeBody->SetTransform(b2Vec2(transformComp.GetPosition().x, transformComp.GetPosition().y), transformComp.GetAngle2D());
		});

	registry.view<TransformComponent, PolygonCollider2DComponent>(entt::exclude<RigidBody2DComponent>).each([=](auto entity, auto& transformComp, auto& colliderComp)
		{
			if (colliderComp.runtimeBody)
				colliderComp.runtimeBody->SetTransform(b2Vec2(transformComp.GetPosition().x, transformComp.GetPosition().y), transformComp.GetAngle2D());
		});

	registry.view<TransformComponent, CapsuleCollider2DComponent>(entt::exclude<RigidBody2DComponent>).each([=](auto entity, auto& transformComp, auto& colliderComp)
		{
			if (colliderComp.runtimeBody)
				colliderComp.runtimeBody->SetTransform(b2Vec2(transformComp.GetPosition().x, transformComp.GetPosition().y), transformComp.GetAngle2D());
		});

	registry.view<TransformComponent, TilemapComponent>(entt::exclude<RigidBody2DComponent>).each([=](auto entity, auto& transformComp, auto& colliderComp)
		{
			if (colliderComp.runtimeBody)
				colliderComp.runtimeBody->SetTransform(b2Vec2(transformComp.GetPosition().x, transformComp.GetPosition().y), transformComp.GetAngle2D());
		});
}
