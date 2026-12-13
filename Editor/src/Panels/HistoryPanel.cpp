#include "HistoryPanel.h"

#include "imgui/imgui.h"
#include "IconsFontAwesome6.h"

#include "MainDockSpace.h"
#include "History/SceneHistory.h"
#include "ImGui/ImGuiUtilities.h"
#include "Scene/SceneManager.h"
#include "Core/Settings.h"
#include "Scene/Scene.h"

#include <algorithm>

#include <optional>
#include <string>

static constexpr const char* s_BudgetSection = "Editor";
static constexpr const char* s_BudgetKey = "Undo_Memory_MB";
static constexpr int s_MinBudgetMB = 1;
static constexpr int s_MaxBudgetMB = 4096;
static constexpr size_t s_Megabyte = 1024 * 1024;

size_t HistoryPanel::LoadBudget()
{
	Settings::SetDefaultInt(s_BudgetSection, s_BudgetKey, (int)(SceneHistory::s_DefaultBudget / s_Megabyte));
	return (size_t)std::clamp(Settings::GetInt(s_BudgetSection, s_BudgetKey), s_MinBudgetMB, s_MaxBudgetMB) * s_Megabyte;
}

HistoryPanel::HistoryPanel(bool* show, Ref<SceneHistory> history)
	:Layer("History"), m_Show(show), m_History(history)
{
}

void HistoryPanel::OnImGuiRender()
{
	if (!*m_Show)
		return;

	ImGui::CentreNextWindowOnFirstUse(ImVec2(320, 420));
	if (!ImGui::Begin(ICON_FA_CLOCK_ROTATE_LEFT" History", m_Show))
	{
		ImGui::End();
		return;
	}

	if (ImGui::IsWindowFocused())
		MainDockSpace::SetFocussedWindow(this);

	Scene* scene = SceneManager::IsSceneLoaded() ? SceneManager::CurrentScene() : nullptr;
	SceneHistory& history = *m_History;
	const bool editable = scene && history.IsEnabled();

	ImGui::BeginDisabled(!editable || history.GetStepCount() == 0);
	if (ImGui::Button(ICON_FA_TRASH_CAN" Clear History"))
		history.ClearSteps(*scene);
	ImGui::EndDisabled();
	if (scene && !history.IsEnabled())
	{
		ImGui::SameLine();
		ImGui::TextDisabled("Off while the scene runs");
	}
	DrawMemory();
	ImGui::Separator();

	const size_t stepCount = history.GetStepCount();
	const size_t position = history.GetPosition();
	const std::optional<size_t> saved = history.GetSavedPosition();
	const bool scroll = position != m_LastPosition || stepCount != m_LastStepCount;
	m_LastPosition = position;
	m_LastStepCount = stepCount;

	if (ImGui::BeginChild("##Steps"))
	{
		ImGui::BeginDisabled(!editable);
		// Row 0 is the state before the first kept step, row i the state after step i
		const float markerWidth = ImGui::CalcTextSize(ICON_FA_CARET_RIGHT).x + ImGui::GetStyle().ItemSpacing.x;
		ImGuiListClipper clipper;
		clipper.Begin((int)stepCount + 1);
		if (scroll)
			clipper.IncludeItemByIndex((int)position);
		while (clipper.Step())
		{
			for (int row = clipper.DisplayStart; row < clipper.DisplayEnd; ++row)
			{
				const size_t rowPosition = (size_t)row;
				ImGui::PushID(row);
				if (ImGui::Selectable("##Step", rowPosition == position) && scene)
					history.JumpTo(*scene, rowPosition);
				if (scroll && rowPosition == position)
					ImGui::SetScrollHereY();

				ImGui::SameLine();
				const float nameX = ImGui::GetCursorPosX() + markerWidth;
				const bool redo = rowPosition > position;
				if (redo)
					ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));
				if (rowPosition == position)
					ImGui::TextUnformatted(ICON_FA_CARET_RIGHT);
				ImGui::SameLine(nameX);
				if (row == 0)
					ImGui::TextUnformatted(history.StartsAtOpen() ? "Opened" : "Oldest kept");
				else
					ImGui::TextUnformatted(history.GetStepName(rowPosition - 1).c_str());
				if (redo)
					ImGui::PopStyleColor();

				if (saved == rowPosition)
				{
					ImGui::SameLine();
					ImGui::TextUnformatted(ICON_FA_FLOPPY_DISK);
					ImGui::Tooltip("Matches the saved file");
				}
				ImGui::PopID();
			}
		}
		ImGui::EndDisabled();
	}
	ImGui::EndChild();

	ImGui::End();
}

void HistoryPanel::DrawMemory()
{
	const size_t used = m_History->GetSize();
	if (used < 1024)
		ImGui::Text("Using %u bytes of", (unsigned)used);
	else if (used < s_Megabyte)
		ImGui::Text("Using %.1f KB of", (double)used / 1024.0);
	else
		ImGui::Text("Using %.1f MB of", (double)used / (double)s_Megabyte);
	ImGui::SameLine();

	int budget = (int)(m_History->GetBudget() / s_Megabyte);
	ImGui::SetNextItemWidth(ImGui::CalcTextSize("00000").x + ImGui::GetFrameHeight() * 2.0f);
	ImGui::InputInt("MB##Budget", &budget, 16, 64);
	ImGui::Tooltip("The most memory undo steps can use; the oldest steps are dropped past it");
	// Applied once typing ends, so a half-typed number doesn't drop steps
	if (ImGui::IsItemDeactivatedAfterEdit() || (ImGui::IsItemEdited() && !ImGui::IsItemActive()))
	{
		budget = std::clamp(budget, s_MinBudgetMB, s_MaxBudgetMB);
		m_History->SetBudget((size_t)budget * s_Megabyte);
		Settings::SetInt(s_BudgetSection, s_BudgetKey, budget);
	}
}
