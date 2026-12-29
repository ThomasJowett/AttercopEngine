#include "TiledMap.h"

#include "TinyXml2/tinyxml2.h"
#include "Utilities/StringUtils.h"

#include <miniz.h>

#include <cmath>
#include <cstddef>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

namespace Tiled
{
namespace
{
	std::string Attribute(const tinyxml2::XMLElement* element, const char* name, const char* fallback = "")
	{
		const char* value = element->Attribute(name);
		return value ? value : fallback;
	}

	float FloatAttribute(const tinyxml2::XMLElement* element, const char* name, float fallback = 0.0f)
	{
		return element->FloatAttribute(name, fallback);
	}

	uint32_t UnsignedAttribute(const tinyxml2::XMLElement* element, const char* name, uint32_t fallback = 0)
	{
		return element->UnsignedAttribute(name, fallback);
	}

	std::string Trim(const std::string& text)
	{
		const size_t start = text.find_first_not_of(" \t\r\n");
		if (start == std::string::npos)
			return {};
		const size_t end = text.find_last_not_of(" \t\r\n");
		return text.substr(start, end - start + 1);
	}

	// A custom property anywhere but a tile's OneWay
	void WarnProperties(const tinyxml2::XMLElement* element, const std::string& where, Warnings& warnings)
	{
		const tinyxml2::XMLElement* properties = element->FirstChildElement("properties");
		if (properties && properties->FirstChildElement("property"))
			warnings.AddOnce("properties", "Custom properties aren't imported; the first is on " + where);
	}

	// "x,y x,y ..."
	std::vector<Vector2f> ReadPoints(const std::string& text)
	{
		std::vector<Vector2f> points;
		for (const std::string& pair : SplitString(text, ' '))
		{
			const std::vector<std::string> xy = SplitString(pair, ',');
			if (xy.size() == 2)
				points.emplace_back((float)std::atof(xy[0].c_str()), (float)std::atof(xy[1].c_str()));
		}
		return points;
	}

	Object ReadObject(const tinyxml2::XMLElement* element, const std::string& where, Warnings& warnings)
	{
		Object object;
		object.name = Attribute(element, "name");
		object.position = Vector2f(FloatAttribute(element, "x"), FloatAttribute(element, "y"));
		object.size = Vector2f(FloatAttribute(element, "width"), FloatAttribute(element, "height"));
		object.rotation = FloatAttribute(element, "rotation");
		object.visible = element->IntAttribute("visible", 1) != 0;
		object.gid = UnsignedAttribute(element, "gid");
		object.fromTemplate = element->Attribute("template") != nullptr;

		if (object.gid != 0)
			object.kind = Object::Kind::Tile;
		else if (element->FirstChildElement("ellipse"))
			object.kind = Object::Kind::Ellipse;
		else if (element->FirstChildElement("point"))
			object.kind = Object::Kind::Point;
		else if (const tinyxml2::XMLElement* polygon = element->FirstChildElement("polygon"))
		{
			object.kind = Object::Kind::Polygon;
			object.points = ReadPoints(Attribute(polygon, "points"));
		}
		else if (const tinyxml2::XMLElement* polyline = element->FirstChildElement("polyline"))
		{
			object.kind = Object::Kind::Polyline;
			object.points = ReadPoints(Attribute(polyline, "points"));
		}
		else if (element->FirstChildElement("text"))
			object.kind = Object::Kind::Text;

		WarnProperties(element, where, warnings);
		return object;
	}

	void ReadCommonLayer(const tinyxml2::XMLElement* element, Layer& layer, Warnings& warnings)
	{
		layer.name = Attribute(element, "name");
		layer.visible = element->IntAttribute("visible", 1) != 0;
		layer.opacity = FloatAttribute(element, "opacity", 1.0f);
		layer.tint = ReadColour(element->Attribute("tintcolor"), Colour(1.0f, 1.0f, 1.0f, 1.0f));
		layer.offset = Vector2f(FloatAttribute(element, "offsetx"), FloatAttribute(element, "offsety"));
		if (FloatAttribute(element, "parallaxx", 1.0f) != 1.0f || FloatAttribute(element, "parallaxy", 1.0f) != 1.0f)
			warnings.Add("Layer \"" + layer.name + "\": parallax isn't imported");
		WarnProperties(element, "layer \"" + layer.name + "\"", warnings);
	}

	void ReadLayers(const tinyxml2::XMLElement* parent, const Map& map, std::vector<Layer>& layers, Warnings& warnings);

	bool ReadLayer(const tinyxml2::XMLElement* element, const Map& map, Layer& layer, Warnings& warnings)
	{
		const std::string type = element->Name();
		if (type != "layer" && type != "objectgroup" && type != "imagelayer" && type != "group")
			return false;
		ReadCommonLayer(element, layer, warnings);

		if (type == "layer")
		{
			layer.kind = Layer::Kind::Tiles;
			layer.width = UnsignedAttribute(element, "width", map.width);
			layer.height = UnsignedAttribute(element, "height", map.height);
			const tinyxml2::XMLElement* data = element->FirstChildElement("data");
			if (!data)
				warnings.Add("Layer \"" + layer.name + "\" has no tile data, so it's empty");
			else if (!ReadTileData(data, layer.width * layer.height, layer.name, layer.gids, warnings))
				layer.gids.clear();
			return true;
		}
		if (type == "objectgroup")
		{
			layer.kind = Layer::Kind::Objects;
			for (const tinyxml2::XMLElement* object = element->FirstChildElement("object"); object; object = object->NextSiblingElement("object"))
				layer.objects.push_back(ReadObject(object, "an object in layer \"" + layer.name + "\"", warnings));
			return true;
		}
		if (type == "imagelayer")
		{
			layer.kind = Layer::Kind::Image;
			if (const tinyxml2::XMLElement* image = element->FirstChildElement("image"))
			{
				const std::string source = Attribute(image, "source");
				if (!source.empty())
					layer.image = map.path.parent_path() / source;
				layer.imageWidth = UnsignedAttribute(image, "width");
				layer.imageHeight = UnsignedAttribute(image, "height");
			}
			if (element->IntAttribute("repeatx") || element->IntAttribute("repeaty"))
				warnings.Add("Image layer \"" + layer.name + "\": repeating isn't imported, so the image is shown once");
			return true;
		}
		layer.kind = Layer::Kind::Group;
		ReadLayers(element, map, layer.children, warnings);
		return true;
	}

	// Every kind of layer, in document order
	void ReadLayers(const tinyxml2::XMLElement* parent, const Map& map, std::vector<Layer>& layers, Warnings& warnings)
	{
		for (const tinyxml2::XMLElement* element = parent->FirstChildElement(); element; element = element->NextSiblingElement())
		{
			Layer layer;
			if (ReadLayer(element, map, layer, warnings))
				layers.push_back(std::move(layer));
		}
	}

	// <tileset> contents, from a .tsx or embedded in a map; paths are relative to directory
	void ReadTilesetElement(const tinyxml2::XMLElement* element, const std::filesystem::path& directory, Tileset& tileset, Warnings& warnings)
	{
		tileset.name = Attribute(element, "name");
		tileset.tileWidth = UnsignedAttribute(element, "tilewidth");
		tileset.tileHeight = UnsignedAttribute(element, "tileheight");
		tileset.spacing = UnsignedAttribute(element, "spacing");
		tileset.margin = UnsignedAttribute(element, "margin");
		tileset.tileCount = UnsignedAttribute(element, "tilecount");
		tileset.columns = UnsignedAttribute(element, "columns");
		const std::string where = "tileset \"" + tileset.name + "\"";

		if (const tinyxml2::XMLElement* image = element->FirstChildElement("image"))
		{
			tileset.image = directory / Attribute(image, "source");
			tileset.imageWidth = UnsignedAttribute(image, "width");
			tileset.imageHeight = UnsignedAttribute(image, "height");
		}
		if (const tinyxml2::XMLElement* grid = element->FirstChildElement("grid"))
			tileset.isometricGrid = Attribute(grid, "orientation") == "isometric";
		if (const tinyxml2::XMLElement* offset = element->FirstChildElement("tileoffset"))
			if (offset->IntAttribute("x") != 0 || offset->IntAttribute("y") != 0)
				warnings.Add("Tileset \"" + tileset.name + "\": the tile offset isn't imported");
		const std::string alignment = Attribute(element, "objectalignment", "unspecified");
		if (alignment != "unspecified" && alignment != "bottomleft")
			warnings.Add("Tileset \"" + tileset.name + "\": object alignment \"" + alignment + "\" isn't imported, so tile objects are placed by their bottom left");
		if (tileset.spacing != 0 || tileset.margin != 0)
			warnings.Add("Tileset \"" + tileset.name + "\": spacing and margin between tiles aren't supported, so its tiles will be misaligned");
		if (element->FirstChildElement("terraintypes"))
			warnings.Add("Tileset \"" + tileset.name + "\": terrains from Tiled before 1.5 aren't imported; open and save it in a newer Tiled to make them Wang sets");
		WarnProperties(element, where, warnings);

		if (const tinyxml2::XMLElement* transformations = element->FirstChildElement("transformations"))
		{
			tileset.hFlip = transformations->IntAttribute("hflip") != 0;
			tileset.vFlip = transformations->IntAttribute("vflip") != 0;
			tileset.rotate = transformations->IntAttribute("rotate") != 0;
			tileset.preferUntransformed = transformations->IntAttribute("preferuntransformed") != 0;
		}

		for (const tinyxml2::XMLElement* element_ = element->FirstChildElement("tile"); element_; element_ = element_->NextSiblingElement("tile"))
		{
			Tile tile;
			tile.id = UnsignedAttribute(element_, "id");
			tile.probability = element_->DoubleAttribute("probability", 1.0);
			tile.hasImage = element_->FirstChildElement("image") != nullptr;
			const std::string tileWhere = "tile " + std::to_string(tile.id) + " of " + where;

			if (const tinyxml2::XMLElement* group = element_->FirstChildElement("objectgroup"))
				for (const tinyxml2::XMLElement* object = group->FirstChildElement("object"); object; object = object->NextSiblingElement("object"))
					tile.collision.push_back(ReadObject(object, "a collision shape of " + tileWhere, warnings));

			if (const tinyxml2::XMLElement* animation = element_->FirstChildElement("animation"))
				for (const tinyxml2::XMLElement* frame = animation->FirstChildElement("frame"); frame; frame = frame->NextSiblingElement("frame"))
					tile.frames.push_back({ UnsignedAttribute(frame, "tileid"), UnsignedAttribute(frame, "duration") });

			if (const tinyxml2::XMLElement* properties = element_->FirstChildElement("properties"))
			{
				for (const tinyxml2::XMLElement* property = properties->FirstChildElement("property"); property; property = property->NextSiblingElement("property"))
				{
					if (Attribute(property, "name") == "OneWay")
						tile.oneWay = Attribute(property, "value") == "true";
					else
						warnings.AddOnce("properties", "Custom properties aren't imported; the first is on " + tileWhere);
				}
			}
			tileset.tiles.push_back(std::move(tile));
		}

		if (tileset.image.empty())
		{
			tileset.unusable = true;
			warnings.Add("Tileset \"" + tileset.name + "\" is a collection of images, which tilesets can't hold, so its tiles are left out; in Tiled, put its images into one image");
		}

		if (const tinyxml2::XMLElement* wangSets = element->FirstChildElement("wangsets"))
		{
			for (const tinyxml2::XMLElement* element_ = wangSets->FirstChildElement("wangset"); element_; element_ = element_->NextSiblingElement("wangset"))
			{
				WangSet set;
				set.name = Attribute(element_, "name");
				const std::string type = Attribute(element_, "type", "mixed");
				set.type = type == "corner" ? WangSet::Type::Corner : (type == "edge" ? WangSet::Type::Edge : WangSet::Type::Mixed);
				WarnProperties(element_, "Wang set \"" + set.name + "\" of " + where, warnings);

				if (element_->FirstChildElement("wangcornercolor") || element_->FirstChildElement("wangedgecolor"))
				{
					warnings.Add("Wang set \"" + set.name + "\" of " + where + " is in the format from before Tiled 1.5, so it's left out; open and save it in a newer Tiled");
					continue;
				}

				for (const tinyxml2::XMLElement* colour = element_->FirstChildElement("wangcolor"); colour; colour = colour->NextSiblingElement("wangcolor"))
				{
					WangColour wangColour{ Attribute(colour, "name"), ReadColour(colour->Attribute("color"), Colour(1.0f, 1.0f, 1.0f, 1.0f)), FloatAttribute(colour, "probability", 1.0f) };
					if (wangColour.probability != 1.0f)
						warnings.Add("Wang set \"" + set.name + "\" of " + where + ": colour probabilities aren't imported");
					set.colours.push_back(wangColour);
				}

				for (const tinyxml2::XMLElement* wangTile = element_->FirstChildElement("wangtile"); wangTile; wangTile = wangTile->NextSiblingElement("wangtile"))
				{
					WangTile tile;
					tile.tile = UnsignedAttribute(wangTile, "tileid");
					const std::vector<std::string> ids = SplitString(Attribute(wangTile, "wangid"), ',');
					if (ids.size() != 8)
						continue;
					for (size_t i = 0; i < 8; ++i)
						tile.wangId[i] = (uint32_t)std::strtoul(ids[i].c_str(), nullptr, 10);
					set.tiles.push_back(tile);
				}
				tileset.wangSets.push_back(std::move(set));
			}
		}
	}

	bool ContainsRulesLayer(const std::vector<Layer>& layers)
	{
		for (const Layer& layer : layers)
		{
			const std::string& name = layer.name;
			if (name.rfind("input_", 0) == 0 || name.rfind("inputnot_", 0) == 0 || name.rfind("output_", 0) == 0 || name.rfind("regions", 0) == 0)
				return true;
			if (ContainsRulesLayer(layer.children))
				return true;
		}
		return false;
	}

	bool Inflate(const std::vector<uint8_t>& compressed, size_t offset, size_t expected, std::vector<uint8_t>& out, bool zlib)
	{
		if (offset > compressed.size())
			return false;
		out.assign(expected, 0);
		const size_t written = tinfl_decompress_mem_to_mem(out.data(), out.size(), compressed.data() + offset, compressed.size() - offset,
			zlib ? TINFL_FLAG_PARSE_ZLIB_HEADER : 0);
		return written == expected;
	}

	// Past a gzip header to its deflate stream
	bool GzipStart(const std::vector<uint8_t>& bytes, size_t& start)
	{
		if (bytes.size() < 18 || bytes[0] != 0x1f || bytes[1] != 0x8b || bytes[2] != 8)
			return false;
		const uint8_t flags = bytes[3];
		size_t at = 10;
		if (flags & 4)
		{
			if (at + 2 > bytes.size())
				return false;
			at += 2 + (size_t)(bytes[at] | (bytes[at + 1] << 8));
		}
		for (uint8_t flag : { (uint8_t)8, (uint8_t)16 })
		{
			if (flags & flag)
			{
				while (at < bytes.size() && bytes[at] != 0)
					at++;
				at++;
			}
		}
		if (flags & 2)
			at += 2;
		start = at;
		return at < bytes.size();
	}
}

Colour ReadColour(const char* text, Colour fallback)
{
	if (!text)
		return fallback;
	std::string hex = text;
	if (!hex.empty() && hex[0] == '#')
		hex.erase(0, 1);
	if (hex.size() != 6 && hex.size() != 8)
		return fallback;
	const uint32_t value = (uint32_t)std::strtoul(hex.c_str(), nullptr, 16);
	const uint32_t alpha = hex.size() == 8 ? (value >> 24) & 0xff : 0xff;
	return Colour(((value >> 16) & 0xff) / 255.0f, ((value >> 8) & 0xff) / 255.0f, (value & 0xff) / 255.0f, alpha / 255.0f);
}

std::vector<uint8_t> DecodeBase64(const std::string& text)
{
	std::vector<uint8_t> bytes;
	uint32_t buffer = 0;
	int bits = 0;
	for (char c : text)
	{
		int value;
		if (c >= 'A' && c <= 'Z') value = c - 'A';
		else if (c >= 'a' && c <= 'z') value = c - 'a' + 26;
		else if (c >= '0' && c <= '9') value = c - '0' + 52;
		else if (c == '+') value = 62;
		else if (c == '/') value = 63;
		else continue;
		buffer = (buffer << 6) | (uint32_t)value;
		bits += 6;
		if (bits >= 8)
		{
			bits -= 8;
			bytes.push_back((uint8_t)((buffer >> bits) & 0xff));
		}
	}
	return bytes;
}

bool ReadTileData(const tinyxml2::XMLElement* data, uint32_t count, const std::string& layerName, std::vector<uint32_t>& gids, Warnings& warnings)
{
	const std::string where = "Layer \"" + layerName + "\"";
	if (data->FirstChildElement("chunk"))
	{
		warnings.Add(where + " is from an infinite map, which isn't supported, so it's empty; in Tiled, untick Infinite in the map's properties");
		return false;
	}

	const std::string encoding = Attribute(data, "encoding");
	const std::string compression = Attribute(data, "compression");
	gids.clear();

	if (encoding.empty())
	{
		for (const tinyxml2::XMLElement* tile = data->FirstChildElement("tile"); tile; tile = tile->NextSiblingElement("tile"))
			gids.push_back(UnsignedAttribute(tile, "gid"));
	}
	else if (encoding == "csv")
	{
		const char* text = data->GetText();
		for (const std::string& value : SplitString(text ? text : "", ','))
		{
			const std::string trimmed = Trim(value);
			if (!trimmed.empty())
				gids.push_back((uint32_t)std::strtoul(trimmed.c_str(), nullptr, 10));
		}
	}
	else if (encoding == "base64")
	{
		const char* text = data->GetText();
		const std::vector<uint8_t> raw = DecodeBase64(text ? text : "");
		std::vector<uint8_t> bytes;
		const size_t expected = (size_t)count * 4;
		size_t start = 0;
		if (compression.empty())
			bytes = raw;
		else if (compression == "zlib")
		{
			if (!Inflate(raw, 0, expected, bytes, true))
				bytes.clear();
		}
		else if (compression == "gzip")
		{
			if (!GzipStart(raw, start) || !Inflate(raw, start, expected, bytes, false))
				bytes.clear();
		}
		else
		{
			warnings.Add(where + " uses " + compression + " compression, which isn't supported, so it's empty; in Tiled, set the map's tile layer format to CSV");
			return false;
		}
		for (size_t i = 0; i + 3 < bytes.size(); i += 4)
			gids.push_back((uint32_t)bytes[i] | ((uint32_t)bytes[i + 1] << 8) | ((uint32_t)bytes[i + 2] << 16) | ((uint32_t)bytes[i + 3] << 24));
	}
	else
	{
		warnings.Add(where + " uses the unknown encoding \"" + encoding + "\", so it's empty");
		return false;
	}

	if (gids.size() != count)
	{
		warnings.Add(where + " has " + std::to_string(gids.size()) + " cells instead of " + std::to_string(count) + ", so it's empty");
		return false;
	}
	return true;
}

bool IsRulesMap(const Map& map)
{
	return ContainsRulesLayer(map.layers);
}

bool ReadTileset(const std::filesystem::path& path, Tileset& tileset, Warnings& warnings, std::string& error)
{
	tinyxml2::XMLDocument doc;
	if (doc.LoadFile(path.string().c_str()) != tinyxml2::XML_SUCCESS)
	{
		error = std::string("It couldn't be read as XML (") + doc.ErrorName() + " on line " + std::to_string(doc.ErrorLineNum()) + "). In Tiled, save tilesets in the XML format.";
		return false;
	}
	const tinyxml2::XMLElement* root = doc.FirstChildElement("tileset");
	if (!root)
	{
		error = "It isn't a Tiled tileset.";
		return false;
	}
	ReadTilesetElement(root, path.parent_path(), tileset, warnings);
	tileset.source = path;
	return true;
}

bool ReadMap(const std::filesystem::path& path, Map& map, Warnings& warnings, std::string& error)
{
	tinyxml2::XMLDocument doc;
	if (doc.LoadFile(path.string().c_str()) != tinyxml2::XML_SUCCESS)
	{
		error = std::string("It couldn't be read as XML (") + doc.ErrorName() + " on line " + std::to_string(doc.ErrorLineNum()) + "). In Tiled, save maps in the XML format.";
		return false;
	}
	const tinyxml2::XMLElement* root = doc.FirstChildElement("map");
	if (!root)
	{
		error = "It isn't a Tiled map.";
		return false;
	}

	map.path = path;
	const std::string orientation = Attribute(root, "orientation", "orthogonal");
	if (orientation == "isometric")
		map.orientation = Map::Orientation::Isometric;
	else if (orientation == "staggered")
		map.orientation = Map::Orientation::Staggered;
	else if (orientation == "hexagonal")
		map.orientation = Map::Orientation::Hexagonal;
	map.width = UnsignedAttribute(root, "width");
	map.height = UnsignedAttribute(root, "height");
	map.tileWidth = UnsignedAttribute(root, "tilewidth");
	map.tileHeight = UnsignedAttribute(root, "tileheight");
	map.hexSideLength = UnsignedAttribute(root, "hexsidelength");
	map.staggerAxis = Attribute(root, "staggeraxis", "x");
	map.staggerIndex = Attribute(root, "staggerindex", "odd");
	if (root->Attribute("backgroundcolor"))
		warnings.Add("The map's background colour isn't imported");
	WarnProperties(root, "the map", warnings);

	for (const tinyxml2::XMLElement* element = root->FirstChildElement("tileset"); element; element = element->NextSiblingElement("tileset"))
	{
		MapTileset entry;
		entry.firstGid = UnsignedAttribute(element, "firstgid", 1);
		if (const char* source = element->Attribute("source"))
		{
			std::string tilesetError;
			if (!ReadTileset(path.parent_path() / source, entry.tileset, warnings, tilesetError))
			{
				warnings.Add(std::string("Tileset ") + source + " couldn't be read, so its tiles are left out: " + tilesetError);
				entry.tileset.unusable = true;
			}
		}
		else
			ReadTilesetElement(element, path.parent_path(), entry.tileset, warnings);
		map.tilesets.push_back(std::move(entry));
	}

	ReadLayers(root, map, map.layers, warnings);
	return true;
}
}
