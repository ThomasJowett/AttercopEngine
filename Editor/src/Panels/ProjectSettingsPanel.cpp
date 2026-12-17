#include "ProjectSettingsPanel.h"

#include "IconsFontAwesome6.h"

#include "ProjectSerializer.h"
#include "MainDockSpace.h"
#include "FileSystem/Directory.h"
#include "ImGui/ImGuiUtilities.h"
#include "Scene/SceneManager.h"
#include "Viewers/ViewerManager.h"
#include "Utilities/FileUtils.h"
#include "FileSystem/WebProject.h"
#include "ImGui/ImGuiAssetEdit.h"
#include "Scene/AssetManager.h"
#include "Migration/Migration.h"
#include "Physics/PhysicsRate.h"
#include "Reflection/SceneXml.h"

#include "Events/ApplicationEvent.h"

#include "TinyXml2/tinyxml2.h"
#include "Asset/Texture.h"
#include "Core/Application.h"
#include "Core/Colour.h"
#include "Core/core.h"
#include "Logging/Logger.h"
#include "imgui/imgui.h"
#include "Events/Event.h"

#include <algorithm>
#include <cfloat>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <system_error>

ProjectSettingsPanel::ProjectSettingsPanel(bool* show)
	:Layer("Project Settings Panel"), m_Show(show)
{
}

void ProjectSettingsPanel::OnImGuiRender()
{
	if (!*m_Show)
	{
		m_WasShown = false;
		return;
	}

	// The .proj file can change on disk without an AppOpenDocumentChangedEvent firing (e.g. a
	// scene rename updating the Default Scene field) - re-read on every hidden-to-shown
	// transition so reopening this window reflects that instead of showing stale cached data.
	if (!m_WasShown)
	{
		ReadProjectFile();
		ReadCollisionLayersFile();
		m_WasShown = true;
	}

	ImGui::CentreNextWindowOnFirstUse(ImVec2(640, 480));
	if (ImGui::Begin(ICON_FA_GEARS" Project Settings", m_Show))
	{
		if (ImGui::IsWindowFocused())
		{
			MainDockSpace::SetFocussedWindow(this);
		}
		if (ImGui::BeginCombo("Default Scene", m_DefaultScenePath.filename().string().c_str()))
		{
			for (std::filesystem::path& file : Directory::GetFilesRecursive(Application::GetOpenDocumentDirectory(), ViewerManager::GetExtensions(FileType::SCENE)))
			{
				const bool is_selected = false;
				if (ImGui::Selectable(file.filename().string().c_str(), is_selected))
				{
					// Directory::GetFilesRecursive returns absolute paths - store project-relative,
					// matching what's actually written to the project file.
					m_DefaultScenePath = FileUtils::RelativePath(file, Application::GetOpenDocumentDirectory());
					break;
				}
				ImGui::Tooltip(file.string().c_str());
			}
			ImGui::EndCombo();
		}
		ImGui::SameLine();
		if (ImGui::Button(ICON_FA_FOLDER_OPEN"##OpenScene"))
		{
			SceneManager::ChangeScene(m_DefaultScenePath);
		}
		ImGui::Tooltip("Open Scene");

		ImGui::InputTextMultiline("Description", m_DescriptionBuffer, sizeof(m_DescriptionBuffer));

		DrawIcon();

		int pageSize = (int)m_ProjectData.spriteAtlasPageSize;
		if (ImGui::InputInt("Sprite Atlas Page Size", &pageSize, 256, 1024))
			m_ProjectData.spriteAtlasPageSize = (uint32_t)std::clamp(pageSize, 256, 8192);
		ImGui::Tooltip("Dimensions (square, pixels) of each packed sprite atlas page. Larger pages\nmean fewer pages but more VRAM per page - changing this only takes effect\non the next atlas rebuild.");

		DrawPhysics();
		DrawCollisionLayers();

		if (ImGui::Button(ICON_FA_FLOPPY_DISK" Save"))
		{
			SaveProjectFile();
			SaveCollisionLayersFile();
		}
	}
	ImGui::End();
}

void ProjectSettingsPanel::OnAttach()
{
	ReadProjectFile();
	ReadCollisionLayersFile();
}

void ProjectSettingsPanel::OnDetach()
{
	SaveProjectFile();
	SaveCollisionLayersFile();
}

void ProjectSettingsPanel::OnEvent(Event& event)
{
	EventDispatcher dispatcher(event);
	dispatcher.Dispatch<AppOpenDocumentChangedEvent>(BIND_EVENT_FN(ProjectSettingsPanel::OnOpenDocumentChanged));
	dispatcher.Dispatch<AssetRenamedEvent>([this](AssetRenamedEvent&)
		{
			ReadPathsFromProjectFile();
			return false;
		});
}

void ProjectSettingsPanel::ReadProjectFile()
{
	// No project open yet: nothing to read, so don't report a missing file
	if (Application::GetOpenDocument().empty()
		|| !ProjectSerializer::Deserialize(m_ProjectData, Application::GetOpenDocument()))
	{
		// Don't leave whatever was read for the previous project sitting in memory - otherwise
		// a project whose file fails to parse looks like it "has" the last successfully-opened
		// project's settings, and hitting Save would write that other project's data into this
		// one's file.
		m_ProjectData = ProjectData();
		m_DefaultScenePath.clear();
		memset(m_DescriptionBuffer, 0, sizeof(m_DescriptionBuffer));
		m_Loaded = false;
		return;
	}

	m_DefaultScenePath = m_ProjectData.defaultScene;

	memset(m_DescriptionBuffer, 0, sizeof(m_DescriptionBuffer));
	for (size_t i = 0; i < m_ProjectData.description.length(); i++)
	{
		m_DescriptionBuffer[i] = m_ProjectData.description[i];
	}
	m_Loaded = true;
}

void ProjectSettingsPanel::ReadPathsFromProjectFile()
{
	ProjectData saved;
	if (!m_Loaded || !ProjectSerializer::Deserialize(saved, Application::GetOpenDocument()))
		return;

	m_DefaultScenePath = saved.defaultScene;
	m_ProjectData.icon = saved.icon;
}

void ProjectSettingsPanel::SaveProjectFile()
{
	// Never successfully read a project file for the currently open project (see
	// ReadProjectFile) - refuse to save rather than overwriting it with empty/stale data.
	if (!m_Loaded)
	{
		if (!Application::GetOpenDocument().empty())
			ENGINE_ERROR("Not saving project settings: the current project file couldn't be read");
		return;
	}

	m_ProjectData.defaultScene = m_DefaultScenePath.string();
	m_ProjectData.description = m_DescriptionBuffer;

	// As on disk now, since the project's upgrade may have marked it after it was read
	ProjectData onDisk;
	if (ProjectSerializer::Deserialize(onDisk, Application::GetOpenDocument()))
		m_ProjectData.engineVersion = onDisk.engineVersion;

	ProjectSerializer::Serialize(m_ProjectData, Application::GetOpenDocument());
	Application::Get().SetFixedUpdateRate(m_ProjectData.physicsStepsPerSecond);

	WebProject::Sync();
}

void ProjectSettingsPanel::ReadCollisionLayersFile()
{
	m_CollisionLayers = CollisionLayers::DefaultNames();
	m_CollisionLayersDirty = false;

	if (Application::GetOpenDocumentDirectory().empty())
		return;

	CollisionLayers::Load(m_CollisionLayers, Application::GetOpenDocumentDirectory() / CollisionLayers::s_FilePath);
}

void ProjectSettingsPanel::SaveCollisionLayersFile()
{
	if (!m_CollisionLayersDirty || Application::GetOpenDocumentDirectory().empty())
		return;

	std::filesystem::path filepath = Application::GetOpenDocumentDirectory() / CollisionLayers::s_FilePath;

	std::error_code errorCode;
	std::filesystem::create_directories(filepath.parent_path(), errorCode);
	if (errorCode)
	{
		ENGINE_ERROR("Could not create directory for collision layers file: {0}, {1}", filepath.parent_path().string(), errorCode.message());
		return;
	}

	if (!CollisionLayers::Save(m_CollisionLayers, filepath))
	{
		ENGINE_ERROR("Could not save collision layers file: {0}", filepath.string());
		return;
	}

	RenameLayersInScenes(CollisionLayers::GetNames(), m_CollisionLayers);
	CollisionLayers::SetNames(m_CollisionLayers);
	m_CollisionLayersDirty = false;

	WebProject::Sync();
}

void ProjectSettingsPanel::RenameLayersInScenes(const CollisionLayers::Names& oldNames, const CollisionLayers::Names& newNames)
{
	if (oldNames == newNames)
		return;

	// Older scenes hold numbers, and newer ones aren't written over
	const int current = Migration::CurrentVersion(Migration::FileType::Scene);
	for (const std::filesystem::path& sceneFile : Directory::GetFilesRecursive(Application::GetOpenDocumentDirectory(), ViewerManager::GetExtensions(FileType::SCENE)))
	{
		tinyxml2::XMLDocument document;
		if (document.LoadFile(sceneFile.string().c_str()) != tinyxml2::XML_SUCCESS || !document.RootElement()
			|| Migration::GetVersion(document.RootElement()) != current)
			continue;
		if (!Reflection::SceneXml::RenameCollisionLayers(document.RootElement(), oldNames, newNames))
			continue;
		if (document.SaveFile(sceneFile.string().c_str()) == tinyxml2::XML_SUCCESS)
			ENGINE_INFO("Renamed collision layers in {0}", sceneFile.string());
		else
			ENGINE_ERROR("Could not rename collision layers in {0}: {1}", sceneFile.string(), document.ErrorName());
	}
}

void ProjectSettingsPanel::DrawIcon()
{
	const ImVec2 previewSize(64.0f, 64.0f);
	const std::filesystem::path projectDirectory = Application::GetOpenDocumentDirectory();

	Ref<Texture2D> texture;
	if (!m_ProjectData.icon.empty())
		texture = AssetManager::GetTexture(m_ProjectData.icon);

	ImGui::BeginGroup();
	if (texture && !texture->IsMissing())
		ImGui::Image(texture, previewSize);
	else
		ImGui::Button("##IconPreview", previewSize);
	ImGui::SameLine();

	ImGui::BeginGroup();
	if (ImGui::BeginAssetCombo("Icon", m_ProjectData.icon, texture.get()))
	{
		for (std::filesystem::path& file : Directory::GetFilesRecursive(projectDirectory, { ".png" }))
		{
			std::string relativePath = FileUtils::RelativePath(file, projectDirectory).generic_string();
			ImGui::PushID(relativePath.c_str());
			if (ImGui::Selectable(file.filename().string().c_str(), relativePath == m_ProjectData.icon))
				m_ProjectData.icon = relativePath;
			ImGui::Tooltip(relativePath.c_str());
			ImGui::PopID();
		}
		ImGui::EndCombo();
	}
	if (!m_ProjectData.icon.empty())
	{
		ImGui::SameLine();
		if (ImGui::Button(ICON_FA_ARROW_ROTATE_LEFT"##ResetIcon"))
			m_ProjectData.icon.clear();
		ImGui::Tooltip("Remove icon");
	}
	ImGui::TextDisabled("A square PNG, 1024x1024 for the sharpest icons");
	ImGui::EndGroup();
	ImGui::EndGroup();

	if (ImGui::BeginDragDropTarget())
	{
		if (const ImGuiPayload* payload = ImGui::AcceptDragDropPayload("Asset", ImGuiDragDropFlags_AcceptPeekOnly))
		{
			std::filesystem::path* file = (std::filesystem::path*)payload->Data;
			if (file->extension() == ".png" && ImGui::AcceptDragDropPayload("Asset", ImGuiDragDropFlags_None))
				m_ProjectData.icon = FileUtils::RelativePath(*file, projectDirectory).generic_string();
		}
		ImGui::EndDragDropTarget();
	}
}

void ProjectSettingsPanel::DrawPhysics()
{
	if (!ImGui::CollapsingHeader("Physics"))
		return;

	int stepsPerSecond = m_ProjectData.physicsStepsPerSecond;
	if (ImGui::InputInt("Steps Per Second", &stepsPerSecond, 10, 50))
		m_ProjectData.physicsStepsPerSecond = PhysicsRate::Clamp(stepsPerSecond);
	ImGui::Tooltip("How many times a second physics steps and scripts' OnFixedUpdate run, from 30 to 240.\n"
		"More is smoother and more precise but costs more. A body moves at most 2 units a step,\n"
		"so 60 units a second at 30 steps. Takes effect the next time Play or Simulate starts.");
}

void ProjectSettingsPanel::DrawCollisionLayers()
{
	if (!ImGui::CollapsingHeader("Collision Layers"))
		return;

	ImGui::TextDisabled("Name a slot to add a layer, clear it to remove the layer");

	if (ImGui::BeginTable("##CollisionLayers", 2, ImGuiTableFlags_BordersInnerH | ImGuiTableFlags_SizingStretchProp))
	{
		ImGui::TableSetupColumn("##Index", ImGuiTableColumnFlags_WidthFixed);
		ImGui::TableSetupColumn("##Name", ImGuiTableColumnFlags_WidthStretch);

		for (int i = 0; i < CollisionLayers::s_MaxLayers; ++i)
		{
			ImGui::PushID(i);
			ImGui::TableNextRow();
			ImGui::TableNextColumn();
			ImGui::AlignTextToFramePadding();
			ImGui::Text("%d", i);

			ImGui::TableNextColumn();
			char nameBuffer[64];
			strncpy(nameBuffer, m_CollisionLayers[i].c_str(), sizeof(nameBuffer) - 1);
			nameBuffer[sizeof(nameBuffer) - 1] = '\0';

			ImGui::SetNextItemWidth(-FLT_MIN);
			ImGui::BeginDisabled(i == 0);
			if (ImGui::InputTextWithHint("##LayerName", "Unused", nameBuffer, sizeof(nameBuffer)))
			{
				m_CollisionLayers[i] = nameBuffer;
				m_CollisionLayersDirty = true;
			}
			ImGui::EndDisabled();

			if (!m_CollisionLayers[i].empty())
			{
				for (int j = 0; j < i; ++j)
				{
					if (m_CollisionLayers[j] == m_CollisionLayers[i])
					{
						Colour textColour(Colours::YELLOW);
						ImGui::TextColored(ImVec4(textColour.r, textColour.g, textColour.b, textColour.a), "Duplicate name, Lua lookups find layer %d", j);
						break;
					}
				}
			}
			ImGui::PopID();
		}
		ImGui::EndTable();
	}
}
