#include "StateMachineSerializer.h"

#include "BlackboardSerializer.h"

#include "TinyXml2/tinyxml2.h"
#include "Core/Application.h"
#include "Migration/Migration.h"
#include "Logging/Instrumentor.h"
#include "Utilities/SerializationUtils.h"
#include "Utilities/FileUtils.h"
#include "Scene/AssetManager.h"
#include "AI/StateMachine.h"
#include "Logging/Logger.h"

#include <cstring>
#include <iterator>
#include <set>
#include <memory>

namespace
{
const char* const c_ComparisonNames[] = { "Equal", "NotEqual", "Less", "LessOrEqual", "Greater", "GreaterOrEqual" };

void ReportLoadError(const std::filesystem::path& filepath, const tinyxml2::XMLElement* element, const std::string& message)
{
	ENGINE_ERROR("State machine {0}, line {1}: {2}", filepath.generic_string(), element->GetLineNum(), message);
}
}

const char* StateMachineSerializer::ComparisonName(StateMachine::Condition::Comparison comparison)
{
	int index = (int)comparison;
	return index >= 0 && index < (int)std::size(c_ComparisonNames) ? c_ComparisonNames[index] : c_ComparisonNames[0];
}

bool StateMachineSerializer::ComparisonFromName(const char* name, StateMachine::Condition::Comparison& comparison)
{
	for (int i = 0; name && i < (int)std::size(c_ComparisonNames); ++i)
	{
		if (std::strcmp(name, c_ComparisonNames[i]) == 0)
		{
			comparison = (StateMachine::Condition::Comparison)i;
			return true;
		}
	}
	return false;
}

void StateMachineSerializer::SerializeConditions(tinyxml2::XMLElement* transition, const std::vector<StateMachine::Condition>& conditions)
{
	using Condition = StateMachine::Condition;
	for (const Condition& condition : conditions)
	{
		switch (condition.type)
		{
		case Condition::Type::Compare:
		{
			tinyxml2::XMLElement* element = transition->InsertNewChildElement("Compare");
			element->SetAttribute("Key", condition.key.c_str());
			element->SetAttribute("Type", BlackboardSerializer::ValueTypeName(condition.value.type));
			element->SetAttribute("Op", ComparisonName(condition.comparison));
			BlackboardSerializer::SerializeValue(element, condition.value, true);
			break;
		}
		case Condition::Type::Trigger:
			transition->InsertNewChildElement("Trigger")->SetAttribute("Key", condition.key.c_str());
			break;
		case Condition::Type::TimeInState:
			transition->InsertNewChildElement("TimeInState")->SetAttribute("Min", condition.minTime);
			break;
		}
	}
}

std::vector<StateMachine::Condition> StateMachineSerializer::DeserializeConditions(const tinyxml2::XMLElement* transition, const std::filesystem::path& filepath)
{
	using Condition = StateMachine::Condition;
	std::vector<Condition> conditions;
	for (const tinyxml2::XMLElement* element = transition->FirstChildElement(); element; element = element->NextSiblingElement())
	{
		const std::string name = element->Name();
		Condition condition;
		if (name == "Compare")
		{
			condition.type = Condition::Type::Compare;
			const char* key = element->Attribute("Key");
			const char* type = element->Attribute("Type");
			const char* op = element->Attribute("Op");
			if (!key || !*key)
			{
				ReportLoadError(filepath, element, "<Compare> has no Key, left out");
				continue;
			}
			if (!BlackboardSerializer::ValueTypeFromName(type, condition.value.type))
			{
				ReportLoadError(filepath, element, std::string("<Compare> has an unknown Type \"") + (type ? type : "") + "\", left out");
				continue;
			}
			if (!ComparisonFromName(op, condition.comparison))
			{
				ReportLoadError(filepath, element, std::string("<Compare> has an unknown Op \"") + (op ? op : "") + "\", left out");
				continue;
			}
			if (!StateMachine::IsComparisonAllowed(condition.value.type, condition.comparison))
			{
				ReportLoadError(filepath, element, std::string("<Compare> can't use ") + op + " on a " + type + ", only Equal and NotEqual, left out");
				continue;
			}
			condition.key = key;
			BlackboardSerializer::DeserializeValue(element, condition.value);
		}
		else if (name == "Trigger")
		{
			condition.type = Condition::Type::Trigger;
			const char* key = element->Attribute("Key");
			if (!key || !*key)
			{
				ReportLoadError(filepath, element, "<Trigger> has no Key, left out");
				continue;
			}
			condition.key = key;
		}
		else if (name == "TimeInState")
		{
			condition.type = Condition::Type::TimeInState;
			condition.minTime = element->FloatAttribute("Min");
		}
		else
		{
			ReportLoadError(filepath, element, "Unknown condition <" + name + ">, left out");
			continue;
		}
		conditions.push_back(condition);
	}
	return conditions;
}

void StateMachineSerializer::BuildDocument(tinyxml2::XMLDocument& doc, StateMachine* stateMachine)
{
	tinyxml2::XMLElement* pRoot = doc.NewElement("StateMachine");

	pRoot->SetAttribute("FormatVersion", Migration::CurrentVersion(Migration::FileType::StateMachine));
	pRoot->SetAttribute("InitialState", stateMachine->GetInitialState().c_str());

	doc.InsertFirstChild(pRoot);

	BlackboardSerializer::Serialize(pRoot->InsertNewChildElement("Blackboard"), *stateMachine->GetBlackboard(), &stateMachine->GetTriggers());

	tinyxml2::XMLElement* pEntry = pRoot->InsertNewChildElement("Entry");
	pEntry->SetAttribute("x", stateMachine->GetEditorPosition().x);
	pEntry->SetAttribute("y", stateMachine->GetEditorPosition().y);

	tinyxml2::XMLElement* pAnyState = pRoot->InsertNewChildElement("AnyState");
	pAnyState->SetAttribute("x", stateMachine->GetAnyStateEditorPosition().x);
	pAnyState->SetAttribute("y", stateMachine->GetAnyStateEditorPosition().y);

	for (const Ref<State>& state : stateMachine->GetStates())
	{
		tinyxml2::XMLElement* pState = pRoot->InsertNewChildElement("State");
		pState->SetAttribute("Name", state->GetName().c_str());
		if (Ref<LuaState> luaState = std::dynamic_pointer_cast<LuaState>(state))
			SerializationUtils::Encode(pState, luaState->GetScriptPath());
		pState->SetAttribute("x", state->GetEditorPosition().x);
		pState->SetAttribute("y", state->GetEditorPosition().y);
	}

	for (const StateMachine::Transition& transition : stateMachine->GetTransitions())
	{
		tinyxml2::XMLElement* pTransition = pRoot->InsertNewChildElement("Transition");
		pTransition->SetAttribute("From", transition.from.c_str());
		pTransition->SetAttribute("To", transition.to.c_str());
		SerializeConditions(pTransition, transition.conditions);
	}
}

bool StateMachineSerializer::Serialize(const std::filesystem::path& filepath, StateMachine* stateMachine)
{
	PROFILE_FUNCTION();

	tinyxml2::XMLDocument doc;
	BuildDocument(doc, stateMachine);
	tinyxml2::XMLError error = doc.SaveFile(filepath.string().c_str());

	return error == tinyxml2::XML_SUCCESS;
}

std::string StateMachineSerializer::SerializeToString(StateMachine* stateMachine)
{
	tinyxml2::XMLDocument doc;
	BuildDocument(doc, stateMachine);
	tinyxml2::XMLPrinter printer;
	doc.Print(&printer);
	return printer.CStr();
}

Ref<StateMachine> StateMachineSerializer::Load(const std::filesystem::path& filepath)
{
	PROFILE_FUNCTION();

	std::filesystem::path relativePath = filepath.is_absolute() ? FileUtils::RelativePath(filepath, Application::GetOpenDocumentDirectory()) : filepath;

	if (AssetManager::HasBundle())
	{
		std::vector<uint8_t> data;
		if (AssetManager::GetFileData(relativePath, data))
			return Deserialize(relativePath, data);
	}

	return Deserialize(std::filesystem::absolute(Application::GetOpenDocumentDirectory() / relativePath));
}

Ref<StateMachine> StateMachineSerializer::Deserialize(const std::filesystem::path& filepath)
{
	PROFILE_FUNCTION();

	tinyxml2::XMLDocument doc;

	if (doc.LoadFile(filepath.string().c_str()) == tinyxml2::XML_SUCCESS)
	{
		return LoadXML(doc, filepath);
	}

	ENGINE_ERROR("could not load state machine {0}. {1} on line {2}", filepath, doc.ErrorName(), doc.ErrorLineNum());
	return nullptr;
}

Ref<StateMachine> StateMachineSerializer::Deserialize(const std::filesystem::path& filepath, const std::vector<uint8_t>& data)
{
	PROFILE_FUNCTION();
	tinyxml2::XMLDocument doc;
	if (doc.Parse((const char*)data.data(), data.size()) == tinyxml2::XML_SUCCESS)
	{
		return LoadXML(doc, filepath);
	}
	ENGINE_ERROR("could not load state machine {0}. {1} on line {2}", filepath, doc.ErrorName(), doc.ErrorLineNum());

	return nullptr;
}

Ref<StateMachine> StateMachineSerializer::LoadXML(tinyxml2::XMLDocument& doc, const std::filesystem::path& filepath)
{
	PROFILE_FUNCTION();

	if (!doc.FirstChildElement("StateMachine")) {
		ENGINE_ERROR("Not a state machine file");
		return nullptr;
	}

	Migration::Report report;
	Migration::Result result = Migration::Upgrade(Migration::FileType::StateMachine, doc, filepath, report);

	tinyxml2::XMLElement* pRoot = doc.FirstChildElement("StateMachine");
	if (!pRoot)
		return nullptr;

	// Errors name the file relative to the project
	const std::filesystem::path displayPath = filepath.is_absolute() ? FileUtils::RelativePath(filepath, Application::GetOpenDocumentDirectory()) : filepath;

	Ref<StateMachine> stateMachine = CreateRef<StateMachine>();
	stateMachine->SetNewerFormat(result == Migration::Result::TooNew);
	stateMachine->SetFilepath(displayPath);

	if (const char* initialState = pRoot->Attribute("InitialState"))
		stateMachine->SetInitialState(initialState);

	std::set<std::string> triggers;
	BlackboardSerializer::Deserialize(pRoot->FirstChildElement("Blackboard"), *stateMachine->GetBlackboard(), &triggers);
	stateMachine->SetTriggers(triggers);

	auto readPosition = [](const tinyxml2::XMLElement* element)
		{
			Vector2f position;
			element->QueryFloatAttribute("x", &position.x);
			element->QueryFloatAttribute("y", &position.y);
			return position;
		};

	if (tinyxml2::XMLElement* pEntry = pRoot->FirstChildElement("Entry"))
		stateMachine->SetEditorPosition(readPosition(pEntry));
	if (tinyxml2::XMLElement* pAnyState = pRoot->FirstChildElement("AnyState"))
		stateMachine->SetAnyStateEditorPosition(readPosition(pAnyState));

	for (tinyxml2::XMLElement* pState = pRoot->FirstChildElement("State"); pState; pState = pState->NextSiblingElement("State"))
	{
		const char* name = pState->Attribute("Name");
		if (!name || !*name)
		{
			ReportLoadError(displayPath, pState, "A state has no name, skipped");
			continue;
		}
		if (std::strcmp(name, StateMachine::c_AnyState) == 0)
		{
			ReportLoadError(displayPath, pState, std::string("'") + StateMachine::c_AnyState + "' is reserved for the Any State node and can't name a state, skipped");
			continue;
		}

		std::filesystem::path scriptPath;
		SerializationUtils::Decode(pState, scriptPath);

		Ref<LuaState> state = CreateRef<LuaState>(name, scriptPath);
		state->SetEditorPosition(readPosition(pState));
		stateMachine->AddState(state);
	}

	for (tinyxml2::XMLElement* pTransition = pRoot->FirstChildElement("Transition"); pTransition; pTransition = pTransition->NextSiblingElement("Transition"))
	{
		const char* from = pTransition->Attribute("From");
		const char* to = pTransition->Attribute("To");
		if (!from || !to)
		{
			ReportLoadError(displayPath, pTransition, "A transition needs From and To, skipped");
			continue;
		}
		if (std::strcmp(from, StateMachine::c_AnyState) != 0 && !stateMachine->GetState(from))
		{
			ReportLoadError(displayPath, pTransition, std::string("A transition is from '") + from + "', which isn't a state, skipped");
			continue;
		}
		if (std::strcmp(from, to) == 0)
		{
			ReportLoadError(displayPath, pTransition, std::string("A transition is from '") + from + "' to itself, skipped");
			continue;
		}
		if (!stateMachine->GetState(to))
		{
			ReportLoadError(displayPath, pTransition, std::string("A transition is to '") + to + "', which isn't a state, skipped");
			continue;
		}

		StateMachine::Transition transition;
		transition.from = from;
		transition.to = to;
		transition.conditions = DeserializeConditions(pTransition, displayPath);
		stateMachine->AddTransition(transition);
	}

	return stateMachine;
}
