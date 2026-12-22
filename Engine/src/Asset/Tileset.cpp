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
#include <cstdlib>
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

Tileset::Tileset(const Tileset& other)
	: Asset(other), m_Texture(other.m_Texture), m_FilterMethod(other.m_FilterMethod), m_WrapMethod(other.m_WrapMethod),
	m_Tiles(other.m_Tiles), m_HasCollision(other.m_HasCollision), m_NewerFormat(other.m_NewerFormat)
{
	CopyBitmasks(other);
}

Tileset& Tileset::operator=(const Tileset& other)
{
	if (this == &other)
		return *this;
	Asset::operator=(other);
	m_Texture = other.m_Texture;
	m_FilterMethod = other.m_FilterMethod;
	m_WrapMethod = other.m_WrapMethod;
	m_Tiles = other.m_Tiles;
	m_HasCollision = other.m_HasCollision;
	m_NewerFormat = other.m_NewerFormat;
	CopyBitmasks(other);
	return *this;
}

void Tileset::CopyBitmasks(const Tileset& other)
{
	m_BitmaskMap.assign(other.m_BitmaskMap.size(), {});
	for (size_t i = 0; i < other.m_BitmaskMap.size(); ++i)
	{
		for (const Tile* tile : other.m_BitmaskMap[i])
			m_BitmaskMap[i].insert(&m_Tiles[(size_t)(tile - other.m_Tiles.data())]);
	}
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

	for (size_t i = 0; i < m_Tiles.size(); i++)
	{
		if (m_Tiles[i].GetProbability() != 1.0 || m_Tiles[i].GetCollisionShape() != Tile::CollisionShape::None || m_Tiles[i].IsAnimated())
		{
			tinyxml2::XMLElement* pTile = pRoot->InsertNewChildElement("Tile");
			pTile->SetAttribute("Id", (int64_t)i);
			pTile->SetAttribute("Probability", m_Tiles[i].GetProbability());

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

void Tileset::SetTileFrames(size_t tile, const std::vector<Tile::Frame>& frames)
{
	if (m_Tiles.size() > tile)
		m_Tiles[tile].SetFrames(frames);
}

void Tileset::SetSubTexture(Ref<SubTexture2D> subTexture)
{
	m_Texture = subTexture;
	if (m_Texture && m_Tiles.size() != m_Texture->GetNumberOfCells())
	{
		m_Tiles.resize(m_Texture->GetNumberOfCells());
	}
}

const std::set<Tile*>* Tileset::GetTilesForBitmask(uint32_t bitmask) const
{
	if (bitmask > m_BitmaskMap.size() - 1 || m_BitmaskMap.empty())
		return nullptr;
	return &m_BitmaskMap.at(bitmask);
}

int Tileset::GetBitmaskForTile(const Tile* tile) const
{
	for (size_t i = 0; i < m_BitmaskMap.size(); ++i)
	{
		for (auto& tileBitmask : m_BitmaskMap[i])
		{
			if (tileBitmask == tile)
				return (int)i;
		}
	}
	return 0;
}

void Tileset::AddBitmask(Bitmask type)
{
	if (type == Bitmask::TwoByTwo && m_BitmaskMap.size() != 16)
	{
		m_BitmaskMap.clear();
		m_BitmaskMap.resize(16);
	}
	else if (type == Bitmask::ThreeByThree && m_BitmaskMap.size() != 48)
	{
		m_BitmaskMap.clear();
		m_BitmaskMap.resize(48);
	}
}

void Tileset::SetTileBitmask(Tile* tile, uint16_t bitmask)
{
	for (auto& tiles : m_BitmaskMap)
	{
		for (auto i = tiles.begin(); i != tiles.end();)
		{
			if (*i == tile)
			{
				i = tiles.erase(i);
			}
			else
				++i;
		}
	}
	m_BitmaskMap.at(bitmask).insert(tile);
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

	// Bitmasks point into the tiles, which are made again
	m_Tiles.clear();
	m_BitmaskMap.clear();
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
	return true;
}

void Tileset::MakeMissing(const std::filesystem::path& filepath)
{
	Asset::MakeMissing(filepath);
	Ref<Texture2D> texture = Texture2D::GetMissingTexture();
	m_Texture = CreateRef<SubTexture2D>(texture, texture->GetWidth(), texture->GetHeight());	ResizeTiles();
}
