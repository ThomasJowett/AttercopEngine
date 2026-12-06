#pragma once

#include "Core/core.h"
#include "math/Vector2f.h"
#include "AI/Tasks.h"
#include "Asset/LuaScript.h"
#include "Scene/Entity.h"

#include "sol/sol.hpp"
#include "AI/BehaviourTree.h"

#include <filesystem>
#include <set>
#include <string>
#include <unordered_map>
#include <vector>
#include <cstddef>

class StateMachine;

class State
{
public:
	explicit State(const std::string& name) : m_Name(name) {}
	virtual ~State() = default;

	virtual void Enter() {}
	virtual void During(float deltaTime) {}
	virtual void Exit() {}

	const std::string& GetName() const { return m_Name; }

	Vector2f GetEditorPosition() const { return m_EditorPosition; }
	void SetEditorPosition(Vector2f editorPosition) { m_EditorPosition = editorPosition; }

private:
	std::string m_Name;
	Vector2f m_EditorPosition;
};

// Runs a Lua script's OnStateEntry, OnStateUpdate and OnStateExit, the same way a behaviour tree CustomTask does
class LuaState : public State
{
public:
	LuaState(const std::string& name, const std::filesystem::path& filepath);
	~LuaState();

	void Enter() override;
	void During(float deltaTime) override;
	void Exit() override;

	// Runs the script in a fresh environment with CurrentScene, CurrentEntity, StateMachine and Blackboard set
	bool Bind(Entity entity, StateMachine* stateMachine);

	const std::filesystem::path& GetScriptPath() const { return m_ScriptPath; }

private:
	template<typename... Args>
	void Call(const Ref<sol::protected_function>& function, const char* name, Args&&... args);

	std::filesystem::path m_ScriptPath;
	Ref<LuaScript> m_LuaScript;

	Ref<sol::environment> m_SolEnvironment;
	Ref<sol::protected_function> m_OnStateEntryFunc;
	Ref<sol::protected_function> m_OnStateUpdateFunc;
	Ref<sol::protected_function> m_OnStateExitFunc;
};

class StateMachine : public std::enable_shared_from_this<StateMachine>
{
public:
	// The reserved name of the node whose transitions apply from every state
	static constexpr const char* c_AnyState = "AnyState";

	// One test on a transition; all of a transition's conditions must pass for it to fire
	struct Condition
	{
		enum class Type { Compare, Trigger, TimeInState };
		enum class Comparison { Equal, NotEqual, Less, LessOrEqual, Greater, GreaterOrEqual };

		Type type = Type::Compare;
		std::string key;	// Compare and Trigger
		Comparison comparison = Comparison::Equal;	// Compare
		BehaviourTree::SetBlackboard::Value value;	// Compare, its type is the key's
		float minTime = 0.0f;	// TimeInState, in seconds

		bool operator==(const Condition& other) const;
		bool operator!=(const Condition& other) const { return !(*this == other); }
	};

	struct Transition
	{
		std::string from;	// a state's name, or c_AnyState
		std::string to;
		std::vector<Condition> conditions;

		// Fires on its own when its conditions pass; a manual one is only taken by ChangeState
		bool IsAutomatic() const { return !conditions.empty(); }
	};

	StateMachine();

	// Binds every Lua state to the entity and resets, so the initial state is entered on the next update
	void Bind(Entity entity);
	// Runs the current state's OnStateUpdate, then the first automatic transition that passes, then clears triggers
	void Update(float deltaTime);

	// Changes along a drawn arrow from the current state or Any State, and fails with an error otherwise. Called
	// from inside a state's callbacks, the change happens once that callback returns.
	bool ChangeState(const std::string& name);

	// Sets a trigger key, which is cleared when a transition that tests it fires, or at the end of the next update
	bool SetTrigger(const std::string& key);

	void AddState(Ref<State> state);
	Ref<State> GetState(const std::string& name) const;
	const std::vector<Ref<State>>& GetStates() const { return m_States; }

	const std::string& GetInitialState() const { return m_InitialState; }
	void SetInitialState(const std::string& name) { m_InitialState = name; }

	// A state's transitions are checked in the order they're added
	void AddTransition(const Transition& transition);
	void AddTransition(const std::string& from, const std::string& to) { AddTransition(Transition{ from, to, {} }); }
	const std::vector<Transition>& GetTransitions() const { return m_Transitions; }
	bool HasTransition(const std::string& from, const std::string& to) const;

	const Ref<BehaviourTree::Blackboard>& GetBlackboard() const { return m_Blackboard; }
	const std::set<std::string>& GetTriggers() const { return m_Triggers; }
	void SetTriggers(const std::set<std::string>& triggers) { m_Triggers = triggers; }

	std::string GetCurrentStateName() const { return m_CurrentState ? m_CurrentState->GetName() : std::string(); }
	std::string GetPreviousStateName() const { return m_PreviousState ? m_PreviousState->GetName() : std::string(); }
	float GetTimeInState() const { return m_TimeInState; }

	Vector2f GetEditorPosition() const { return m_EditorPosition; }
	void SetEditorPosition(Vector2f editorPosition) { m_EditorPosition = editorPosition; }
	Vector2f GetAnyStateEditorPosition() const { return m_AnyStatePosition; }
	void SetAnyStateEditorPosition(Vector2f editorPosition) { m_AnyStatePosition = editorPosition; }

	// Named in errors
	const std::filesystem::path& GetFilepath() const { return m_Filepath; }
	void SetFilepath(const std::filesystem::path& filepath) { m_Filepath = filepath; }

	// Loaded from a file in a newer format, which the Editor won't save over
	bool IsNewerFormat() const { return m_NewerFormat; }
	void SetNewerFormat(bool newerFormat) { m_NewerFormat = newerFormat; }

	// Whether a comparison can be used on a value type: == and != on any, the rest on numbers only
	static bool IsComparisonAllowed(BehaviourTree::SetBlackboard::ValueType type, Condition::Comparison comparison);

private:
	void TransitionTo(Ref<State> newState);
	void BuildTransitionLookup();
	bool Passes(const Condition& condition) const;
	bool Passes(const Transition& transition) const;
	// The first automatic transition that passes, from Any State then the current state
	const Transition* FindPassingTransition();
	void ClearTriggers();
	std::string Describe() const;

	std::vector<Ref<State>> m_States;
	std::vector<Transition> m_Transitions;
	std::string m_InitialState;

	// Indices into m_Transitions in priority order, built on the first update after they change
	std::unordered_map<std::string, std::vector<size_t>> m_TransitionsFrom;
	std::vector<size_t> m_AnyStateTransitions;
	bool m_TransitionLookupBuilt = false;

	Ref<BehaviourTree::Blackboard> m_Blackboard;
	std::set<std::string> m_Triggers;

	Ref<State> m_CurrentState;
	Ref<State> m_PreviousState;
	Ref<State> m_PendingState;
	float m_TimeInState = 0.0f;
	bool m_Started = false;
	bool m_InCallback = false;
	bool m_NewerFormat = false;

	std::filesystem::path m_Filepath;
	Vector2f m_EditorPosition; // Entry node
	Vector2f m_AnyStatePosition = Vector2f(0.0f, 120.0f); // below Entry
};
