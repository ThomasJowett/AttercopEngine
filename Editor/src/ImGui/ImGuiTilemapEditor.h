#pragma once
#include "Core/Layer.h"

#include "History/PropertyCommands.h"
#include "AI/Astar.h"
#include "Core/core.h"
#include "Scene/AutoTile.h"
#include "Scene/Entity.h"
#include "math/Matrix.h"
#include "math/Vector3f.h"

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <string>
#include <utility>
#include <vector>

class Colour;
class Event;
class SceneHistory;
struct TilemapComponent;
struct TransformComponent;

class TilemapEditor : public Layer
{
	enum class DrawMode
	{
		Stamp,
		Random,
		Fill,
		Rect
	};
public:
	TilemapEditor(bool* show, Ref<SceneHistory> history);
	virtual void OnImGuiRender() override;
	virtual void OnEvent(Event& event) override;
	void OnRender(const Vector3f& mousePosition);
	void SetTilemapEntity(Entity tilemapEntity);
	bool HasSelection();
	bool IsShown() const { return *m_Show; }
	bool IsHovered() const;
	// A stroke is in progress
	bool IsPainting() const { return m_Painting; }
	// A terrain is selected, so the tools paint terrain instead of tiles
	bool IsPaintingTerrain() const { return m_Terrain >= 0; }
	// Outlines the cells whose tiles don't fit their neighbours' terrain
	void DrawMismatches();

	void Show();
	void Hide();
private:
	// A selected tile placed relative to the stamp's top-left cell
	struct StampCell
	{
		int column;
		int row;
		uint32_t cell;
	};

	void FloodFillTile(uint32_t x, uint32_t y, bool erase);
	// A selected tile picked by probability, with the brush's flips; 0 with nothing selected
	uint32_t GetRandomSelectedTile();
	// The first selected tile with the brush's flips; 0 with nothing selected
	uint32_t GetFirstSelectedTile() const;
	// The selected tiles, laid out and turned by the brush's flips
	std::vector<StampCell> GetStamp() const;
	void ApplyStamp(int startX, int startY);
	// X and Y flip the brush and Z turns it, as in Tiled
	void HandleFlipKeys();
	// The quad a cell's tile image is drawn on, flipped
	Matrix4x4 GetTileTransform(int x, int y, uint32_t flips = 0);
	void DrawTile(int x, int y, uint32_t cell);
	void DrawCellOutline(Astar::GridCoord cell, const Colour& colour);

	// Each terrain of the tileset's sets, shown by its full tile or its colour
	void DrawTerrains();
	void SelectTerrain(int32_t set, int32_t terrain);
	void ClearSelectedTiles();
	// The cells the current tool paints with a terrain, from the hovered cell
	std::vector<Astar::GridCoord> GetTerrainCells() const;
	// Paints or erases terrain into cells, keeping any missing tiles to report
	void PaintTerrain(const std::vector<Astar::GridCoord>& cells, bool erase);
	// The tiles the stroke would place, and red outlines where none fits
	void DrawTerrainPreview();
private:
	bool* m_Show;
	DrawMode m_DrawMode = DrawMode::Stamp;
	// TilemapComponent's flip bits, applied to every tile painted
	uint32_t m_BrushFlips = 0;

	std::vector<std::vector<bool>> m_SelectedTiles;

	uint32_t m_Rows = 0;
	uint32_t m_Columns = 0;

	std::filesystem::file_time_type m_CurrentFileTime;

	int m_HoveredCoords[2];
	int m_RectStartCoords[2];

	Entity m_TilemapEntity;
	TilemapComponent* m_TilemapComp = nullptr;
	const TransformComponent* m_TransformComp = nullptr;

	Ref<SceneHistory> m_History;
	bool m_Painting = false;

	// The selected terrain; -1 when painting tiles
	int32_t m_TerrainSet = -1;
	int32_t m_Terrain = -1;
	// Seeds each stroke's random choices
	uint32_t m_TerrainStroke = 0;
	// The last cell a dragged stroke painted, so it isn't painted again each frame
	Astar::GridCoord m_LastTerrainCell{ -1, -1 };
	// Each pattern the last stroke had no tile for, the first cell that needed it, and how many did
	struct TerrainError
	{
		AutoTile::Pattern pattern;
		Astar::GridCoord firstCell;
		size_t cells = 0;
	};
	std::vector<TerrainError> m_TerrainErrors;

	// The tiles the mismatch outlines were found for
	std::vector<std::vector<uint32_t>> m_CheckedTiles;
	std::vector<Astar::GridCoord> m_Mismatches;
	double m_MismatchCheckTime = -1.0;

	// The preview is only worked out again when what it's for changes
	struct TerrainPreview
	{
		std::vector<Astar::GridCoord> cells;
		std::vector<std::vector<uint32_t>> tiles;
		int32_t set = -1;
		int32_t terrain = -1;
		uint32_t stroke = 0;
		std::vector<std::pair<Astar::GridCoord, uint32_t>> changes;
		std::vector<Astar::GridCoord> missing;
	};
	TerrainPreview m_Preview;
};
