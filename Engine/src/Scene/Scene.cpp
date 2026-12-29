#include "Scene.h"
#include "Entity.h"

#include "Components.h"
#include "Renderer/Renderer2D.h"
#include "Renderer/Renderer.h"

#include "Scene/SceneManager.h"

#include "Events/SceneEvent.h"
#include "TinyXml2/tinyxml2.h"

#include "SceneSerializer.h"
#include "SceneGraph.h"
#include "Scripting/Lua/LuaManager.h"
#include "Scripting/Lua/LuaCoroutines.h"
#include "AI/Pathfinding.h"
#include "Physics/HitResult2D.h"
#include "Physics/PhysicsEngine2D.h"
#include "Scene/Systems/AnimationSystem.h"
#include "Scene/Systems/AudioSystem.h"
#include "Scene/Systems/BehaviourTreeSystem.h"
#include "Scene/Systems/PhysicsSystem.h"
#include "Scene/Systems/PhysicsSyncSystem.h"
#include "Scene/Systems/SceneSystem.h"
#include "Scene/Systems/ScriptSystem.h"
#include "Scene/Systems/StateMachineSystem.h"
#include "Scene/Systems/WorldTransformSystem.h"

#include "Input/Input.h"
#include "Core/Application.h"
#include "Math/MathUtils.h"
#include "Asset/Asset.h"
#include "Asset/Material.h"
#include "Input/MouseButtonCodes.h"
#include "Logging/Instrumentor.h"
#include "Logging/Logger.h"
#include "Renderer/RendererAPI.h"
#include "Scene/AssetManager.h"
#include "Scene/YSort.h"
#include "Utilities/StringUtils.h"
#include "math/Quaternion.h"
#include "Asset/SpriteSheet.h"
#include "Asset/Tileset.h"

#include <algorithm>
#include <cstddef>
#include <exception>
#include <iostream>
#include <system_error>
#include <utility>

Scene::Scene(const std::filesystem::path& filepath)
	:m_Filepath(filepath)
{
	m_Registry.on_construct<IDComponent>().connect<&Scene::OnIDAdded>(this);
	m_Registry.on_destroy<IDComponent>().connect<&Scene::OnIDRemoved>(this);

	auto& [animation, scripts, behaviourTrees, stateMachines, audio, physics, worldTransforms, physicsSync] = m_Systems;
	animation = CreateScope<AnimationSystem>(*this);
	scripts = CreateScope<ScriptSystem>(*this);
	behaviourTrees = CreateScope<BehaviourTreeSystem>(*this);
	stateMachines = CreateScope<StateMachineSystem>(*this);
	audio = CreateScope<AudioSystem>(*this);
	physics = CreateScope<PhysicsSystem>(*this);
	worldTransforms = CreateScope<WorldTransformSystem>(*this);
	physicsSync = CreateScope<PhysicsSyncSystem>(*this);

	// Start, and stop in reverse:
	//   scripts          OnCreate, before the physics world exists
	//   behaviourTrees   bound once scripts have run OnCreate
	//   stateMachines    bound after behaviour trees
	//   physics          creates the world from the transforms OnCreate left
	//   audio            needs nothing from the others
	m_StartOrder = { scripts.get(), behaviourTrees.get(), stateMachines.get(), physics.get(), audio.get() };

	// Entities instantiated while running:
	//   physics          first, as creating bodies unparents them, which the others' walk below the roots sees
	//   the rest         as at start
	m_AddedOrder = { physics.get(), scripts.get(), behaviourTrees.get(), stateMachines.get(), audio.get() };

	// Each frame:
	//   physics          draws bodies between steps first, so everything after sees this frame's poses
	//   animation        moves sprites to this frame's cell, then sends its events to scripts
	//   scripts          OnUpdate, then input actions
	//   behaviourTrees   see what scripts changed this frame
	//   stateMachines    see what behaviour trees changed this frame
	//   audio            last, so sounds play from this frame's positions with this frame's commands
	m_UpdateOrder = { physics.get(), animation.get(), scripts.get(), behaviourTrees.get(), stateMachines.get(), audio.get() };

	// Each fixed step:
	//   physics          pushes the transforms that moved, steps Box2D and reads the bodies' poses back
	//   worldTransforms  so scripts see the new poses in world space
	//   scripts          OnFixedUpdate, then this step's contacts
	//   physicsSync      drops ended contacts
	m_FixedUpdateOrder = { physics.get(), worldTransforms.get(), scripts.get(), physicsSync.get() };
}

/* ------------------------------------------------------------------------------------------------------------------ */

Scene::~Scene()
{
	m_Registry.on_construct<IDComponent>().disconnect(this);
	m_Registry.on_destroy<IDComponent>().disconnect(this);
	Pathfinding::ClearCache(this);
	LuaManager::CleanUp();
}

/* ------------------------------------------------------------------------------------------------------------------ */

void Scene::OnIDAdded(entt::registry& registry, entt::entity entity)
{
	IDComponent& idComponent = registry.get<IDComponent>(entity);
	if (idComponent.ID.IsNil())
		idComponent.ID = Uuid();

	auto [existing, added] = m_EntitiesByID.try_emplace(idComponent.ID, entity);
	if (!added)
	{
		const NameComponent* name = registry.try_get<NameComponent>(existing->second);
		ENGINE_WARN("ID {0} is already used by {1}, the new entity gets a new one", idComponent.ID.to_string(), name ? name->name : "another entity");
		do
			idComponent.ID = Uuid();
		while (!m_EntitiesByID.try_emplace(idComponent.ID, entity).second);
	}
}

void Scene::OnIDRemoved(entt::registry& registry, entt::entity entity)
{
	auto found = m_EntitiesByID.find(registry.get<IDComponent>(entity).ID);
	if (found != m_EntitiesByID.end() && found->second == entity)
		m_EntitiesByID.erase(found);
}

void Scene::SwapIDs(Entity a, Entity b)
{
	Uuid& idA = a.GetComponent<IDComponent>().ID;
	Uuid& idB = b.GetComponent<IDComponent>().ID;
	std::swap(idA, idB);
	m_EntitiesByID[idA] = a.GetHandle();
	m_EntitiesByID[idB] = b.GetHandle();
}

/* ------------------------------------------------------------------------------------------------------------------ */

Entity Scene::CreateEntity(const std::string& name)
{
	return CreateEntity(Uuid(), name);
}

/* ------------------------------------------------------------------------------------------------------------------ */

Entity Scene::CreateEntity(Uuid id, const std::string& name, entt::entity hint)
{
	PROFILE_FUNCTION();
	Entity entity(m_Registry.create(hint), this, name);
	entity.AddComponent<IDComponent>(id);
	entity.AddComponent<NameComponent>(name.empty() ? "Unnamed Entity" : name);
	entity.AddComponent<HierarchyComponent>();
	SceneGraph::AppendRoot(entity);
	m_Dirty = true;
	return entity;
}

std::vector<Entity> Scene::InstantiateScene(const Ref<Scene> prefab, const Vector3f& position)
{
	PROFILE_FUNCTION();
	std::vector<Entity> roots = CloneEntities(SceneGraph::GetRoots(*prefab));
	for (Entity root : roots)
	{
		if (TransformComponent* transformComp = root.TryGetComponent<TransformComponent>(); transformComp)
			transformComp->SetPosition(transformComp->GetPosition() + position);
	}
	StartRuntimeState(roots);
	return roots;
}

/* ------------------------------------------------------------------------------------------------------------------ */

Entity Scene::InstantiateEntity(const Entity prefab, const Vector3f& position)
{
	PROFILE_FUNCTION();
	std::vector<Entity> copies = CloneEntities({ prefab });
	if (copies.empty())
		return Entity();
	Entity newEntity = copies.front();

	if (TransformComponent* transformComp = newEntity.TryGetComponent<TransformComponent>(); transformComp)
		transformComp->SetPosition(transformComp->GetPosition() + position);

	StartRuntimeState(copies);
	return newEntity;
}

/* ------------------------------------------------------------------------------------------------------------------ */

std::vector<Entity> Scene::CloneEntities(const std::vector<Entity>& sources)
{
	PROFILE_FUNCTION();
	return SceneSerializer::CopyEntities(this, sources);
}

/* ------------------------------------------------------------------------------------------------------------------ */

void Scene::StartRuntimeState(const std::vector<Entity>& roots)
{
	PROFILE_FUNCTION();
	if (!m_IsRunning)
		return;

	// Collected first, as physics unparents rigid bodies, which would then be missed by the walks below the roots
	std::vector<Entity> added = roots;
	for (size_t i = 0; i < added.size(); ++i)
	{
		std::vector<Entity> children = SceneGraph::GetChildren(added[i]);
		added.insert(added.end(), children.begin(), children.end());
	}

	std::vector<Entity> current = roots;
	for (SceneSystem* system : m_AddedOrder)
	{
		system->OnEntitiesAdded(current);
		// Any added entity that is now a root is walked from too
		for (size_t i = roots.size(); i < added.size(); ++i)
		{
			if (added[i].GetParent() || std::find(current.begin(), current.end(), added[i]) != current.end())
				continue;
			current.push_back(added[i]);
		}
	}
}

bool Scene::RemoveEntity(Entity& entity)
{
	PROFILE_FUNCTION();
	if (entity.BelongsToScene(this))
	{
		if (entity.HasComponent<LuaScriptComponent>())
		{
			LuaManager::GetSignalBus().Disconnect(entity);
		}
		if (m_IsUpdating) {
			if (!m_Registry.any_of<DestroyMarker>(entity))
				m_Registry.emplace<DestroyMarker>(entity);
		}
		else
			SceneGraph::Remove(entity);
		return true;
	}
	return false;
}

/* ------------------------------------------------------------------------------------------------------------------ */

Entity Scene::DuplicateEntity(Entity entity, Entity parent)
{
	PROFILE_FUNCTION();
	std::vector<Entity> copies = CloneEntities({ entity });
	if (copies.empty())
		return Entity();
	PlaceCopy(copies.front(), parent ? parent : entity.GetParent());
	StartRuntimeState(copies);
	return copies.front();
}

std::vector<Entity> Scene::DuplicateEntities(const std::vector<Entity>& entities)
{
	PROFILE_FUNCTION();
	std::vector<Entity> copies = CloneEntities(entities);
	for (size_t i = 0; i < copies.size() && i < entities.size(); ++i)
		PlaceCopy(copies[i], Entity(entities[i]).GetParent());
	StartRuntimeState(copies);
	return copies;
}

void Scene::PlaceCopy(Entity copy, Entity parent)
{
	if (!parent)
		return;

	SceneGraph::Reparent(copy, parent);
	SceneGraph::UpdateWorldTransform(m_Registry, copy);
	TransformComponent* transformComp = copy.TryGetComponent<TransformComponent>();

	// While running, physics bodies are unparented, as at runtime start: keep the copy where it is in the world
	PhysicsEngine2D* physics = GetSystem<PhysicsSystem>().GetEngine();
	if (physics && transformComp && physics->HasPhysicsComponents(copy))
	{
		Vector3f position, scale;
		Quaternion rotation;
		// Keeping the scale's signs leaves a mirrored copy's values as they were
		const bool hasRotation = transformComp->GetWorldMatrix().Decompose(position, rotation, scale, transformComp->GetScale());
		SceneGraph::Unparent(copy);
		transformComp->SetPosition(position);
		if (hasRotation)
			transformComp->SetRotation(rotation);
		transformComp->SetScale(scale);
	}
}

/* ------------------------------------------------------------------------------------------------------------------ */

void Scene::OnRuntimeStart(bool createSnapshot)
{
	PROFILE_FUNCTION();

	// Lets SceneManager::ChangeScene() defer instead of destroying this Scene mid-iteration.
	m_IsUpdating = true;
	LuaManager::StartWatchdog();

	ENGINE_DEBUG("Runtime Start");
	if (m_Dirty)
		Save();

	m_HoveredWidget = entt::null;
	m_PressedWidget = entt::null;

	if (createSnapshot)
	{
		m_Snapshot = CreateScope<tinyxml2::XMLDocument>();
		SceneSerializer::WriteSnapshot(this, *m_Snapshot);
	}

	// A rate changed in the project settings takes effect from here
	Application::Get().ApplyFixedUpdateRate();
	for (SceneSystem* system : m_StartOrder)
		system->OnRuntimeStart();

	m_IsRunning = true;

	LuaManager::StopWatchdog();
	m_IsUpdating = false;
}

/* ------------------------------------------------------------------------------------------------------------------ */

void Scene::OnRuntimePause()
{
}

/* ------------------------------------------------------------------------------------------------------------------ */

void Scene::OnRuntimeStop()
{
	PROFILE_FUNCTION();

	m_IsRunning = false;
	Pathfinding::ClearCache(this);

	for (auto system = m_StartOrder.rbegin(); system != m_StartOrder.rend(); ++system)
		(*system)->OnRuntimeStop();

	if (m_Snapshot)
	{
		ENGINE_DEBUG("Runtime End");
		// So the restored components find their assets loaded, instead of reading them from disk again
		std::vector<Ref<Asset>> loadedAssets = AssetManager::HoldLoadedAssets();
		m_Registry.clear();
		m_FirstRoot = entt::null;
		m_LastRoot = entt::null;
		SceneSerializer::ReadSnapshot(this, *m_Snapshot);
		m_Snapshot.reset();
	}

	// Restored cameras carry the aspect ratio from when the runtime started, not the current viewport
	if (m_ViewportWidth > 0 && m_ViewportHeight > 0)
		OnViewportResize(m_ViewportWidth, m_ViewportHeight);

	m_HoveredWidget = entt::null;
	m_PressedWidget = entt::null;

	m_Dirty = false;
	AssetManager::CleanUp();
	Renderer::ClearPostProcessEffects();
}

/* ------------------------------------------------------------------------------------------------------------------ */

std::vector<Lighting::SceneLight> Scene::GatherLights()
{
	std::vector<Lighting::SceneLight> lights;

	// Shines along the entity's world -Z, so a flipped parent flips it as it flips the entity
	auto place = [](Lighting::SceneLight& light, const TransformComponent& transformComp)
		{
			const Matrix4x4& world = transformComp.GetWorldMatrix();
			light.position = world.ExtractTranslation();
			const Vector3f forward(-world(0, 2), -world(1, 2), -world(2, 2));
			if (forward.Magnitude() > 1e-6f)
				light.direction = forward.GetNormalized();
		};

	auto directionalView = m_Registry.view<TransformComponent, DirectionalLightComponent>(entt::exclude<HiddenInHierarchyMarker>);
	for (auto entity : directionalView)
	{
		auto&& [transformComp, lightComp] = directionalView.get(entity);
		Lighting::SceneLight& light = lights.emplace_back();
		light.type = Lighting::LightType::Directional;
		place(light, transformComp);
		light.colour = lightComp.colour;
		light.intensity = lightComp.intensity;
	}

	auto pointView = m_Registry.view<TransformComponent, PointLightComponent>(entt::exclude<HiddenInHierarchyMarker>);
	for (auto entity : pointView)
	{
		auto&& [transformComp, lightComp] = pointView.get(entity);
		Lighting::SceneLight& light = lights.emplace_back();
		light.type = Lighting::LightType::Point;
		place(light, transformComp);
		light.colour = lightComp.colour;
		light.intensity = lightComp.intensity;
		light.range = lightComp.range;
	}

	auto spotView = m_Registry.view<TransformComponent, SpotLightComponent>(entt::exclude<HiddenInHierarchyMarker>);
	for (auto entity : spotView)
	{
		auto&& [transformComp, lightComp] = spotView.get(entity);
		Lighting::SceneLight& light = lights.emplace_back();
		light.type = Lighting::LightType::Spot;
		place(light, transformComp);
		light.colour = lightComp.colour;
		light.intensity = lightComp.intensity;
		light.range = lightComp.range;
		light.innerAngle = lightComp.GetClampedInnerAngle();
		light.outerAngle = lightComp.GetClampedOuterAngle();
	}

	return lights;
}

/* ------------------------------------------------------------------------------------------------------------------ */

// While the scene runs, the rope's pieces from the physics world; otherwise laid out as it starts, sagging or short
static std::vector<std::vector<Vector2f>> GetRopePieces(Scene& scene, entt::entity entity, const Matrix4x4& world, Rope2DComponent& ropeComp)
{
	if (scene.GetSystem<PhysicsSystem>().GetEngine())
		return ropeComp.GetPoints(scene);

	// The other end: a free end's point is in this entity's space, a tied end's in the connected entity's, or the world's
	entt::registry& registry = scene.GetRegistry();
	Vector2f end = ropeComp.connectedAnchor;
	const Matrix4x4* endSpace = nullptr;
	if (ropeComp.freeEnd)
		endSpace = &world;
	else
	{
		entt::entity connected = entt::null;
		if (ropeComp.connectedEntity.IsSet())
		{
			connected = ropeComp.connectedEntity.Resolve(&scene).GetHandle();
			if (connected == entt::null)
				return {};
		}
		else if (const HierarchyComponent* hierarchyComp = registry.try_get<HierarchyComponent>(entity);
			hierarchyComp && hierarchyComp->parent != entt::null && registry.any_of<RigidBody2DComponent, TilemapComponent>(hierarchyComp->parent))
			connected = hierarchyComp->parent;
		if (const TransformComponent* connectedTransform = connected != entt::null ? registry.try_get<TransformComponent>(connected) : nullptr)
			endSpace = &connectedTransform->GetWorldMatrix();
	}
	if (endSpace)
		end = Vector2f(*endSpace * Vector3f(end.x, end.y, 0.0f));
	const Vector2f start(world * Vector3f(ropeComp.anchor.x, ropeComp.anchor.y, 0.0f));

	Vector2f span = end - start;
	const float distance = span.Magnitude();
	const float length = ropeComp.length > 0.0f ? ropeComp.length : distance;
	if (length <= 1e-6f)
		return {};
	// A free end hangs straight towards its point, or along gravity if that's at the anchor
	if (ropeComp.freeEnd)
	{
		Vector2f direction = distance > 1e-6f ? span * (1.0f / distance) : scene.GetGravity().GetNormalized();
		if (direction.SqrMagnitude() == 0.0f)
			direction = Vector2f(0.0f, -1.0f);
		end = start + direction * length;
	}
	// Fewer points than a long rope has segments still draw the same curve
	return { Rope2DComponent::Lay(start, end, length, std::clamp(ropeComp.segments, 1, 100), scene.GetGravity()) };
}

void Scene::Render(const Matrix4x4& cameraTransform, const Matrix4x4& projection, ViewportShadingMode shading)
{
	PROFILE_FUNCTION();

	// Billboards turn to point at the camera rendering this view, leaving their own transform alone

	// Orthographic projections have no perspective divide, so their bottom row is (0, 0, 0, 1)
	const bool orthographic = projection(3, 3) == 1.0f;

	// A rotation whose +Z points at the camera, or back along its view when orthographic; upright only turns around the world Y axis
	auto pointAtCamera = [orthographic](const Vector3f& position, const Matrix4x4& camera, bool upright)
		{
			Vector3f toCamera = orthographic ? Vector3f(camera(0, 2), camera(1, 2), camera(2, 2)) : camera.ExtractTranslation() - position;
			Vector3f up = upright ? Vector3f(0.0f, 1.0f, 0.0f) : Vector3f(camera(0, 1), camera(1, 1), camera(2, 1));
			if (upright)
				toCamera.y = 0.0f;

			Vector3f right = Vector3f::Cross(up, toCamera);
			if (toCamera.Magnitude() < 1e-6f || right.Magnitude() < 1e-6f)
			{
				// Camera directly on or above the billboard: line up with the camera instead
				Matrix4x4 rotation = camera;
				rotation.m[0][3] = rotation.m[1][3] = rotation.m[2][3] = 0.0f;
				return rotation;
			}

			Vector3f forward = toCamera.GetNormalized();
			right.Normalize();
			up = Vector3f::Cross(forward, right);

			Matrix4x4 rotation;
			rotation.m[0][0] = right.x;		rotation.m[0][1] = up.x;	rotation.m[0][2] = forward.x;
			rotation.m[1][0] = right.y;		rotation.m[1][1] = up.y;	rotation.m[1][2] = forward.y;
			rotation.m[2][0] = right.z;		rotation.m[2][1] = up.z;	rotation.m[2][2] = forward.z;
			return rotation;
		};

	auto billboardView = m_Registry.view<TransformComponent, BillboardComponent>();
	for (auto entity : billboardView)
	{
		auto&& [transformComp, billboardComp] = billboardView.get(entity);

		Vector3f position = transformComp.GetWorldPosition();

		// The entity's own rotation applies on top, e.g. 180 degrees around Y to show its back
		bool upright = billboardComp.orientation == BillboardComponent::Orientation::WorldUp;
		Matrix4x4 facing = pointAtCamera(position, cameraTransform, upright);
		Matrix4x4 localRotation = Matrix4x4::Rotate(transformComp.GetRotation());
		transformComp.OverrideWorldMatrix(Matrix4x4::Translate(position) * facing * localRotation * Matrix4x4::Scale(transformComp.GetWorldMatrix().ExtractScale()));
	}

	if (RendererAPI::GetAPI() == RendererAPI::API::None)
		return;

	Renderer::BeginScene(cameraTransform, projection);
	Renderer::SetLights(GatherLights(), m_Lighting, shading);
	const YSort::View ySortView = YSort::ViewOf(cameraTransform, projection);

	auto spriteGroup = m_Registry.view<TransformComponent, SpriteComponent>(entt::exclude<HiddenInHierarchyMarker>);
	for (auto entity : spriteGroup)
	{
		auto&& [transformComp, spriteComp] = spriteGroup.get(entity);
		if (spriteComp.ySort)
			Renderer2D::DrawSprite(YSort::SortQuad(ySortView, transformComp.GetWorldMatrix()), spriteComp, (int)entity);
		else
			Renderer2D::DrawSprite(transformComp.GetWorldMatrix(), spriteComp, (int)entity);
	}

	auto animatedSpriteGroup = m_Registry.view<TransformComponent, AnimatedSpriteComponent>(entt::exclude<HiddenInHierarchyMarker>);
	for (auto entity : animatedSpriteGroup)
	{
		auto&& [transformComp, spriteComp] = animatedSpriteGroup.get(entity);
		if (spriteComp.spriteSheet && spriteComp.spriteSheet->GetSubTexture()) {
			spriteComp.spriteSheet->GetSubTexture()->SetCurrentCell(spriteComp.currentFrame);
			const Matrix4x4 world = spriteComp.ySort ? YSort::SortQuad(ySortView, transformComp.GetWorldMatrix()) : transformComp.GetWorldMatrix();
			Renderer2D::DrawQuad(world, spriteComp.spriteSheet->GetSubTexture(), spriteComp.spriteSheet->GetFilterMethod(),
				spriteComp.spriteSheet->GetWrapMethod(), spriteComp.tint, (int)entity);
		}
	}

	auto circleGroup = m_Registry.view<TransformComponent, CircleRendererComponent>(entt::exclude<HiddenInHierarchyMarker>);
	for (auto entity : circleGroup)
	{
		auto&& [transformComp, circleComp] = circleGroup.get(entity);
		Renderer2D::DrawCircle(transformComp.GetWorldMatrix(), circleComp, (int)entity);
	}

	auto ropeGroup = m_Registry.view<TransformComponent, Rope2DComponent>(entt::exclude<HiddenInHierarchyMarker>);
	for (auto entity : ropeGroup)
	{
		auto&& [transformComp, ropeComp] = ropeGroup.get(entity);
		const Matrix4x4& world = transformComp.GetWorldMatrix();
		const float z = world.ExtractTranslation().z;
		// The texture keeps its shape, its height fitted to the rope's width
		const float textureLength = ropeComp.texture && ropeComp.texture->GetHeight() > 0
			? ropeComp.width * (float)ropeComp.texture->GetWidth() / (float)ropeComp.texture->GetHeight() : 1.0f;
		std::vector<Vector3f> points;
		for (const std::vector<Vector2f>& piece : GetRopePieces(*this, entity, world, ropeComp))
		{
			points.clear();
			for (const Vector2f& point : piece)
				points.emplace_back(point.x, point.y, z);
			if (ropeComp.texture)
				Renderer2D::DrawPolyline(points, ropeComp.width, ropeComp.texture, textureLength, ropeComp.colour, false, Renderer2D::LineWidth::World, (int)entity);
			else
				Renderer2D::DrawPolyline(points, ropeComp.width, ropeComp.colour, false, Renderer2D::LineWidth::World, (int)entity);
		}
	}

	auto textGroup = m_Registry.view<TransformComponent, TextComponent>(entt::exclude<HiddenInHierarchyMarker>);
	for (auto entity : textGroup)
	{
		auto&& [transformComp, textComp] = textGroup.get(entity);
		Renderer2D::DrawString(transformComp.GetWorldMatrix(), textComp, (int)entity);
	}

	auto staticMeshGroup = m_Registry.view<TransformComponent, StaticMeshComponent>(entt::exclude<HiddenInHierarchyMarker>);
	for (auto entity : staticMeshGroup)
	{
		auto&& [transformComp, staticMeshComp] = staticMeshGroup.get(entity);
		if (!staticMeshComp.mesh || !staticMeshComp.mesh->GetMesh())
			continue;

		// A missing mesh is a checker cube, whatever its overrides
		if (staticMeshComp.mesh->IsMissing())
			Renderer::Submit(staticMeshComp.mesh->GetMesh(), transformComp.GetWorldMatrix(), (int)entity);
		else
			Renderer::Submit(staticMeshComp.mesh->GetMesh(), staticMeshComp.materialOverrides, transformComp.GetWorldMatrix(), (int)entity);
	}

	auto primitiveGroup = m_Registry.view<TransformComponent, PrimitiveComponent>();
	for (auto entity : primitiveGroup)
	{
		auto&& [transformComp, primitiveComp] = primitiveGroup.get(entity);
		if (primitiveComp.needsUpdating)
			primitiveComp.SetType(primitiveComp.type);
		if (m_Registry.all_of<HiddenInHierarchyMarker>(entity))
			continue;
		Renderer::Submit(primitiveComp.mesh, primitiveComp.material, transformComp.GetWorldMatrix(), (int)entity);
	}

	auto tilemapGroup = m_Registry.view<TransformComponent, TilemapComponent>();
	for (auto entity : tilemapGroup)
	{
		auto&& [transformComp, tilemapComp] = tilemapGroup.get(entity);
		if (tilemapComp.meshChanged)
			tilemapComp.Rebuild();
		tilemapComp.UpdateRebuild();
		if (m_Registry.all_of<HiddenInHierarchyMarker>(entity) || !tilemapComp.visible)
			continue;
		if (tilemapComp.tileset && tilemapComp.mesh)
		{
			// Follow the tileset's current sampling, so edits apply without a rebuild
			Material::TextureSampling& sampling = tilemapComp.mesh->GetMaterials()[0]->GetTextureSampling(0);
			sampling.filterMethod = tilemapComp.tileset->GetFilterMethod();
			sampling.wrapMethod = tilemapComp.tileset->GetWrapMethod();
			const Matrix4x4& world = transformComp.GetWorldMatrix();
			Renderer::Submit(tilemapComp.mesh, tilemapComp.meshYSorted ? YSort::SortMesh(ySortView, world) : world, (int)entity);
		}
	}

	GetSystem<PhysicsSystem>().OnRender();

	Renderer::EndScene();
}

/* ------------------------------------------------------------------------------------------------------------------ */

void Scene::Render()
{
	PROFILE_FUNCTION();

	Matrix4x4 view;
	Matrix4x4 projection;

	Entity cameraEntity = GetPrimaryCameraEntity();

	if (cameraEntity)
	{
		auto [cameraComp, transformComp] = cameraEntity.GetComponents<CameraComponent, TransformComponent>();
		view = Matrix4x4::Translate(transformComp.GetWorldPosition()) * Matrix4x4::Rotate(transformComp.GetWorldRotation());
		projection = cameraComp.camera.GetProjectionMatrix();
	}

	Render(view, projection);
}

void Scene::RenderUI(uint32_t canvasWidth, uint32_t canvasHeight)
{
	SceneGraph::TraverseUI(m_Registry, canvasWidth, canvasHeight);

	if (RendererAPI::GetAPI() == RendererAPI::API::None)
		return;

	float halfWidth = canvasWidth / 2.0f;
	float halfHeight = canvasHeight / 2.0f;
	Renderer::BeginScene(Matrix4x4::Translate(Vector3f(halfWidth, -halfHeight, 0.0f)), Matrix4x4::OrthographicRH(-halfWidth, halfWidth, -halfHeight, halfHeight, -1, 1.0f));

	// Draw in the same order HitTestUI resolves topmost-hit from (Canvas -> firstChild -> nextSibling),
	// so what's visually on top is also what's clickable on top.
	std::vector<entt::entity> drawOrder;
	SceneGraph::CollectUIDrawOrder(m_Registry, drawOrder);

	for (entt::entity entity : drawOrder)
	{
		ButtonComponent* buttonComp = m_Registry.try_get<ButtonComponent>(entity);
		if (buttonComp == nullptr)
			continue;

		WidgetComponent& widgetComp = m_Registry.get<WidgetComponent>(entity);

		switch (widgetComp.state)
		{
		case WidgetComponent::WidgetState::normal:
			Renderer2D::DrawQuad(widgetComp.GetTransformMatrix(), buttonComp->normalTexture, buttonComp->normalFilterMethod, buttonComp->normalWrapMethod, buttonComp->normalTint, (int)entity);
			break;
		case WidgetComponent::WidgetState::hovered:
			Renderer2D::DrawQuad(widgetComp.GetTransformMatrix(), buttonComp->hoveredTexture, buttonComp->hoveredFilterMethod, buttonComp->hoveredWrapMethod, buttonComp->hoveredTint, (int)entity);
			break;
		case WidgetComponent::WidgetState::clicked:
			Renderer2D::DrawQuad(widgetComp.GetTransformMatrix(), buttonComp->clickedTexture, buttonComp->clickedFilterMethod, buttonComp->clickedWrapMethod, buttonComp->clickedTint, (int)entity);
			break;
		case WidgetComponent::WidgetState::disabled:
			Renderer2D::DrawQuad(widgetComp.GetTransformMatrix(), buttonComp->disabledTexture, buttonComp->disabledFilterMethod, buttonComp->disabledWrapMethod, buttonComp->disabledTint, (int)entity);
			break;
		default:
			break;
		}
	}

	Renderer::EndScene();
}

void Scene::UpdateUIInput(Vector2f mousePosition, uint32_t canvasWidth, uint32_t canvasHeight)
{
	PROFILE_FUNCTION();

	SceneGraph::TraverseUI(m_Registry, canvasWidth, canvasHeight);
	entt::entity hit = SceneGraph::HitTestUI(m_Registry, mousePosition, (float)canvasWidth, (float)canvasHeight);

	if (m_HoveredWidget != entt::null && m_HoveredWidget != hit && m_Registry.valid(m_HoveredWidget))
	{
		WidgetComponent* widget = m_Registry.try_get<WidgetComponent>(m_HoveredWidget);
		if (widget != nullptr && !widget->disabled)
		{
			widget->state = WidgetComponent::WidgetState::normal;
			if (LuaScriptComponent* script = m_Registry.try_get<LuaScriptComponent>(m_HoveredWidget))
				script->OnUnHovered();
		}
	}

	entt::entity previousHovered = m_HoveredWidget;
	m_HoveredWidget = hit;

	if (hit != entt::null)
	{
		WidgetComponent& widget = m_Registry.get<WidgetComponent>(hit);
		if (widget.disabled)
		{
			widget.state = WidgetComponent::WidgetState::disabled;
		}
		else
		{
			if (hit != previousHovered)
			{
				if (LuaScriptComponent* script = m_Registry.try_get<LuaScriptComponent>(hit))
					script->OnHovered();
			}
			widget.state = (m_PressedWidget == hit && Input::IsMouseButtonPressed(MOUSE_BUTTON_LEFT))
				? WidgetComponent::WidgetState::clicked
				: WidgetComponent::WidgetState::hovered;
		}
	}

	if (Input::IsMouseJustPressed(MOUSE_BUTTON_LEFT) && hit != entt::null && !m_Registry.get<WidgetComponent>(hit).disabled)
	{
		m_PressedWidget = hit;
		if (LuaScriptComponent* script = m_Registry.try_get<LuaScriptComponent>(hit))
			script->OnPressed();
	}

	if (Input::IsMouseButtonReleased(MOUSE_BUTTON_LEFT) && m_PressedWidget != entt::null)
	{
		// Press and release over the same widget = a completed click; releasing elsewhere cancels it -
		// standard button semantics.
		if (m_PressedWidget == hit)
		{
			if (LuaScriptComponent* script = m_Registry.try_get<LuaScriptComponent>(m_PressedWidget))
				script->OnReleased();
		}
		m_PressedWidget = entt::null;
	}
}

/* ------------------------------------------------------------------------------------------------------------------ */

void Scene::OnUpdate(float deltaTime)
{
	PROFILE_FUNCTION();

	m_IsUpdating = true;
	LuaManager::StartWatchdog();
	Lua::AdvanceCoroutineFrame();

	for (SceneSystem* system : m_UpdateOrder)
		system->OnUpdate(deltaTime);

	RunDeferredActions();
	DestroyMarkedEntities();

	LuaManager::StopWatchdog();
	m_IsUpdating = false;
}

/* ------------------------------------------------------------------------------------------------------------------ */

void Scene::OnFixedUpdate()
{
	PROFILE_FUNCTION();

	m_IsUpdating = true;
	LuaManager::StartWatchdog();
	Lua::AdvanceCoroutineFixedStep();

	for (SceneSystem* system : m_FixedUpdateOrder)
		system->OnFixedUpdate();

	RunDeferredActions();
	DestroyMarkedEntities();

	LuaManager::StopWatchdog();
	m_IsUpdating = false;
}

/* ------------------------------------------------------------------------------------------------------------------ */

void Scene::DeferUntilUpdateEnds(std::function<void()> action)
{
	if (m_IsUpdating)
		m_DeferredActions.push_back(std::move(action));
	else
		action();
}

void Scene::RunDeferredActions()
{
	PROFILE_FUNCTION();
	// Actions queued by these actions wait for the next update
	std::vector<std::function<void()>> actions;
	actions.swap(m_DeferredActions);
	for (std::function<void()>& action : actions)
		action();
}

void Scene::DestroyMarkedEntities()
{
	PROFILE_FUNCTION();
	// Removing a parent also removes its children, which may be marked too, so walk a copy and skip any already gone
	auto destroyView = m_Registry.view<DestroyMarker>();
	std::vector<entt::entity> marked(destroyView.begin(), destroyView.end());

	for (entt::entity entity : marked)
	{
		if (m_Registry.valid(entity))
			SceneGraph::Remove(Entity(entity, this));
	}
}

/* ------------------------------------------------------------------------------------------------------------------ */

void Scene::OnViewportResize(uint32_t width, uint32_t height)
{
	m_ViewportHeight = height;
	m_ViewportWidth = width;

	// Resize non fixed aspect ratio cameras
	m_Registry.view<CameraComponent>().each(
		[=]([[maybe_unused]] const auto cameraEntity, auto& cameraComp)
		{
			if (!cameraComp.fixedAspectRatio)
			{
				cameraComp.camera.SetAspectRatio((float)width / (float)height);
			}
		});
}

/* ------------------------------------------------------------------------------------------------------------------ */

void Scene::Save(std::filesystem::path filepath)
{
	PROFILE_FUNCTION();

	if (m_Snapshot)
		return;

	std::filesystem::path finalPath = filepath;
	finalPath.replace_extension(".scene");

	if (!m_NewerFormatFile.empty())
	{
		std::error_code error;
		if (std::filesystem::equivalent(finalPath, m_NewerFormatFile, error) || finalPath.lexically_normal() == m_NewerFormatFile.lexically_normal())
		{
			ENGINE_ERROR("Not saving {0}: it was saved by a newer version of Attercop, and saving would lose what this version can't read", finalPath.string());
			return;
		}
	}

	m_IsSaving = true;

	ENGINE_INFO("Saving Scene to {0}", finalPath.string());

	if (!std::filesystem::exists(finalPath))
	{
		std::filesystem::path filepathStem = finalPath;
		filepathStem.remove_filename();
		if (!std::filesystem::exists(filepathStem))
		{
			CLIENT_INFO("Creating Directory {0}", filepath);
			try
			{
				std::filesystem::create_directories(filepathStem);
			}
			catch (const std::exception& e)
			{
				std::cerr << e.what() << '\n';
			}
		}
	}

	SceneSerializer sceneSerializer = SceneSerializer(this);
	if (!sceneSerializer.Serialize(finalPath))
		ENGINE_ERROR("Failed to save scene to {0}.", finalPath.string());

	m_Dirty = false;
	SceneSavedEvent event(finalPath);
	Application::CallEvent(event);
	m_IsSaving = false;
}

/* ------------------------------------------------------------------------------------------------------------------ */

void Scene::Save()
{
	if (!m_Filepath.empty())
		Save(m_Filepath);
}

/* ------------------------------------------------------------------------------------------------------------------ */

bool Scene::Load()
{
	PROFILE_FUNCTION();

	std::filesystem::path filepath = m_Filepath;

	if (!std::filesystem::exists(filepath))
	{
		ENGINE_ERROR("File not found {0}", filepath);
		SceneManager::CancelChangeScene();
		return false;
	}

	SceneSerializer sceneSerializer = SceneSerializer(this);
	if (!sceneSerializer.Deserialize(filepath))
		ENGINE_ERROR("Failed to load scene. Could not read file {0}", filepath);

	m_Dirty = false;
	SceneLoadedEvent event(filepath);
	Application::CallEvent(event);
	return true;
}

bool Scene::Load(const std::vector<uint8_t>& data)
{
	PROFILE_FUNCTION();

	SceneSerializer sceneSerializer = SceneSerializer(this);
	if (!sceneSerializer.Deserialize(m_Filepath, data))
	{
		ENGINE_ERROR("Failed to load scene from memory. {0}", m_Filepath.string());
	}

	m_Dirty = false;
	SceneLoadedEvent event(m_Filepath);
	Application::CallEvent(event);

	return true;
}

/* ------------------------------------------------------------------------------------------------------------------ */

void Scene::SetFilepath(std::filesystem::path filepath)
{
	filepath.replace_extension(".scene");
	m_Filepath = filepath;
	m_Filepath.make_preferred();
}

/* ------------------------------------------------------------------------------------------------------------------ */

Entity Scene::GetPrimaryCameraEntity()
{
	auto view = m_Registry.view<CameraComponent>();
	for (auto entity : view)
	{
		CameraComponent const& cameraComp = view.get<CameraComponent>(entity);
		if (cameraComp.primary)
			return Entity{ entity, this };
	}
	return Entity();
}

/* ------------------------------------------------------------------------------------------------------------------ */

Entity Scene::GetPrimaryListenerEntity()
{
	auto view = m_Registry.view<AudioListenerComponent>();
	for (auto entity : view)
	{
		AudioListenerComponent const& listenerComp = view.get<AudioListenerComponent>(entity);
		if (listenerComp.primary)
			return Entity{ entity, this };
	}
	return Entity();
}

/* ------------------------------------------------------------------------------------------------------------------ */

Entity Scene::GetEntityByName(const std::string& name)
{
	auto view = m_Registry.view<NameComponent>();
	for (auto entity : view)
	{
		auto [nameComp] = view.get(entity);
		if (name == nameComp.name)
			return Entity(entity, this);
	}
	return Entity();
}

/* ------------------------------------------------------------------------------------------------------------------ */

Entity Scene::GetEntityByID(const Uuid& id)
{
	auto found = m_EntitiesByID.find(id);
	return found != m_EntitiesByID.end() ? Entity(found->second, this) : Entity();
}

/* ------------------------------------------------------------------------------------------------------------------ */

Entity Scene::GetEntityByPath(const std::string& path)
{
	std::vector<std::string> splitPath = SplitString(path, '/');

	if (splitPath.size() == 1)
		return GetEntityByName(splitPath[0]);
	else
	{
		entt::entity entity = SceneGraph::FindEntity(splitPath, m_Registry);
		if (entity != entt::null)
			return Entity(entity, this);
		else
			return Entity();
	}
}

std::tuple<Matrix4x4, Matrix4x4> Scene::GetPrimaryCameraViewProjection()
{
	Entity cameraEntity = GetPrimaryCameraEntity();
	if (cameraEntity)
	{
		SceneGraph::UpdateWorldTransform(m_Registry, cameraEntity);
		auto [cameraComp, transformComp] = cameraEntity.GetComponents<CameraComponent, TransformComponent>();
		Matrix4x4 view = Matrix4x4::Translate(transformComp.GetWorldPosition()) * Matrix4x4::Rotate(transformComp.GetWorldRotation());
		Matrix4x4 projection = cameraComp.camera.GetProjectionMatrix();
		return std::make_tuple(view, projection);
	}
	return std::tuple<Matrix4x4, Matrix4x4>();
}

/* ------------------------------------------------------------------------------------------------------------------ */

void Scene::SetShowDebug(bool show)
{
	GetSystem<PhysicsSystem>().SetShowDebug(show);
}

void Scene::SetGravity(const Vector2f& gravity)
{
	m_Gravity = gravity;
	GetSystem<PhysicsSystem>().SetGravity(gravity);
}

/* ------------------------------------------------------------------------------------------------------------------ */

HitResult2D Scene::RayCast2D(Vector2f begin, Vector2f end)
{
	if (PhysicsEngine2D* physics = GetSystem<PhysicsSystem>().GetEngine())
		return physics->RayCast(begin, end);
	return HitResult2D();
}

/* ------------------------------------------------------------------------------------------------------------------ */

std::vector<HitResult2D> Scene::MultiRayCast2D(Vector2f begin, Vector2f end)
{
	if (PhysicsEngine2D* physics = GetSystem<PhysicsSystem>().GetEngine())
		return physics->MultiRayCast2D(begin, end);
	return std::vector<HitResult2D>();
}

std::vector<Entity> Scene::QueryPoint(Vector2f point)
{
	if (PhysicsEngine2D* physics = GetSystem<PhysicsSystem>().GetEngine())
		return physics->QueryPoint(point);
	return std::vector<Entity>();
}

/* ------------------------------------------------------------------------------------------------------------------ */

Vector3f Scene::ScreenToWorldPoint(Vector2f screenPosition, float worldZ)
{
	auto [cameraTransform, projection] = GetPrimaryCameraViewProjection();
	Vector2f viewportSize((float)Application::GetGameViewportWidth(), (float)Application::GetGameViewportHeight());
	return MathUtils::ScreenToWorldPoint(Matrix4x4::Inverse(cameraTransform), projection, screenPosition, viewportSize, worldZ);
}

Vector3f Scene::WorldToScreenPoint(Vector3f worldPosition)
{
	auto [cameraTransform, projection] = GetPrimaryCameraViewProjection();
	Vector2f viewportSize((float)Application::GetGameViewportWidth(), (float)Application::GetGameViewportHeight());
	return MathUtils::WorldToScreenSpace(Matrix4x4::Inverse(cameraTransform), projection, worldPosition, viewportSize);
}

/* ------------------------------------------------------------------------------------------------------------------ */

void Scene::PlaySoundAtLocation(const Ref<AudioClip>& clip, const Vector3f& position, float volume)
{
	GetSystem<AudioSystem>().PlaySoundAtLocation(clip, position, volume);
}

/* ------------------------------------------------------------------------------------------------------------------ */

void Scene::OnEntityDestroyed(Entity entity)
{
	GetSystem<PhysicsSystem>().OnEntityDestroyed(entity);
	GetSystem<AudioSystem>().OnEntityDestroyed(entity);
}
