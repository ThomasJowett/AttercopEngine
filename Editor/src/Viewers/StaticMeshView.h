#pragma once

#include <filesystem>

#include "Core/Layer.h"
#include "Renderer/Mesh.h"
#include "Asset/Material.h"
#include "Asset/StaticMesh.h"

#include "Renderer/FrameBuffer.h"
#include "imgui/imgui.h"

#include "Interfaces/ISaveable.h"
#include "Interfaces/IUndoable.h"
#include "History/SnapshotHistory.h"
#include "OrbitCameraController.h"
#include "ViewerManager.h"
#include "Core/core.h"
#include "Math/BoundingBox.h"
#include "math/Vector2f.h"

#include <vector>

class StaticMeshView :
	public View, public ISaveable, public IUndoable
{
public:
	StaticMeshView(bool* show, std::filesystem::path filepath);
	~StaticMeshView() = default;

	virtual void OnAttach() override;
	virtual void OnImGuiRender() override;
	virtual void OnUpdate(float deltaTime) override;
	virtual void OnFixedUpdate() override;

	// Inherited via IUndoable
	virtual void Undo(int asteps) override;
	virtual void Redo(int asteps) override;
	virtual bool CanUndo() const override;
	virtual bool CanRedo() const override;
private:
	// Commits the open edit once no item is active
	void CloseEdit(bool force = false);
	void DrawDetailsPanel();
	void DrawViewport();

	// Inherited via ISaveable
	virtual void Save() override;
	virtual void SaveAs() override;
	virtual bool NeedsSaving() override { return m_History.IsDirty(); }

private:
	bool* m_Show;

	Ref<StaticMesh> m_Mesh;

	// Edited copy of the mesh's default materials, only written back on save
	std::vector<Ref<Material>> m_Materials;

	DocumentHistory<std::vector<Ref<Material>>> m_History;

	ImVec2 m_ViewportSize;
	Ref<FrameBuffer> m_Framebuffer;

	OrbitCameraController m_CameraController;
	BoundingBox m_Bounds;
	bool m_NeedsFraming = true;

	bool m_MouseLooking = false;
	Vector2f m_LastMousePosition;
	int m_IgnoreMouseFrames = 0;

	Ref<Mesh> m_GridMesh;
	Ref<Material> m_GridMaterial;
	bool m_ShowGrid = true;
};
