#include "Core/core.h"
#include "IconsFontAwesome6.h"

#include "ViewerManager.h"
#include "TextureView.h"
#include "ScriptView.h"
#include "StaticMeshView.h"
#include "MaterialView.h"
#include "TilesetView.h"
#include "SpriteSheetView.h"
#include "PhysicsMaterialView.h"
#include "FontView.h"
#include "BehaviourTreeView.h"
#include "StateMachineView.h"
#include "Scene/SceneManager.h"
#include "AudioView.h"
#include "Utilities/FileUtils.h"
#include "Core/Application.h"
#include "Interfaces/ISaveable.h"
#include "Utilities/FileWatcher.h"
#include "imgui/imgui.h"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cstddef>
#include <cstring>
#include <map>
#include <utility>

std::map<std::filesystem::path, std::pair<Ref<View>, bool*>> s_AssetViewers;
Ref<FileWatcher> s_FileWatcher = nullptr;

static const char* s_TextExtensions[] =
{
  ".txt", ".ini", ".cpp", ".h", ".c", ".hlsl", ".fx",
  ".glsl", ".frag", ".vert", ".tesc", ".tese", ".geom", ".comp",
  ".json"
};

static const char* s_ImageExtensions[] =
{
  ".png", ".jpg", ".jpeg", ".tga", ".bmp", ".psd", ".gif", ".hdr", ".pic", ".pnm"
};

static const char* s_MeshExtensions[] =
{
  ".staticmesh"
  //".3ds", ".blend", ".dae", ".fbx", ".obj", ".mesh", ".stl"
};

static const char* s_AudioExtensions[] =
{
  ".mp3", ".wav", ".flac"
};

static const char* s_FontExtensions[] =
{
  ".ttf", ".otf"
};

// The path the viewer was opened with, made unique among the open viewers
static std::string MakeWindowId(const std::filesystem::path& assetPath)
{
	const std::string base = assetPath.generic_string();
	std::string id = base;
	auto inUse = [&id]()
	{
		for (const auto& [path, viewer] : s_AssetViewers)
		{
			if (viewer.first->GetWindowId() == id)
				return true;
		}
		return false;
	};
	for (int suffix = 2; inUse(); ++suffix)
		id = base + "#" + std::to_string(suffix);
	return id;
}

View::View(const std::string& name, const std::filesystem::path& filepath)
	:Layer(name), m_Filepath(filepath), m_WindowId(MakeWindowId(filepath))
{
}

void View::OnFileRenamed(const std::filesystem::path& newPath)
{
	m_Filepath = newPath;
	if (!m_WindowName.empty())
		m_WindowName = GetDisplayTitle() + "###" + m_WindowId;
}

void View::OnReferenceRenamed(const std::filesystem::path&, const std::filesystem::path&)
{
}

void View::SetWindowName(const char* icon)
{
	m_Icon = icon;
	m_WindowName = GetDisplayTitle() + "###" + m_WindowId;
}

std::string View::GetPopupName(const char* label) const
{
	return std::string(label) + " " + GetDisplayTitle() + "###" + label + m_WindowId;
}

bool View::FollowSaveAs(const std::filesystem::path& newPath)
{
	std::filesystem::path relativePath = FileUtils::RelativePath(newPath, Application::GetOpenDocumentDirectory());
	if (!ViewerManager::MoveViewer(m_Filepath, relativePath))
	{
		CLIENT_ERROR("Not saving {0}: it's open in another viewer", relativePath);
		return false;
	}
	View::OnFileRenamed(relativePath);
	return true;
}

std::string View::GetDisplayTitle() const
{
	return m_Icon + " " + m_Filepath.filename().string();
}

template<typename T>
void OpenAssetViewer(const std::filesystem::path& assetPath)
{
	bool* show = new bool(true);
	Ref<View> layer = CreateRef<T>(show, assetPath);
	s_AssetViewers[assetPath] = std::make_pair(layer, show);
	Application::GetLayerStack().AddOverlay(layer);
}

void ViewerManager::OpenViewer(const std::filesystem::path& assetPath)
{
	if (s_FileWatcher == nullptr)
	{
		s_FileWatcher = CreateRef<FileWatcher>(std::chrono::seconds(1));
		s_FileWatcher->SetPathToWatch(Application::GetOpenDocumentDirectory());
		s_FileWatcher->Start([=](std::string path, FileStatus status)
			{
				if (status == FileStatus::Erased)
				{
					if (s_AssetViewers.find(path) != s_AssetViewers.end())
						CloseViewer(path);
				}
			});
	}

	//check if any old ones can be closed
	if (s_AssetViewers.size() > MAX_ASSET_VIEWERS)
	{
		auto iter = s_AssetViewers.begin();

		for (; iter != s_AssetViewers.end();)
		{
			if (!*iter->second.second)
			{
				Application::GetLayerStack().RemoveOverlay(iter->second.first);
				iter = s_AssetViewers.erase(iter);
			}
			else
				++iter;
		}
	}

	if (s_AssetViewers.find(assetPath) != s_AssetViewers.end())
	{
		*s_AssetViewers.at(assetPath).second = true;
		ImGui::SetWindowFocus(s_AssetViewers.at(assetPath).first->GetWindowName().c_str());
		return;
	}

	switch (GetFileType(assetPath))
	{
	case FileType::SCENE:			SceneManager::ChangeScene(assetPath);				return;
	case FileType::IMAGE:			OpenAssetViewer<TextureView>(assetPath);			return;
	case FileType::MESH:			OpenAssetViewer<StaticMeshView>(assetPath);			return;
	case FileType::SCRIPT:
	case FileType::TEXT:			OpenAssetViewer<ScriptView>(assetPath);				return;
	case FileType::MATERIAL:		OpenAssetViewer<MaterialView>(assetPath);			return;
	case FileType::AUDIO:			OpenAssetViewer<AudioView>(assetPath);				return;
	case FileType::TILESET:			OpenAssetViewer<TilesetView>(assetPath);			return;
	case FileType::SPRITESHEET:		OpenAssetViewer<SpriteSheetView>(assetPath);		return;
	case FileType::PHYSICSMATERIAL:	OpenAssetViewer<PhysicsMaterialView>(assetPath);	return;
	case FileType::FONT:			OpenAssetViewer<FontView>(assetPath);				return;
	case FileType::BEHAVIOURTREE:	OpenAssetViewer<BehaviourTreeView>(assetPath);			return;
	case FileType::STATEMACHINE:	OpenAssetViewer<StateMachineView>(assetPath);			return;
	default: return;
	}
}

void ViewerManager::OpenViewer(const std::filesystem::path& assetPath, int line, const std::string& errorMessage)
{
	OpenViewer(assetPath);

	auto it = s_AssetViewers.find(assetPath);
	if (line > 0 && it != s_AssetViewers.end())
	{
		if (Ref<ScriptView> scriptView = std::dynamic_pointer_cast<ScriptView>(it->second.first))
			scriptView->GoToLine(line, errorMessage);
	}
}

void ViewerManager::CloseViewer(const std::filesystem::path& assetPath)
{
	Application::GetLayerStack().RemoveOverlay(s_AssetViewers.at(assetPath).first);
	s_AssetViewers.erase(assetPath);
}

void ViewerManager::CloseAll()
{
	while (s_AssetViewers.size() > 0)
	{
		CloseViewer(s_AssetViewers.begin()->first);
	}
}

void ViewerManager::OnAssetRenamed(const std::filesystem::path& oldPath, const std::filesystem::path& newPath)
{
	for (const std::filesystem::path& renamed : FileUtils::RenameKeys(s_AssetViewers, oldPath, newPath, Application::GetOpenDocumentDirectory()))
		s_AssetViewers.at(renamed).first->OnFileRenamed(renamed);

	for (auto& [path, viewer] : s_AssetViewers)
		viewer.first->OnReferenceRenamed(oldPath, newPath);
}

bool ViewerManager::MoveViewer(const std::filesystem::path& oldPath, const std::filesystem::path& newPath)
{
	if (oldPath == newPath)
		return true;
	if (s_AssetViewers.find(newPath) != s_AssetViewers.end())
		return false;
	auto node = s_AssetViewers.extract(oldPath);
	if (node.empty())
		return false;
	node.key() = newPath;
	s_AssetViewers.insert(std::move(node));
	return true;
}

std::optional<std::string> ViewerManager::GetUnsavedText(const std::filesystem::path& assetPath)
{
	auto it = s_AssetViewers.find(assetPath);
	if (it == s_AssetViewers.end())
		return std::nullopt;

	if (Ref<ScriptView> scriptView = std::dynamic_pointer_cast<ScriptView>(it->second.first))
		if (scriptView->NeedsSaving())
			return scriptView->GetText();
	return std::nullopt;
}

FileType ViewerManager::GetFileType(const std::filesystem::path& assetPath)
{
	std::string extString = assetPath.extension().string();

	std::transform(extString.begin(), extString.end(), extString.begin(), ::tolower);

	const char* ext = extString.c_str();

	for (const char* knownExt : s_TextExtensions)
	{
		if (strcmp(ext, knownExt) == 0)
		{
			return FileType::TEXT;
		}
	}

	for (const char* knownExt : s_ImageExtensions)
	{
		if (strcmp(ext, knownExt) == 0)
		{
			return FileType::IMAGE;
		}
	}

	for (const char* knownExt : s_MeshExtensions)
	{
		if (strcmp(ext, knownExt) == 0)
		{
			return FileType::MESH;
		}
	}

	if (strcmp(ext, ".scene") == 0)
	{
		return FileType::SCENE;
	}

	if (strcmp(ext, ".lua") == 0)
	{
		return FileType::SCRIPT;
	}

	if (strcmp(ext, ".material") == 0)
	{
		return FileType::MATERIAL;
	}

	for (const char* knownExt : s_AudioExtensions)
	{
		if (strcmp(ext, knownExt) == 0)
		{
			return FileType::AUDIO;
		}
	}

	if (strcmp(ext, ".tileset") == 0)
	{
		return FileType::TILESET;
	}

	if (strcmp(ext, ".spritesheet") == 0)
	{
		return FileType::SPRITESHEET;
	}

	if (strcmp(ext, ".physicsmaterial") == 0)
	{
		return FileType::PHYSICSMATERIAL;
	}

	for (const char* knownExt : s_FontExtensions)
	{
		if (strcmp(ext, knownExt) == 0)
		{
			return FileType::FONT;
		}
	}

	if (strcmp(ext, ".behaviourtree") == 0)
	{
		return FileType::BEHAVIOURTREE;
	}

	if (strcmp(ext, ".statemachine") == 0)
	{
		return FileType::STATEMACHINE;
	}
	return FileType::UNKNOWN;
}

const char* ViewerManager::GetIcon(FileType fileType)
{
	switch (fileType)
	{
	case FileType::TEXT:			return ICON_FA_FILE_LINES;
	case FileType::IMAGE:			return ICON_FA_FILE_IMAGE;
	case FileType::MESH:			return ICON_FA_SHAPES;
	case FileType::SCENE:			return ICON_FA_IMAGE;
	case FileType::SCRIPT:			return ICON_FA_FILE_CODE;
	case FileType::AUDIO:			return ICON_FA_FILE_AUDIO;
	case FileType::MATERIAL:		return ICON_FA_BOWLING_BALL;
	case FileType::TILESET:			return ICON_FA_GRIP;
	case FileType::SPRITESHEET:		return ICON_FA_PHOTO_FILM;
	case FileType::PHYSICSMATERIAL:	return ICON_FA_VOLLEYBALL;
	case FileType::FONT:			return ICON_FA_FONT;
	case FileType::BEHAVIOURTREE:	return ICON_FA_CODE_BRANCH;
	case FileType::STATEMACHINE:	return ICON_FA_DIAGRAM_PROJECT;
	default:						return ICON_FA_FILE;
	}
}

const char* ViewerManager::GetTypeName(FileType fileType)
{
	switch (fileType)
	{
	case FileType::TEXT:			return "Text";
	case FileType::IMAGE:			return "Image";
	case FileType::MESH:			return "Mesh";
	case FileType::SCENE:			return "Scene";
	case FileType::SCRIPT:			return "Script";
	case FileType::AUDIO:			return "Audio";
	case FileType::MATERIAL:		return "Material";
	case FileType::TILESET:			return "Tileset";
	case FileType::SPRITESHEET:		return "Sprite Sheet";
	case FileType::PHYSICSMATERIAL:	return "Physics Material";
	case FileType::FONT:			return "Font";
	case FileType::BEHAVIOURTREE:	return "Behaviour Tree";
	case FileType::STATEMACHINE:	return "State Machine";
	default:						return "Other";
	}
}

std::vector<std::string> ViewerManager::GetExtensions(FileType fileType)
{
	std::vector<std::string> extensions;
	switch (fileType)
	{
	case FileType::UNKNOWN:
		return extensions;
	case FileType::TEXT:
	{
		for (const char* ext : s_TextExtensions)
		{
			extensions.push_back(ext);
		}
		break;
	}
	case FileType::IMAGE:
	{
		for (const char* ext : s_ImageExtensions)
		{
			extensions.push_back(ext);
		}
		break;
	}
	case FileType::MESH:
	{
		for (const char* ext : s_MeshExtensions)
		{
			extensions.push_back(ext);
		}
		break;
	}
	case FileType::SCENE:
	{
		extensions.push_back(".scene");
		break;
	}
	case FileType::SCRIPT:
	{
		extensions.push_back(".lua");
		break;
	}
	case FileType::AUDIO:
	{
		for (const char* ext : s_AudioExtensions)
		{
			extensions.push_back(ext);
		}
		break;
	}
	case FileType::MATERIAL:
	{
		extensions.push_back(".material");
		break;
	}
	case FileType::TILESET:
	{
		extensions.push_back(".tileset");
		break;
	}
	case FileType::SPRITESHEET:
	{
		extensions.push_back(".spritesheet");
		break;
	}
	case FileType::PHYSICSMATERIAL:
		extensions.push_back(".physicsmaterial");
		break;
	case FileType::FONT:
		for (const char* ext : s_FontExtensions)
		{
			extensions.push_back(ext);
		}
		break;
	case FileType::BEHAVIOURTREE:
	{
		extensions.push_back(".behaviourtree");
		break;
	}
	case FileType::STATEMACHINE:
	{
		extensions.push_back(".statemachine");
		break;
	}
	}
	return extensions;
}

template<size_t N>
void AppendExtensions(std::vector<std::string>& extensions, const char* (&extensionsArray)[N])
{
	for (size_t i = 0; i < N; ++i)
	{
		extensions.push_back(extensionsArray[i]);
	}
}

std::vector<std::string> ViewerManager::GetAllExtensions()
{
	std::vector<std::string> result;
	AppendExtensions(result, s_TextExtensions);
	AppendExtensions(result, s_ImageExtensions);
	AppendExtensions(result, s_MeshExtensions);
	AppendExtensions(result, s_AudioExtensions);
	AppendExtensions(result, s_FontExtensions);
	result.push_back(".lua");
	result.push_back(".scene");
	result.push_back(".material");
	result.push_back(".physicsmaterial");
	result.push_back(".tileset");
	result.push_back(".spritesheet");
	result.push_back(".behaviourtree");
	result.push_back(".statemachine");
	return result;
}

void ViewerManager::SaveAll()
{
	for (auto&& [path, viewer] : s_AssetViewers)
	{
		if (Ref<ISaveable> saveableView = std::dynamic_pointer_cast<ISaveable>(viewer.first))
			if (saveableView->NeedsSaving())
				saveableView->Save();
	}
}
