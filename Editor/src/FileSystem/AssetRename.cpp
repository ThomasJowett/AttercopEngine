#include "AssetRename.h"

#include "Core/Application.h"
#include "Events/ApplicationEvent.h"
#include "Scene/SceneManager.h"
#include "Utilities/AssetReferenceUtils.h"
#include "Viewers/ViewerManager.h"

void AssetRename::UpdateEditor(const std::filesystem::path& oldPath, const std::filesystem::path& newPath)
{
	if (Scene* scene = SceneManager::CurrentScene())
		AssetReferenceUtils::UpdateScenePaths(*scene, oldPath, newPath);

	ViewerManager::OnAssetRenamed(oldPath, newPath);

	AssetRenamedEvent event(oldPath, newPath);
	Application::CallEvent(event);
}
