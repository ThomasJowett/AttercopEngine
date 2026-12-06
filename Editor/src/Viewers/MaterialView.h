#pragma once

#include <filesystem>

#include "imgui/imgui.h"

#include "Core/Layer.h"
#include "Renderer/FrameBuffer.h"
#include "Renderer/Mesh.h"
#include "Renderer/Camera.h"

#include "Interfaces/ISaveable.h"
#include "Interfaces/IUndoable.h"
#include "History/SnapshotHistory.h"
#include "ViewerManager.h"
#include "Asset/Material.h"
#include "Core/core.h"

#include <string>

class MaterialView :
	public View, public ISaveable, public IUndoable
{
public:
	MaterialView(bool* show, std::filesystem::path filepath);
	~MaterialView() = default;

	virtual void OnAttach() override;
	virtual void OnImGuiRender() override;
	virtual void OnUpdate(float deltaTime) override;
	virtual void OnFileRenamed(const std::filesystem::path& newPath) override;
	virtual void OnReferenceRenamed(const std::filesystem::path& oldPath, const std::filesystem::path& newPath) override;

	// Inherited via IUndoable
	virtual void Undo(int asteps) override;
	virtual void Redo(int asteps) override;
	virtual bool CanUndo() const override;
	virtual bool CanRedo() const override;
private:
	// Puts back what's saved, with a new history
	void DiscardEdits();
	// Commits the open edit once no item is active
	void CloseEdit(bool force = false);
	void ApplyState(const std::string& state);

	bool* m_Show;

	// The local material's saved form
	DocumentHistory<std::string> m_History;

	Ref<FrameBuffer> m_Framebuffer;
	OrthographicCamera m_Camera;
	Ref<Material> m_Material;
	Ref<Mesh> m_Mesh;

	Ref<Material> m_LocalMaterial;

	ImVec2 m_ViewportSize;

	// Inherited via ISaveable
	virtual void Save() override;

	virtual void SaveAs() override;

	virtual bool NeedsSaving() override { return m_History.IsDirty(); }
};