#pragma once

#include "imgui/imgui.h"

#include "ViewportCameraController.h"

#include "Interfaces/ICopyable.h"

#include "Renderer/Lighting.h"

#include "Selection/EntitySelection.h"
#include "Selection/GizmoTransform.h"
#include "Core/Layer.h"
#include "Core/UUID.h"
#include "Core/core.h"
#include "Math/BoundingBox.h"
#include "Scene/Entity.h"
#include "math/Matrix.h"
#include "math/Vector2f.h"
#include "Physics/PhysicsHandle.h"
#include "Scene/Scene.h"

#include <cstdint>
#include <string>
#include <vector>

class Event;
class HierarchyPanel;
class Mesh;
class PhysicsEngine2D;
class Scene;
class SceneHistory;
class TilemapEditor;

class ViewportPanel
	:public Layer, public ICopyable
{
	enum class OperationMode
	{
		Select = 0,
		Move,
		Rotate,
		Scale,
		Universal
	};

	enum class TranslationMode
	{
		Local,
		World
	};

public:
	ViewportPanel(bool* show, Ref<HierarchyPanel> hierarchyPanel, Ref<EntitySelection> selection, Ref<TilemapEditor> tilemapEditor, Ref<SceneHistory> history);
	~ViewportPanel() = default;

	void OnAttach() override;
	void OnDetach() override;
	void OnUpdate(float deltaTime) override;
	void OnImGuiRender() override;
	void OnEvent(Event& event) override;

	virtual void Copy() override;
	virtual void Cut() override;
	virtual void Paste() override;
	virtual void Duplicate() override;
	virtual void Delete() override;
	virtual void SelectAll() override;
	virtual void SelectNone() override;
	virtual void InvertSelection() override;
	virtual bool HasSelection() const override;
	virtual bool IsReadOnly() const override { return false; }

	// The window's ImGui ID, which stays the same when the scene in its title changes
	static constexpr const char* s_WindowId = "###Viewport";

private:
	// The title, with the open scene's file name
	std::string GetWindowName();
	// Docks the window where a layout saved under its old title had it
	void KeepOldLayoutPlace();
	void HandleKeyboardInputs();

	// Bounds of what the entity draws, in its own space before its transform
	BoundingBox GetLocalBounds(Entity entity) const;
	// Frames the union of the selected entities' bounds
	void FrameSelectedEntities();
	// The selected entity when exactly one is selected, for what only works on one
	Entity GetSingleSelected(Scene& scene) const;

	// Clicks select on release; a drag from empty space is a box select
	void HandleSelectionMouse(Scene& scene, const ImVec2& windowPos);
	// Every visible entity with a transform whose bounds touch the rectangle, in viewport pixels
	std::vector<Uuid> BoxSelectHits(Scene& scene, const Vector2f& corner, const Vector2f& otherCorner);
	// The bounds of each selected entity, the active one brighter, and their colliders
	void DrawSelectionOutlines(Scene& scene);
	void DrawColliderOutlines(Entity entity);
	// The gizmo moves a pivot, and each frame's change moves every top-level selected entity; view and projection are transposed
	void DrawGizmo(Scene& scene, const Matrix4x4& view, const Matrix4x4& projection);
	// The pivot matrix and, in Select mode, the selection's bounds around it
	void BuildGizmoPivot(Scene& scene, const std::vector<GizmoTransform::Item>& targets);
	// The running physics, in Simulate or while it is paused
	PhysicsEngine2D* SimulationEngine() const;
	// The mouse on the z = 0 plane
	Vector2f MouseWorldPoint() const;
	void EndMouseDrag();
	void EndGizmoDrags();
	// What frustum culling tests: one box per submesh for static meshes, otherwise one per entity
	void DrawBoundingBoxes();
	// Hair lines in each selected light's colour: the range sphere and the spot cone
	void DrawSelectedLightShapes(Scene& scene);
	// A gizmo-style arrow along each selected directional and spot light, in its colour
	void DrawSelectedLightArrows(Scene& scene, const ImVec2& windowPos);
	// An icon at each camera, and at each light in its colour when lighting is shown; returns the one under
	// the mouse, drawn last so on top
	Entity DrawIcons(Scene& scene, const ImVec2& windowPos);

private:
	bool* m_Show;
	bool m_WindowHovered = false;
	bool m_WindowFocussed = false;
	bool m_ViewportHovered = false;
	bool m_CursorDisabled = false;
	ImVec2 m_ViewportSize;
	Ref<FrameBuffer> m_Framebuffer;
	Ref<FrameBuffer> m_CameraPreview;
	Vector2f m_RelativeMousePosition;
	Vector2f m_MousePositionBeginClick;

	ViewportCameraController m_CameraController;

	OperationMode m_Operation;
	TranslationMode m_Translation;
	GizmoTransform::Pivot m_Pivot = GizmoTransform::Pivot::Centre;
	// Whether the gizmo drag in progress snaps rotation, in degrees, rather than units
	bool m_SnapInDegrees = false;
	bool m_Is2DMode = true;
	char m_GridAxis = 'z';

	bool m_ShowCollision = false;
	bool m_ShowFrameRate = true;
	bool m_ShowGrid = false;
	bool m_ShowStats = false;
	bool m_ShowBoundingBoxes = false;
	bool m_ShowShadows = true;
	bool m_ShowLighting = true;
	bool m_ShowReflections = true;

	// Only this viewport's own view; the camera preview and Play are always lit
	ViewportShadingMode m_ShadingMode = ViewportShadingMode::Lit;
	// From this viewport's last scene render, for the statistics
	uint32_t m_LightsInView = 0;
	uint32_t m_LightsDrawn = 0;

	// Copy, paste and the other selection commands go through the Hierarchy
	Ref<HierarchyPanel> m_HierarchyPanel;
	Ref<EntitySelection> m_Selection;
	Entity m_HoveredEntity;

	int m_PixelData = -1;

	Ref<TilemapEditor> m_TilemapEditor;
	bool m_RightClickMenuOpen = false;
	// A widget or collider point handle is under the mouse or held
	bool m_WidgetHandleActive = false;
	// The gizmo drag's undo interaction, 0 when it isn't in use
	uint32_t m_GizmoInteraction = 0;
	// Drawn this frame, so ImGuizmo's hover state is current
	bool m_GizmoDrawn = false;
	Matrix4x4 m_GizmoPivot;
	// Select mode's bounds, relative to the pivot
	float m_GizmoBounds[6] = {};

	// A left press in the viewport that may become a click or a box select
	bool m_SelectPressed = false;
	bool m_BoxSelecting = false;
	Vector2f m_SelectPressPosition;
	bool m_SelectPressShift = false;
	bool m_SelectPressCtrl = false;
	// Escape puts this back
	SelectionState m_SelectionBeforeBox;

	// In Simulate, a press on a dynamic body drags it with a joint once the mouse moves
	PhysicsBodyHandle m_DragBody;
	Vector2f m_DragGrabPoint;
	PhysicsJointHandle m_DragJoint;

	// In Simulate, the gizmo pulls each dynamic body it moves with a joint
	struct GizmoDrag
	{
		Uuid id;
		PhysicsJointHandle joint;
		Vector2f target;
	};
	std::vector<GizmoDrag> m_GizmoDrags;

	Ref<Mesh> m_GridMesh;

	Ref<SceneHistory> m_History;

	bool m_Fullscreen = false;
	bool m_CheckedOldLayout = false;
};