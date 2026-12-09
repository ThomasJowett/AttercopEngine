#include "StateMachineSystem.h"

#include "AI/StateMachine.h"
#include "Logging/Instrumentor.h"
#include "Scene/Components/StateMachineComponent.h"
#include "Scene/Entity.h"
#include "Scene/Scene.h"

void StateMachineSystem::OnRuntimeStart()
{
	PROFILE_SCOPE("StateMachineSystem::OnRuntimeStart");
	m_Scene.GetRegistry().view<StateMachineComponent>().each(
		[this](const auto entity, auto& stateMachineComponent)
		{
			if (stateMachineComponent.stateMachine)
				stateMachineComponent.stateMachine->Bind(Entity{ entity, &m_Scene });
		});
}

void StateMachineSystem::OnEntitiesAdded(const std::vector<Entity>& roots)
{
	PROFILE_SCOPE("StateMachineSystem::OnEntitiesAdded");
	for (Entity& entity : WithDescendants(roots))
	{
		if (StateMachineComponent* stateMachineComponent = entity.TryGetComponent<StateMachineComponent>())
		{
			if (stateMachineComponent->stateMachine)
				stateMachineComponent->stateMachine->Bind(entity);
		}
	}
}

void StateMachineSystem::OnUpdate(float deltaTime)
{
	PROFILE_SCOPE("StateMachineSystem::OnUpdate");
	m_Scene.GetRegistry().view<StateMachineComponent>(entt::exclude<DestroyMarker>).each([deltaTime](auto entity, auto& stateMachineComponent)
		{
			if (stateMachineComponent.stateMachine)
				stateMachineComponent.stateMachine->Update(deltaTime);
		});
}
