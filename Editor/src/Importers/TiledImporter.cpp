#include "TiledImporter.h"

#include "TiledBuilder.h"
#include "TiledMap.h"

#include "Logging/Logger.h"
#include "Scene/Entity.h"
#include "Scene/Scene.h"
#include "Scene/SceneManager.h"

namespace
{
	void LogWarnings(const std::filesystem::path& filepath, const Tiled::Warnings& warnings)
	{
		for (const std::string& message : warnings.messages)
			CLIENT_WARN("{0}: {1}", filepath.filename().string(), message);
	}
}

std::string TiledImporter::ImportTileset(const std::filesystem::path& filepath, const std::filesystem::path& destination)
{
	Tiled::Warnings warnings;
	Tiled::Tileset tileset;
	std::string error;
	if (!Tiled::ReadTileset(filepath, tileset, warnings, error))
		return error;

	const bool written = Tiled::WriteTileset(tileset, destination, false, warnings) != nullptr;
	LogWarnings(filepath, warnings);
	return written ? std::string() : "The tileset couldn't be written; see the warnings in the Console.";
}

std::string TiledImporter::ImportTilemap(const std::filesystem::path& filepath, const std::filesystem::path& destination,
	std::vector<Entity>* createdRoots)
{
	Scene* scene = SceneManager::CurrentScene();
	if (!scene)
		return "There's no open scene to import the map into.";
	return ImportTilemap(*scene, filepath, destination, createdRoots);
}

std::string TiledImporter::ImportTilemap(Scene& scene, const std::filesystem::path& filepath, const std::filesystem::path& destination,
	std::vector<Entity>* createdRoots)
{
	Tiled::Warnings warnings;
	Tiled::Map map;
	std::string error;
	if (!Tiled::ReadMap(filepath, map, warnings, error))
		return error;

	error = Tiled::CheckMap(map, warnings);
	if (!error.empty())
		return error;

	Entity root = Tiled::BuildMap(scene, map, destination, warnings);
	if (createdRoots && root)
		createdRoots->push_back(root);
	LogWarnings(filepath, warnings);
	return {};
}
