#pragma once
#include "Core/Layer.h"

#include "History/PropertyCommands.h"
#include "Core/core.h"
#include "Scene/Entity.h"
#include "math/Matrix.h"
#include "math/Vector3f.h"

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <vector>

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
};
