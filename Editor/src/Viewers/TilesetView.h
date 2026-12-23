#pragma once
#include "Interfaces/ISaveable.h"
#include "Interfaces/IUndoable.h"
#include "History/SnapshotHistory.h"
#include "ViewerManager.h"
#include "Core/core.h"
#include "Scene/AutoTile.h"

#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>

class Tile;
class Tileset;
struct TerrainSet;
struct ImVec2;

class TilesetView :
	public View, public ISaveable, public IUndoable
{
public:
	TilesetView(bool* show, std::filesystem::path filepath);
	~TilesetView() = default;

	virtual void OnAttach() override;
	virtual void OnImGuiRender() override;
	virtual void OnFileRenamed(const std::filesystem::path& newPath) override;
	virtual void OnReferenceRenamed(const std::filesystem::path& oldPath, const std::filesystem::path& newPath) override;
	// Inherited via ISaveable
	virtual void Save() override;
	virtual void SaveAs() override;
	virtual bool NeedsSaving() override { return m_History.IsDirty(); }
	// Inherited via IUndoable
	virtual void Undo(int asteps) override;
	virtual void Redo(int asteps) override;
	virtual bool CanUndo() const override;
	virtual bool CanRedo() const override;
private:
	// Puts back what's saved, with a new history
	void DiscardEdits();
	// Commits the open edit once no item is active and no point is dragged
	void CloseEdit(bool force = false);
	void ApplyState(const std::string& state);
	// The selected tile's Y sort offset, in its pixels
	void DrawSortOffset(Tile& tile);
	// The selected tile's frames: a preview, and each frame's tile and time
	void DrawAnimation(Tile& tile);
	// Sets the frame being picked to a tile, or adds one
	void PickFrameTile(uint32_t tileIndex);
	// The Terrain tab: terrain sets, their settings and terrains
	void DrawTerrainSets();
	void DrawTerrains(TerrainSet& set);
	// Each pair of terrains' tiles, the patterns missing, and the tiles half painted
	void DrawCoverage(size_t setIndex, bool squareTiles);
	// The selected set's slot grid over every tile, painted with the selected terrain
	void DrawTerrainGrids(const ImVec2& imageTopLeft, const ImVec2& tileSize);

	bool* m_Show;

	Ref<Tileset> m_Tileset;
	Ref<Tileset> m_LocalTileset;

	// The local tileset's saved form
	DocumentHistory<std::string> m_History;

	float m_Zoom = 1.0f;

	uint32_t m_SelectedYCoord = 0, m_SelectedXCoord = 0;

	bool m_SnapEnabled = true;
	bool m_AddingPolygon = false;
	int m_DraggedPoint = -1;
	// The frame whose tile the next click on the tileset sets, or the frame count to add one; -1 when not picking
	int m_PickingFrame = -1;

	bool m_TerrainTab = false;
	int m_SelectedTerrainSet = -1;
	int m_SelectedTerrain = -1;
	// A drag painting slots, so the edit closes once it ends
	bool m_PaintingSlots = false;
	// Why the name being typed isn't taken, shown until the edit ends
	std::string m_NameWarning;
	// A pattern picked to fill in the next tile clicked
	std::optional<AutoTile::Pattern> m_PendingPattern;
	// Set by a click that placed a pattern, so holding the button doesn't also paint
	bool m_IgnoreUntilRelease = false;
};
