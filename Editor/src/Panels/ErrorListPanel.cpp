#include "ErrorListPanel.h"
#include "IconsFontAwesome6.h"
#include "imgui/imgui.h"

#include "Scripting/Lua/LuaManager.h"
#include "Scene/SceneManager.h"
#include "Scene/Components.h"
#include "Logging/Instrumentor.h"
#include "Core/Settings.h"

#include "MainDockSpace.h"
#include "Viewers/ViewerManager.h"
#include <Events/SceneEvent.h>
#include "Events/ApplicationEvent.h"
#include "Utilities/AssetReferenceUtils.h"
#include "Scripting/Lua/LuaErrorEvent.h"

#include <algorithm>
#include <cmath>

ErrorListPanel::ErrorListPanel(bool* show)
	:Layer("ErrorList"), m_Show(show)
{
}

void ErrorListPanel::OnAttach()
{
}

void ErrorListPanel::OnUpdate(float deltaTime)
{
}

void ErrorListPanel::OnImGuiRender()
{
	PROFILE_FUNCTION();

	// Once the scene has loaded or stopped
	if (m_FindMissingAssets && SceneManager::GetSceneState() == SceneState::Edit)
	{
		m_FindMissingAssets = false;
		FindMissingAssets();
	}

	if (m_PauseRequested)
	{
		m_PauseRequested = false;
		if (SceneManager::GetSceneState() == SceneState::Play)
			SceneManager::ChangeSceneState(SceneState::Pause);
		else if (SceneManager::GetSceneState() == SceneState::Simulate)
			SceneManager::ChangeSceneState(SceneState::SimulatePause);
	}

	if (m_FocusRequested)
	{
		m_FocusRequested = false;
		*m_Show = true;
		ImGui::SetNextWindowFocus();
	}

	if (!*m_Show)
		return;

	ImGui::SetNextWindowSize(ImVec2(600, 600), ImGuiCond_FirstUseEver);

	if (ImGui::Begin(ICON_FA_CIRCLE_XMARK" Error List", m_Show))
	{
		if (ImGui::IsWindowFocused())
		{
			MainDockSpace::SetFocussedWindow(this);

			if (m_NumberSelected > 0 && ImGui::Shortcut(ImGuiMod_Ctrl | ImGuiKey_C))
				CopyErrors(true);
		}

		ImGuiTableFlags table_flags = 
			ImGuiTableFlags_Resizable | ImGuiTableFlags_Reorderable | ImGuiTableFlags_Hideable
			| ImGuiTableFlags_Sortable | ImGuiTableFlags_SortMulti
			| ImGuiTableFlags_ScrollY | ImGuiTableFlags_NoHostExtendY;

		if (ImGui::BeginTable("Error List", 3, table_flags))
		{
			ImGui::TableSetupColumn("Message");
			ImGui::TableSetupColumn("File");
			ImGui::TableSetupColumn("Line");
			ImGui::TableSetupScrollFreeze(0, 1);
			ImGui::TableHeadersRow();

			for (size_t i = 0; i < m_UpgradeFailures.size(); i++)
				DrawRow(i, m_UpgradeFailures[i].first, m_UpgradeFailures[i].second, true);
			for (size_t i = 0; i < m_MissingAssets.size(); i++)
				DrawRow(m_UpgradeFailures.size() + i, m_MissingAssets[i].first, m_MissingAssets[i].second, true);
			for (size_t i = 0; i < m_ErrorList.size(); i++)
				DrawRow(FixedRowCount() + i, m_ErrorList[i].first, m_ErrorList[i].second, false);
			ImGui::EndTable();
		}
	}
	ImGui::End();
}

void ErrorListPanel::DrawRow(size_t row, Error& error, bool& selected, bool fixedRow)
{
	ImGuiSelectableFlags selectableFlags = ImGuiSelectableFlags_SpanAllColumns
		| ImGuiSelectableFlags_AllowItemOverlap
		| ImGuiSelectableFlags_AllowDoubleClick;

	// Errors can share a message, so give each row its own ID
	ImGui::PushID((int)row);
	ImGui::TableNextRow();
	ImGui::TableSetColumnIndex(0);

	const bool newest = !fixedRow && m_NewestError && *m_NewestError + FixedRowCount() == row;
	if (newest)
	{
		// Pulses for the first few seconds, then stays tinted
		float t = (float)(ImGui::GetTime() - m_NewestErrorTime);
		float alpha = t < 3.0f ? 0.35f + 0.25f * cosf(t * 6.0f) : 0.35f;
		ImGui::TableSetBgColor(ImGuiTableBgTarget_RowBg1, ImGui::GetColorU32(ImVec4(0.9f, 0.1f, 0.1f, alpha)));
	}

	if (ImGui::Selectable(error.message.c_str(), selected, selectableFlags))
	{
		m_NewestError.reset();
		if (!ImGui::GetIO().KeyCtrl)
		{
			// A fixed row has no line to open
			if (ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left) && !fixedRow)
				ViewerManager::OpenViewer(error.filepath, error.lineNumber, error.message);

			ClearSelection();
			selected = true;
			m_NumberSelected = 1;
		}
		else
		{
			m_NumberSelected -= selected;
			selected = !selected;
			m_NumberSelected += selected;

			if (ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left))
			{
				for (auto&& [e, s] : m_ErrorList)
				{
					if (s)
						ViewerManager::OpenViewer(e.filepath, e.lineNumber, e.message);
				}
			}
		}
	}

	if (ImGui::BeginPopupContextItem("ErrorContext"))
	{
		if (!selected)
		{
			ClearSelection();
			selected = true;
			m_NumberSelected = 1;
		}
		if (ImGui::MenuItem(m_NumberSelected > 1 ? "Copy Errors" : "Copy Error"))
			CopyErrors(true);
		if (ImGui::MenuItem("Copy All Errors"))
			CopyErrors(false);
		ImGui::EndPopup();
	}

	if (newest && m_ScrollToNewest)
	{
		ImGui::SetScrollHereY();
		m_ScrollToNewest = false;
	}

	ImGui::TableSetColumnIndex(1);
	ImGui::TextUnformatted(error.filepath.filename().string().c_str());
	ImGui::TableSetColumnIndex(2);
	if (!fixedRow)
		ImGui::Text("%i", error.lineNumber);
	ImGui::PopID();
}

void ErrorListPanel::ClearSelection()
{
	for (auto&& [_, s] : m_ErrorList)
		s = false;
	for (auto&& [_, s] : m_MissingAssets)
		s = false;
	for (auto&& [_, s] : m_UpgradeFailures)
		s = false;
	m_NumberSelected = 0;
}

void ErrorListPanel::CountSelected()
{
	m_NumberSelected = 0;
	for (auto&& [_, s] : m_ErrorList)
		m_NumberSelected += s;
	for (auto&& [_, s] : m_MissingAssets)
		m_NumberSelected += s;
	for (auto&& [_, s] : m_UpgradeFailures)
		m_NumberSelected += s;
}

void ErrorListPanel::SetUpgradeFailures(const std::vector<Migration::ProjectReport::File>& failed)
{
	m_UpgradeFailures.clear();
	for (const Migration::ProjectReport::File& file : failed)
	{
		std::string reasons;
		for (const std::string& reason : file.steps)
			reasons += (reasons.empty() ? "" : "; ") + reason;
		std::string message = "Could not upgrade " + file.path.generic_string() + " -- " + (reasons.empty() ? std::string("no reason given") : reasons)
			+ ". It was left as it was, and is tried again when the project next opens";
		m_UpgradeFailures.push_back({ Error(file.path, 0, message), false });
	}
	CountSelected();
	if (!m_UpgradeFailures.empty())
		m_FocusRequested = true;
}

void ErrorListPanel::FindMissingAssets()
{
	Scene* scene = SceneManager::CurrentScene();
	std::vector<AssetReferenceUtils::MissingAsset> missingAssets;
	if (scene)
		missingAssets = AssetReferenceUtils::FindMissingAssets(*scene);

	bool found = false;
	std::vector<std::pair<Error, bool>> rows;
	for (const AssetReferenceUtils::MissingAsset& missing : missingAssets)
	{
		std::string entities;
		for (const std::string& entity : missing.entities)
			entities += (entities.empty() ? "" : ", ") + entity;
		std::string message = "Missing asset " + missing.path.generic_string() + " -- used by " + entities;

		auto previous = std::find_if(m_MissingAssets.begin(), m_MissingAssets.end(),
			[&missing](const std::pair<Error, bool>& row) { return row.first.filepath == missing.path; });
		found |= previous == m_MissingAssets.end();
		rows.push_back({ Error(missing.path, 0, message), previous != m_MissingAssets.end() && previous->second });
	}

	m_MissingAssets = std::move(rows);
	CountSelected();
	if (found)
		m_FocusRequested = true;
}

void ErrorListPanel::OnEvent(Event& event)
{
	PROFILE_FUNCTION();
	EventDispatcher dispatcher(event);
	dispatcher.Dispatch<LuaErrorEvent>([this](LuaErrorEvent& luaErrorEvent)
		{
			auto error = Error(luaErrorEvent.GetFile(), luaErrorEvent.GetLine(), luaErrorEvent.GetErrorMessage());
			if (AddError(error))
			{
				m_FocusRequested = true;
				SceneState state = SceneManager::GetSceneState();
				if ((state == SceneState::Play || state == SceneState::Simulate)
					&& Settings::GetBool("Editor", "Pause_On_Script_Error"))
					m_PauseRequested = true;
			}
			return false;
		});
	dispatcher.Dispatch<SceneStateChangedEvent>([this](SceneStateChangedEvent& sceneStateChangedEvent)
		{
			if (sceneStateChangedEvent.GetSceneState() == SceneState::Play
				|| sceneStateChangedEvent.GetSceneState() == SceneState::Simulate)
			{
				ClearAllErrors();
			}
			else if (sceneStateChangedEvent.GetSceneState() == SceneState::Edit)
			{
				m_FindMissingAssets = true;
			}
			return false;
		});
	dispatcher.Dispatch<SceneChangedEvent>([this](SceneChangedEvent&)
		{
			m_FindMissingAssets = true;
			return false;
		});
	dispatcher.Dispatch<AssetRenamedEvent>([this](AssetRenamedEvent&)
		{
			m_FindMissingAssets = true;
			return false;
		});
	dispatcher.Dispatch<SceneSavedEvent>([this](SceneSavedEvent&)
		{
			m_FindMissingAssets = true;
			return false;
		});
}

bool ErrorListPanel::AddError(Error& error)
{
	auto it = std::find_if(m_ErrorList.begin(), m_ErrorList.end(),
		[&error](const std::pair<Error, bool>& e) { return e.first.filepath == error.filepath && e.first.lineNumber == error.lineNumber; });
	if (it != m_ErrorList.end())
		return false;

	m_ErrorList.push_back(std::make_pair(error, false));
	m_NewestError = m_ErrorList.size() - 1;
	m_NewestErrorTime = ImGui::GetCurrentContext() ? ImGui::GetTime() : 0.0;
	m_ScrollToNewest = true;
	return true;
}

void ErrorListPanel::ClearAllErrors()
{
	m_ErrorList.clear();
	m_NewestError.reset();
	CountSelected();
}

void ErrorListPanel::CopyErrors(bool selectedOnly)
{
	std::string text;
	for (auto&& [error, selected] : m_UpgradeFailures)
	{
		if (!selectedOnly || selected)
			text += error.message + "\n";
	}
	for (auto&& [error, selected] : m_MissingAssets)
	{
		if (!selectedOnly || selected)
			text += error.message + "\n";
	}
	for (auto&& [error, selected] : m_ErrorList)
	{
		if (selectedOnly && !selected)
			continue;
		text += error.filepath.filename().string() + ":" + std::to_string(error.lineNumber) + ": " + error.message + "\n";
	}
	ImGui::SetClipboardText(text.c_str());
}
