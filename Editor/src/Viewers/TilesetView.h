#pragma once
#include "Core/Layer.h"
#include "Interfaces/ISaveable.h"
#include "Interfaces/IUndoable.h"
#include "History/SnapshotHistory.h"
#include "Asset/Tileset.h"
#include "ViewerManager.h"
#include "Core/core.h"

#include <filesystem>
#include <string>
#include <cstdint>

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
};
