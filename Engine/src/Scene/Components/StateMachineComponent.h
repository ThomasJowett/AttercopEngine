#pragma once

#include "AI/StateMachine.h"
#include "AI/StateMachineSerializer.h"
#include "Reflection/ReflectionFwd.h"
#include "AI/BehaviourTree.h"

#include <string>
#include <utility>

struct StateMachineComponent
{
	StateMachineComponent() = default;
	// Copies reload the state machine so each entity gets its own current state and Lua environments
	StateMachineComponent(const StateMachineComponent& other)
		:filepath(other.filepath)
	{
		stateMachine = filepath.empty() ? other.stateMachine : StateMachineSerializer::Load(filepath);
	}
	StateMachineComponent& operator=(const StateMachineComponent& other)
	{
		if (this != &other)
		{
			StateMachineComponent copy(other);
			*this = std::move(copy);
		}
		return *this;
	}
	StateMachineComponent(StateMachineComponent&&) = default;
	StateMachineComponent& operator=(StateMachineComponent&&) = default;

	// Loaded per entity rather than shared through AssetManager, as the state machine holds runtime state
	Ref<StateMachine> stateMachine;

	std::filesystem::path filepath;

	std::string GetCurrentStateName() const { return stateMachine ? stateMachine->GetCurrentStateName() : std::string(); }
	std::string GetPreviousStateName() const { return stateMachine ? stateMachine->GetPreviousStateName() : std::string(); }
	bool ChangeState(const std::string& name) { return stateMachine && stateMachine->ChangeState(name); }
	Ref<BehaviourTree::Blackboard> GetBlackboard() const { return stateMachine ? stateMachine->GetBlackboard() : nullptr; }
	bool SetTrigger(const std::string& key) { return stateMachine && stateMachine->SetTrigger(key); }

	static void Describe(Reflection::Builder<StateMachineComponent>& c);
};
