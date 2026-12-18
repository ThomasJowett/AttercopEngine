#include "Tileset.h"

#include "TinyXml2/tinyxml2.h"
#include "Logging/Instrumentor.h"
#include "Utilities/SerializationUtils.h"
#include "Core/Application.h"
#include "Logging/Logger.h"

#include <algorithm>
#include <cstdlib>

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
	m_Tiles(other.m_Tiles), m_HasCollision(other.m_HasCollision)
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
		if (!LoadXML(&doc))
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
		if (!LoadXML(&doc))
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
		if (m_Tiles[i].GetProbability() != 1.0 || m_Tiles[i].GetCollisionShape() != Tile::CollisionShape::None)
		{
			tinyxml2::XMLElement* pTile = pRoot->InsertNewChildElement("Tile");
			pTile->SetAttribute("Id", (int64_t)i);
			pTile->SetAttribute("Probability", m_Tiles[i].GetProbability());
			pTile->SetAttribute("Shape", (int)m_Tiles[i].GetCollisionShape());
			if (m_Tiles[i].IsOneWay())
				pTile->SetAttribute("OneWay", true);

			if (m_Tiles[i].GetCollisionShape() == Tile::CollisionShape::Polygon)
			{
				for (const auto& vertex : m_Tiles[i].GetVertices())
				{
					SerializationUtils::Encode(pTile->InsertNewChildElement("Vertex"), vertex);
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

bool Tileset::LoadXML(tinyxml2::XMLDocument* doc)
{
	tinyxml2::XMLElement* pRoot;

	pRoot = doc->FirstChildElement("Tileset");

	if (!pRoot)
	{
		ENGINE_ERROR("Tileset does not have a Tileset node");
		return false;
	}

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

		const int shape = pTile->IntAttribute("Shape", (int)Tile::CollisionShape::None);
		if (shape < (int)Tile::CollisionShape::None || shape > (int)Tile::CollisionShape::Polygon)
		{
			ENGINE_WARN("Tileset: tile {0} has an unknown Shape {1}, so it has no collision", tileId, shape);
			continue;
		}
		tile.SetCollisionShape((Tile::CollisionShape)shape);
		tile.SetOneWay(pTile->BoolAttribute("OneWay"));
		if (tile.GetCollisionShape() != Tile::CollisionShape::None)
			m_HasCollision = true;

		if (tile.GetCollisionShape() == Tile::CollisionShape::Polygon)
		{
			std::vector<Vector2f> vertices;
			for (const tinyxml2::XMLElement* pVertex = pTile->FirstChildElement("Vertex"); pVertex; pVertex = pVertex->NextSiblingElement("Vertex"))
			{
				Vector2f vertex;
				SerializationUtils::Decode(pVertex, vertex);
				vertices.push_back(vertex);
			}
			tile.SetVertices(vertices);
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
