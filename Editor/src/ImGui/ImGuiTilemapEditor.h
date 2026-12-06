#pragma once
#include "Scene/Components/TilemapComponent.h"
#include "Scene/Components/TransformComponent.h"
#include "Core/Layer.h"

#include "History/PropertyCommands.h"
#include "History/SceneHistory.h"
#include "Core/core.h"
#include "Events/Event.h"
#include "Scene/Entity.h"
#include "math/Matrix.h"
#include "math/Vector3f.h"

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <vector>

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
	void FloodFillTile(uint32_t x, uint32_t y, uint32_t tileIndex);
	uint32_t GetRandomSelectedTile();
	void ApplyStamp(uint32_t startX, uint32_t startY, size_t topRightSelectionX, size_t topRightSelectionY);
	Matrix4x4 GetTileTransform(int x, int y);
private:
	bool* m_Show;
	DrawMode m_DrawMode = DrawMode::Stamp;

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
