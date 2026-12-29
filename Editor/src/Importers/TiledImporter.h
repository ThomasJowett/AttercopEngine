#pragma once

#include <filesystem>
#include <string>
#include <vector>

class Entity;
class Scene;

class TiledImporter
{
public:
	// Both return why the import failed, or an empty string if it worked
	// Adds the roots it creates in the open scene to createdRoots, if given
	// Into the open scene; unsupported parts are listed as warnings in the Console
	static std::string ImportTilemap(const std::filesystem::path& filepath, const std::filesystem::path& destination,
		std::vector<Entity>* createdRoots = nullptr);
	static std::string ImportTilemap(Scene& scene, const std::filesystem::path& filepath, const std::filesystem::path& destination,
		std::vector<Entity>* createdRoots = nullptr);
	static std::string ImportTileset(const std::filesystem::path& filepath, const std::filesystem::path& destination);
};
