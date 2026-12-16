#include "PointHandles.h"

#include "History/PropertyCommands.h"
#include "ImGui/ImGuizmo.h"
#include "Inspector/PropertyEdits.h"
#include "Math/MathUtils.h"
#include "Reflection/Reflection.h"
#include "Scene/Components/EdgeCollider2DComponent.h"
#include "Scene/Components/HierarchyComponent.h"
#include "Scene/Components/PolygonCollider2DComponent.h"
#include "Scene/Components/RigidBody2DComponent.h"
#include "Scene/Components/Rope2DComponent.h"
#include "Scene/Components/TilemapComponent.h"
#include "Scene/Components/TransformComponent.h"
#include "Scene/Entity.h"
#include "Scene/Scene.h"
#include "Scene/SceneManager.h"
#include "Scene/Systems/PhysicsSystem.h"
#include "imgui/imgui_internal.h"
#include "math/Vector3f.h"
#include "math/Vector4f.h"

#include <algorithm>
#include <cfloat>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

namespace
{
	constexpr float s_HandleRadius = 5.0f;
	constexpr float s_Snap = 0.1f;

	struct Viewport
	{
		const Matrix4x4& view;
		const Matrix4x4& projection;
		ImVec2 windowPos;
		Vector2f size;
	};

	// A collider's points are offset + point * scale in the entity's unscaled space
	struct PointSpace
	{
		Matrix4x4 world;
		Matrix4x4 inverse;
		Vector2f offset;
		Vector2f scale;
		float z = 0.0f;

		Vector3f ToWorld(const Vector2f& point) const
		{
			return world * Vector3f(offset.x + point.x * scale.x, offset.y + point.y * scale.y, 0.0f);
		}

		Vector2f FromWorld(const Vector3f& point) const
		{
			const Vector3f local = inverse * point;
			return Vector2f((local.x - offset.x) / scale.x, (local.y - offset.y) / scale.y);
		}
	};

	// False for a point behind the camera
	bool ToScreen(const Viewport& viewport, const Vector3f& world, ImVec2& screen)
	{
		const Vector4f clip = viewport.projection * viewport.view * Vector4f(world, 1.0f);
		if (clip.w <= 1e-6f)
			return false;
		screen = ImVec2(viewport.windowPos.x + (clip.x / clip.w * 0.5f + 0.5f) * viewport.size.x,
			viewport.windowPos.y + (0.5f - clip.y / clip.w * 0.5f) * viewport.size.y);
		return true;
	}

	// The mouse as a collider point, snapped with Ctrl
	Vector2f MousePoint(const Viewport& viewport, const PointSpace& space)
	{
		const ImVec2 mouse = ImGui::GetMousePos();
		const Vector3f world = MathUtils::ScreenToWorldPoint(viewport.view, viewport.projection,
			Vector2f(mouse.x - viewport.windowPos.x, mouse.y - viewport.windowPos.y), viewport.size, space.z);
		Vector2f point = space.FromWorld(world);
		if (ImGui::GetIO().KeyCtrl || ImGui::GetIO().KeySuper)
			point = Vector2f(std::round(point.x / s_Snap) * s_Snap, std::round(point.y / s_Snap) * s_Snap);
		return point;
	}

	// A button over the point that takes no layout space, so it can't make the panel scroll; false if it's
	// outside the viewport
	bool Button(const char* id, ImVec2 at, float radius, const Viewport& viewport, bool& over)
	{
		const ImGuiID buttonId = ImGui::GetCurrentWindow()->GetID(id);
		const ImRect viewportRect(viewport.windowPos, ImVec2(viewport.windowPos.x + viewport.size.x, viewport.windowPos.y + viewport.size.y));
		// A held handle keeps its drag when the mouse takes it off the viewport
		if (!viewportRect.Contains(at) && ImGui::GetActiveID() != buttonId)
			return false;
		const ImRect bounds(ImVec2(at.x - radius, at.y - radius), ImVec2(at.x + radius, at.y + radius));
		if (!ImGui::ItemAdd(bounds, buttonId))
			return false;
		bool hovered = false;
		bool held = false;
		ImGui::ButtonBehavior(bounds, buttonId, &hovered, &held);
		over = hovered || held;
		return true;
	}

	void Dot(ImVec2 at, float radius, ImU32 colour)
	{
		ImDrawList* drawList = ImGui::GetWindowDrawList();
		drawList->AddCircleFilled(at, radius + 1.0f, IM_COL32(44, 44, 44, 255));
		drawList->AddCircleFilled(at, radius, colour);
	}

	float DistanceToSegment(const Vector2f& point, const Vector2f& start, const Vector2f& end, float& along)
	{
		const Vector2f edge = end - start;
		const float lengthSquared = edge.x * edge.x + edge.y * edge.y;
		along = lengthSquared > 0.0f ? ((point.x - start.x) * edge.x + (point.y - start.y) * edge.y) / lengthSquared : 0.0f;
		const Vector2f nearest = start + edge * std::clamp(along, 0.0f, 1.0f);
		return std::hypot(point.x - nearest.x, point.y - nearest.y);
	}

	// Where a new point goes in the list: into the nearest edge, measured in the world so scale doesn't skew it,
	// or before the first or after the last point of a line when it's past that end
	size_t InsertIndex(const std::vector<Vector2f>& points, bool closed, const Vector2f& added, const PointSpace& space)
	{
		if (points.size() < 2)
			return points.size();

		auto flat = [&](const Vector2f& point) { const Vector3f world = space.ToWorld(point); return Vector2f(world.x, world.y); };
		const Vector2f target = flat(added);
		const size_t edgeCount = closed ? points.size() : points.size() - 1;
		size_t best = 0;
		float bestDistance = FLT_MAX;
		float bestAlong = 0.0f;
		for (size_t i = 0; i < edgeCount; ++i)
		{
			float along = 0.0f;
			const float distance = DistanceToSegment(target, flat(points[i]), flat(points[(i + 1) % points.size()]), along);
			if (distance < bestDistance)
			{
				best = i;
				bestDistance = distance;
				bestAlong = along;
			}
		}
		if (!closed && best == 0 && bestAlong < 0.0f)
			return 0;
		if (!closed && best == edgeCount - 1 && bestAlong > 1.0f)
			return points.size();
		return best + 1;
	}

	// Handles for one collider's points, at least fewest of them; returns whether any is hovered or held
	template<typename T>
	bool PointHandles(Entity entity, T& component, std::vector<Vector2f>& points, bool closed, size_t fewest,
		SceneHistory& history, const Viewport& viewport)
	{
		const TransformComponent& transformComp = entity.GetComponent<TransformComponent>();
		const Vector3f& scale = transformComp.GetScale();
		if (std::abs(scale.x) < 1e-6f || std::abs(scale.y) < 1e-6f)
			return false;

		PointSpace space;
		space.world = transformComp.GetParentMatrix() * Matrix4x4::Translate(transformComp.GetPosition())
			* Matrix4x4::RotateZ(transformComp.GetAngle2D());
		space.inverse = Matrix4x4::Inverse(space.world);
		space.offset = component.offset;
		space.scale = Vector2f(scale.x, scale.y);
		space.z = (space.world * Vector3f(0.0f, 0.0f, 0.0f)).z;

		auto record = [&]()
			{
				HistoryCommands::RecordComponent(history, PropertyEdits::NewInteraction(), { entity }, Reflection::TypeOf<T>());
			};

		bool hot = false;
		bool changed = false;

		// A dot in the middle of each edge adds a point there, which follows the mouse while it's held
		const size_t edgeCount = points.size() < 2 ? 0 : (closed ? points.size() : points.size() - 1);
		for (size_t i = 0; i < edgeCount && i + 1 <= points.size(); ++i)
		{
			ImGui::PushID(static_cast<int>(i));
			const Vector2f middle = (points[i] + points[(i + 1) % points.size()]) * 0.5f;
			ImVec2 at;
			bool over = false;
			if (!ToScreen(viewport, space.ToWorld(middle), at) || !Button("Middle", at, s_HandleRadius, viewport, over))
			{
				ImGui::PopID();
				continue;
			}
			if (ImGui::IsItemActivated())
			{
				record();
				points.insert(points.begin() + static_cast<std::ptrdiff_t>(i) + 1, MousePoint(viewport, space));
				changed = true;
			}
			else if (ImGui::IsItemActive() && i + 1 < points.size())
			{
				points[i + 1] = MousePoint(viewport, space);
				changed = true;
			}
			if (ImGui::IsItemHovered() && !ImGui::IsItemActive())
				ImGui::SetTooltip("Drag to add a point");
			Dot(at, s_HandleRadius - 2.0f, over ? IM_COL32(255, 255, 255, 255) : IM_COL32(170, 170, 170, 200));
			hot |= over;
			ImGui::PopID();
		}

		for (size_t i = 0; i < points.size(); ++i)
		{
			ImGui::PushID(static_cast<int>(i));
			ImVec2 at;
			bool over = false;
			if (!ToScreen(viewport, space.ToWorld(points[i]), at) || !Button("Point", at, s_HandleRadius + 1.0f, viewport, over))
			{
				ImGui::PopID();
				continue;
			}
			if (ImGui::IsItemActivated() && ImGui::GetIO().KeyAlt)
			{
				if (points.size() > fewest)
				{
					record();
					points.erase(points.begin() + static_cast<std::ptrdiff_t>(i));
					changed = true;
				}
				// The press removes, so it doesn't drag the point that takes this one's place
				ImGui::ClearActiveID();
				ImGui::PopID();
				hot = true;
				break;
			}
			if (ImGui::IsItemActivated())
				record();
			if (ImGui::IsItemActive())
			{
				points[i] = MousePoint(viewport, space);
				changed = true;
			}
			if (ImGui::IsItemHovered() && !ImGui::IsItemActive())
				ImGui::SetTooltip("Drag to move, Ctrl snaps to %.1f, Alt-click to remove; Alt-click elsewhere to add a point", s_Snap);
			// Red while Alt is held over it, as a click removes it
			const ImU32 colour = !over ? IM_COL32(255, 255, 255, 255)
				: (ImGui::GetIO().KeyAlt && points.size() > fewest ? IM_COL32(255, 80, 60, 255) : IM_COL32(255, 200, 60, 255));
			Dot(at, s_HandleRadius, colour);
			hot |= over;
			ImGui::PopID();
		}

		// With Alt held, a click away from the points adds one under the mouse, in the nearest edge or past the nearest end of a line
		const ImVec2 mouse = ImGui::GetMousePos();
		const ImRect viewportRect(viewport.windowPos, ImVec2(viewport.windowPos.x + viewport.size.x, viewport.windowPos.y + viewport.size.y));
		if (!hot && ImGui::GetIO().KeyAlt && viewportRect.Contains(mouse) && ImGui::IsWindowHovered() && !ImGui::IsAnyItemActive())
		{
			const Vector2f added = MousePoint(viewport, space);
			const size_t at = InsertIndex(points, closed, added, space);
			ImVec2 screen;
			if (ToScreen(viewport, space.ToWorld(added), screen))
			{
				ImDrawList* drawList = ImGui::GetWindowDrawList();
				const ImU32 ghost = IM_COL32(255, 255, 255, 140);
				ImVec2 neighbour;
				if (at > 0 && ToScreen(viewport, space.ToWorld(points[at - 1]), neighbour))
					drawList->AddLine(neighbour, screen, ghost);
				else if (at == 0 && closed && !points.empty() && ToScreen(viewport, space.ToWorld(points.back()), neighbour))
					drawList->AddLine(neighbour, screen, ghost);
				if ((at < points.size() || (closed && !points.empty()))
					&& ToScreen(viewport, space.ToWorld(points[at % points.size()]), neighbour))
					drawList->AddLine(screen, neighbour, ghost);
				Dot(screen, s_HandleRadius, ghost);
			}
			if (ImGui::IsMouseClicked(ImGuiMouseButton_Left))
			{
				record();
				points.insert(points.begin() + static_cast<std::ptrdiff_t>(at), added);
				changed = true;
			}
			hot = true;
		}

		if (changed)
		{
			Scene& scene = *entity.GetScene();
			scene.MakeDirty();
			if (SceneManager::GetSceneState() != SceneState::Edit)
				scene.GetSystem<PhysicsSystem>().RebuildBody(entity);
		}
		return hot;
	}

	// A point in a transform's space, such as an anchor in its entity's scaled local space; false if it's flattened
	bool SpaceOf(const Matrix4x4& world, PointSpace& space)
	{
		const float area = world(0, 0) * world(1, 1) - world(1, 0) * world(0, 1);
		if (std::abs(area) < 1e-9f)
			return false;
		space.world = world;
		space.inverse = Matrix4x4::Inverse(world);
		space.offset = Vector2f();
		space.scale = Vector2f(1.0f, 1.0f);
		space.z = (world * Vector3f()).z;
		return true;
	}

	// A handle on one point field, edited as the Properties panel edits it, so a running rope is made again
	bool FieldHandle(const char* id, Entity entity, const Reflection::PropertyPath& path, const PointSpace& space,
		ImU32 colour, SceneHistory& history, const Viewport& viewport)
	{
		// One undo step from press to release
		static uint32_t s_Interaction = 0;
		const std::optional<Reflection::Value> value = Reflection::Get(entity, path);
		if (!value || !value->Is<Vector2f>())
			return false;
		ImVec2 at;
		bool over = false;
		if (!ToScreen(viewport, space.ToWorld(value->As<Vector2f>()), at) || !Button(id, at, s_HandleRadius + 1.0f, viewport, over))
			return false;
		if (ImGui::IsItemActivated())
			s_Interaction = PropertyEdits::NewInteraction();
		if (ImGui::IsItemActive())
		{
			HistoryCommands::RecordProperty(history, s_Interaction, { entity }, path);
			Reflection::Set(entity, path, Reflection::Value(MousePoint(viewport, space)), Reflection::ChangeSource::Editor, s_Interaction);
		}
		if (ImGui::IsItemHovered() && !ImGui::IsItemActive())
			ImGui::SetTooltip("Drag to move, Ctrl snaps to %.1f", s_Snap);
		Dot(at, s_HandleRadius, over ? IM_COL32(255, 200, 60, 255) : colour);
		return over;
	}

	// The rope's anchor on this body, and its other end on the connected body, a point in the world, or, for a
	// free end, the point in this entity's space it's laid towards
	bool RopeHandles(Entity entity, const Rope2DComponent& ropeComp, SceneHistory& history, const Viewport& viewport)
	{
		PointSpace own;
		if (!SpaceOf(entity.GetComponent<TransformComponent>().GetWorldMatrix(), own))
			return false;
		PointSpace other;
		bool hasOther = true;
		if (ropeComp.freeEnd)
			other = own;
		else
		{
			Scene* scene = entity.GetScene();
			Entity connected;
			if (ropeComp.connectedEntity.IsSet())
				connected = ropeComp.connectedEntity.Resolve(scene);
			else if (const HierarchyComponent* hierarchyComp = entity.TryGetComponent<HierarchyComponent>();
				hierarchyComp && hierarchyComp->parent != entt::null
				&& scene->GetRegistry().any_of<RigidBody2DComponent, TilemapComponent>(hierarchyComp->parent))
				connected = Entity(hierarchyComp->parent, scene);
			if (ropeComp.connectedEntity.IsSet() && !connected)
				hasOther = false;
			else if (connected && connected.HasComponent<TransformComponent>())
				hasOther = SpaceOf(connected.GetComponent<TransformComponent>().GetWorldMatrix(), other);
			else
				hasOther = SpaceOf(Matrix4x4(), other);
		}

		static const std::optional<Reflection::PropertyPath> s_Anchor = Reflection::PropertyPath::Parse("Rope2D.Anchor");
		static const std::optional<Reflection::PropertyPath> s_ConnectedAnchor = Reflection::PropertyPath::Parse("Rope2D.ConnectedAnchor");
		bool hot = false;
		if (hasOther && s_ConnectedAnchor)
			hot |= FieldHandle("Connected Anchor", entity, *s_ConnectedAnchor, other, IM_COL32(77, 153, 255, 255), history, viewport);
		if (s_Anchor)
			hot |= FieldHandle("Anchor", entity, *s_Anchor, own, IM_COL32(255, 140, 26, 255), history, viewport);
		return hot;
	}
}

bool DrawPointHandles(Entity entity, SceneHistory& history, const Matrix4x4& view, const Matrix4x4& projection,
	const ImVec2& windowPos, const Vector2f& viewportSize)
{
	if (!entity.HasComponent<TransformComponent>() || ImGuizmo::IsUsing())
		return false;

	const Viewport viewport{ view, projection, windowPos, viewportSize };
	bool hot = false;
	if (PolygonCollider2DComponent* polygonComp = entity.TryGetComponent<PolygonCollider2DComponent>())
	{
		ImGui::PushID("Polygon Collider");
		hot |= PointHandles(entity, *polygonComp, polygonComp->vertices, true, 3, history, viewport);
		ImGui::PopID();
	}
	if (EdgeCollider2DComponent* edgeComp = entity.TryGetComponent<EdgeCollider2DComponent>())
	{
		ImGui::PushID("Edge Collider");
		hot |= PointHandles(entity, *edgeComp, edgeComp->points, edgeComp->loop, edgeComp->loop ? 3 : 2, history, viewport);
		ImGui::PopID();
	}
	if (const Rope2DComponent* ropeComp = entity.TryGetComponent<Rope2DComponent>())
	{
		ImGui::PushID("Rope 2D");
		hot |= RopeHandles(entity, *ropeComp, history, viewport);
		ImGui::PopID();
	}
	return hot;
}
