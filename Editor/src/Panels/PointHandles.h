#pragma once

#include "imgui/imgui.h"
#include "math/Matrix.h"
#include "math/Vector2f.h"

class Entity;
class SceneHistory;

// Handles on the entity's polygon and edge collider points: drag a point to move it, Ctrl snaps it to 0.1,
// drag the dot in the middle of an edge to add a point there, Alt-click a point to remove it, and Alt-click
// anywhere else to add one under the mouse. A rope's two anchors can be dragged too. View and projection are not
// transposed. Returns whether a handle is under the mouse or being dragged
bool DrawPointHandles(Entity entity, SceneHistory& history, const Matrix4x4& view, const Matrix4x4& projection,
	const ImVec2& windowPos, const Vector2f& viewportSize);
