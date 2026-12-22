#include "AnimationSystem.h"

#include "Animation/Animation.h"
#include "Logging/Instrumentor.h"
#include "Scene/Components/AnimatedSpriteComponent.h"
#include "Scene/Components/LuaScriptComponent.h"
#include "Scene/Components/TilemapComponent.h"
#include "Scene/Entity.h"
#include "Scene/Scene.h"

#include <string>
#include <utility>
#include <vector>

void AnimationSystem::OnUpdate(float deltaTime)
{
	PROFILE_SCOPE("AnimationSystem::OnUpdate");
	entt::registry& registry = m_Scene.GetRegistry();

	struct PendingAnimationEvents
	{
		entt::entity entity;
		std::string animationName;
		std::vector<FiredAnimationEvent> events;
	};
	std::vector<PendingAnimationEvents> pendingAnimationEvents;

	registry.view<AnimatedSpriteComponent>(entt::exclude<DestroyMarker>).each([&pendingAnimationEvents, deltaTime](auto entity, auto& animatedSpriteComp)
		{
			if (!animatedSpriteComp.spriteSheet)
				return;

			std::vector<FiredAnimationEvent> events = animatedSpriteComp.Animate(deltaTime);
			if (!events.empty())
				pendingAnimationEvents.push_back({ entity, animatedSpriteComp.animation, std::move(events) });
		});

	registry.view<TilemapComponent>(entt::exclude<DestroyMarker>).each([deltaTime](auto& tilemapComp)
		{
			tilemapComp.Animate(deltaTime);
		});

	// Called after the view so scripts can add or remove components while handling them
	for (PendingAnimationEvents& pending : pendingAnimationEvents)
	{
		for (const FiredAnimationEvent& event : pending.events)
		{
			if (!registry.valid(pending.entity) || registry.all_of<DestroyMarker>(pending.entity))
				break;
			// Stop once a script has switched clips, so the old clip's later events don't follow
			AnimatedSpriteComponent* animatedSpriteComp = registry.try_get<AnimatedSpriteComponent>(pending.entity);
			if (!animatedSpriteComp || animatedSpriteComp->animation != pending.animationName)
				break;
			LuaScriptComponent* luaScriptComp = registry.try_get<LuaScriptComponent>(pending.entity);
			if (!luaScriptComp)
				break;

			luaScriptComp->Create(Entity{ pending.entity, &m_Scene });
			if (event.type == FiredAnimationEvent::Type::Event)
				luaScriptComp->OnAnimationEvent(event.name, pending.animationName);
			else
				luaScriptComp->OnAnimationFinished(pending.animationName);
		}
	}
}
