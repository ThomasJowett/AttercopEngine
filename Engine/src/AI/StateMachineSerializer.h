#pragma once

#include "Core/core.h"

#include "StateMachine.h"

#include <filesystem>
#include <string>
#include <vector>
#include <cstdint>

namespace tinyxml2
{
class XMLDocument;
class XMLElement;
}

class StateMachineSerializer
{
public:
	StateMachineSerializer() = delete;
	static bool Serialize(const std::filesystem::path& filepath, StateMachine* stateMachine);
	static std::string SerializeToString(StateMachine* stateMachine);
	// Loads a new state machine instance, from the asset bundle in exported games or from disk otherwise
	static Ref<StateMachine> Load(const std::filesystem::path& filepath);
	static Ref<StateMachine> Deserialize(const std::filesystem::path& filepath);
	static Ref<StateMachine> Deserialize(const std::filesystem::path& filepath, const std::vector<uint8_t>& data);

	// A transition's conditions as its child elements, also used by the Editor's clipboard
	static void SerializeConditions(tinyxml2::XMLElement* transition, const std::vector<StateMachine::Condition>& conditions);
	// Reports conditions it can't read, naming the file and line, and leaves them out
	static std::vector<StateMachine::Condition> DeserializeConditions(const tinyxml2::XMLElement* transition, const std::filesystem::path& filepath);

	// "Equal", "NotEqual", "Less", "LessOrEqual", "Greater" or "GreaterOrEqual"
	static const char* ComparisonName(StateMachine::Condition::Comparison comparison);
	static bool ComparisonFromName(const char* name, StateMachine::Condition::Comparison& comparison);

private:
	static void BuildDocument(tinyxml2::XMLDocument& doc, StateMachine* stateMachine);
	static Ref<StateMachine> LoadXML(tinyxml2::XMLDocument& doc, const std::filesystem::path& filepath);
};
