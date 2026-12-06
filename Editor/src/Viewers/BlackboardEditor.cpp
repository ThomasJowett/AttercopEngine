#include "BlackboardEditor.h"

#include "IconsFontAwesome6.h"
#include "AI/Tasks.h"
#include "ImGui/ImGuiUtilities.h"
#include "ImGui/ImGuiVectorEdit.h"
#include "Logging/Logger.h"
#include "imgui/imgui.h"

#include <cfloat>
#include <cstring>
#include <optional>
#include <spdlog/fmt/fmt.h>

namespace
{
const char* const c_BlackboardTypeNames[] = { "Bool", "Int", "Float", "Double", "String", "Vec2", "Vec3" };

static_assert((int)BehaviourTree::SetBlackboard::ValueType::Vec3 == (int)BlackboardType::Vec3, "Blackboard value types out of sync");

const ImColor c_BlackboardWarningColour(255, 200, 80);
const ImColor c_BlackboardErrorColour(255, 90, 90);
}

const char* GetBlackboardTypeName(BlackboardType type)
{
	return c_BlackboardTypeNames[(int)type];
}

std::string FormatBlackboardValue(const BlackboardEntry& entry)
{
	switch (entry.type)
	{
	case BlackboardType::Bool:		return entry.boolValue ? "true" : "false";
	case BlackboardType::Int:		return std::to_string(entry.intValue);
	case BlackboardType::Float:
	case BlackboardType::Double:	return fmt::format("{:g}", entry.numberValue);
	case BlackboardType::String:	return "\"" + entry.stringValue + "\"";
	case BlackboardType::Vec2:		return fmt::format("({:g}, {:g})", entry.vectorValue.x, entry.vectorValue.y);
	case BlackboardType::Vec3:		return fmt::format("({:g}, {:g}, {:g})", entry.vectorValue.x, entry.vectorValue.y, entry.vectorValue.z);
	}
	return "";
}

BlackboardEntry* FindBlackboardEntry(std::vector<BlackboardEntry>& entries, const std::string& key)
{
	for (BlackboardEntry& entry : entries)
		if (entry.key == key)
			return &entry;
	return nullptr;
}

const BlackboardEntry* FindBlackboardEntry(const std::vector<BlackboardEntry>& entries, const std::string& key)
{
	for (const BlackboardEntry& entry : entries)
		if (entry.key == key)
			return &entry;
	return nullptr;
}

/* ------------------------------------------------------------------------------------------------------------------ */

void BlackboardEditor::Draw(std::vector<BlackboardEntry>& entries, const char* description, bool& changed, bool& finished)
{
	ImGui::SeparatorText(ICON_FA_TABLE_LIST" Blackboard");
	ImGui::TextDisabled("%s", description);

	std::optional<size_t> removeIndex;

	const ImGuiStyle& style = ImGui::GetStyle();
	const float typeWidth = ImGui::CalcTextSize("Double").x + ImGui::GetFrameHeight() + style.FramePadding.x * 2.0f;
	const float buttonWidth = ImGui::GetFrameHeight();

	for (size_t i = 0; i < entries.size(); ++i)
	{
		BlackboardEntry& entry = entries[i];
		ImGui::PushID((int)i);

		// Renames are applied when the field is released so partial keys never reach what uses them
		bool renaming = m_RenamingEntry == (int)i;
		char keyBuffer[256];
		strncpy(keyBuffer, renaming ? m_RenameBuffer.c_str() : entry.key.c_str(), sizeof(keyBuffer) - 1);
		keyBuffer[sizeof(keyBuffer) - 1] = '\0';

		ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x - typeWidth - buttonWidth - style.ItemSpacing.x * 2.0f);
		if (ImGui::InputText("##Key", keyBuffer, sizeof(keyBuffer)))
		{
			m_RenamingEntry = (int)i;
			m_RenameBuffer = keyBuffer;
			renaming = true;
		}
		if (ImGui::IsItemDeactivated() && renaming)
		{
			if (Rename(entries, i, m_RenameBuffer))
				changed = finished = true;
			m_RenamingEntry = -1;
		}

		ImGui::SameLine();
		ImGui::SetNextItemWidth(typeWidth);
		int type = (int)entry.type;
		if (ImGui::Combo("##Type", &type, c_BlackboardTypeNames, IM_ARRAYSIZE(c_BlackboardTypeNames)))
		{
			entry.type = (BlackboardType)type;
			if (entry.type != BlackboardType::Bool)
				entry.trigger = false;
			if (onTypeChanged)
				onTypeChanged(entry.key, entry.type);
			changed = finished = true;
		}

		ImGui::SameLine();
		if (ImGui::Button(ICON_FA_TRASH_CAN, ImVec2(buttonWidth, 0)))
			removeIndex = i;
		ImGui::Tooltip("Remove this key");

		if (renaming && m_RenameBuffer != entry.key)
		{
			if (m_RenameBuffer.empty())
				ImGui::TextColored(c_BlackboardErrorColour, "Key can't be empty");
			else if (FindBlackboardEntry(entries, m_RenameBuffer))
				ImGui::TextColored(c_BlackboardErrorColour, "Key already exists");
		}

		DrawValue(entry, changed, finished);

		if (showTriggers && entry.type == BlackboardType::Bool)
		{
			if (ImGui::Checkbox("Trigger", &entry.trigger))
				changed = finished = true;
			ImGui::Tooltip("Set with SetTrigger, and cleared when a transition that tests it fires, or at the end of the frame if none does");
		}

		ImGui::PopID();
		ImGui::Spacing();
	}

	if (entries.empty())
		ImGui::TextDisabled("No keys yet");

	if (ImGui::Button(ICON_FA_PLUS" Add key", ImVec2(-FLT_MIN, 0)))
	{
		BlackboardEntry entry;
		entry.key = MakeUniqueKey(entries, "NewKey");
		entries.push_back(entry);
		changed = finished = true;
	}

	if (removeIndex)
	{
		entries.erase(entries.begin() + (std::ptrdiff_t)*removeIndex);
		m_RenamingEntry = -1;
		changed = finished = true;
	}
}

void BlackboardEditor::DrawValue(BlackboardEntry& entry, bool& changed, bool& finished)
{
	ImGui::SetNextItemWidth(-FLT_MIN);
	switch (entry.type)
	{
	case BlackboardType::Bool:
		if (ImGui::Checkbox("##Value", &entry.boolValue))
			changed = finished = true;
		break;
	case BlackboardType::Int:
		changed |= ImGui::DragInt("##Value", &entry.intValue);
		finished |= ImGui::IsItemDeactivatedAfterEdit();
		break;
	case BlackboardType::Float:
	{
		float value = (float)entry.numberValue;
		if (ImGui::DragFloat("##Value", &value, 0.1f))
		{
			entry.numberValue = value;
			changed = true;
		}
		finished |= ImGui::IsItemDeactivatedAfterEdit();
		break;
	}
	case BlackboardType::Double:
		changed |= ImGui::DragScalar("##Value", ImGuiDataType_Double, &entry.numberValue, 0.1f);
		finished |= ImGui::IsItemDeactivatedAfterEdit();
		break;
	case BlackboardType::String:
	{
		char buffer[256];
		strncpy(buffer, entry.stringValue.c_str(), sizeof(buffer) - 1);
		buffer[sizeof(buffer) - 1] = '\0';
		if (ImGui::InputText("##Value", buffer, sizeof(buffer)))
		{
			entry.stringValue = buffer;
			changed = true;
		}
		finished |= ImGui::IsItemDeactivatedAfterEdit();
		break;
	}
	case BlackboardType::Vec2:
	{
		Vector2f value(entry.vectorValue.x, entry.vectorValue.y);
		if (ImGui::Vector("##Value", value))
		{
			entry.vectorValue = Vector3f(value.x, value.y, 0.0f);
			changed = true;
			// A right click reset isn't a drag, so it has no release to wait for
			finished |= !ImGui::IsAnyItemActive();
		}
		finished |= ImGui::IsItemDeactivatedAfterEdit();
		break;
	}
	case BlackboardType::Vec3:
		if (ImGui::Vector("##Value", entry.vectorValue))
		{
			changed = true;
			finished |= !ImGui::IsAnyItemActive();
		}
		finished |= ImGui::IsItemDeactivatedAfterEdit();
		break;
	}
}

bool BlackboardEditor::KeyCombo(const char* label, std::string& key, BlackboardType type, std::vector<BlackboardEntry>& entries, const KeyComboOptions& options)
{
	bool changed = false;

	if (ImGui::BeginCombo(label, key.c_str()))
	{
		bool any = false;
		for (const BlackboardEntry& entry : entries)
		{
			if (!options.anyType && entry.type != type)
				continue;
			if (options.triggersOnly && !entry.trigger)
				continue;
			any = true;
			std::string itemLabel = options.anyType ? fmt::format("{} ({})", entry.key, GetBlackboardTypeName(entry.type)) : entry.key;
			if (ImGui::Selectable(itemLabel.c_str(), entry.key == key))
			{
				key = entry.key;
				changed = true;
			}
		}
		if (!any)
		{
			if (options.triggersOnly)
				ImGui::TextDisabled("No triggers in the blackboard");
			else if (options.anyType)
				ImGui::TextDisabled("No keys in the blackboard");
			else
				ImGui::TextDisabled("No %s keys in the blackboard", GetBlackboardTypeName(type));
		}
		ImGui::EndCombo();
	}

	if (const BlackboardEntry* entry = FindBlackboardEntry(entries, key))
	{
		if (entry->type != type)
			ImGui::TextColored(c_BlackboardErrorColour, ICON_FA_TRIANGLE_EXCLAMATION" '%s' is a %s, not a %s", key.c_str(), GetBlackboardTypeName(entry->type), GetBlackboardTypeName(type));
		else if (options.triggersOnly && !entry->trigger)
		{
			ImGui::TextColored(c_BlackboardWarningColour, ICON_FA_TRIANGLE_EXCLAMATION" '%s' isn't a trigger", key.c_str());
			ImGui::Tooltip("It's still cleared when this transition fires, but not at the end of a frame");
		}
	}
	else if (!key.empty())
	{
		ImGui::TextColored(c_BlackboardWarningColour, ICON_FA_TRIANGLE_EXCLAMATION" Not in the blackboard");
		ImGui::Tooltip(options.missingTooltip);
		ImGui::SameLine();
		if (ImGui::SmallButton((std::string(ICON_FA_PLUS" Add##") + label).c_str()))
		{
			BlackboardEntry newEntry;
			newEntry.key = key;
			newEntry.type = type;
			newEntry.trigger = options.triggersOnly;
			entries.push_back(newEntry);
			changed = true;
		}
	}

	return changed;
}

std::string BlackboardEditor::MakeUniqueKey(const std::vector<BlackboardEntry>& entries, const std::string& base)
{
	std::string key = base;
	for (int i = 1; FindBlackboardEntry(entries, key); ++i)
		key = base + std::to_string(i);
	return key;
}

bool BlackboardEditor::Rename(std::vector<BlackboardEntry>& entries, size_t index, const std::string& newKey)
{
	BlackboardEntry& entry = entries[index];
	if (newKey.empty() || newKey == entry.key || FindBlackboardEntry(entries, newKey))
		return false;

	std::string oldKey = entry.key;
	entry.key = newKey;
	if (onRename)
		onRename(oldKey, newKey);
	return true;
}
