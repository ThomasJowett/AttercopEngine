#pragma once

#include <filesystem>
#include "Core/Layer.h"

#include "Interfaces/ISaveable.h"
#include "Interfaces/IUndoable.h"
#include "History/SnapshotHistory.h"
#include "Asset/PhysicsMaterial.h"
#include "ViewerManager.h"
#include "Core/core.h"

class PhysicsMaterialView :
	public View, public ISaveable, public IUndoable
{
public:
	PhysicsMaterialView(bool* show, std::filesystem::path filepath);
	~PhysicsMaterialView() = default;

	virtual void OnAttach() override;
	virtual void OnImGuiRender() override;
	virtual void OnFileRenamed(const std::filesystem::path& newPath) override;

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
	// The values the file saves
	struct State
	{
		float density = 0.0f;
		float friction = 0.0f;
		float restitution = 0.0f;

		bool operator==(const State& other) const
		{
			return density == other.density && friction == other.friction && restitution == other.restitution;
		}
	};

	State CaptureState() const;
	void ApplyState(const State& state);
	// Puts back what's saved, with a new history
	void DiscardEdits();
	// Commits the open edit once no item is active
	void CloseEdit(bool force = false);

	bool* m_Show;

	Ref<PhysicsMaterial> m_PhysicsMaterial;
	// The copy the viewer edits; the cached asset changes on save
	Ref<PhysicsMaterial> m_LocalMaterial;

	DocumentHistory<State> m_History;
};
