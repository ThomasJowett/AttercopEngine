#include "AssetRename.h"

#include "Core/Application.h"
#include "Events/ApplicationEvent.h"
#include "Logging/Logger.h"
#include "Renderer/Renderer2D.h"
#include "Asset/SpriteAtlas.h"
#include "Scene/SceneManager.h"
#include "Utilities/AssetReferenceUtils.h"
#include "Viewers/ViewerManager.h"
#include "Panels/FindInFilesPanel.h"
#include "FileSystem/WebProject.h"
#include "Core/core.h"

#include <optional>

bool AssetRename::CanRename()
{
	return SceneManager::GetSceneState() == SceneState::Edit;
}

bool AssetRename::RenameAssets(const std::vector<Move>& moves, std::string* error)
{
	if (!CanRename())
	{
		const std::string message = "Stop the scene to rename or move files";
		CLIENT_ERROR("{0}", message);
		if (error)
			*error = message;
		return false;
	}

	std::optional<std::vector<AssetReferenceUtils::Move>> renamed = AssetReferenceUtils::RenameFiles(moves, Application::GetOpenDocumentDirectory(), error);
	if (!renamed)
		return false;
	if (renamed->empty())
		return true;

	std::vector<std::filesystem::path> oldPaths;
	for (const AssetReferenceUtils::Move& move : *renamed)
	{
		UpdateEditor(move.first, move.second);
		oldPaths.push_back(move.first);
	}

	FindInFilesPanel::RequestScriptMentions(oldPaths);

	WebProject::Sync();
	return true;
}

void AssetRename::UpdateEditor(const std::filesystem::path& oldPath, const std::filesystem::path& newPath)
{
	if (Scene* scene = SceneManager::CurrentScene())
		AssetReferenceUtils::UpdateScenePaths(*scene, oldPath, newPath);

	if (Ref<SpriteAtlas> atlas = Renderer2D::GetSpriteAtlas())
		atlas->RenameSources(oldPath, newPath);

	ViewerManager::OnAssetRenamed(oldPath, newPath);

	AssetRenamedEvent event(oldPath, newPath);
	Application::CallEvent(event);
}
