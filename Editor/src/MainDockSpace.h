#pragma once

#include "Core/Layer.h"
#include "imgui/imgui.h"

#include "Toolbars/PlayPauseToolbar.h"
#include "Toolbars/SaveOpenToolbar.h"
#include "ImGui/ImGuiTilemapEditor.h"
#include "History/SceneHistory.h"
#include "Selection/EntitySelection.h"
#include "Core/core.h"
#include "Events/ApplicationEvent.h"
#include "Events/Event.h"

#include <filesystem>
#include <memory>
#include <vector>

class HierarchyPanel;

class ContentExplorerPanel;
class ErrorListPanel;

class MainDockSpace :
	public Layer
{
public:
	MainDockSpace();
	~MainDockSpace();

	virtual void OnAttach() override;
	virtual void OnDetach() override;
	virtual void OnEvent(Event& event) override;
	virtual void OnUpdate(float deltaTime) override;

	virtual void OnImGuiRender() override;

	static void SetFocussedWindow(Layer* focussedPanel) { s_CurrentlyFocusedPanel = focussedPanel->weak_from_this(); }
	static bool IsFocussedWindow(const Layer* panel) { return s_CurrentlyFocusedPanel.lock().get() == panel; }

private:
	void OpenProject(const std::filesystem::path& filename);
	void OpenProjectDialog();
	bool OnOpenProject(AppOpenDocumentChangedEvent& event);

	void HandleKeyBoardInputs();
	void UndoScene();
	void RedoScene();
	// Closes the open history step once nothing is being dragged, typed or painted
	void CloseFinishedEdit();

	void ShowDefaultWindows();
	void BuildDefaultLayout(ImGuiID dockspaceId);
	void ResetLayout(ImGuiID dockspaceId);
private:
	bool m_Show;
	bool m_ResetLayout = false;

	bool m_ShowEditorPreferences;
	bool m_ShowProjectSettings;
	bool m_ShowInputMappings;

	bool m_ShowViewport;
	bool m_ShowConsole;
	bool m_ShowErrorList;
	bool m_ShowFindInFiles;
	bool m_ShowTaskList;
	bool m_ShowProperties;
	bool m_ShowHierarchy;
	bool m_ShowContentExplorer;
	bool m_ShowJoystickInfo;
	bool m_ShowHistory;
	bool m_ShowTilemapEditor;

	bool m_ShowAssetPacker = false;

#ifdef DEBUG
	bool m_ShowImGuiDemo;
#endif // DEBUG


	bool m_ShowPlayPauseToolbar;
	bool m_ShowLandscapeToolbar;
	bool m_ShowFoliageToolbar;
	bool m_ShowMultiplayerToolbar;
	bool m_ShowSaveOpenToolbar;
	bool m_ShowTargetPlatformToolbar;

	static std::weak_ptr<Layer> s_CurrentlyFocusedPanel;

	Ref<ContentExplorerPanel> m_ContentExplorer;
	Ref<ErrorListPanel> m_ErrorList;
	Ref<TilemapEditor> m_TilemapEditor;
	Ref<HierarchyPanel> m_HierarchyPanel;

	Ref<SceneHistory> m_History;
	// The selected entities, shared by the Hierarchy, Viewport and Properties panels
	Ref<EntitySelection> m_Selection;
	// The scene the history belongs to
	std::filesystem::path m_HistoryScene;

	std::vector<std::filesystem::path> m_RecentProjects;
#ifdef __EMSCRIPTEN__
	std::vector<std::string> m_RecentWebProjects;
#endif

	PlayPauseToolbar m_PlayPauseToolbar;
	SaveOpenToolbar m_SaveOpenToolbar;
};