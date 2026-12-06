#include "BlackboardSerializer.h"

#include "TinyXml2/tinyxml2.h"
#include "Utilities/SerializationUtils.h"
#include "math/Vector2f.h"
#include "math/Vector3f.h"

#include <algorithm>
#include <cstring>
#include <iterator>
#include <unordered_map>
#include <vector>

namespace BlackboardSerializer
{
namespace
{
const char* const c_ValueTypeNames[] = { "Bool", "Int", "Float", "Double", "String", "Vec2", "Vec3" };

// The map's keys, sorted
template<typename T>
std::vector<std::string> SortedKeys(const std::unordered_map<std::string, T>& map)
{
	std::vector<std::string> keys;
	keys.reserve(map.size());
	for (const auto& [key, value] : map)
		keys.push_back(key);
	std::sort(keys.begin(), keys.end());
	return keys;
}

template<typename T, typename Write>
void SerializeAll(tinyxml2::XMLElement* element, const char* name, const std::unordered_map<std::string, T>& map, Write write)
{
	for (const std::string& key : SortedKeys(map))
	{
		tinyxml2::XMLElement* child = element->InsertNewChildElement(name);
		child->SetAttribute("Key", key.c_str());
		write(child, key, map.at(key));
	}
}

template<typename Read>
void DeserializeAll(const tinyxml2::XMLElement* element, const char* name, Read read)
{
	for (const tinyxml2::XMLElement* child = element->FirstChildElement(name); child; child = child->NextSiblingElement(name))
	{
		if (const char* key = child->Attribute("Key"))
			read(child, key);
	}
}
}

const char* ValueTypeName(ValueType type)
{
	int index = (int)type;
	return index >= 0 && index < (int)std::size(c_ValueTypeNames) ? c_ValueTypeNames[index] : c_ValueTypeNames[0];
}

bool ValueTypeFromName(const char* name, ValueType& type)
{
	for (int i = 0; name && i < (int)std::size(c_ValueTypeNames); ++i)
	{
		if (std::strcmp(name, c_ValueTypeNames[i]) == 0)
		{
			type = (ValueType)i;
			return true;
		}
	}
	return false;
}

void Serialize(tinyxml2::XMLElement* element, const BehaviourTree::Blackboard& blackboard, const std::set<std::string>* triggers)
{
	SerializeAll(element, "Bool", blackboard.getBools(), [triggers](tinyxml2::XMLElement* child, const std::string& key, bool value)
		{
			child->SetAttribute("Value", value);
			if (triggers && triggers->count(key))
				child->SetAttribute("Trigger", true);
		});
	SerializeAll(element, "Int", blackboard.getInts(), [](tinyxml2::XMLElement* child, const std::string&, int value) { child->SetAttribute("Value", value); });
	SerializeAll(element, "Float", blackboard.getFloats(), [](tinyxml2::XMLElement* child, const std::string&, float value) { child->SetAttribute("Value", value); });
	SerializeAll(element, "Double", blackboard.getDoubles(), [](tinyxml2::XMLElement* child, const std::string&, double value) { child->SetAttribute("Value", value); });
	SerializeAll(element, "String", blackboard.getStrings(), [](tinyxml2::XMLElement* child, const std::string&, const std::string& value) { child->SetAttribute("Value", value.c_str()); });
	SerializeAll(element, "Vec2", blackboard.getVector2s(), [](tinyxml2::XMLElement* child, const std::string&, const Vector2f& value) { SerializationUtils::Encode(child, value); });
	SerializeAll(element, "Vec3", blackboard.getVector3s(), [](tinyxml2::XMLElement* child, const std::string&, const Vector3f& value) { SerializationUtils::Encode(child, value); });
}

void Deserialize(const tinyxml2::XMLElement* element, BehaviourTree::Blackboard& blackboard, std::set<std::string>* triggers)
{
	if (!element)
		return;

	DeserializeAll(element, "Bool", [&](const tinyxml2::XMLElement* child, const char* key)
		{
			blackboard.setBool(key, child->BoolAttribute("Value"));
			if (triggers && child->BoolAttribute("Trigger"))
				triggers->insert(key);
		});
	DeserializeAll(element, "Int", [&](const tinyxml2::XMLElement* child, const char* key) { blackboard.setInt(key, child->IntAttribute("Value")); });
	DeserializeAll(element, "Float", [&](const tinyxml2::XMLElement* child, const char* key) { blackboard.setFloat(key, child->FloatAttribute("Value")); });
	DeserializeAll(element, "Double", [&](const tinyxml2::XMLElement* child, const char* key) { blackboard.setDouble(key, child->DoubleAttribute("Value")); });
	DeserializeAll(element, "String", [&](const tinyxml2::XMLElement* child, const char* key)
		{
			const char* value = child->Attribute("Value");
			blackboard.setString(key, value ? value : "");
		});
	DeserializeAll(element, "Vec2", [&](const tinyxml2::XMLElement* child, const char* key)
		{
			Vector2f value;
			SerializationUtils::Decode(child, value);
			blackboard.setVector2(key, value);
		});
	DeserializeAll(element, "Vec3", [&](const tinyxml2::XMLElement* child, const char* key)
		{
			Vector3f value;
			SerializationUtils::Decode(child, value);
			blackboard.setVector3(key, value);
		});
}

void SerializeValue(tinyxml2::XMLElement* element, const Value& value, bool floatPrecision)
{
	switch (value.type)
	{
	case ValueType::Bool:	element->SetAttribute("Value", value.boolValue); break;
	case ValueType::Int:	element->SetAttribute("Value", value.intValue); break;
	case ValueType::Float:
		if (floatPrecision)
			element->SetAttribute("Value", (float)value.numberValue);
		else
			element->SetAttribute("Value", value.numberValue);
		break;
	case ValueType::Double:	element->SetAttribute("Value", value.numberValue); break;
	case ValueType::String:	element->SetAttribute("Value", value.stringValue.c_str()); break;
	case ValueType::Vec2:	SerializationUtils::Encode(element->InsertNewChildElement("Vector"), Vector2f(value.vectorValue.x, value.vectorValue.y)); break;
	case ValueType::Vec3:	SerializationUtils::Encode(element->InsertNewChildElement("Vector"), value.vectorValue); break;
	}
}

void DeserializeValue(const tinyxml2::XMLElement* element, Value& value)
{
	switch (value.type)
	{
	case ValueType::Bool:	value.boolValue = element->BoolAttribute("Value"); break;
	case ValueType::Int:	value.intValue = element->IntAttribute("Value"); break;
	case ValueType::Float:
	case ValueType::Double:	value.numberValue = element->DoubleAttribute("Value"); break;
	case ValueType::String:
		if (const char* stringValue = element->Attribute("Value"))
			value.stringValue = stringValue;
		break;
	case ValueType::Vec2:
	{
		Vector2f vector;
		SerializationUtils::Decode(element->FirstChildElement("Vector"), vector);
		value.vectorValue = Vector3f(vector.x, vector.y, 0.0f);
		break;
	}
	case ValueType::Vec3:	SerializationUtils::Decode(element->FirstChildElement("Vector"), value.vectorValue); break;
	}
}
}
