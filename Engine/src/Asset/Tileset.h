#pragma once

#include "Renderer/SubTexture2D.h"
#include "Asset/Asset.h"
#include "Asset/Texture.h"
#include "Core/core.h"
#include "math/Vector2f.h"

#include <cstdint>
#include <set>
#include <filesystem>
#include <cstddef>
#include <string>
#include <vector>

namespace tinyxml2
{
class XMLDocument;
}

class Tile
{
public:
	enum class CollisionShape
	{
		None,
		Rect,
		Polygon
	};
	void SetProbability(double probability) { m_Probability = probability; }
	double GetProbability() const { return m_Probability; }

	CollisionShape GetCollisionShape() const { return m_CollisionShape; }
	void SetCollisionShape(CollisionShape shape) { m_CollisionShape = shape; }

	const std::vector<Vector2f>& GetVertices() const { return m_Vertices; }
	void SetVertices(const std::vector<Vector2f>& vertices) { m_Vertices = vertices; }

	// A Rect tile that bodies can pass up through and land on
	bool IsOneWay() const { return m_OneWay; }
	void SetOneWay(bool oneWay) { m_OneWay = oneWay; }

	// One frame of a tile's animation: another tile of the tileset, shown for a time
	struct Frame
	{
		uint32_t tile = 0;
		float duration = 0.1f;

		bool operator==(const Frame& other) const { return tile == other.tile && duration == other.duration; }
	};

	const std::vector<Frame>& GetFrames() const { return m_Frames; }
	void SetFrames(const std::vector<Frame>& frames) { m_Frames = frames; }
	bool IsAnimated() const { return !m_Frames.empty(); }
	// All the frames' durations, in seconds
	double GetAnimationLength() const { return GetAnimationLength(m_Frames); }
	// The frame shown at a time in seconds, looping; 0 if it isn't animated
	size_t GetFrameAt(double time) const { return GetFrameAt(m_Frames, time); }
	static double GetAnimationLength(const std::vector<Frame>& frames);
	static size_t GetFrameAt(const std::vector<Frame>& frames, double time);
private:
	double m_Probability = 1.0;
	CollisionShape m_CollisionShape = CollisionShape::None;
	bool m_OneWay = false;
	std::vector<Vector2f> m_Vertices;
	std::vector<Frame> m_Frames;
};

class Tileset : public Asset
{
public:
	enum class Bitmask
	{
		TwoByTwo,
		ThreeByThree
	};

	Tileset();

	Tileset(const std::filesystem::path& filepath);
	Tileset(const std::filesystem::path& filepath, const std::vector<uint8_t>& data);
	// A copy's bitmasks point into its own tiles
	Tileset(const Tileset& other);
	Tileset& operator=(const Tileset& other);
	virtual bool Load(const std::filesystem::path& filepath) override;
	virtual bool Load(const std::filesystem::path& filepath, const std::vector<uint8_t>& data) override;
	bool Save() const;
	bool SaveAs(const std::filesystem::path& filepath) const;
	// The file's contents as SaveAs writes them
	std::string SaveToText() const;

	void SetCurrentTile(uint32_t tile);
	void SetCurrentTile(uint32_t x, uint32_t y);

	Ref<SubTexture2D> GetSubTexture() const { return m_Texture; }

	// The missing-texture checker as a single cell
	void MakeMissing(const std::filesystem::path& filepath) override;
	void SetSubTexture(Ref<SubTexture2D> subTexture);

	Texture::FilterMethod& GetFilterMethod() { return m_FilterMethod; }
	Texture::WrapMethod& GetWrapMethod() { return m_WrapMethod; }

	void ResizeTiles() { m_Tiles.resize(m_Texture->GetNumberOfCells()); };

	void SetTileProbability(size_t tile, double probability);
	void SetTileFrames(size_t tile, const std::vector<Tile::Frame>& frames);
	const Tile& GetTile(uint32_t index) { ASSERT(index < m_Tiles.size(), "Index out of range!"); return m_Tiles[index]; }
	const Tile& GetTile(uint32_t x, uint32_t y) const { return m_Tiles[CoordsToIndex(x, y)]; }
	Tile& GetTile(uint32_t x, uint32_t y) { return m_Tiles[CoordsToIndex(x, y)]; }

	const std::set<Tile*>* GetTilesForBitmask(uint32_t bitmask) const;
	int GetBitmaskForTile(const Tile* tile) const;
	void AddBitmask(Bitmask type);
	void SetTileBitmask(Tile* tile, uint16_t bitmask);

	void SetHasCollision(bool hasCollision) { m_HasCollision = hasCollision; };
	bool HasCollision() const { return m_HasCollision; }

	size_t GetNumberOfTiles() { return m_Tiles.size(); }

	// Saved by a newer Attercop, so it isn't saved over
	bool IsNewerFormat() const { return m_NewerFormat; }

private:
	uint32_t CoordsToIndex(uint32_t x, uint32_t y) const;
	void CopyBitmasks(const Tileset& other);
	bool LoadXML(tinyxml2::XMLDocument* doc, const std::filesystem::path& filepath);
	void SaveXML(tinyxml2::XMLDocument& doc) const;
	Ref<SubTexture2D> m_Texture;
	Texture::FilterMethod m_FilterMethod = Texture::FilterMethod::Nearest;
	Texture::WrapMethod m_WrapMethod = Texture::WrapMethod::Repeat;

	std::vector<Tile> m_Tiles;
	std::vector<std::set<Tile*>> m_BitmaskMap;

	bool m_HasCollision = false;
	bool m_NewerFormat = false;
};
