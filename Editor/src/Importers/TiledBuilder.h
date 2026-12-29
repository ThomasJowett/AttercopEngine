#pragma once

#include "TiledMap.h"

#include "Core/core.h"
#include "Scene/Entity.h"

#include <filesystem>
#include <string>

class Scene;
class Tileset;

// Turns a Tiled map or tileset read by TiledMap into .tileset files and entities
namespace Tiled
{
	// Why the map can't be imported, or empty
	std::string CheckMap(const Map& map, Warnings& warnings);

	// Writes it to <destination>/<file name>.tileset, copying its image into destination if it isn't in the project,
	// and returns it as loaded from there; null if it has no image. destination is in the project
	Ref<::Tileset> WriteTileset(const Tileset& tileset, const std::filesystem::path& destination, bool isometric, Warnings& warnings);

	// The file name WriteTileset uses: the .tsx's name, or the embedded tileset's name as Tiled would export it
	std::string TilesetFileName(const Tileset& tileset);

	// A root entity named after the map, holding its layers in order
	Entity BuildMap(Scene& scene, const Map& map, const std::filesystem::path& destination, Warnings& warnings);
}
