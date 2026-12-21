#include "MainDockSpace.h"
#include "Core/Application.h"
#include "Input/InputMappings.h"
#include "Logging/Instrumentor.h"
#include "Logging/Logger.h"
#include "Renderer/RendererAPI.h"
#include "Utilities/StringUtils.h"
#include "Viewers/ViewerManager.h"
#include "History/SceneHistory.h"
#include "ImGui/ImGuiTilemapEditor.h"
#include "Events/Event.h"

#include <cstddef>
#include <optional>
#include <string>

#ifdef _WINDOWS
#include <shellapi.h>
#endif // _WINDOWS

#include <imgui_internal.h> // Required for DockBuilder API
#include <algorithm>

#include "Fonts/Fonts.h"
#include "IconsFontAwesome6.h"
#include "IconsFontAwesome5Brands.h"
#include "FileSystem/FileDialog.h"
#include "FileSystem/Webpage.h"
#include "FileSystem/WebProject.h"
#include "Migration/Migration.h"

#include "ProjectsStartScreen.h"

#include "Panels/ContentExplorerPanel.h"
#include "Panels/JoystickInfoPanel.h"
#include "Panels/ContentExplorerPanel.h"
#include "Panels/EditorPreferencesPanel.h"
#include "Panels/ProjectSettingsPanel.h"
#include "Panels/InputMappingsPanel.h"
#include "Physics/CollisionLayers.h"
#include "Panels/ViewportPanel.h"
#include "Panels/HierarchyPanel.h"
#include "Panels/PropertiesPanel.h"
#include "Panels/ConsolePanel.h"
#include "Panels/ErrorListPanel.h"
#include "Panels/FindInFilesPanel.h"
#include "Panels/HistoryPanel.h"
#include "Toolbars/PlayPauseToolbar.h"

#include "Interfaces/ICopyable.h"
#include "Interfaces/IUndoable.h"
#include "Interfaces/ISaveable.h"

#include "ProjectData.h"
#include "ProjectSerializer.h"
#include "Input/InputActionSystem.h"

#include "FileSystem/AssetPacker.h"
#include "FileSystem/SpriteAtlasBuilder.h"
#include "ImGui/ImGuiUtilities.h"
#include "ImGui/ImGuizmo.h"

#include "Core/Version.h"
#include "Core/Settings.h"
#include "Scene/SceneManager.h"
#include "Renderer/RenderCommand.h"
#include "Events/SceneEvent.h"
#include "Events/ApplicationEvent.h"
#include "Utilities/FileUtils.h"
#include "ImGui/ImGuiShortcut.h"
#include "spdlog/version.h"
// Lua is compiled as C
extern "C" {
#include "lua/lua.h"
}
#include "box2d/b2_common.h"

std::weak_ptr<Layer> MainDockSpace::s_CurrentlyFocusedPanel;

// A step's name cut to fit the Edit menu, on a UTF-8 character boundary
static std::string MenuStepName(const std::string& name)
{
	constexpr size_t maxLength = 40;
	if (name.size() <= maxLength)
		return name;
	size_t length = maxLength;
	while (length > 0 && (static_cast<unsigned char>(name[length]) & 0xC0) == 0x80)
		--length;
	return name.substr(0, length) + "...";
}

// Whether a save or load is of the scene's own file
static bool IsSceneFile(const Scene& scene, std::filesystem::path path)
{
	std::filesystem::path scenePath = scene.GetFilepath();
	scenePath.replace_extension(".scene");
	path.replace_extension(".scene");
	return scenePath.lexically_normal() == path.lexically_normal();
}

MainDockSpace::MainDockSpace()
	:Layer("Dockspace")
{
	m_Show = true;

	m_ShowEditorPreferences = false;
	m_ShowProjectSettings = false;
	m_ShowInputMappings = false;
	m_ShowTaskList = false;
	ShowDefaultWindows();

	m_ShowTilemapEditor = false;

	m_ShowPlayPauseToolbar = true;
	m_ShowLandscapeToolbar = false;
	m_ShowFoliageToolbar = false;
	m_ShowMultiplayerToolbar = false;
	m_ShowSaveOpenToolbar = true;
	m_ShowTargetPlatformToolbar = false;

	m_ContentExplorer = nullptr;
	m_History = CreateRef<SceneHistory>();
	m_Selection = CreateRef<EntitySelection>();
	m_History->SetSelection(m_Selection.get());

#ifdef DEBUG
	m_ShowImGuiDemo = true;
#endif // DEBUG
}

MainDockSpace::~MainDockSpace()
{
}

void MainDockSpace::OnAttach()
{
	PROFILE_FUNCTION();

	Fonts::LoadFonts();

	Settings::SetDefaultBool("Windows", "Viewport", m_ShowViewport);
	Settings::SetDefaultBool("Windows", "Console", m_ShowConsole);
	Settings::SetDefaultBool("Windows", "ContentExplorer", m_ShowContentExplorer);
	Settings::SetDefaultBool("Windows", "JoystickInfo", m_ShowJoystickInfo);
	Settings::SetDefaultBool("Windows", "Hierarchy", m_ShowHierarchy);
	Settings::SetDefaultBool("Windows", "Properties", m_ShowProperties);
	Settings::SetDefaultBool("Windows", "ErrorList", m_ShowErrorList);
	Settings::SetDefaultBool("Windows", "FindInFiles", m_ShowFindInFiles);
	Settings::SetDefaultBool("Windows", "History", m_ShowHistory);
	Settings::SetDefaultBool("Windows", "EditorPreferences", m_ShowEditorPreferences);
	Settings::SetDefaultBool("Windows", "ProjectSettings", m_ShowProjectSettings);
	Settings::SetDefaultBool("Windows", "InputMappings", m_ShowInputMappings);

#ifdef DEBUG
	Settings::SetDefaultBool("Windows", "ImGuiDemo", m_ShowImGuiDemo);
	m_ShowImGuiDemo = Settings::GetBool("Windows", "ImGuiDemo");
#endif // DEBUG

	Settings::SetDefaultBool("Toolbars", "PlayPause", m_ShowPlayPauseToolbar);
	Settings::SetDefaultBool("Toolbars", "SaveOpen", m_ShowSaveOpenToolbar);

	m_ShowViewport = Settings::GetBool("Windows", "Viewport");
	m_ShowConsole = Settings::GetBool("Windows", "Console");
	m_ShowEditorPreferences = Settings::GetBool("Windows", "EditorPreferences");
	m_ShowProjectSettings = Settings::GetBool("Windows", "ProjectSettings");
	m_ShowInputMappings = Settings::GetBool("Windows", "InputMappings");
	m_ShowContentExplorer = Settings::GetBool("Windows", "ContentExplorer");
	m_ShowJoystickInfo = Settings::GetBool("Windows", "JoystickInfo");
	m_ShowErrorList = Settings::GetBool("Windows", "ErrorList");
	m_ShowProperties = Settings::GetBool("Windows", "Properties");
	m_ShowHierarchy = Settings::GetBool("Windows", "Hierarchy");
	m_ShowFindInFiles = Settings::GetBool("Windows", "FindInFiles");
	m_ShowHistory = Settings::GetBool("Windows", "History");
	m_History->SetBudget(HistoryPanel::LoadBudget());
	m_ShowErrorList = Settings::GetBool("Windows", "ErrorList");

	m_ShowPlayPauseToolbar = Settings::GetBool("Toolbars", "PlayPause");
	m_ShowSaveOpenToolbar = Settings::GetBool("Toolbars", "SaveOpen");

	m_ContentExplorer = CreateRef<ContentExplorerPanel>(&m_ShowContentExplorer);

	m_TilemapEditor = CreateRef<TilemapEditor>(&m_ShowTilemapEditor, m_History);

	Application::GetLayerStack().AddOverlay(CreateRef<EditorPreferencesPanel>(&m_ShowEditorPreferences));
	Application::GetLayerStack().AddOverlay(CreateRef<ProjectSettingsPanel>(&m_ShowProjectSettings));
	Application::GetLayerStack().AddOverlay(CreateRef<InputMappingsPanel>(&m_ShowInputMappings));
	Application::GetLayerStack().AddOverlay(m_ContentExplorer);
	// Added before the other bottom panels so it's their first tab
	Application::GetLayerStack().AddOverlay(CreateRef<ConsolePanel>(&m_ShowConsole));
	Application::GetLayerStack().AddOverlay(CreateRef<JoystickInfoPanel>(&m_ShowJoystickInfo));
	m_ErrorList = CreateRef<ErrorListPanel>(&m_ShowErrorList);
	Application::GetLayerStack().AddOverlay(m_ErrorList);
	Application::GetLayerStack().AddOverlay(CreateRef<FindInFilesPanel>(&m_ShowFindInFiles));
	Application::GetLayerStack().AddOverlay(CreateRef<HistoryPanel>(&m_ShowHistory, m_History));
	Ref<HierarchyPanel> hierarchyPanel = CreateRef<HierarchyPanel>(&m_ShowHierarchy, m_History, m_Selection);
	m_HierarchyPanel = hierarchyPanel;
	Application::GetLayerStack().AddOverlay(hierarchyPanel);
	Application::GetLayerStack().AddOverlay(CreateRef<ViewportPanel>(&m_ShowViewport, hierarchyPanel, m_Selection, m_TilemapEditor, m_History));
	Application::GetLayerStack().AddOverlay(CreateRef<PropertiesPanel>(&m_ShowProperties, m_Selection, m_TilemapEditor, m_History));

	Application::GetLayerStack().AddOverlay(m_TilemapEditor);

	if (!Application::GetOpenDocument().empty())
	{
		OpenProject(Application::GetOpenDocument());
	}

#ifdef __EMSCRIPTEN__
	m_RecentWebProjects = WebProject::GetRecentProjects();
#endif

	std::string recentProjectsStr = Settings::GetValue("Files", "Recent_Files");

	std::vector<std::string> recentProjectsList = SplitString(recentProjectsStr, ',');

	for (std::filesystem::path project : recentProjectsList)
	{
		if (project.extension() == ".proj" && std::filesystem::exists(project)
			&& std::find(m_RecentProjects.begin(), m_RecentProjects.end(), project) == m_RecentProjects.end())
		{
			m_RecentProjects.push_back(project);
		}
	}

	SceneManager::ChangeSceneState(SceneState::Edit);
}

void MainDockSpace::OnDetach()
{
	Settings::SetBool("Windows", "EditorPreferences", m_ShowEditorPreferences);
	Settings::SetBool("Windows", "Viewport", m_ShowViewport);
	Settings::SetBool("Windows", "Console", m_ShowConsole);
	Settings::SetBool("Windows", "ContentExplorer", m_ShowContentExplorer);
	Settings::SetBool("Windows", "JoystickInfo", m_ShowJoystickInfo);
	Settings::SetBool("Windows", "Hierarchy", m_ShowHierarchy);
	Settings::SetBool("Windows", "Properties", m_ShowProperties);
	Settings::SetBool("Windows", "ErrorList", m_ShowErrorList);
	Settings::SetBool("Windows", "FindInFiles", m_ShowFindInFiles);
	Settings::SetBool("Windows", "History", m_ShowHistory);

#ifdef DEBUG
	Settings::SetBool("Windows", "ImGuiDemo", m_ShowImGuiDemo);
#endif // DEBUG

	Settings::SetBool("Toolbars", "PlayPause", m_ShowPlayPauseToolbar);
	Settings::SetBool("Toolbars", "SaveOpen", m_ShowSaveOpenToolbar);

	Settings::SaveSettings();
	ViewerManager::CloseAll();
}

void MainDockSpace::OnEvent(Event& event)
{
	EventDispatcher dispatcher(event);
	dispatcher.Dispatch<AppOpenDocumentChangedEvent>(BIND_EVENT_FN(MainDockSpace::OnOpenProject));
	dispatcher.Dispatch<SceneSavedEvent>([this](SceneSavedEvent& e)
		{
			Scene* scene = SceneManager::CurrentScene();
			if (scene && IsSceneFile(*scene, e.GetFilePath()))
			{
				m_History->End(*scene);
				m_History->MarkSaved();
			}
			WebProject::Sync();
			return false;
		});
	dispatcher.Dispatch<AssetRenamedEvent>([this](AssetRenamedEvent& e)
		{
			if (std::optional<std::filesystem::path> renamed = FileUtils::RenamedPath(m_HistoryScene, e.GetOldPath(), e.GetNewPath(), Application::GetOpenDocumentDirectory()))
				m_HistoryScene = *renamed;
			return false;
		});
	dispatcher.Dispatch<SceneChangedEvent>([this](SceneChangedEvent e)
		{
			// Kept through Play, and when Stop reloads the scene that was being edited
			if (SceneManager::GetSceneState() == SceneState::Edit && e.GetFilepath() != m_HistoryScene)
			{
				m_History->Clear();
				m_Selection->Clear();
				m_HistoryScene = e.GetFilepath();
			}
			ViewerManager::CloseAll();
			return false;
		});
	// Nothing is recorded, undone or redone while the scene runs
	dispatcher.Dispatch<SceneStateChangedEvent>([this](SceneStateChangedEvent& e)
		{
			if (e.GetSceneState() != SceneState::Edit && SceneManager::IsSceneLoaded())
				m_History->End(*SceneManager::CurrentScene());
			m_History->SetEnabled(e.GetSceneState() == SceneState::Edit);
			return false;
		});
	// A script quitting the game stops Play mode rather than closing the editor
	dispatcher.Dispatch<AppQuitRequestedEvent>([](AppQuitRequestedEvent& e)
		{
			if (SceneManager::GetSceneState() != SceneState::Edit)
				SceneManager::ChangeSceneState(SceneState::Edit);
			return true;
		});
}

void MainDockSpace::OnUpdate(float deltaTime)
{
	RenderCommand::Clear();
	WebProject::Update(deltaTime);
}

void MainDockSpace::OnImGuiRender()
{
	PROFILE_FUNCTION();
#ifdef DEBUG
	if (m_ShowImGuiDemo) ImGui::ShowDemoWindow(&m_ShowImGuiDemo);
#endif // DEBUG

	static bool s_FullscreenPersistent = true;
	bool opt_fullscreen = s_FullscreenPersistent;
	static ImGuiDockNodeFlags s_DockspaceFlags = ImGuiDockNodeFlags_None;

	ImGuiWindowFlags window_flags = ImGuiWindowFlags_MenuBar | ImGuiWindowFlags_NoDocking;
	if (opt_fullscreen)
	{
		ImGuiViewport* viewport = ImGui::GetMainViewport();
		ImGui::SetNextWindowPos(viewport->Pos);
		ImGui::SetNextWindowSize(viewport->Size);
		ImGui::SetNextWindowViewport(viewport->ID);
		ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0.0f);
		ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
		window_flags |= ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove;
		window_flags |= ImGuiWindowFlags_NoBringToFrontOnFocus | ImGuiWindowFlags_NoNavFocus;
	}

	if (s_DockspaceFlags & ImGuiDockNodeFlags_PassthruCentralNode)
		window_flags |= ImGuiWindowFlags_NoBackground;

	// Important: note that we proceed even if Begin() returns false (aka window is collapsed).
	// This is because we want to keep our DockSpace() active. If a DockSpace() is inactive, 
	// all active windows docked into it will lose their parent and become un-docked.
	// We cannot preserve the docking relationship between an active window and an inactive docking, otherwise 
	// any change of dockspace/settings would lead to windows being stuck in limbo and never being visible.
	ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
	ImGui::Begin("DockSpace", &m_Show, window_flags);
	ImGui::PopStyleVar();

	if (opt_fullscreen)
		ImGui::PopStyleVar(2);

	CloseFinishedEdit();
	HandleKeyBoardInputs();

	// DockSpace
	ImGuiIO& io = ImGui::GetIO();
	if (io.ConfigFlags & ImGuiConfigFlags_DockingEnable)
	{
		ImGuiID dockspace_id = ImGui::GetID("MyDockSpace");

		if (m_ResetLayout)
		{
			m_ResetLayout = false;
			ResetLayout(dockspace_id);
		}
		// No dock space means no imgui.ini in the settings folder yet
		else if (ImGui::DockBuilderGetNode(dockspace_id) == nullptr)
		{
			BuildDefaultLayout(dockspace_id);
		}

		ImGui::DockSpace(dockspace_id, ImVec2(0.0f, 0.0f), s_DockspaceFlags);
	}
	else
	{
		CLIENT_ERROR("Docking not enabled.");
	}
	bool about = false;
	if (ImGui::BeginMenuBar())
	{
		if (ImGui::BeginMenu("File"))
		{
			if (ImGui::MenuItem(ICON_FA_FOLDER_PLUS" New Project", ShortcutLabel("Shift + N").c_str(), false, ProjectsStartScreen::CanCreateProjects()))
			{
				Application::GetLayerStack().AddOverlay(CreateRef<ProjectsStartScreen>(true));
			}
			if (ImGui::MenuItem(ICON_FA_FOLDER_OPEN" Open Project...", ShortcutLabel("O").c_str()))
			{
				OpenProjectDialog();
			}
			if (ImGui::BeginMenu(ICON_FA_FOLDER_OPEN" Open Recent"))
			{
#ifdef __EMSCRIPTEN__
				for (const std::string& name : m_RecentWebProjects)
				{
					ImGui::PushID(name.c_str());
					if (ImGui::MenuItem(name.c_str()))
					{
						if (std::optional<std::filesystem::path> projectFile = WebProject::OpenRecent(name))
							Application::SetOpenDocument(projectFile.value());
					}
					ImGui::PopID();
				}
#endif
				// ImGui::MenuItem's ID defaults to its label text - two recent projects with the
				// same filename (in different folders) would otherwise collide, so scope each
				// one's ID to its full path instead.
				for (auto& project : m_RecentProjects)
				{
					ImGui::PushID(project.string().c_str());
					if (ImGui::MenuItem(project.filename().string().c_str()))
					{
						Application::SetOpenDocument(project);
					}
					ImGui::Tooltip(project.string().c_str());
					ImGui::PopID();
				}
				ImGui::EndMenu();
			}
			if (ImGui::MenuItem(ICON_FA_FLOPPY_DISK" Save Scene", ShortcutLabel("S").c_str(), nullptr, SceneManager::IsSceneLoaded()))
			{
				SceneManager::CurrentScene()->Save();
			}
			if (ImGui::MenuItem(ICON_FA_FILE_EXPORT" Export Game", nullptr, nullptr, true))
			{
#ifdef __EMSCRIPTEN__
				// Built in memory and downloaded as a .zip
				std::filesystem::path projectName = Application::GetOpenDocument().stem();
				std::optional<std::wstring> exportLocation = (std::filesystem::temp_directory_path() / "Export" / projectName).wstring();
#elif defined(_WINDOWS)
				std::optional<std::wstring> exportLocation = FileDialog::SaveAs(L"Export Game...", { {L"Executable", L"*.exe"} });
#elif defined(__APPLE__)
				std::optional<std::wstring> exportLocation = FileDialog::SaveAs(L"Export Game...", { {L"Application", L"*.app"} });
#else
				std::optional<std::wstring> exportLocation = FileDialog::SaveAs(L"Export Game...", { {L"Any File", L"*.*"} });
#endif
				if (exportLocation.has_value())
				{
					Application::GetLayerStack().AddOverlay(CreateRef<AssetPacker>(&m_ShowAssetPacker, Application::GetOpenDocumentDirectory(), exportLocation.value()));
				}
			}
#ifdef __EMSCRIPTEN__
			if (ImGui::MenuItem(ICON_FA_DOWNLOAD" Download Project", nullptr, nullptr, !Application::GetOpenDocument().empty()))
			{
				WebProject::DownloadAsZip(Application::GetOpenDocumentDirectory());
			}
			ImGui::Tooltip(WebProject::IsReadOnly(Application::GetOpenDocumentDirectory())
				? "This browser can't save to the project folder, download it to keep your changes"
				: "Download the whole project as a .zip");
#endif
			if (ImGui::MenuItem(ICON_FA_ARROWS_ROTATE" Rebuild Sprite Atlas"))
			{
				SpriteAtlasBuilder::Rebuild();
			}
			ImGui::Tooltip("Forces a full repack even if nothing looks stale - use after adding\nsprites the automatic per-project-open check hasn't caught up with yet.");
			if (ImGui::MenuItem(ICON_FA_RIGHT_FROM_BRACKET" Exit", "Alt + F4")) Application::Get().Close();
			ImGui::EndMenu();
		}

		if (ImGui::BeginMenu("Edit"))
		{
			Ref<Layer> focusedPanel = s_CurrentlyFocusedPanel.lock();
			ICopyable* iCopy = dynamic_cast<ICopyable*>(focusedPanel.get());

			bool copyable = false;

			if (iCopy != nullptr)
				copyable = !iCopy->IsReadOnly();

			// A panel with its own history, otherwise the scene's
			IUndoable* iUndo = dynamic_cast<IUndoable*>(focusedPanel.get());
			const bool undoable = iUndo ? iUndo->CanUndo() : m_History->CanUndo();
			const bool redoable = iUndo ? iUndo->CanRedo() : m_History->CanRedo();

			// The scene's steps are named, a viewer's aren't
			std::string undoLabel = ICON_FA_ROTATE_LEFT" Undo";
			std::string redoLabel = ICON_FA_ROTATE_RIGHT" Redo";
			if (!iUndo)
			{
				if (std::string name = m_History->GetUndoName(); undoable && !name.empty())
					undoLabel += " " + MenuStepName(name);
				if (std::string name = m_History->GetRedoName(); redoable && !name.empty())
					redoLabel += " " + MenuStepName(name);
			}
			undoLabel += "###Undo";
			redoLabel += "###Redo";

			if (ImGui::MenuItem(undoLabel.c_str(), ShortcutLabel("Z").c_str(), nullptr, undoable))
			{
				if (iUndo)
					iUndo->Undo();
				else
					UndoScene();
			}
			if (ImGui::MenuItem(redoLabel.c_str(), ShortcutLabel("Y", "Shift + Z").c_str(), nullptr, redoable))
			{
				if (iUndo)
					iUndo->Redo();
				else
					RedoScene();
			}
			ImGui::Separator();//-----------------------------------------------
			if (ImGui::MenuItem(ICON_FA_SCISSORS" Cut", ShortcutLabel("X").c_str(), nullptr, copyable && iCopy->HasSelection() && iCopy->CanCut()))
				iCopy->Cut();
			if (ImGui::MenuItem(ICON_FA_COPY" Copy", ShortcutLabel("C").c_str(), nullptr, copyable && iCopy->HasSelection()))
				iCopy->Copy();
			if (ImGui::MenuItem(ICON_FA_PASTE" Paste", ShortcutLabel("V").c_str(), nullptr, copyable && iCopy->CanPaste()))
				iCopy->Paste();
			if (ImGui::MenuItem(ICON_FA_CLONE" Duplicate", ShortcutLabel("D").c_str(), nullptr, copyable && iCopy->HasSelection()))
				iCopy->Duplicate();
			if (ImGui::MenuItem(ICON_FA_TRASH_CAN" Delete", "Del", nullptr, copyable && iCopy->HasSelection() && iCopy->CanDelete()))
				iCopy->Delete();
			ImGui::Separator();//-----------------------------------------------
			if (ImGui::MenuItem(ICON_FA_ARROW_POINTER" Select All", ShortcutLabel("A").c_str(), nullptr, copyable))
				iCopy->SelectAll();
			if (ImGui::MenuItem("Select None", ShortcutLabel("Shift + A").c_str(), nullptr, copyable))
				iCopy->SelectNone();
			if (ImGui::MenuItem("Invert Selection", ShortcutLabel("I").c_str(), nullptr, copyable))
				iCopy->InvertSelection();
			ImGui::Separator();//-----------------------------------------------
			if (ImGui::MenuItem(ICON_FA_MAGNIFYING_GLASS" Find in Files", ShortcutLabel("Shift + F").c_str()))
				FindInFilesPanel::RequestFocus();
			ImGui::Separator();//-----------------------------------------------
			ImGui::MenuItem(ICON_FA_GEAR" Preferences", "", &m_ShowEditorPreferences);
			ImGui::MenuItem(ICON_FA_GEARS" Project Settings", "", &m_ShowProjectSettings);
			ImGui::MenuItem(ICON_FA_SLIDERS" Input Mappings", "", &m_ShowInputMappings);
			ImGui::EndMenu();
		}

		if (ImGui::BeginMenu("Window"))
		{
			ImGui::MenuItem(ICON_FA_SCREWDRIVER_WRENCH" Properties", "", &m_ShowProperties);
			ImGui::MenuItem(ICON_FA_SITEMAP" Hierarchy", "", &m_ShowHierarchy);
			ImGui::MenuItem(ICON_FA_FOLDER_OPEN" Content Explorer", "", &m_ShowContentExplorer);
			ImGui::MenuItem(ICON_FA_BORDER_ALL" Viewport", "", &m_ShowViewport);
			ImGui::MenuItem(ICON_FA_TERMINAL" Console", "", &m_ShowConsole);
			ImGui::MenuItem(ICON_FA_CIRCLE_XMARK" Error List", "", &m_ShowErrorList);
			ImGui::MenuItem(ICON_FA_CLIPBOARD_LIST" Task List", "", &m_ShowTaskList, false);//TODO: Create Task List ImguiPanel
			ImGui::MenuItem(ICON_FA_GAMEPAD" Joystick Info", "", &m_ShowJoystickInfo);
			ImGui::MenuItem(ICON_FA_CLOCK_ROTATE_LEFT" History", "", &m_ShowHistory);
#ifdef DEBUG
			ImGui::MenuItem("ImGui Demo", "", &m_ShowImGuiDemo);
#endif // DEBUG
			ImGui::Separator();//-----------------------------------------------
			if (ImGui::MenuItem(ICON_FA_TABLE_COLUMNS" Reset Layout"))
				m_ResetLayout = true;
			ImGui::EndMenu();
		}

		if (ImGui::BeginMenu("Tools"))
		{
			//TODO: create a toolbar for these tools
			ImGui::MenuItem(ICON_FA_PLAY" Play", "", &m_ShowPlayPauseToolbar);
			ImGui::MenuItem(ICON_FA_MOUNTAIN" Landscape", "", &m_ShowLandscapeToolbar, false); //TODO: create landscape tool
			ImGui::MenuItem(ICON_FA_SEEDLING" Foliage", "", &m_ShowFoliageToolbar, false); //TODO: create a foliage tool
			ImGui::MenuItem(ICON_FA_NETWORK_WIRED" Multiplayer", "", &m_ShowMultiplayerToolbar, false); //TODO: Create multiplayer tool
			ImGui::MenuItem(ICON_FA_FLOPPY_DISK" Save/Open", "", &m_ShowSaveOpenToolbar);
			ImGui::MenuItem(ICON_FA_STEAM" Target Platform", "", &m_ShowTargetPlatformToolbar, false); //TODO: Create target Platform tool
			ImGui::EndMenu();
		}

		if (ImGui::BeginMenu("Help"))
		{
			ImGui::MenuItem(ICON_FA_CIRCLE_INFO" About", "", &about);
			if (ImGui::MenuItem(ICON_FA_BOOK" Documentation", ""))
			{
				Webpage::OpenWebpage(L"https://thomasjowett.github.io/AttercopEngine/");
			}
			ImGui::EndMenu();
		}

		//Toolbars------------------------------------------------------------------------------------------------------------
		int numberToolbarsOpen = 0;
		numberToolbarsOpen += m_ShowPlayPauseToolbar;
		numberToolbarsOpen += m_ShowSaveOpenToolbar;

		ImGui::PushStyleColor(ImGuiCol_Button, ImGui::GetStyle().Colors[ImGuiCol_MenuBarBg]);
		ImGui::SameLine(ImGui::GetWindowContentRegionMax().x / 2.0f);

		if (m_ShowPlayPauseToolbar)
		{
			ImGui::Separator();
			m_PlayPauseToolbar.Render();
		}

		if (m_ShowSaveOpenToolbar)
		{
			ImGui::Separator();
			m_SaveOpenToolbar.Render();
		}

		ImGui::PopStyleColor();

		if (numberToolbarsOpen > 0)
			ImGui::Separator();

		ImGui::EndMenuBar();
	}

	if (about) ImGui::OpenPopup("About");

	if (ImGui::BeginPopupModal("About", NULL, ImGuiWindowFlags_AlwaysAutoResize))
	{
		ImGui::TextUnformatted("Attercop Engine");
		ImGui::Text("Version: %i.%i.%i", VERSION_MAJOR, VERSION_MINOR, VERSION_PATCH);
		ImGui::Text("Built on: %s", __DATE__);
		ImGui::Text("Renderer: %s", RendererAPI::GetAPIName());
		ImGui::Separator();
		ImGui::Text("Dear ImGui version: %s", ImGui::GetVersion());
		ImGui::Text("spd log version: %i.%i.%i", SPDLOG_VER_MAJOR, SPDLOG_VER_MINOR, SPDLOG_VER_PATCH);
		ImGui::Text("Simple ini version: %i.%i", 4, 17);
		ImGui::Text("entt version: %i.%i.%i", 3, 9, 0);
		ImGui::Text("lua version: %s.%s.%s", LUA_VERSION_MAJOR, LUA_VERSION_MINOR, LUA_VERSION_RELEASE);
		ImGui::Text("Box2D version: %i.%i.%i", b2_version.major, b2_version.minor, b2_version.revision);
		if (ImGui::Button("OK", ImVec2(120, 0))) { ImGui::CloseCurrentPopup(); }
		ImGui::EndPopup();
	}

	ImGui::End();
}

void MainDockSpace::ShowDefaultWindows()
{
	m_ShowViewport = true;
	m_ShowHierarchy = true;
	m_ShowProperties = true;
	m_ShowContentExplorer = true;
	m_ShowConsole = true;
	m_ShowErrorList = true;
	m_ShowFindInFiles = false;
	m_ShowJoystickInfo = false;
	m_ShowHistory = false;
}

// Other floating windows aren't docked here, they centre themselves with ImGui::CentreNextWindowOnFirstUse
void MainDockSpace::BuildDefaultLayout(ImGuiID dockspaceId)
{
	ImGui::DockBuilderRemoveNode(dockspaceId);
	ImGui::DockBuilderAddNode(dockspaceId, ImGuiDockNodeFlags_DockSpace);
	ImGui::DockBuilderSetNodeSize(dockspaceId, ImGui::GetMainViewport()->WorkSize);

	ImGuiID centre = dockspaceId;
	ImGuiID right = ImGui::DockBuilderSplitNode(centre, ImGuiDir_Right, 0.22f, nullptr, &centre);
	ImGuiID bottom = ImGui::DockBuilderSplitNode(centre, ImGuiDir_Down, 0.30f, nullptr, &centre);
	ImGuiID left = ImGui::DockBuilderSplitNode(centre, ImGuiDir_Left, 0.22f, nullptr, &centre);
	ImGuiID bottomRight = ImGui::DockBuilderSplitNode(bottom, ImGuiDir_Right, 0.5f, nullptr, &bottom);

	ImGui::DockBuilderDockWindow(ViewportPanel::s_WindowId, centre);
	ImGui::DockBuilderDockWindow(ICON_FA_SITEMAP" Hierarchy", left);
	ImGui::DockBuilderDockWindow("Tilemap Editor", left);
	ImGui::DockBuilderDockWindow(ICON_FA_SCREWDRIVER_WRENCH" Properties", right);
	ImGui::DockBuilderDockWindow(ICON_FA_FOLDER_OPEN " Content Explorer", bottomRight);
	ImGui::DockBuilderDockWindow(ICON_FA_TERMINAL" Console", bottom);
	ImGui::DockBuilderDockWindow(ICON_FA_CIRCLE_XMARK" Error List", bottom);
	ImGui::DockBuilderDockWindow(ICON_FA_MAGNIFYING_GLASS" Find in Files", bottom);
	ImGui::DockBuilderDockWindow(ICON_FA_GAMEPAD" Joystick Info", bottom);

	ImGui::DockBuilderFinish(dockspaceId);
}

// Clears every saved window position, so all windows come back as they do on a first start
void MainDockSpace::ResetLayout(ImGuiID dockspaceId)
{
	ImGuiContext& context = *ImGui::GetCurrentContext();
	const std::string dockSpaceWindow = ImGui::GetCurrentWindow()->Name;

	std::vector<std::string> windows;
	for (ImGuiWindowSettings* settings = context.SettingsWindows.begin(); settings != nullptr; settings = context.SettingsWindows.next_chunk(settings))
		windows.push_back(settings->GetName());
	for (ImGuiWindow* window : context.Windows)
	{
		if (!(window->Flags & (ImGuiWindowFlags_ChildWindow | ImGuiWindowFlags_Popup | ImGuiWindowFlags_Tooltip | ImGuiWindowFlags_NoSavedSettings)))
			windows.push_back(window->Name);
	}

	ImGui::DockBuilderRemoveNode(dockspaceId);
	for (const std::string& window : windows)
	{
		if (window != dockSpaceWindow)
			ImGui::ClearWindowSettings(window.c_str());
	}

	ShowDefaultWindows();
	BuildDefaultLayout(dockspaceId);
}

void MainDockSpace::OpenProject(const std::filesystem::path& filename)
{

	ENGINE_INFO("Opened Project: {0}", filename.string());

	m_ContentExplorer->SwitchTo(filename);

	ProjectData data;
	ProjectSerializer::Deserialize(data, filename);
	Application::Get().SetFixedUpdateRate(data.physicsStepsPerSecond);
	Application::Get().ApplyFixedUpdateRate();

	std::filesystem::path projectDirectory = filename;
	projectDirectory.remove_filename();
	InputActionSystem::LoadMappings(projectDirectory / InputMappings::FilePath);
	CollisionLayers::LoadNames(projectDirectory / CollisionLayers::s_FilePath);

	// Files from an older Attercop are upgraded before anything else reads them
	Migration::ProjectReport upgrade = Migration::UpgradeProject(filename);
	if (!upgrade.upgraded.empty() || upgrade.projectRaised)
	{
		if (WebProject::IsReadOnly(projectDirectory))
			ENGINE_INFO("{0} is read-only, so its upgrade is in memory only. Download the project to keep it", filename.filename().string());
		else
			WebProject::Sync();
	}
	m_ErrorList->SetUpgradeFailures(upgrade.failed);

	SpriteAtlasBuilder::EnsureUpToDate();

	// --scene: overrides the project's own default scene, for testing a specific scene directly.
	const std::string& sceneOverride = Application::GetSceneOverride();
	const std::string& sceneToLoad = !sceneOverride.empty() ? sceneOverride : data.defaultScene;

	std::filesystem::path scenePath = sceneToLoad;
	if (sceneOverride.empty() && scenePath.is_relative())
		scenePath = projectDirectory / scenePath;

	if (!sceneToLoad.empty())
		SceneManager::ChangeScene(scenePath);
	else
		SceneManager::ChangeScene("");
}

bool MainDockSpace::OnOpenProject(AppOpenDocumentChangedEvent& event)
{
	m_History->Clear();
	m_Selection->Clear();
	m_HistoryScene.clear();
	OpenProject(Application::Get().GetOpenDocument());
#ifdef __EMSCRIPTEN__
	m_RecentWebProjects = WebProject::GetRecentProjects();
#endif

	return false;
}

void MainDockSpace::UndoScene()
{
	if (!SceneManager::IsSceneLoaded() || !m_History->CanUndo())
		return;
	Scene& scene = *SceneManager::CurrentScene();
	m_History->Undo(scene);
}

void MainDockSpace::RedoScene()
{
	if (!SceneManager::IsSceneLoaded() || !m_History->CanRedo())
		return;
	Scene& scene = *SceneManager::CurrentScene();
	m_History->Redo(scene);
}

void MainDockSpace::CloseFinishedEdit()
{
	if (!SceneManager::IsSceneLoaded())
		return;

	Scene& scene = *SceneManager::CurrentScene();
	if (m_History->HasOpenStep())
	{
		if (ImGui::GetActiveID() == 0 && !ImGuizmo::IsUsing() && !m_TilemapEditor->IsPainting())
			m_History->End(scene);
	}
	// A change made without a step keeps the scene unsaved until the next save
	else if (m_History->IsEnabled() && scene.IsDirty() && m_History->IsAtSavedPoint())
	{
		m_History->MarkUnrecordedChange();
	}
}

void MainDockSpace::HandleKeyBoardInputs()
{
	ImGuiIO& io = ImGui::GetIO();
	bool shift = io.KeyShift;
	// Cmd on macOS, as ImGui swaps it with Ctrl
	bool ctrl = io.KeyCtrl;
	bool alt = io.KeyAlt;

	Ref<Layer> focusedPanel = s_CurrentlyFocusedPanel.lock();
	// An ImGui text field handles its own undo
	const bool editingText = ImGui::GetInputTextState(ImGui::GetActiveID()) != nullptr;

	if (ctrl && !shift && !alt && ImGui::IsKeyPressed(ImGuiKey_S))
	{
		if (ISaveable* iSave = dynamic_cast<ISaveable*>(focusedPanel.get()))
		{
			if (iSave->NeedsSaving())
				iSave->Save();
		}
		else if (SceneManager::IsSceneLoaded())
			SceneManager::CurrentScene()->Save();
	}
	else if (ctrl && shift && !alt && ImGui::IsKeyPressed(ImGuiKey_S))
	{
		if (ISaveable* iSave = dynamic_cast<ISaveable*>(focusedPanel.get()))
			iSave->SaveAs();
	}
	else if (ctrl && !shift && !alt && ImGui::IsKeyPressed(ImGuiKey_N))
	{
		m_ContentExplorer->CreateNewScene();
	}
	else if (ctrl && shift && !alt && ImGui::IsKeyPressed(ImGuiKey_N) && ProjectsStartScreen::CanCreateProjects())
	{
		Application::GetLayerStack().AddOverlay(CreateRef<ProjectsStartScreen>(true));
	}
	else if (ctrl && shift && !alt && ImGui::IsKeyPressed(ImGuiKey_F))
	{
		FindInFilesPanel::RequestFocus();
	}
	else if (ctrl && !shift && !alt && ImGui::IsKeyPressed(ImGuiKey_O))
	{
		OpenProjectDialog();
	}
	else if (ctrl && !shift && !alt && ImGui::IsKeyPressed(ImGuiKey_Z) && !editingText)
	{
		if (IUndoable* iUndo = dynamic_cast<IUndoable*>(focusedPanel.get()))
		{
			if (iUndo->CanUndo())
				iUndo->Undo();
		}
		else
			UndoScene();
	}
	else if (ctrl && !alt && ((!shift && ImGui::IsKeyPressed(ImGuiKey_Y)) || (shift && ImGui::IsKeyPressed(ImGuiKey_Z))) && !editingText)
	{
		if (IUndoable* iUndo = dynamic_cast<IUndoable*>(focusedPanel.get()))
		{
			if (iUndo->CanRedo())
				iUndo->Redo();
		}
		else
			RedoScene();
	}
	else if (!ctrl && !shift && !alt && ImGui::IsKeyPressed(ImGuiKey_Delete))
	{
		if (ICopyable* iCopy = dynamic_cast<ICopyable*>(focusedPanel.get()))
			if (iCopy->HasSelection() && iCopy->CanDelete())
				iCopy->Delete();
	}
	else if ((ctrl && !shift && !alt && ImGui::IsKeyPressed(ImGuiKey_C))
		|| (ctrl && !shift && !alt && ImGui::IsKeyPressed(ImGuiKey_Insert)))
	{
		if (ICopyable* iCopy = dynamic_cast<ICopyable*>(focusedPanel.get()))
			if (iCopy->HasSelection())
				iCopy->Copy();
	}
	else if ((ctrl && !shift && !alt && ImGui::IsKeyPressed(ImGuiKey_V))
		|| (!ctrl && shift && !alt && ImGui::IsKeyPressed(ImGuiKey_Insert)))
	{
		if (ICopyable* iCopy = dynamic_cast<ICopyable*>(focusedPanel.get()))
			iCopy->Paste();
	}
	else if (ctrl && !shift && !alt && ImGui::IsKeyPressed(ImGuiKey_X))
	{
		if (ICopyable* iCopy = dynamic_cast<ICopyable*>(focusedPanel.get()))
			if (iCopy->HasSelection() && iCopy->CanCut())
				iCopy->Cut();
	}
	else if (ctrl && !shift && !alt && ImGui::IsKeyPressed(ImGuiKey_D))
	{
		if (ICopyable* iCopy = dynamic_cast<ICopyable*>(focusedPanel.get()))
			if (iCopy->HasSelection())
				iCopy->Duplicate();
	}
	else if (ctrl && !shift && !alt && ImGui::IsKeyPressed(ImGuiKey_A) && !editingText)
	{
		if (ICopyable* iCopy = dynamic_cast<ICopyable*>(focusedPanel.get()))
			iCopy->SelectAll();
	}
	else if (ctrl && shift && !alt && ImGui::IsKeyPressed(ImGuiKey_A) && !editingText)
	{
		if (ICopyable* iCopy = dynamic_cast<ICopyable*>(focusedPanel.get()))
			iCopy->SelectNone();
	}
	else if (ctrl && !shift && !alt && ImGui::IsKeyPressed(ImGuiKey_I) && !editingText)
	{
		if (ICopyable* iCopy = dynamic_cast<ICopyable*>(focusedPanel.get()))
			iCopy->InvertSelection();
	}
}

void MainDockSpace::OpenProjectDialog()
{
#ifdef __EMSCRIPTEN__
	std::optional<std::filesystem::path> fileToOpen = WebProject::OpenFolder();
#else
	std::optional<std::wstring> fileToOpen = FileDialog::Open(L"Open Project...", { {L"Project Files (*.proj)", L"*.proj"}, {L"Any File", L"*.*"} });
#endif
	if (fileToOpen)
		Application::Get().SetOpenDocument(fileToOpen.value());
}
