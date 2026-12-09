#include "ScriptSystem.h"

#include "Asset/LuaScript.h"
#include "Input/InputActionSystem.h"
#include "Logging/Instrumentor.h"
#include "Logging/Logger.h"
#include "Scene/Components/LuaScriptComponent.h"
#include "Scene/Entity.h"
#include "Scene/Scene.h"
#include "Scene/Systems/PhysicsSystem.h"
#include "Scripting/Lua/LuaManager.h"

void ScriptSystem::OnRuntimeStart()
{
	PROFILE_SCOPE("ScriptSystem::OnRuntimeStart");
	InputActionSystem::ResetState();

	m_Scene.GetRegistry().view<LuaScriptComponent>().each(
		[this](const auto entity, auto& scriptComponent)
		{
			if (!scriptComponent.script)
			{
				ENGINE_WARN("{0} has a Lua Script component with no script", Entity{ entity, &m_Scene }.GetName());
				return;
			}

			bool result = scriptComponent.ParseScript(Entity{ entity, &m_Scene });
			if (result)
			{
				scriptComponent.OnCreate();
				scriptComponent.created = true;
			}
			else
			{
				ENGINE_ERROR("Failed to parse lua script {0}", scriptComponent.script->GetFilepath().string());
			}
		});
}

void ScriptSystem::OnEntitiesAdded(const std::vector<Entity>& roots)
{
	PROFILE_SCOPE("ScriptSystem::OnEntitiesAdded");
	for (Entity& entity : WithDescendants(roots))
	{
		if (LuaScriptComponent* scriptComponent = entity.TryGetComponent<LuaScriptComponent>(); scriptComponent && scriptComponent->script)
		{
			if (!scriptComponent->ParseScript(entity))
				ENGINE_ERROR("Failed to parse lua script {0}", scriptComponent->script->GetFilepath());
		}
	}
}

void ScriptSystem::OnRuntimeStop()
{
	PROFILE_SCOPE("ScriptSystem::OnRuntimeStop");
	InputActionSystem::ResetState();
	LuaManager::CleanUp();
}

void ScriptSystem::OnUpdate(float deltaTime)
{
	PROFILE_SCOPE("ScriptSystem::OnUpdate");
	m_Scene.GetRegistry().view<LuaScriptComponent>(entt::exclude<DestroyMarker>).each([this, deltaTime](auto entity, auto& luaScriptComp)
		{
			luaScriptComp.Create(Entity{ entity, &m_Scene });
			luaScriptComp.OnUpdate(deltaTime);

			for (const InputActionEvent& inputActionEvent : InputActionSystem::GetPendingEvents())
				luaScriptComp.OnInputAction(inputActionEvent.actionName, inputActionEvent.phase);
		});
}

void ScriptSystem::OnFixedUpdate()
{
	PROFILE_SCOPE("ScriptSystem::OnFixedUpdate");
	m_Scene.GetRegistry().view<LuaScriptComponent>(entt::exclude<DestroyMarker>).each([this](auto entity, auto& luaScriptComp)
		{
			luaScriptComp.Create(Entity{ entity, &m_Scene });
			luaScriptComp.OnFixedUpdate();
		});
	// After every script's OnFixedUpdate, so each sees the step before any contact is sent
	m_Scene.GetSystem<PhysicsSystem>().DispatchContacts();
}
