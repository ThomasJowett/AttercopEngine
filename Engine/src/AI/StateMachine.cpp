#include "StateMachine.h"

#include "Core/Application.h"
#include "Logging/Instrumentor.h"
#include "Scene/AssetManager.h"
#include "Scene/SceneManager.h"
#include "Scripting/Lua/LuaErrorEvent.h"
#include "Scripting/Lua/LuaManager.h"
#include "Logging/Logger.h"
#include "Asset/LuaScript.h"

#include <algorithm>
#include <memory>

namespace
{
// Caps chained changes (a state changing again from OnStateEntry) so a loop can't hang the game
constexpr int c_MaxTransitionsPerChange = 16;
}

LuaState::LuaState(const std::string& name, const std::filesystem::path& filepath)
	:State(name), m_ScriptPath(filepath)
{
	PROFILE_FUNCTION();

	if (!filepath.empty())
		m_LuaScript = AssetManager::GetAsset<LuaScript>(filepath);
}

LuaState::~LuaState()
{
}

bool LuaState::Bind(Entity entity, StateMachine* stateMachine)
{
	PROFILE_FUNCTION();

	m_SolEnvironment.reset();
	m_OnStateEntryFunc.reset();
	m_OnStateUpdateFunc.reset();
	m_OnStateExitFunc.reset();

	if (!m_LuaScript)
	{
		if (!m_ScriptPath.empty())
			ENGINE_ERROR("State '{0}' could not load lua script {1}", GetName(), m_ScriptPath);
		return false;
	}

	sol::state& lua = LuaManager::GetState();
	m_SolEnvironment = CreateRef<sol::environment>(lua, sol::create, lua.globals());

	(*m_SolEnvironment)["CurrentScene"] = SceneManager::CurrentScene();
	(*m_SolEnvironment)["CurrentEntity"] = entity;

	// Weak so a script holding on to these can't keep the state machine alive
	std::weak_ptr<StateMachine> weakStateMachine = stateMachine->weak_from_this();
	sol::table stateMachineTable = lua.create_table();
	stateMachineTable.set_function("ChangeState", [weakStateMachine](const std::string& name)
		{
			if (Ref<StateMachine> machine = weakStateMachine.lock())
				return machine->ChangeState(name);
			return false;
		});
	stateMachineTable.set_function("GetCurrentStateName", [weakStateMachine]()
		{
			Ref<StateMachine> machine = weakStateMachine.lock();
			return machine ? machine->GetCurrentStateName() : std::string();
		});
	stateMachineTable.set_function("GetPreviousStateName", [weakStateMachine]()
		{
			Ref<StateMachine> machine = weakStateMachine.lock();
			return machine ? machine->GetPreviousStateName() : std::string();
		});
	(*m_SolEnvironment)["StateMachine"] = stateMachineTable;
	(*m_SolEnvironment)["Blackboard"] = stateMachine->GetBlackboard();

	sol::protected_function_result result = lua.script(m_LuaScript->GetSource(), *m_SolEnvironment, sol::script_pass_on_error);

	if (!result.valid())
	{
		sol::error error = result;

		auto event = LuaErrorEvent(m_ScriptPath.string(), error.what());
		Application::CallEvent(event);
		return false;
	}

	m_OnStateEntryFunc = CreateRef<sol::protected_function>((*m_SolEnvironment)["OnStateEntry"]);
	if (!m_OnStateEntryFunc->valid())
		m_OnStateEntryFunc.reset();

	m_OnStateUpdateFunc = CreateRef<sol::protected_function>((*m_SolEnvironment)["OnStateUpdate"]);
	if (!m_OnStateUpdateFunc->valid())
		m_OnStateUpdateFunc.reset();

	m_OnStateExitFunc = CreateRef<sol::protected_function>((*m_SolEnvironment)["OnStateExit"]);
	if (!m_OnStateExitFunc->valid())
		m_OnStateExitFunc.reset();

	lua.collect_garbage();
	return true;
}

template<typename... Args>
void LuaState::Call(const Ref<sol::protected_function>& function, const char* name, Args&&... args)
{
	if (!function)
		return;

	sol::protected_function_result result = function->call(std::forward<Args>(args)...);
	if (!result.valid())
	{
		sol::error error = result;
		ENGINE_ERROR("Failed to execute lua script '{0}' in state '{1}': {2}", name, GetName(), error.what());
		LuaErrorEvent luaErrorEvent(m_ScriptPath.string(), error.what());
		Application::CallEvent(luaErrorEvent);
	}
}

void LuaState::Enter()
{
	PROFILE_FUNCTION();
	Call(m_OnStateEntryFunc, "OnStateEntry");
}

void LuaState::During(float deltaTime)
{
	PROFILE_FUNCTION();
	Call(m_OnStateUpdateFunc, "OnStateUpdate", deltaTime);
}

void LuaState::Exit()
{
	PROFILE_FUNCTION();
	Call(m_OnStateExitFunc, "OnStateExit");
}

/* ------------------------------------------------------------------------------------------------------------------ */

StateMachine::StateMachine()
	:m_Blackboard(CreateRef<BehaviourTree::Blackboard>())
{
}

bool StateMachine::Condition::operator==(const Condition& other) const
{
	if (type != other.type)
		return false;
	switch (type)
	{
	case Type::TimeInState:
		return minTime == other.minTime;
	case Type::Trigger:
		return key == other.key;
	case Type::Compare:
		break;
	}

	using ValueType = BehaviourTree::SetBlackboard::ValueType;
	if (key != other.key || comparison != other.comparison || value.type != other.value.type)
		return false;
	switch (value.type)
	{
	case ValueType::Bool:	return value.boolValue == other.value.boolValue;
	case ValueType::Int:	return value.intValue == other.value.intValue;
	case ValueType::Float:
	case ValueType::Double:	return value.numberValue == other.value.numberValue;
	case ValueType::String:	return value.stringValue == other.value.stringValue;
	case ValueType::Vec2:	return value.vectorValue.x == other.value.vectorValue.x && value.vectorValue.y == other.value.vectorValue.y;
	case ValueType::Vec3:	return value.vectorValue == other.value.vectorValue;
	}
	return false;
}

bool StateMachine::IsComparisonAllowed(BehaviourTree::SetBlackboard::ValueType type, Condition::Comparison comparison)
{
	using ValueType = BehaviourTree::SetBlackboard::ValueType;
	if (comparison == Condition::Comparison::Equal || comparison == Condition::Comparison::NotEqual)
		return true;
	return type == ValueType::Int || type == ValueType::Float || type == ValueType::Double;
}

void StateMachine::Bind(Entity entity)
{
	PROFILE_FUNCTION();

	for (const Ref<State>& state : m_States)
	{
		if (Ref<LuaState> luaState = std::dynamic_pointer_cast<LuaState>(state))
			luaState->Bind(entity, this);
	}

	m_CurrentState.reset();
	m_PreviousState.reset();
	m_PendingState.reset();
	m_TimeInState = 0.0f;
	m_Started = false;
}

void StateMachine::Update(float deltaTime)
{
	PROFILE_FUNCTION();

	if (!m_TransitionLookupBuilt)
		BuildTransitionLookup();

	if (!m_Started)
	{
		m_Started = true;
		if (Ref<State> initialState = GetState(m_InitialState))
			TransitionTo(initialState);
		else if (!m_States.empty())
			ENGINE_ERROR("{0} has no initial state named '{1}'", Describe(), m_InitialState);
	}

	if (!m_CurrentState)
	{
		ClearTriggers();
		return;
	}

	m_TimeInState += deltaTime;

	m_InCallback = true;
	m_CurrentState->During(deltaTime);
	m_InCallback = false;

	// A script's own ChangeState takes precedence over the rules
	if (m_PendingState)
		TransitionTo(m_PendingState);
	else if (const Transition* transition = FindPassingTransition())
	{
		for (const Condition& condition : transition->conditions)
		{
			if (condition.type == Condition::Type::Trigger)
				m_Blackboard->setBool(condition.key, false);
		}
		TransitionTo(GetState(transition->to));
	}

	ClearTriggers();
}

bool StateMachine::ChangeState(const std::string& name)
{
	Ref<State> state = GetState(name);
	if (!state)
	{
		ENGINE_ERROR("{0} has no state named '{1}'", Describe(), name);
		return false;
	}

	// Before the first update the machine is about to start in its initial state
	std::string from = m_CurrentState ? m_CurrentState->GetName() : (m_Started ? std::string() : m_InitialState);
	if (from != name && !HasTransition(from, name) && !HasTransition(c_AnyState, name))
	{
		ENGINE_ERROR("{0} can't change from '{1}' to '{2}': there's no arrow between them. Draw an arrow from {1} to {2}, or from Any State to {2}, in the state machine editor",
			Describe(), from.empty() ? "no state" : from, name);
		return false;
	}

	if (m_InCallback)
		m_PendingState = state;
	else
		TransitionTo(state);
	return true;
}

bool StateMachine::SetTrigger(const std::string& key)
{
	if (m_Triggers.find(key) == m_Triggers.end())
	{
		ENGINE_ERROR("{0} has no trigger named '{1}'. Add it to the blackboard as a Bool marked Trigger", Describe(), key);
		return false;
	}
	m_Blackboard->setBool(key, true);
	return true;
}

void StateMachine::TransitionTo(Ref<State> newState)
{
	PROFILE_FUNCTION();

	// A change made before the first update replaces the initial state
	m_Started = true;

	for (int i = 0; i < c_MaxTransitionsPerChange; ++i)
	{
		m_PendingState.reset();
		if (!newState || newState == m_CurrentState)
			return;

		m_InCallback = true;
		if (m_CurrentState)
			m_CurrentState->Exit();
		if (m_PendingState)
		{
			ENGINE_WARN("ChangeState called from OnStateExit of '{0}' is ignored", m_CurrentState->GetName());
			m_PendingState.reset();
		}

		m_PreviousState = m_CurrentState;
		m_CurrentState = newState;
		m_TimeInState = 0.0f;
		m_CurrentState->Enter();
		m_InCallback = false;

		newState = m_PendingState;
	}

	m_PendingState.reset();
	ENGINE_ERROR("{0} changed state more than {1} times in a row, stopped in '{2}'", Describe(), c_MaxTransitionsPerChange, GetCurrentStateName());
}

void StateMachine::AddState(Ref<State> state)
{
	if (!state)
		return;
	if (state->GetName() == c_AnyState)
	{
		ENGINE_ERROR("{0}: '{1}' is reserved for the Any State node and can't name a state, state ignored", Describe(), c_AnyState);
		return;
	}
	if (GetState(state->GetName()))
	{
		ENGINE_WARN("{0} already has a state named '{1}', duplicate ignored", Describe(), state->GetName());
		return;
	}
	m_States.push_back(state);
}

Ref<State> StateMachine::GetState(const std::string& name) const
{
	for (const Ref<State>& state : m_States)
		if (state->GetName() == name)
			return state;
	return nullptr;
}

void StateMachine::AddTransition(const Transition& transition)
{
	m_Transitions.push_back(transition);
	m_TransitionLookupBuilt = false;
}

bool StateMachine::HasTransition(const std::string& from, const std::string& to) const
{
	return std::any_of(m_Transitions.begin(), m_Transitions.end(), [&](const Transition& transition) { return transition.from == from && transition.to == to; });
}

void StateMachine::BuildTransitionLookup()
{
	m_TransitionsFrom.clear();
	m_AnyStateTransitions.clear();
	for (size_t i = 0; i < m_Transitions.size(); ++i)
	{
		const Transition& transition = m_Transitions[i];
		if (!transition.IsAutomatic() || !GetState(transition.to))
			continue;
		if (transition.from == c_AnyState)
			m_AnyStateTransitions.push_back(i);
		else
			m_TransitionsFrom[transition.from].push_back(i);
	}
	m_TransitionLookupBuilt = true;
}

namespace
{
template<typename T>
bool CompareOrdered(const T& a, const T& b, StateMachine::Condition::Comparison comparison)
{
	using Comparison = StateMachine::Condition::Comparison;
	switch (comparison)
	{
	case Comparison::Equal:				return a == b;
	case Comparison::NotEqual:			return !(a == b);
	case Comparison::Less:				return a < b;
	case Comparison::LessOrEqual:		return a <= b;
	case Comparison::Greater:			return a > b;
	case Comparison::GreaterOrEqual:	return a >= b;
	}
	return false;
}

// Only == and != for types without an order
template<typename T>
bool CompareUnordered(const T& a, const T& b, StateMachine::Condition::Comparison comparison)
{
	using Comparison = StateMachine::Condition::Comparison;
	if (comparison == Comparison::Equal)
		return a == b;
	if (comparison == Comparison::NotEqual)
		return !(a == b);
	return false;
}
}

bool StateMachine::Passes(const Condition& condition) const
{
	using ValueType = BehaviourTree::SetBlackboard::ValueType;
	BehaviourTree::Blackboard& blackboard = *m_Blackboard;

	// A missing key reads as false, 0 or empty, without being added
	switch (condition.type)
	{
	case Condition::Type::TimeInState:
		return m_TimeInState >= condition.minTime;
	case Condition::Type::Trigger:
		return blackboard.hasBool(condition.key) && blackboard.getBool(condition.key);
	case Condition::Type::Compare:
		break;
	}

	const BehaviourTree::SetBlackboard::Value& value = condition.value;
	const std::string& key = condition.key;
	switch (value.type)
	{
	case ValueType::Bool:
		return CompareUnordered(blackboard.hasBool(key) && blackboard.getBool(key), value.boolValue, condition.comparison);
	case ValueType::Int:
		return CompareOrdered(blackboard.hasInt(key) ? blackboard.getInt(key) : 0, value.intValue, condition.comparison);
	case ValueType::Float:
		return CompareOrdered(blackboard.hasFloat(key) ? blackboard.getFloat(key) : 0.0f, (float)value.numberValue, condition.comparison);
	case ValueType::Double:
		return CompareOrdered(blackboard.hasDouble(key) ? blackboard.getDouble(key) : 0.0, value.numberValue, condition.comparison);
	case ValueType::String:
		return CompareUnordered(blackboard.hasString(key) ? blackboard.getString(key) : std::string(), value.stringValue, condition.comparison);
	case ValueType::Vec2:
	{
		Vector2f current = blackboard.hasVector2D(key) ? blackboard.getVector2(key) : Vector2f();
		Vector2f expected(value.vectorValue.x, value.vectorValue.y);
		return CompareUnordered(current.x == expected.x && current.y == expected.y, true, condition.comparison);
	}
	case ValueType::Vec3:
		return CompareUnordered(blackboard.hasVector3(key) ? blackboard.getVector3(key) : Vector3f(), value.vectorValue, condition.comparison);
	}
	return false;
}

bool StateMachine::Passes(const Transition& transition) const
{
	return std::all_of(transition.conditions.begin(), transition.conditions.end(), [this](const Condition& condition) { return Passes(condition); });
}

const StateMachine::Transition* StateMachine::FindPassingTransition()
{
	for (size_t index : m_AnyStateTransitions)
	{
		const Transition& transition = m_Transitions[index];
		if (transition.to != m_CurrentState->GetName() && Passes(transition))
			return &transition;
	}

	auto found = m_TransitionsFrom.find(m_CurrentState->GetName());
	if (found == m_TransitionsFrom.end())
		return nullptr;
	for (size_t index : found->second)
	{
		if (Passes(m_Transitions[index]))
			return &m_Transitions[index];
	}
	return nullptr;
}

void StateMachine::ClearTriggers()
{
	for (const std::string& key : m_Triggers)
	{
		if (m_Blackboard->hasBool(key))
			m_Blackboard->setBool(key, false);
	}
}

std::string StateMachine::Describe() const
{
	return m_Filepath.empty() ? std::string("State machine") : "State machine " + m_Filepath.generic_string();
}
