#pragma once

#include <filesystem>

namespace AssetRename
{
	// Points the open scene, the viewers and the Editor's panels at newPath, once oldPath has been renamed on disk,
	// in the files that reference it and in the asset cache. Paths are project-relative
	void UpdateEditor(const std::filesystem::path& oldPath, const std::filesystem::path& newPath);
}
