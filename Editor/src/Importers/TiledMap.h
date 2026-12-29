#pragma once

#include "Core/Colour.h"
#include "math/Vector2f.h"

#include <array>
#include <cstdint>
#include <filesystem>
#include <set>
#include <string>
#include <vector>

namespace tinyxml2
{
	class XMLElement;
}

// A Tiled map or tileset read into memory, without touching the scene or the project
namespace Tiled
{
	// Each message once, in the order they were first given
	struct Warnings
	{
		std::vector<std::string> messages;
		std::set<std::string> seen;

		void Add(const std::string& message)
		{
			if (seen.insert(message).second)
				messages.push_back(message);
		}

		// Only the first message given for the key
		void AddOnce(const std::string& key, const std::string& message)
		{
			if (seen.insert("\x01" + key).second)
				Add(message);
		}
	};

	// Tiled's cell flags; the first three are the same bits as a tilemap cell's flips
	static constexpr uint32_t s_FlipBits = 0xE0000000u;
	static constexpr uint32_t s_RotateHexBit = 0x10000000u;
	static constexpr uint32_t s_GidMask = 0x0FFFFFFFu;

	// An object in pixels, y down: x and y are its top left (bottom left for a tile object), points relative to them
	struct Object
	{
		enum class Kind
		{
			Rectangle,
			Ellipse,
			Point,
			Polygon,
			Polyline,
			Tile,
			Text
		};

		Kind kind = Kind::Rectangle;
		std::string name;
		Vector2f position;
		Vector2f size;
		// Degrees clockwise
		float rotation = 0.0f;
		std::vector<Vector2f> points;
		// For tile objects, with Tiled's flip bits
		uint32_t gid = 0;
		bool visible = true;
		bool fromTemplate = false;
	};

	struct Frame
	{
		uint32_t tile = 0;
		uint32_t milliseconds = 0;
	};

	struct Tile
	{
		uint32_t id = 0;
		double probability = 1.0;
		std::vector<Object> collision;
		bool oneWay = false;
		std::vector<Frame> frames;
		bool hasImage = false;
	};

	struct WangColour
	{
		std::string name;
		Colour colour;
		float probability = 1.0f;
	};

	struct WangTile
	{
		uint32_t tile = 0;
		// Colour numbers clockwise from the top, 0 for none
		std::array<uint32_t, 8> wangId{};
	};

	struct WangSet
	{
		enum class Type
		{
			Corner,
			Edge,
			Mixed
		};

		std::string name;
		Type type = Type::Corner;
		std::vector<WangColour> colours;
		std::vector<WangTile> tiles;
	};

	struct Tileset
	{
		std::string name;
		// The .tsx it came from; empty for a tileset embedded in a map
		std::filesystem::path source;
		std::filesystem::path image;
		uint32_t imageWidth = 0;
		uint32_t imageHeight = 0;
		uint32_t tileWidth = 0;
		uint32_t tileHeight = 0;
		uint32_t spacing = 0;
		uint32_t margin = 0;
		uint32_t tileCount = 0;
		uint32_t columns = 0;
		bool isometricGrid = false;
		std::vector<Tile> tiles;
		std::vector<WangSet> wangSets;
		bool hFlip = false;
		bool vFlip = false;
		bool rotate = false;
		bool preferUntransformed = false;
		// No image to cut tiles from: a collection of images, or a .tsx that couldn't be read
		bool unusable = false;
	};

	struct Layer
	{
		enum class Kind
		{
			Tiles,
			Objects,
			Image,
			Group
		};

		Kind kind = Kind::Tiles;
		std::string name;
		bool visible = true;
		float opacity = 1.0f;
		Colour tint{ 1.0f, 1.0f, 1.0f, 1.0f };
		// Pixels, y down
		Vector2f offset;

		uint32_t width = 0;
		uint32_t height = 0;
		// Row by row, with Tiled's flags; empty if the data couldn't be read
		std::vector<uint32_t> gids;

		std::vector<Object> objects;

		std::filesystem::path image;
		uint32_t imageWidth = 0;
		uint32_t imageHeight = 0;

		std::vector<Layer> children;
	};

	struct MapTileset
	{
		uint32_t firstGid = 1;
		Tileset tileset;
	};

	struct Map
	{
		enum class Orientation
		{
			Orthogonal,
			Isometric,
			Staggered,
			Hexagonal
		};

		std::filesystem::path path;
		Orientation orientation = Orientation::Orthogonal;
		uint32_t width = 0;
		uint32_t height = 0;
		uint32_t tileWidth = 0;
		uint32_t tileHeight = 0;
		uint32_t hexSideLength = 0;
		// "x" or "y", and "odd" or "even", on hexagonal and staggered maps
		std::string staggerAxis = "x";
		std::string staggerIndex = "odd";
		std::vector<MapTileset> tilesets;
		std::vector<Layer> layers;
	};

	// False with the reason if it isn't a Tiled map; problems with parts of it are warnings
	bool ReadMap(const std::filesystem::path& path, Map& map, Warnings& warnings, std::string& error);
	bool ReadTileset(const std::filesystem::path& path, Tileset& tileset, Warnings& warnings, std::string& error);

	// A <data> element's cells: CSV, <tile> elements or Base64, uncompressed, zlib or gzip; false after a warning
	bool ReadTileData(const tinyxml2::XMLElement* data, uint32_t count, const std::string& layerName, std::vector<uint32_t>& gids, Warnings& warnings);

	std::vector<uint8_t> DecodeBase64(const std::string& text);

	// "#RRGGBB" or "#AARRGGBB"
	Colour ReadColour(const char* text, Colour fallback);

	// The layer names Tiled's Automapping reads from a rules map
	bool IsRulesMap(const Map& map);
}
