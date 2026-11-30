#include "SceneGraph.h"
#include "Components.h"

// Whether the entity or any of its ancestors is hidden
static bool IsHiddenInHierarchy(entt::registry& registry, entt::entity entity)
{
	while (entity != entt::null)
	{
		if (HiddenComponent* hiddenComp = registry.try_get<HiddenComponent>(entity); hiddenComp && hiddenComp->hidden)
			return true;
		HierarchyComponent* hierarchyComp = registry.try_get<HierarchyComponent>(entity);
		entity = hierarchyComp != nullptr ? hierarchyComp->parent : entt::null;
	}
	return false;
}

void SceneGraph::Traverse(entt::registry& registry)
{
	PROFILE_FUNCTION();

	UpdateHidden(registry);
	UpdateWorldTransforms(registry);
}

void SceneGraph::UpdateHidden(entt::registry& registry)
{
	PROFILE_FUNCTION();

	std::vector<entt::entity> entities;
	for (entt::entity entity : registry.view<HiddenInHierarchyMarker>())
	{
		if (!IsHiddenInHierarchy(registry, entity))
			entities.push_back(entity);
	}
	registry.remove<HiddenInHierarchyMarker>(entities.begin(), entities.end());

	// Only hidden entities and their descendants are visited
	entities.clear();
	for (auto [entity, hiddenComp] : registry.view<HiddenComponent>().each())
	{
		if (hiddenComp.hidden)
			entities.push_back(entity);
	}

	while (!entities.empty())
	{
		entt::entity entity = entities.back();
		entities.pop_back();

		if (!registry.all_of<HiddenInHierarchyMarker>(entity))
			registry.emplace<HiddenInHierarchyMarker>(entity);

		HierarchyComponent* hierarchyComp = registry.try_get<HierarchyComponent>(entity);
		for (entt::entity child = hierarchyComp != nullptr ? hierarchyComp->firstChild : entt::null; child != entt::null;)
		{
			entities.push_back(child);
			HierarchyComponent* childHierarchyComp = registry.try_get<HierarchyComponent>(child);
			child = childHierarchyComp != nullptr ? childHierarchyComp->nextSibling : entt::null;
		}
	}
}

void SceneGraph::UpdateWorldTransforms(entt::registry& registry)
{
	PROFILE_FUNCTION();

	std::vector<entt::entity> stack;
	for (auto [entity, transformComp] : registry.view<TransformComponent>().each())
	{
		if (transformComp.IsDirty())
			UpdateSubtree(registry, FindDirtyRoot(registry, entity), stack);
	}
}

void SceneGraph::UpdateWorldTransform(entt::registry& registry, entt::entity entity)
{
	if (!registry.valid(entity))
		return;

	entt::entity root = FindDirtyRoot(registry, entity);
	if (root != entt::null)
	{
		std::vector<entt::entity> stack;
		UpdateSubtree(registry, root, stack);
	}
}

void SceneGraph::TraverseUI(entt::registry& registry, uint32_t viewportWidth, uint32_t viewportHeight)
{
	PROFILE_FUNCTION();

	// Every widget is authored against a virtual s_referenceWidth x s_referenceHeight canvas - anchors
	// are resolution-independent fractions, so nothing else needs to know the real viewport size except
	// this one global scale, applied once per widget at render-matrix time (see UpdateUIWidgetTransform).
	float globalScaleX = (float)viewportWidth / (float)WidgetComponent::s_referenceWidth;
	float globalScaleY = (float)viewportHeight / (float)WidgetComponent::s_referenceHeight;

	// Every widget must hang off a CanvasComponent root - a widget with no Canvas ancestor is not traversed.
	auto canvasView = registry.view<CanvasComponent, HierarchyComponent>();
	for (auto canvasEntity : canvasView)
	{
		HierarchyComponent& canvasHierarchyComp = canvasView.get<HierarchyComponent>(canvasEntity);

		entt::entity child = canvasHierarchyComp.firstChild;
		while (child != entt::null)
		{
			WidgetComponent* childWidget = registry.try_get<WidgetComponent>(child);
			HierarchyComponent* childHierarchyComp = registry.try_get<HierarchyComponent>(child);
			if (childWidget != nullptr && childHierarchyComp != nullptr && childHierarchyComp->isActive)
			{
				UpdateUIWidgetTransform(child, childWidget, childHierarchyComp, registry, Matrix4x4(),
					(float)WidgetComponent::s_referenceWidth, (float)WidgetComponent::s_referenceHeight, globalScaleX, globalScaleY, false);
			}
			child = childHierarchyComp != nullptr ? childHierarchyComp->nextSibling : entt::null;
		}
	}
}

// ancestorHidden is carried down from the parent, since this walk visits every ancestor before its descendants
static void CollectUIDrawOrderRecursive(entt::registry& registry, entt::entity node, bool ancestorHidden, std::vector<entt::entity>& outOrder)
{
	while (node != entt::null)
	{
		HierarchyComponent* hierarchyComp = registry.try_get<HierarchyComponent>(node);

		bool selfHidden = false;
		if (HiddenComponent* hiddenComp = registry.try_get<HiddenComponent>(node))
			selfHidden = hiddenComp->hidden;
		bool effectivelyHidden = ancestorHidden || selfHidden;

		if (!effectivelyHidden
			&& registry.try_get<WidgetComponent>(node) != nullptr
			&& (hierarchyComp == nullptr || hierarchyComp->isActive))
		{
			outOrder.push_back(node);
		}

		if (hierarchyComp != nullptr)
			CollectUIDrawOrderRecursive(registry, hierarchyComp->firstChild, effectivelyHidden, outOrder);

		node = hierarchyComp != nullptr ? hierarchyComp->nextSibling : entt::null;
	}
}

void SceneGraph::CollectUIDrawOrder(entt::registry& registry, std::vector<entt::entity>& outOrder)
{
	PROFILE_FUNCTION();

	auto canvasView = registry.view<CanvasComponent, HierarchyComponent>();
	for (auto canvasEntity : canvasView)
	{
		HierarchyComponent& canvasHierarchyComp = canvasView.get<HierarchyComponent>(canvasEntity);
		bool canvasHidden = false;
		if (HiddenComponent* hiddenComp = registry.try_get<HiddenComponent>(canvasEntity))
			canvasHidden = hiddenComp->hidden;
		CollectUIDrawOrderRecursive(registry, canvasHierarchyComp.firstChild, canvasHidden, outOrder);
	}
}

entt::entity SceneGraph::HitTestUI(entt::registry& registry, Vector2f mousePosition, float canvasWidth, float canvasHeight)
{
	PROFILE_FUNCTION();

	// Same fixed-vs-scaled rect math already proven in ViewportPanel.cpp's anchor/margin handles -
	// widget->position/size are reference-resolution pixels, converted to canvas-local screen pixels.
	float globalScaleX = canvasWidth / (float)WidgetComponent::s_referenceWidth;
	float globalScaleY = canvasHeight / (float)WidgetComponent::s_referenceHeight;

	std::vector<entt::entity> drawOrder;
	CollectUIDrawOrder(registry, drawOrder);

	// Walking in draw order and always overwriting on a hit means the last (topmost) match wins,
	// with a single pass and no need to walk in reverse.
	entt::entity result = entt::null;
	for (entt::entity entity : drawOrder)
	{
		// Only entities with an interactive widget type participate - containers (Canvas/Stack/Grid/
		// ScrollBox) draw nothing of their own, so they have no visual footprint to block clicks with.
		if (registry.try_get<ButtonComponent>(entity) == nullptr)
			continue;

		WidgetComponent& widget = registry.get<WidgetComponent>(entity);
		float renderWidth = widget.fixedWidth ? widget.size.x : widget.size.x * globalScaleX;
		float renderHeight = widget.fixedHeight ? widget.size.y : widget.size.y * globalScaleY;
		float left = widget.position.x * globalScaleX;
		float top = widget.position.y * globalScaleY;

		if (mousePosition.x >= left && mousePosition.x <= left + renderWidth
			&& mousePosition.y >= top && mousePosition.y <= top + renderHeight)
		{
			result = entity;
		}
	}
	return result;
}

void SceneGraph::Reparent(Entity entity, Entity parent)
{
	PROFILE_FUNCTION();
	ASSERT(entity.BelongsToScene(parent.GetScene()), "Entities must belong to the same scene");
	ASSERT(parent.GetHandle() != entt::null, "Parent must not be null");
	ASSERT(entity.IsSceneValid(), "Entity must be valid!");
	entt::registry& registry = entity.GetScene()->GetRegistry();

	// Not under itself or one of its descendants
	for (entt::entity ancestor = parent.GetHandle(); ancestor != entt::null;)
	{
		if (ancestor == entity.GetHandle())
			return;
		HierarchyComponent* ancestorHierarchyComp = registry.try_get<HierarchyComponent>(ancestor);
		ancestor = ancestorHierarchyComp ? ancestorHierarchyComp->parent : entt::null;
	}

	Detach(entity);

	// Fetched after both may be added, as adding one can move the other in memory
	parent.GetOrAddComponent<HierarchyComponent>();
	HierarchyComponent& hierarchyComp = entity.GetOrAddComponent<HierarchyComponent>();
	HierarchyComponent& parentHierarchyComp = parent.GetComponent<HierarchyComponent>();
	hierarchyComp.parent = parent.GetHandle();

	if (parentHierarchyComp.firstChild == entt::null)
	{
		parentHierarchyComp.firstChild = entity.GetHandle();
	}
	else
	{
		entt::entity lastChild = parentHierarchyComp.firstChild;
		for (HierarchyComponent* lastHierarchyComp = registry.try_get<HierarchyComponent>(lastChild);
			lastHierarchyComp && lastHierarchyComp->nextSibling != entt::null;
			lastHierarchyComp = registry.try_get<HierarchyComponent>(lastChild))
			lastChild = lastHierarchyComp->nextSibling;

		registry.get<HierarchyComponent>(lastChild).nextSibling = entity.GetHandle();
		hierarchyComp.previousSibling = lastChild;
	}
	MarkDirty(registry, entity);
}

void SceneGraph::Unparent(Entity entity)
{
	PROFILE_FUNCTION();
	HierarchyComponent* hierarchyComp = entity.TryGetComponent<HierarchyComponent>();
	if (!hierarchyComp || hierarchyComp->parent == entt::null)
		return;

	MarkDirty(entity.GetScene()->GetRegistry(), entity);
	Detach(entity);
	AppendRoot(entity);
}

void SceneGraph::Remove(Entity entity)
{
	PROFILE_FUNCTION();
	entt::registry& registry = entity.GetScene()->GetRegistry();
	HierarchyComponent* hierarchyComp = entity.TryGetComponent<HierarchyComponent>();

	if (hierarchyComp != nullptr)
	{
		std::vector<entt::entity> children;
		for (entt::entity child = hierarchyComp->firstChild; child != entt::null; child = registry.get<HierarchyComponent>(child).nextSibling)
			children.push_back(child);

		for (entt::entity child : children)
		{
			Entity childEntity = {child, entity.GetScene()};
			Remove(childEntity);
		}
	}
	Detach(entity);

	ENGINE_DEBUG("Removed {0}", entity.GetName());
	entity.GetScene()->OnEntityDestroyed(entity);
	registry.destroy(entity);
}

void SceneGraph::MoveBefore(Entity entity, Entity before)
{
	PROFILE_FUNCTION();
	if (entity == before) return;
	entt::registry& registry = entity.GetScene()->GetRegistry();
	Scene* scene = entity.GetScene();

	Detach(entity);

	before.GetOrAddComponent<HierarchyComponent>();
	HierarchyComponent& entityHC = entity.GetOrAddComponent<HierarchyComponent>();
	HierarchyComponent& beforeHC = before.GetComponent<HierarchyComponent>();
	const entt::entity parentHandle = beforeHC.parent;

	entityHC.parent = parentHandle;
	entityHC.nextSibling = before.GetHandle();
	entityHC.previousSibling = beforeHC.previousSibling;

	if (beforeHC.previousSibling != entt::null)
		registry.get<HierarchyComponent>(beforeHC.previousSibling).nextSibling = entity.GetHandle();
	else if (parentHandle != entt::null)
		registry.get<HierarchyComponent>(parentHandle).firstChild = entity.GetHandle();
	else
		scene->m_FirstRoot = entity.GetHandle();

	beforeHC.previousSibling = entity.GetHandle();
	MarkDirty(registry, entity);
}

void SceneGraph::MoveAfter(Entity entity, Entity after)
{
	PROFILE_FUNCTION();
	if (entity == after) return;
	entt::registry& registry = entity.GetScene()->GetRegistry();
	Scene* scene = entity.GetScene();

	Detach(entity);

	after.GetOrAddComponent<HierarchyComponent>();
	HierarchyComponent& entityHC = entity.GetOrAddComponent<HierarchyComponent>();
	HierarchyComponent& afterHC = after.GetComponent<HierarchyComponent>();
	const entt::entity parentHandle = afterHC.parent;

	entityHC.parent = parentHandle;
	entityHC.previousSibling = after.GetHandle();
	entityHC.nextSibling = afterHC.nextSibling;

	if (afterHC.nextSibling != entt::null)
		registry.get<HierarchyComponent>(afterHC.nextSibling).previousSibling = entity.GetHandle();
	else if (parentHandle == entt::null)
		scene->m_LastRoot = entity.GetHandle();

	afterHC.nextSibling = entity.GetHandle();
	MarkDirty(registry, entity);
}

void SceneGraph::AppendRoot(Entity entity)
{
	Scene* scene = entity.GetScene();
	entt::registry& registry = scene->GetRegistry();
	HierarchyComponent& hierarchyComp = entity.GetOrAddComponent<HierarchyComponent>();
	hierarchyComp.parent = entt::null;
	hierarchyComp.nextSibling = entt::null;
	hierarchyComp.previousSibling = scene->m_LastRoot;

	if (HierarchyComponent* lastHierarchyComp = scene->m_LastRoot != entt::null ? registry.try_get<HierarchyComponent>(scene->m_LastRoot) : nullptr)
		lastHierarchyComp->nextSibling = entity.GetHandle();
	else
		scene->m_FirstRoot = entity.GetHandle();
	scene->m_LastRoot = entity.GetHandle();
}

std::vector<Entity> SceneGraph::GetRoots(Scene& scene)
{
	std::vector<Entity> roots;
	entt::registry& registry = scene.GetRegistry();
	for (entt::entity root = scene.m_FirstRoot; root != entt::null && registry.valid(root);)
	{
		roots.emplace_back(root, &scene);
		const HierarchyComponent* hierarchyComp = registry.try_get<HierarchyComponent>(root);
		root = hierarchyComp ? hierarchyComp->nextSibling : entt::null;
	}
	return roots;
}

void SceneGraph::RelinkRoots(Scene& scene)
{
	scene.m_FirstRoot = entt::null;
	scene.m_LastRoot = entt::null;
	std::vector<entt::entity> roots;
	scene.GetRegistry().each([&](entt::entity entity)
		{
			const HierarchyComponent* hierarchyComp = scene.GetRegistry().try_get<HierarchyComponent>(entity);
			if (!hierarchyComp || hierarchyComp->parent == entt::null)
				roots.push_back(entity);
		});
	for (entt::entity root : roots)
		AppendRoot(Entity(root, &scene));
}

void SceneGraph::Detach(Entity entity)
{
	Scene* scene = entity.GetScene();
	entt::registry& registry = scene->GetRegistry();
	HierarchyComponent* hierarchyComp = entity.TryGetComponent<HierarchyComponent>();
	if (!hierarchyComp)
		return;

	const entt::entity handle = entity.GetHandle();
	const entt::entity previous = hierarchyComp->previousSibling;
	const entt::entity next = hierarchyComp->nextSibling;

	if (previous != entt::null)
	{
		if (HierarchyComponent* previousHierarchyComp = registry.try_get<HierarchyComponent>(previous))
			previousHierarchyComp->nextSibling = next;
	}
	if (next != entt::null)
	{
		if (HierarchyComponent* nextHierarchyComp = registry.try_get<HierarchyComponent>(next))
			nextHierarchyComp->previousSibling = previous;
	}

	if (hierarchyComp->parent != entt::null)
	{
		HierarchyComponent* parentHierarchyComp = registry.try_get<HierarchyComponent>(hierarchyComp->parent);
		if (parentHierarchyComp && parentHierarchyComp->firstChild == handle)
			parentHierarchyComp->firstChild = next;
	}
	else
	{
		if (scene->m_FirstRoot == handle)
			scene->m_FirstRoot = next;
		if (scene->m_LastRoot == handle)
			scene->m_LastRoot = previous;
	}

	hierarchyComp->parent = entt::null;
	hierarchyComp->previousSibling = entt::null;
	hierarchyComp->nextSibling = entt::null;
}

std::vector<Entity> SceneGraph::GetChildren(Entity entity)
{
	PROFILE_FUNCTION();
	entt::registry& registry = entity.GetScene()->GetRegistry();
	std::vector<Entity> children;
	HierarchyComponent* hierarchyComp = entity.TryGetComponent<HierarchyComponent>();
	if (hierarchyComp != nullptr)
	{
		entt::entity child = hierarchyComp->firstChild;
		while (child != entt::null && registry.valid(child))
		{
			children.emplace_back(Entity(child, entity.GetScene()));
			hierarchyComp = registry.try_get<HierarchyComponent>(child);
			if (hierarchyComp)
				child = hierarchyComp->nextSibling;
		}
	}
	return children;
}

entt::entity SceneGraph::FindEntity(const std::vector<std::string>& path, entt::registry& registry)
{
	PROFILE_FUNCTION();
	auto view = registry.view<NameComponent, HierarchyComponent>();
	for (auto entity : view)
	{
		auto [nameComp, hierarchyComp] = view.get<NameComponent, HierarchyComponent>(entity);
		if (hierarchyComp.parent == entt::null && nameComp.name == path[0])
		{
			if (path.size() == 1)
				return entity;
			else
			{
				size_t i = 1;
				entt::entity child = hierarchyComp.firstChild;
				while (child != entt::null && registry.valid(child) && i < path.size())
				{
					// Fresh references: assigning through nameComp/hierarchyComp would overwrite the root's components
					const NameComponent& childNameComp = registry.get<NameComponent>(child);
					const HierarchyComponent& childHierarchyComp = registry.get<HierarchyComponent>(child);
					if (childNameComp.name == path[i])
					{
						i++;
						if (i == path.size())
							return child;
						child = childHierarchyComp.firstChild;
					}
					else
						child = childHierarchyComp.nextSibling;
				}
			}
		}
	}
	return entt::null;
}

// The highest of the entity and its ancestors with a changed transform, or null if none have changed.
// An ancestor without a transform ends the search, as its children are placed relative to the world.
entt::entity SceneGraph::FindDirtyRoot(entt::registry& registry, entt::entity entity)
{
	entt::entity dirtyRoot = entt::null;
	while (entity != entt::null)
	{
		TransformComponent* transformComp = registry.try_get<TransformComponent>(entity);
		if (transformComp == nullptr)
			break;
		if (transformComp->IsDirty())
			dirtyRoot = entity;

		HierarchyComponent* hierarchyComp = registry.try_get<HierarchyComponent>(entity);
		entity = hierarchyComp != nullptr ? hierarchyComp->parent : entt::null;
	}
	return dirtyRoot;
}

// Recomputes root and everything below it; the root's ancestors must already be up to date
void SceneGraph::UpdateSubtree(entt::registry& registry, entt::entity root, std::vector<entt::entity>& stack)
{
	stack.clear();
	stack.push_back(root);

	while (!stack.empty())
	{
		entt::entity entity = stack.back();
		stack.pop_back();

		HierarchyComponent* hierarchyComp = registry.try_get<HierarchyComponent>(entity);
		if (TransformComponent* transformComp = registry.try_get<TransformComponent>(entity))
		{
			TransformComponent* parentTransformComp = hierarchyComp != nullptr && hierarchyComp->parent != entt::null
				? registry.try_get<TransformComponent>(hierarchyComp->parent) : nullptr;
			if (parentTransformComp != nullptr)
				transformComp->UpdateWorldMatrix(parentTransformComp->GetWorldMatrix());
			else
				transformComp->UpdateWorldMatrix();
		}

		for (entt::entity child = hierarchyComp != nullptr ? hierarchyComp->firstChild : entt::null; child != entt::null;)
		{
			stack.push_back(child);
			HierarchyComponent* childHierarchyComp = registry.try_get<HierarchyComponent>(child);
			child = childHierarchyComp != nullptr ? childHierarchyComp->nextSibling : entt::null;
		}
	}
}

void SceneGraph::MarkDirty(entt::registry& registry, entt::entity entity)
{
	if (TransformComponent* transformComp = registry.try_get<TransformComponent>(entity))
		transformComp->m_Dirty = true;
}

void SceneGraph::UpdateUIWidgetTransform(entt::entity entity, WidgetComponent* widget, HierarchyComponent* hierarchyComp,
	entt::registry& registry, const Matrix4x4& parentWorldOrigin, float parentWidth, float parentHeight,
	float globalScaleX, float globalScaleY, bool rectProvidedByParent)
{
	PROFILE_FUNCTION();

	Vector2f localPos, localSize;

	if (rectProvidedByParent)
	{
		// A Stack/Grid/ScrollBox ancestor already wrote position/size for this widget this frame -
		// anchors are ignored while a widget is under container-managed layout.
		localPos = widget->position;
		localSize = widget->size;
	}
	else
	{
		// parentWidth/Height, and every value here, are reference-resolution pixels - anchors need no
		// scaling (they're fractions), and margins/sizes are authored directly in reference pixels too,
		// exactly matching WidgetComponent's own Set* setters. The only viewport-size-aware step in this
		// whole tree is globalScale, applied once below when building the render matrix.
		float leftAnchorPx = parentWidth * widget->anchorLeft;
		float rightAnchorPx = parentWidth * widget->anchorRight;
		float topAnchorPx = parentHeight * widget->anchorTop;
		float bottomAnchorPx = parentHeight * widget->anchorBottom;

		localPos.x = leftAnchorPx + widget->marginLeft;
		localPos.y = topAnchorPx + widget->marginTop;

		localSize.x = widget->fixedWidth ? widget->size.x : (rightAnchorPx + widget->marginRight) - localPos.x;
		localSize.y = widget->fixedHeight ? widget->size.y : (bottomAnchorPx + widget->marginBottom) - localPos.y;

		widget->position = localPos;
		widget->size = localSize;
	}

	// Origin (translate+rotate, no scale) is what gets passed to children - keeps this widget's
	// pixel-size Scale out of the matrix children compose their own translation against. Stays in
	// reference-resolution space the whole way down; globalScale is applied fresh below, never baked
	// into worldOrigin, or it would compound once per level of nesting.
	//
	// Fixed width/height means literally fixed - the same real screen-pixel size at any resolution -
	// not a reference-resolution size that still scales with the viewport. Pre-dividing by globalScale
	// here cancels out the multiply below, so the rendered size ends up exactly widget->size unscaled.
	// (Position still scales normally, so the widget stays correctly anchored either way.)
	Vector3f renderSize(
		widget->fixedWidth ? localSize.x / globalScaleX : localSize.x,
		widget->fixedHeight ? localSize.y / globalScaleY : localSize.y,
		1.0f);
	Vector3f halfRenderSize(renderSize.x * 0.5f, -renderSize.y * 0.5f, 0.0f);
	Matrix4x4 localOrigin = Matrix4x4::Translate(Vector3f(localPos.x, -localPos.y, 0.0f)) * Matrix4x4::RotateZ(widget->rotation);
	Matrix4x4 worldOrigin = parentWorldOrigin * localOrigin;
	Matrix4x4 globalScale = Matrix4x4::Scale(Vector3f(globalScaleX, globalScaleY, 1.0f));
	Matrix4x4 renderMatrix = globalScale * worldOrigin * Matrix4x4::Translate(halfRenderSize) * Matrix4x4::Scale(renderSize);

	widget->SetWorldOriginMatrix(worldOrigin);
	widget->SetTransformMatrix(renderMatrix);

	bool childrenRectProvided = false;
	if (StackLayoutComponent* stack = registry.try_get<StackLayoutComponent>(entity))
	{
		LayoutStack(*stack, widget, localSize, hierarchyComp, registry);
		childrenRectProvided = true;
	}
	else if (GridLayoutComponent* grid = registry.try_get<GridLayoutComponent>(entity))
	{
		LayoutGrid(*grid, widget, localSize, hierarchyComp, registry);
		childrenRectProvided = true;
	}
	else if (ScrollBoxComponent* scrollBox = registry.try_get<ScrollBoxComponent>(entity))
	{
		LayoutScrollBox(*scrollBox, localSize, hierarchyComp, registry);
		childrenRectProvided = true;
	}

	entt::entity child = hierarchyComp->firstChild;
	while (child != entt::null)
	{
		WidgetComponent* childWidget = registry.try_get<WidgetComponent>(child);
		HierarchyComponent* childHierarchyComp = registry.try_get<HierarchyComponent>(child);
		if (childWidget != nullptr && childHierarchyComp != nullptr && childHierarchyComp->isActive)
		{
			UpdateUIWidgetTransform(child, childWidget, childHierarchyComp, registry, worldOrigin,
				localSize.x, localSize.y, globalScaleX, globalScaleY, childrenRectProvided);
		}
		child = childHierarchyComp != nullptr ? childHierarchyComp->nextSibling : entt::null;
	}
}

void SceneGraph::LayoutStack(const StackLayoutComponent& stack, WidgetComponent* containerWidget, Vector2f containerSize,
	HierarchyComponent* hierarchyComp, entt::registry& registry)
{
	PROFILE_FUNCTION();

	float padLeft = stack.paddingLeft;
	float padTop = stack.paddingTop;
	float padRight = stack.paddingRight;
	float padBottom = stack.paddingBottom;
	float spacingPx = stack.spacing;
	float crossSize = stack.horizontal ? (containerSize.y - padTop - padBottom) : (containerSize.x - padLeft - padRight);

	float cursor = stack.horizontal ? padLeft : padTop;
	bool first = true;

	entt::entity child = hierarchyComp->firstChild;
	while (child != entt::null)
	{
		WidgetComponent* childWidget = registry.try_get<WidgetComponent>(child);
		HierarchyComponent* childHierarchyComp = registry.try_get<HierarchyComponent>(child);
		if (childWidget != nullptr && childHierarchyComp != nullptr && childHierarchyComp->isActive)
		{
			if (!first)
				cursor += spacingPx;
			first = false;

			Vector2f desired = childWidget->size;
			if (stack.horizontal)
			{
				childWidget->position = Vector2f(cursor, padTop);
				childWidget->size = Vector2f(desired.x, stack.stretchCrossAxis ? crossSize : desired.y);
				cursor += childWidget->size.x;
			}
			else
			{
				childWidget->position = Vector2f(padLeft, cursor);
				childWidget->size = Vector2f(stack.stretchCrossAxis ? crossSize : desired.x, desired.y);
				cursor += childWidget->size.y;
			}
		}
		child = childHierarchyComp != nullptr ? childHierarchyComp->nextSibling : entt::null;
	}

	// Auto-size the stack's own main axis to fit its content (matching Godot's VBox/HBoxContainer) -
	// besides being generally expected, this is what lets a Stack inside a ScrollBox report a meaningful
	// contentSize (see LayoutScrollBox) instead of being stuck at whatever size it last had.
	if (stack.horizontal)
		containerWidget->size.x = cursor + padRight;
	else
		containerWidget->size.y = cursor + padBottom;
}

void SceneGraph::LayoutGrid(const GridLayoutComponent& grid, WidgetComponent* containerWidget, Vector2f containerSize,
	HierarchyComponent* hierarchyComp, entt::registry& registry)
{
	PROFILE_FUNCTION();

	int columns = std::max(1, grid.columns);
	float padLeft = grid.paddingLeft;
	float padTop = grid.paddingTop;
	float padRight = grid.paddingRight;
	float padBottom = grid.paddingBottom;
	float gapX = grid.cellSpacing.x;
	float gapY = grid.cellSpacing.y;
	float cellWidth = (containerSize.x - padLeft - padRight - (columns - 1) * gapX) / columns;

	std::vector<entt::entity> children;
	entt::entity c = hierarchyComp->firstChild;
	while (c != entt::null)
	{
		HierarchyComponent* childHierarchyComp = registry.try_get<HierarchyComponent>(c);
		if (registry.try_get<WidgetComponent>(c) != nullptr && childHierarchyComp != nullptr && childHierarchyComp->isActive)
			children.push_back(c);
		c = childHierarchyComp != nullptr ? childHierarchyComp->nextSibling : entt::null;
	}

	if (children.empty())
	{
		containerWidget->size.y = padTop + padBottom;
		return;
	}

	int rows = (int)((children.size() + columns - 1) / columns);
	std::vector<float> rowHeights(rows, grid.fixedRowHeight > 0.0f ? grid.fixedRowHeight : 0.0f);
	if (grid.fixedRowHeight <= 0.0f)
	{
		for (size_t i = 0; i < children.size(); i++)
		{
			WidgetComponent* childWidget = registry.try_get<WidgetComponent>(children[i]);
			rowHeights[i / columns] = std::max(rowHeights[i / columns], childWidget->size.y);
		}
	}

	float y = padTop;
	for (int row = 0; row < rows; row++)
	{
		float x = padLeft;
		for (int col = 0; col < columns; col++)
		{
			size_t idx = (size_t)row * columns + col;
			if (idx >= children.size())
				break;

			WidgetComponent* childWidget = registry.try_get<WidgetComponent>(children[idx]);
			childWidget->position = Vector2f(x, y);
			if (grid.uniformCellSize)
				childWidget->size = Vector2f(cellWidth, rowHeights[row]);
			x += cellWidth + gapX;
		}
		y += rowHeights[row] + gapY;
	}

	// Auto-size the grid's own height to fit its rows (see LayoutStack for why) - width stays whatever
	// the grid's own anchors/fixedWidth already gave it, since column width is derived from that.
	containerWidget->size.y = y - gapY + padBottom;
}

void SceneGraph::LayoutScrollBox(ScrollBoxComponent& scrollBox, Vector2f containerSize, HierarchyComponent* hierarchyComp,
	entt::registry& registry)
{
	PROFILE_FUNCTION();

	float maxScrollX = std::max(0.0f, scrollBox.contentSize.x - containerSize.x);
	float maxScrollY = std::max(0.0f, scrollBox.contentSize.y - containerSize.y);
	scrollBox.scrollOffset.x = scrollBox.horizontalScroll ? std::clamp(scrollBox.scrollOffset.x, 0.0f, maxScrollX) : 0.0f;
	scrollBox.scrollOffset.y = scrollBox.verticalScroll ? std::clamp(scrollBox.scrollOffset.y, 0.0f, maxScrollY) : 0.0f;

	entt::entity child = hierarchyComp->firstChild;
	if (child != entt::null)
	{
		if (WidgetComponent* childWidget = registry.try_get<WidgetComponent>(child))
		{
			childWidget->position = Vector2f(-scrollBox.scrollOffset.x, -scrollBox.scrollOffset.y);
			scrollBox.contentSize = childWidget->size;
		}
	}
}
