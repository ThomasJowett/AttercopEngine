#include "BehaviourTreeSystem.h"

#include "AI/BehaviourTree.h"
#include "Logging/Instrumentor.h"
#include "Scene/Components/BehaviourTreeComponent.h"
#include "Scene/Entity.h"
#include "Scene/Scene.h"

void BehaviourTreeSystem::OnRuntimeStart()
{
	PROFILE_SCOPE("BehaviourTreeSystem::OnRuntimeStart");
	m_Scene.GetRegistry().view<BehaviourTreeComponent>().each(
		[this](const auto entity, auto& behaviourTreeComponent)
		{
			if (behaviourTreeComponent.behaviourTree)
				behaviourTreeComponent.behaviourTree->Bind(Entity{ entity, &m_Scene });
		});
}

void BehaviourTreeSystem::OnEntitiesAdded(const std::vector<Entity>& roots)
{
	PROFILE_SCOPE("BehaviourTreeSystem::OnEntitiesAdded");
	for (Entity& entity : WithDescendants(roots))
	{
		if (BehaviourTreeComponent* behaviourTreeComponent = entity.TryGetComponent<BehaviourTreeComponent>())
		{
			if (behaviourTreeComponent->behaviourTree)
				behaviourTreeComponent->behaviourTree->Bind(entity);
		}
	}
}

void BehaviourTreeSystem::OnUpdate(float deltaTime)
{
	PROFILE_SCOPE("BehaviourTreeSystem::OnUpdate");
	m_Scene.GetRegistry().view<BehaviourTreeComponent>(entt::exclude<DestroyMarker>).each([deltaTime](auto entity, auto& behaviourTreeComponent)
		{
			if (behaviourTreeComponent.behaviourTree)
				behaviourTreeComponent.behaviourTree->update(deltaTime);
		});
}
