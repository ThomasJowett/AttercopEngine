#pragma once

#include "Tasks.h"
#include "AI/BehaviourTree.h"

#include <set>
#include <string>

namespace tinyxml2
{
class XMLElement;
}

// Reads and writes a <Blackboard> and typed blackboard values, shared by behaviour trees and state machines
namespace BlackboardSerializer
{
	using ValueType = BehaviourTree::SetBlackboard::ValueType;
	using Value = BehaviourTree::SetBlackboard::Value;

	// "Bool", "Int", "Float", "Double", "String", "Vec2" or "Vec3"
	const char* ValueTypeName(ValueType type);
	// False, leaving type alone, for a missing or unknown name
	bool ValueTypeFromName(const char* name, ValueType& type);

	// One child element per key, grouped by type and sorted by key; bool keys in triggers get Trigger="true"
	void Serialize(tinyxml2::XMLElement* element, const BehaviourTree::Blackboard& blackboard, const std::set<std::string>* triggers = nullptr);
	// Adds each key to the blackboard, and bool keys with Trigger="true" to triggers when given
	void Deserialize(const tinyxml2::XMLElement* element, BehaviourTree::Blackboard& blackboard, std::set<std::string>* triggers = nullptr);

	// A value of value.type as a Value attribute, or a <Vector> child for Vec2 and Vec3; a Float at double precision
	// unless floatPrecision
	void SerializeValue(tinyxml2::XMLElement* element, const Value& value, bool floatPrecision = false);
	// Reads the value of value.type, set beforehand
	void DeserializeValue(const tinyxml2::XMLElement* element, Value& value);
}
