#pragma once
#include <filesystem>
#include <map>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace FileUtils
{
	std::filesystem::path RelativePath(const std::filesystem::path& path, const std::filesystem::path& relative_to);

	// True for absolute paths from any platform, including "C:/..." on Linux and macOS
	bool IsAbsolutePath(const std::filesystem::path& path);

	// Makes an absolute path relative to the project if it is in the project, or if its tail
	// (e.g. "Scripts/Player.lua" from "F:/OldMachine/Project/Scripts/Player.lua") exists in the project
	std::filesystem::path ToProjectRelative(const std::filesystem::path& path, const std::filesystem::path& projectDirectory);

	// Normalises separators to '/' for path matching
	std::string NormalisePath(const std::filesystem::path& path);

	// The part of reference after path: empty for the path itself, "/rest" for something inside it, nullopt otherwise
	std::optional<std::string> MatchReference(const std::string& reference, const std::string& path);

	// Where path is after oldPath is renamed to newPath, both project-relative, or nullopt if it isn't
	// oldPath or inside it. An absolute path stays absolute, under projectDirectory
	std::optional<std::filesystem::path> RenamedPath(const std::filesystem::path& path, const std::filesystem::path& oldPath,
		const std::filesystem::path& newPath, const std::filesystem::path& projectDirectory);

	// Moves each key that RenamedPath renames, keeping its value; returns the moved keys' new paths
	template<typename T>
	std::vector<std::filesystem::path> RenameKeys(std::map<std::filesystem::path, T>& map, const std::filesystem::path& oldPath,
		const std::filesystem::path& newPath, const std::filesystem::path& projectDirectory)
	{
		std::vector<std::pair<std::filesystem::path, std::filesystem::path>> moves;
		for (const auto& entry : map)
		{
			if (std::optional<std::filesystem::path> renamed = RenamedPath(entry.first, oldPath, newPath, projectDirectory))
				moves.emplace_back(entry.first, *renamed);
		}

		std::vector<std::filesystem::path> moved;
		for (const auto& [from, to] : moves)
		{
			auto node = map.extract(from);
			node.key() = to;
			auto result = map.insert(std::move(node));
			if (result.inserted)
			{
				moved.push_back(to);
			}
			else
			{
				// Something is already at the new path: leave this one where it was
				result.node.key() = from;
				map.insert(std::move(result.node));
			}
		}
		return moved;
	}
}
