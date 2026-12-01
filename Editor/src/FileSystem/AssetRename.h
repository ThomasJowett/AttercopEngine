#pragma once

#include <filesystem>
#include <string>
#include <utility>
#include <vector>

namespace AssetRename
{
	// An old and a new path, absolute or relative to the project
	using Move = std::pair<std::filesystem::path, std::filesystem::path>;

	// False while the scene is playing or simulating, when the play-mode snapshot holds paths that wouldn't follow
	bool CanRename();

	// Renames or moves files and folders in the open project, and every reference to them on disk and in memory, with
	// one walk of the project for the whole batch, then lists the scripts that mention the old paths. Returns false,
	// with nothing changed and the reason in error, if the scene is playing, a target exists or any rename failed
	bool RenameAssets(const std::vector<Move>& moves, std::string* error = nullptr);

	// Points the open scene, the sprite atlas, the viewers and the Editor's panels at newPath, once oldPath has been
	// renamed on disk, in the files that reference it and in the asset cache. Paths are project-relative
	void UpdateEditor(const std::filesystem::path& oldPath, const std::filesystem::path& newPath);
}
