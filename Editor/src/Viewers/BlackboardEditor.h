#pragma once

#include "math/Vector3f.h"

#include <functional>
#include <string>
#include <vector>
#include <cstddef>

// Same order as BehaviourTree::SetBlackboard::ValueType, so they can be cast between
enum class BlackboardType
{
	Bool,
	Int,
	Float,
	Double,
	String,
	Vec2,
	Vec3
};

struct BlackboardEntry
{
	std::string key;
	BlackboardType type = BlackboardType::Bool;

	// Only the value matching the type is used
	bool boolValue = false;
	int intValue = 0;
	double numberValue = 0.0; // Float and Double
	std::string stringValue;
	Vector3f vectorValue; // Vec2 uses x and y

	bool trigger = false; // Bool only, state machines only
};

const char* GetBlackboardTypeName(BlackboardType type);
std::string FormatBlackboardValue(const BlackboardEntry& entry);
BlackboardEntry* FindBlackboardEntry(std::vector<BlackboardEntry>& entries, const std::string& key);
const BlackboardEntry* FindBlackboardEntry(const std::vector<BlackboardEntry>& entries, const std::string& key);

// Edits a viewer's blackboard starting values; the viewer keeps the entries in its undo snapshots
class BlackboardEditor
{
public:
	struct KeyComboOptions
	{
		bool anyType = false;		// lists keys of every type, not only the given one
		bool triggersOnly = false;	// lists trigger keys only, and adds missing keys as triggers
		const char* missingTooltip = "";	// what happens to a key that isn't in the blackboard
	};

	// Called after a key is renamed, so the viewer can update what refers to it
	std::function<void(const std::string& oldKey, const std::string& newKey)> onRename;
	// Called after a key's type is changed
	std::function<void(const std::string& key, BlackboardType type)> onTypeChanged;

	// Shows a Trigger checkbox on Bool keys
	bool showTriggers = false;

	// Sets changed while the entries are edited, and finished when the edit is complete
	void Draw(std::vector<BlackboardEntry>& entries, const char* description, bool& changed, bool& finished);
	void CancelRename() { m_RenamingEntry = -1; }

	static void DrawValue(BlackboardEntry& entry, bool& changed, bool& finished);
	// True when key changed, or a missing key was added to the entries
	static bool KeyCombo(const char* label, std::string& key, BlackboardType type, std::vector<BlackboardEntry>& entries, const KeyComboOptions& options);
	static std::string MakeUniqueKey(const std::vector<BlackboardEntry>& entries, const std::string& base);

private:
	bool Rename(std::vector<BlackboardEntry>& entries, size_t index, const std::string& newKey);

	int m_RenamingEntry = -1;
	std::string m_RenameBuffer;
};
