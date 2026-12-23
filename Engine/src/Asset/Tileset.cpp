#include "Tileset.h"

#include "TinyXml2/tinyxml2.h"
#include "Logging/Instrumentor.h"
#include "Utilities/SerializationUtils.h"
#include "Core/Application.h"
#include "Logging/Logger.h"
#include "Migration/Migration.h"
#include "Reflection/SceneXml.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdlib>
#include <string>
#include <utility>
#include <vector>

namespace
{
	// An <Animation>'s frames, skipping any with a tile outside the tileset or no time
	std::vector<Tile::Frame> LoadFrames(const tinyxml2::XMLElement* pAnimation, int64_t tileId, size_t tileCount)
	{
		std::vector<Tile::Frame> frames;
		for (const tinyxml2::XMLElement* pFrame = pAnimation->FirstChildElement(); pFrame; pFrame = pFrame->NextSiblingElement())
		{
			if (std::string(pFrame->Name()) != "Frame")
			{
				ENGINE_WARN("Tileset: tile {0}'s animation has an unknown <{1}>, which is ignored", tileId, pFrame->Name());
				continue;
			}
			int64_t frameTile = -1;
			pFrame->QueryInt64Attribute("Tile", &frameTile);
			if (frameTile < 0 || (uint64_t)frameTile >= tileCount)
			{
				ENGINE_WARN("Tileset: tile {0}'s animation shows tile {1}, which isn't one of the tileset's {2} tiles, so the frame is skipped", tileId, frameTile, tileCount);
				continue;
			}
			Tile::Frame frame;
			frame.tile = (uint32_t)frameTile;
			pFrame->QueryFloatAttribute("Duration", &frame.duration);
			if (!(frame.duration > 0.0f))
			{
				ENGINE_WARN("Tileset: tile {0}'s animation has a frame of {1} seconds, so the frame is skipped", tileId, frame.duration);
				continue;
			}
			frames.push_back(frame);
		}
		return frames;
	}

	// A <TerrainSet> and its terrains
	TerrainSet LoadTerrainSet(const tinyxml2::XMLElement* pSet)
	{
		TerrainSet set;
		if (const char* name = pSet->Attribute("Name"))
			set.name = name;
		if (const char* mode = pSet->Attribute("Mode"))
		{
			bool found = false;
			for (TerrainSet::Mode candidate : { TerrainSet::Mode::Corners, TerrainSet::Mode::CornersAndSides })
			{
				if (std::string(mode) == TerrainSet::ModeToText(candidate))
				{
					set.mode = candidate;
					found = true;
				}
			}
			if (!found)
				ENGINE_WARN("Tileset: terrain set \"{0}\" has an unknown Mode \"{1}\", so it's Corners", set.name, mode);
		}
		if (const char* grid = pSet->Attribute("Grid"))
		{
			if (std::string(grid) == TerrainSet::GridToText(TerrainSet::Grid::Isometric))
				set.grid = TerrainSet::Grid::Isometric;
			else if (std::string(grid) != TerrainSet::GridToText(TerrainSet::Grid::Square))
				ENGINE_WARN("Tileset: terrain set \"{0}\" has an unknown Grid \"{1}\", so it's Square", set.name, grid);
		}
		pSet->QueryBoolAttribute("FlipHorizontally", &set.flipHorizontally);
		pSet->QueryBoolAttribute("FlipVertically", &set.flipVertically);
		pSet->QueryBoolAttribute("Rotate", &set.rotate);
		pSet->QueryBoolAttribute("PreferDrawnTiles", &set.preferDrawnTiles);

		for (const tinyxml2::XMLElement* pTerrain = pSet->FirstChildElement(); pTerrain; pTerrain = pTerrain->NextSiblingElement())
		{
			if (std::string(pTerrain->Name()) != "Terrain")
			{
				ENGINE_WARN("Tileset: terrain set \"{0}\" has an unknown <{1}>, which is ignored", set.name, pTerrain->Name());
				continue;
			}
			Terrain terrain;
			if (const char* name = pTerrain->Attribute("Name"))
				terrain.name = name;
			if (const tinyxml2::XMLElement* pColour = pTerrain->FirstChildElement("Colour"))
				SerializationUtils::Decode(pColour, terrain.colour);
			set.terrains.push_back(terrain);
		}
		return set;
	}

	// A tile's <Terrain>: its set, centre and slots by name
	TileTerrain LoadTileTerrain(const tinyxml2::XMLElement* pTerrain, int64_t tileId, const std::vector<TerrainSet>& sets)
	{
		TileTerrain terrain;
		const char* setName = pTerrain->Attribute("Set");
		for (size_t i = 0; setName && i < sets.size(); i++)
		{
			if (sets[i].name == setName)
			{
				terrain.set = (int32_t)i;
				break;
			}
		}
		if (terrain.set == TileTerrain::s_None)
		{
			ENGINE_WARN("Tileset: tile {0}'s terrain set \"{1}\" isn't one of the tileset's, so the tile has no terrain", tileId, setName ? setName : "");
			return terrain;
		}

		const TerrainSet& set = sets[(size_t)terrain.set];
		auto findTerrain = [&](const char* name)
			{
				const int32_t index = set.FindTerrain(name);
				if (index == TileTerrain::s_None)
					ENGINE_WARN("Tileset: tile {0} uses terrain \"{1}\", which isn't in set \"{2}\", so it's none", tileId, name, set.name);
				return index;
			};
		for (const tinyxml2::XMLAttribute* pAttribute = pTerrain->FirstAttribute(); pAttribute; pAttribute = pAttribute->Next())
		{
			const std::string name = pAttribute->Name();
			if (name == "Set")
				continue;
			if (name == "Centre")
			{
				terrain.centre = findTerrain(pAttribute->Value());
				continue;
			}
			bool found = false;
			for (size_t slot = 0; slot < TileTerrain::SlotCount; slot++)
			{
				if (name == TerrainSet::SlotToText(slot))
				{
					terrain.slots[slot] = findTerrain(pAttribute->Value());
					found = true;
				}
			}
			if (!found)
				ENGINE_WARN("Tileset: tile {0}'s terrain has an unknown {1}, which is ignored", tileId, name);
		}
		return terrain;
	}
}

int32_t TerrainSet::FindTerrain(const std::string& terrainName) const
{
	for (size_t i = 0; i < terrains.size(); i++)
	{
		if (terrains[i].name == terrainName)
			return (int32_t)i;
	}
	return TileTerrain::s_None;
}

const char* TerrainSet::ModeToText(Mode mode)
{
	switch (mode)
	{
	case Mode::CornersAndSides: return "CornersAndSides";
	default: return "Corners";
	}
}

int32_t TerrainSet::CornerCentre(const std::array<int32_t, TileTerrain::SlotCount>& slots)
{
	int32_t best = TileTerrain::s_None;
	int bestCount = 0;
	for (size_t corner = 1; corner < TileTerrain::SlotCount; corner += 2)
	{
		const int32_t terrain = slots[corner];
		if (terrain == TileTerrain::s_None)
			continue;
		int count = 0;
		for (size_t other = 1; other < TileTerrain::SlotCount; other += 2)
			count += slots[other] == terrain ? 1 : 0;
		if (count > bestCount || (count == bestCount && terrain > best))
		{
			best = terrain;
			bestCount = count;
		}
	}
	return best;
}

const char* TerrainSet::GridToText(Grid grid)
{
	return grid == Grid::Isometric ? "Isometric" : "Square";
}

const char* TerrainSet::SlotToText(size_t slot)
{
	static const char* s_Names[TileTerrain::SlotCount] = { "Top", "TopRight", "Right", "BottomRight", "Bottom", "BottomLeft", "Left", "TopLeft" };
	return slot < TileTerrain::SlotCount ? s_Names[slot] : "";
}

double Tile::GetAnimationLength(const std::vector<Frame>& frames)
{
	double length = 0.0;
	for (const Frame& frame : frames)
		length += (double)frame.duration;
	return length;
}

size_t Tile::GetFrameAt(const std::vector<Frame>& frames, double time)
{
	const double length = GetAnimationLength(frames);
	if (frames.empty() || !(length > 0.0))
		return 0;

	double remaining = std::fmod(time, length);
	if (remaining < 0.0)
		remaining += length;
	for (size_t i = 0; i < frames.size(); i++)
	{
		remaining -= (double)frames[i].duration;
		if (remaining < 0.0)
			return i;
	}
	return frames.size() - 1;
}

Tileset::Tileset()
{
	m_Texture = CreateRef<SubTexture2D>();
}

Tileset::Tileset(const std::filesystem::path& filepath)
{
	m_Texture = CreateRef<SubTexture2D>();
	Load(filepath);
}

Tileset::Tileset(const std::filesystem::path& filepath, const std::vector<uint8_t>& data)
{
	m_Texture = CreateRef<SubTexture2D>();
	Load(filepath, data);
}

bool Tileset::Load(const std::filesystem::path& filepath)
{
	PROFILE_FUNCTION();
	std::filesystem::path absolutePath = std::filesystem::absolute(Application::GetOpenDocumentDirectory() / filepath);

	if (!std::filesystem::exists(absolutePath))
	{
		ENGINE_ERROR("Could not load Tileset: {0}, File does not exist!", absolutePath);
		return false;
	}
	tinyxml2::XMLDocument doc;

	if (doc.LoadFile(absolutePath.string().c_str()) == tinyxml2::XML_SUCCESS)
	{
		if (!LoadXML(&doc, filepath))
		{
			ENGINE_ERROR("Could not load tileset file: {0}", absolutePath);
			return false;
		}
	}
	else
	{
		ENGINE_ERROR("Could not load tileset {0}. {1} on line {2}", absolutePath, doc.ErrorName(), doc.ErrorLineNum());
		return false;
	}
	m_Filepath = filepath;
	m_Filepath.make_preferred();
	return true;
}

bool Tileset::Load(const std::filesystem::path& filepath, const std::vector<uint8_t>& data)
{
	PROFILE_FUNCTION();
	tinyxml2::XMLDocument doc;
	if (doc.Parse((const char*)data.data(), data.size()) == tinyxml2::XML_SUCCESS)
	{
		if (!LoadXML(&doc, filepath))
		{
			ENGINE_ERROR("Could not load tileset from memory: {0}", filepath);
			return false;
		}
	}
	else
	{
		ENGINE_ERROR("Could not load tileset from memory {0}. {1} on line {2}", filepath, doc.ErrorName(), doc.ErrorLineNum());
		return false;
	}
	m_Filepath = filepath;
	m_Filepath.make_preferred();
	return true;
}

bool Tileset::Save() const
{
	return SaveAs(m_Filepath);
}

bool Tileset::SaveAs(const std::filesystem::path& filepath) const
{
	PROFILE_FUNCTION();

	if (m_NewerFormat)
	{
		ENGINE_ERROR("{0} was saved by a newer version of Attercop, so it isn't saved over", filepath);
		return false;
	}

	tinyxml2::XMLDocument doc;
	SaveXML(doc);

	std::filesystem::path absolutePath = std::filesystem::absolute(Application::GetOpenDocumentDirectory() / filepath);

	tinyxml2::XMLError error = doc.SaveFile(absolutePath.string().c_str());
	return error == tinyxml2::XML_SUCCESS;
}

std::string Tileset::SaveToText() const
{
	tinyxml2::XMLDocument doc;
	SaveXML(doc);
	return SerializationUtils::ToText(doc);
}

void Tileset::SaveXML(tinyxml2::XMLDocument& doc) const
{
	tinyxml2::XMLElement* pRoot = doc.NewElement("Tileset");
	pRoot->SetAttribute("FormatVersion", Migration::CurrentVersion(Migration::FileType::Tileset));

	if (m_Texture)
	{
		pRoot->SetAttribute("TileWidth", m_Texture->GetSpriteWidth());
		pRoot->SetAttribute("TileHeight", m_Texture->GetSpriteHeight());
	}

	doc.InsertFirstChild(pRoot);

	if (m_Texture && m_Texture->GetTexture())
	{
		SerializationUtils::Encode(pRoot->InsertNewChildElement("Texture"), m_Texture->GetTexture(), m_FilterMethod, m_WrapMethod);
	}

	for (const TerrainSet& set : m_TerrainSets)
	{
		tinyxml2::XMLElement* pSet = pRoot->InsertNewChildElement("TerrainSet");
		pSet->SetAttribute("Name", set.name.c_str());
		pSet->SetAttribute("Mode", TerrainSet::ModeToText(set.mode));
		pSet->SetAttribute("Grid", TerrainSet::GridToText(set.grid));
		pSet->SetAttribute("FlipHorizontally", set.flipHorizontally);
		pSet->SetAttribute("FlipVertically", set.flipVertically);
		pSet->SetAttribute("Rotate", set.rotate);
		pSet->SetAttribute("PreferDrawnTiles", set.preferDrawnTiles);
		for (const Terrain& terrain : set.terrains)
		{
			tinyxml2::XMLElement* pTerrain = pSet->InsertNewChildElement("Terrain");
			pTerrain->SetAttribute("Name", terrain.name.c_str());
			// Shortest text that reads back the same, as scenes write colours
			tinyxml2::XMLElement* pColour = pTerrain->InsertNewChildElement("Colour");
			pColour->SetAttribute("R", Reflection::SceneXml::FloatToText(terrain.colour.r).c_str());
			pColour->SetAttribute("G", Reflection::SceneXml::FloatToText(terrain.colour.g).c_str());
			pColour->SetAttribute("B", Reflection::SceneXml::FloatToText(terrain.colour.b).c_str());
			pColour->SetAttribute("A", Reflection::SceneXml::FloatToText(terrain.colour.a).c_str());
		}
	}

	for (size_t i = 0; i < m_Tiles.size(); i++)
	{
		if (m_Tiles[i].GetProbability() != 1.0 || m_Tiles[i].GetCollisionShape() != Tile::CollisionShape::None || m_Tiles[i].IsAnimated()
			|| m_Tiles[i].GetTerrain().set != TileTerrain::s_None || m_Tiles[i].GetSortOffset() != 0)
		{
			tinyxml2::XMLElement* pTile = pRoot->InsertNewChildElement("Tile");
			pTile->SetAttribute("Id", (int64_t)i);
			pTile->SetAttribute("Probability", m_Tiles[i].GetProbability());
			if (m_Tiles[i].GetSortOffset() != 0)
				pTile->SetAttribute("SortOffset", m_Tiles[i].GetSortOffset());

			if (m_Tiles[i].GetCollisionShape() == Tile::CollisionShape::Rect)
			{
				tinyxml2::XMLElement* pRect = pTile->InsertNewChildElement("Rect");
				if (m_Tiles[i].IsOneWay())
					pRect->SetAttribute("OneWay", true);
			}
			else if (m_Tiles[i].GetCollisionShape() == Tile::CollisionShape::Polygon)
			{
				tinyxml2::XMLElement* pPolygon = pTile->InsertNewChildElement("Polygon");
				for (const auto& vertex : m_Tiles[i].GetVertices())
				{
					SerializationUtils::Encode(pPolygon->InsertNewChildElement("Vertex"), vertex);
				}
			}

			if (m_Tiles[i].IsAnimated())
			{
				tinyxml2::XMLElement* pAnimation = pTile->InsertNewChildElement("Animation");
				for (const Tile::Frame& frame : m_Tiles[i].GetFrames())
				{
					tinyxml2::XMLElement* pFrame = pAnimation->InsertNewChildElement("Frame");
					pFrame->SetAttribute("Tile", frame.tile);
					pFrame->SetAttribute("Duration", Reflection::SceneXml::FloatToText(frame.duration).c_str());
				}
			}

			const TileTerrain& terrain = m_Tiles[i].GetTerrain();
			if (terrain.set >= 0 && (size_t)terrain.set < m_TerrainSets.size())
			{
				const TerrainSet& set = m_TerrainSets[(size_t)terrain.set];
				auto terrainName = [&set](int32_t index) { return set.terrains[(size_t)index].name.c_str(); };
				tinyxml2::XMLElement* pTerrain = pTile->InsertNewChildElement("Terrain");
				pTerrain->SetAttribute("Set", set.name.c_str());
				// Corners tiles take their centre from their corners
				if (set.mode != TerrainSet::Mode::Corners && terrain.centre >= 0 && (size_t)terrain.centre < set.terrains.size())
					pTerrain->SetAttribute("Centre", terrainName(terrain.centre));
				for (size_t slot = 0; slot < TileTerrain::SlotCount; slot++)
				{
					if (terrain.slots[slot] >= 0 && (size_t)terrain.slots[slot] < set.terrains.size())
						pTerrain->SetAttribute(TerrainSet::SlotToText(slot), terrainName(terrain.slots[slot]));
				}
			}
		}
	}
}

void Tileset::SetCurrentTile(uint32_t tile)
{
	if (m_Texture)
	{
		m_Texture->SetCurrentCell(tile);
	}
}

void Tileset::SetCurrentTile(uint32_t x, uint32_t y)
{
	if (m_Texture)
	{
		m_Texture->SetCurrentCell(CoordsToIndex(x, y));
	}
}

void Tileset::SetTileProbability(size_t tile, double probability)
{
	if (m_Tiles.size() > tile)
		m_Tiles[tile].SetProbability(probability);
}

void Tileset::SetTileSortOffset(size_t tile, int32_t sortOffset)
{
	if (m_Tiles.size() > tile)
		m_Tiles[tile].SetSortOffset(sortOffset);
}

void Tileset::SetTileFrames(size_t tile, const std::vector<Tile::Frame>& frames)
{
	if (m_Tiles.size() > tile)
	{
		m_Tiles[tile].SetFrames(frames);
		TidyTerrains();
	}
}

void Tileset::SetSubTexture(Ref<SubTexture2D> subTexture)
{
	m_Texture = subTexture;
	if (m_Texture && m_Tiles.size() != m_Texture->GetNumberOfCells())
	{
		m_Tiles.resize(m_Texture->GetNumberOfCells());
	}
}

int32_t Tileset::FindTerrainSet(const std::string& name) const
{
	for (size_t i = 0; i < m_TerrainSets.size(); i++)
	{
		if (m_TerrainSets[i].name == name)
			return (int32_t)i;
	}
	return TileTerrain::s_None;
}

void Tileset::RemoveTerrainSet(size_t set)
{
	if (set >= m_TerrainSets.size())
		return;
	m_TerrainSets.erase(m_TerrainSets.begin() + (std::ptrdiff_t)set);
	for (Tile& tile : m_Tiles)
	{
		TileTerrain terrain = tile.GetTerrain();
		if (terrain.set == (int32_t)set)
			terrain = TileTerrain();
		else if (terrain.set > (int32_t)set)
			terrain.set--;
		tile.SetTerrain(terrain);
	}
}

void Tileset::RemoveTerrain(size_t set, size_t terrainIndex)
{
	if (set >= m_TerrainSets.size() || terrainIndex >= m_TerrainSets[set].terrains.size())
		return;
	std::vector<Terrain>& terrains = m_TerrainSets[set].terrains;
	terrains.erase(terrains.begin() + (std::ptrdiff_t)terrainIndex);

	// Removed becomes none, later ones move down
	auto renumber = [terrainIndex](int32_t& value)
		{
			if (value == (int32_t)terrainIndex)
				value = TileTerrain::s_None;
			else if (value > (int32_t)terrainIndex)
				value--;
		};
	for (Tile& tile : m_Tiles)
	{
		TileTerrain terrain = tile.GetTerrain();
		if (terrain.set != (int32_t)set)
			continue;
		renumber(terrain.centre);
		for (int32_t& slot : terrain.slots)
			renumber(slot);
		tile.SetTerrain(terrain);
	}
	TidyTerrains();
}

void Tileset::SwapTerrains(size_t set, size_t first, size_t second)
{
	if (set >= m_TerrainSets.size() || first >= m_TerrainSets[set].terrains.size() || second >= m_TerrainSets[set].terrains.size())
		return;
	std::swap(m_TerrainSets[set].terrains[first], m_TerrainSets[set].terrains[second]);
	auto swapped = [first, second](int32_t& value)
		{
			if (value == (int32_t)first)
				value = (int32_t)second;
			else if (value == (int32_t)second)
				value = (int32_t)first;
		};
	for (Tile& tile : m_Tiles)
	{
		TileTerrain terrain = tile.GetTerrain();
		if (terrain.set != (int32_t)set)
			continue;
		swapped(terrain.centre);
		for (int32_t& slot : terrain.slots)
			swapped(slot);
		tile.SetTerrain(terrain);
	}
	TidyTerrains();
}

bool Tileset::IsAnimationFrame(size_t tile) const
{
	for (size_t i = 0; i < m_Tiles.size(); i++)
	{
		if (i == tile)
			continue;
		for (const Tile::Frame& frame : m_Tiles[i].GetFrames())
		{
			if (frame.tile == tile)
				return true;
		}
	}
	return false;
}

void Tileset::TidyTerrains()
{
	std::vector<bool> frames(m_Tiles.size(), false);
	for (size_t i = 0; i < m_Tiles.size(); i++)
	{
		for (const Tile::Frame& frame : m_Tiles[i].GetFrames())
		{
			if (frame.tile != i && frame.tile < frames.size())
				frames[frame.tile] = true;
		}
	}
	for (size_t i = 0; i < m_Tiles.size(); i++)
		TidyTerrain(i, frames[i]);
}

void Tileset::TidyTerrain(size_t tile, bool isFrame)
{
	TileTerrain terrain = m_Tiles[tile].GetTerrain();
	if (terrain.set == TileTerrain::s_None)
		return;
	if (isFrame)
		terrain = TileTerrain();
	else if ((size_t)terrain.set < m_TerrainSets.size() && m_TerrainSets[(size_t)terrain.set].mode == TerrainSet::Mode::Corners)
		terrain.centre = TerrainSet::CornerCentre(terrain.slots);
	m_Tiles[tile].SetTerrain(terrain);
}

void Tileset::SetTileTerrain(size_t tile, const TileTerrain& terrain)
{
	if (m_Tiles.size() > tile)
	{
		m_Tiles[tile].SetTerrain(terrain);
		TidyTerrain(tile, IsAnimationFrame(tile));
	}
}

uint32_t Tileset::CoordsToIndex(uint32_t x, uint32_t y) const
{
	if (m_Texture)
		return std::clamp((y * m_Texture->GetCellsWide()) + x, 0U, m_Texture->GetNumberOfCells() - 1);
	return 0;
}

bool Tileset::LoadXML(tinyxml2::XMLDocument* doc, const std::filesystem::path& filepath)
{
	if (!doc->FirstChildElement("Tileset"))
	{
		ENGINE_ERROR("Tileset does not have a Tileset node");
		return false;
	}

	Migration::Report report;
	m_NewerFormat = Migration::Upgrade(Migration::FileType::Tileset, *doc, filepath, report) == Migration::Result::TooNew;
	for (const std::string& warning : report.warnings)
		ENGINE_WARN("{0}: {1}", filepath, warning);

	tinyxml2::XMLElement* pRoot = doc->FirstChildElement("Tileset");
	if (!pRoot)
		return false;

	m_Tiles.clear();
	m_TerrainSets.clear();
	m_HasCollision = false;
	Ref<Texture2D> texture;

	SerializationUtils::Decode(pRoot->FirstChildElement("Texture"), texture, m_FilterMethod, m_WrapMethod);

	if (texture)
	{
		uint32_t tileWidth, tileHeight;
		pRoot->QueryUnsignedAttribute("TileWidth", &tileWidth);
		pRoot->QueryUnsignedAttribute("TileHeight", &tileHeight);

		m_Texture = CreateRef<SubTexture2D>(texture, tileWidth, tileHeight);
		m_Tiles.resize(m_Texture->GetNumberOfCells());
	}
	else
		m_Texture = CreateRef<SubTexture2D>();

	// Before the tiles, which name them
	for (const tinyxml2::XMLElement* pSet = pRoot->FirstChildElement("TerrainSet"); pSet; pSet = pSet->NextSiblingElement("TerrainSet"))
		m_TerrainSets.push_back(LoadTerrainSet(pSet));

	for (const tinyxml2::XMLElement* pTile = pRoot->FirstChildElement("Tile"); pTile; pTile = pTile->NextSiblingElement("Tile"))
	{
		int64_t tileId = -1;
		if (pTile->QueryInt64Attribute("Id", &tileId) != tinyxml2::XML_SUCCESS)
		{
			ENGINE_WARN("Tileset: a Tile has no Id, so it's skipped");
			continue;
		}
		if (tileId < 0 || (uint64_t)tileId >= m_Tiles.size())
		{
			ENGINE_WARN("Tileset: tile {0} isn't one of the tileset's {1} tiles, so it's skipped", tileId, m_Tiles.size());
			continue;
		}

		Tile& tile = m_Tiles[(size_t)tileId];
		const char* probability = pTile->Attribute("Probability");
		if (probability != nullptr)
			tile.SetProbability(atof(probability));
		tile.SetSortOffset(pTile->IntAttribute("SortOffset", 0));

		// One collision shape: the first of <Rect/> or <Polygon>
		bool hasShape = false;
		for (const tinyxml2::XMLElement* pShape = pTile->FirstChildElement(); pShape; pShape = pShape->NextSiblingElement())
		{
			const std::string name = pShape->Name();
			if (name == "Animation")
			{
				tile.SetFrames(LoadFrames(pShape, tileId, m_Tiles.size()));
				continue;
			}
			if (name == "Terrain")
			{
				tile.SetTerrain(LoadTileTerrain(pShape, tileId, m_TerrainSets));
				continue;
			}
			if (hasShape && (name == "Rect" || name == "Polygon"))
				continue;
			if (name == "Rect")
			{
				tile.SetCollisionShape(Tile::CollisionShape::Rect);
				tile.SetOneWay(pShape->BoolAttribute("OneWay"));
			}
			else if (name == "Polygon")
			{
				std::vector<Vector2f> vertices;
				for (const tinyxml2::XMLElement* pVertex = pShape->FirstChildElement("Vertex"); pVertex; pVertex = pVertex->NextSiblingElement("Vertex"))
				{
					Vector2f vertex;
					SerializationUtils::Decode(pVertex, vertex);
					vertices.push_back(vertex);
				}
				tile.SetCollisionShape(Tile::CollisionShape::Polygon);
				tile.SetVertices(vertices);
			}
			else
			{
				ENGINE_WARN("Tileset: tile {0} has an unknown <{1}>, which is ignored", tileId, name);
				continue;
			}
			m_HasCollision = true;
			hasShape = true;
		}
	}
	TidyTerrains();
	return true;
}

void Tileset::MakeMissing(const std::filesystem::path& filepath)
{
	Asset::MakeMissing(filepath);
	Ref<Texture2D> texture = Texture2D::GetMissingTexture();
	m_Texture = CreateRef<SubTexture2D>(texture, texture->GetWidth(), texture->GetHeight());	ResizeTiles();
}
