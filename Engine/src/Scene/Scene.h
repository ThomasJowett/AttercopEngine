#pragma once

#include <cstdint>
#include <filesystem>
#include <functional>
#include <unordered_map>
#include <string>
#include <tuple>
#include <vector>

#include "EnTT/entt.hpp"
#include "Core/UUID.h"
#include "math/Vector2f.h"
#include "Reflection/Reflection.h"
#include "Renderer/Lighting.h"
#include "Core/core.h"
#include "math/Vector3f.h"

class Entity;

namespace tinyxml2
{
	class XMLDocument;
}
class FrameBuffer;
class Camera;
class Matrix4x4;
struct HitResult2D;
class AnimationSystem;
class BehaviourTreeSystem;
class PhysicsSystem;
class PhysicsSyncSystem;
class ScriptSystem;
class StateMachineSystem;
class WorldTransformSystem;
struct ma_engine;
struct ma_sound;
class AudioClip;
class BundleAudioStream;

// Marks an entity removed during an update, which is destroyed once the update ends
struct DestroyMarker {};

class Scene
{
public:
	explicit Scene(const std::filesystem::path& filepath);
	~Scene();

	Entity CreateEntity(const std::string& name = "");
	// hint gives the entity that handle when it's free, as the play-mode snapshot does
	Entity CreateEntity(Uuid id, const std::string& name = "", entt::entity hint = entt::null);

	// Copies every root of the prefab in one pass, so references between them point at the copies; returns the copies
	std::vector<Entity> InstantiateScene(const Ref<Scene> prefab, const Vector3f& position);
	Entity InstantiateEntity(const Entity prefab, const Vector3f& position);

	bool RemoveEntity(Entity& entity);

	Entity DuplicateEntity(Entity entity, Entity parent);
	// Copies each entity under its own parent in one pass, so references between them point at the copies
	std::vector<Entity> DuplicateEntities(const std::vector<Entity>& entities);

	void OnRuntimeStart(bool createSnapshot = true);
	void OnRuntimePause();
	void OnRuntimeStop();

	// Render the scene to the render target from the camera transform and projection
	void Render(const Matrix4x4& cameraTransform, const Matrix4x4& projection, ViewportShadingMode shading = ViewportShadingMode::Lit);

	// Render the scene to the render target from the primary camera entity in the scene
	void Render();

	void RenderUI(uint32_t canvasWidth, uint32_t canvasHeight);

	// Hit-tests and dispatches hover/press/release to any hovered/clicked widget's LuaScriptComponent.
	// mousePosition must be in the same canvas-local pixel space as canvasWidth/canvasHeight (the
	// caller is responsible for that conversion - see ViewportPanel.cpp/RuntimeLayer.cpp).
	void UpdateUIInput(Vector2f mousePosition, uint32_t canvasWidth, uint32_t canvasHeight);

	// Called once per frame
	void OnUpdate(float deltaTime);

	// Called 100 times a second
	void OnFixedUpdate();

	void OnViewportResize(uint32_t width, uint32_t height);

	entt::registry& GetRegistry() { return m_Registry; }

	// Roots are linked in order through their HierarchyComponent's sibling links, from the first to the last
	entt::entity GetFirstRoot() const { return m_FirstRoot; }
	entt::entity GetLastRoot() const { return m_LastRoot; }

	void Save();
	void Save(std::filesystem::path filepath);
	bool Load();
	bool Load(const std::vector<uint8_t>& data);

	void MakeDirty() { m_Dirty = true; }
	bool IsDirty() const { return m_Dirty; }
	void MakeClean() { m_Dirty = false; }

	// From the end of OnRuntimeStart to the start of OnRuntimeStop
	bool IsRunning() const { return m_IsRunning; }

	// One of the scene's systems, which it creates with itself
	template<typename T>
	T& GetSystem() { return *std::get<Scope<T>>(m_Systems); }

	// Sent for each property changed through Reflection::Set or Restore
	entt::sink<entt::sigh<void(const Reflection::PropertyChanged&)>> OnPropertyChanged() { return { m_PropertyChanged }; }
	bool HasPropertyChangedListeners() const { return !m_PropertyChanged.empty(); }
	void SendPropertyChanged(const Reflection::PropertyChanged& change) { m_PropertyChanged.publish(change); }

	bool IsSaving() const { return m_IsSaving; }
	bool IsUpdating() const { return m_IsUpdating; }

	// Runs once the current update has finished, or straight away if the scene isn't updating
	void DeferUntilUpdateEnds(std::function<void()> action);

	std::filesystem::path GetFilepath() const { return m_Filepath; }
	void SetFilepath(std::filesystem::path filepath);

	Entity GetPrimaryCameraEntity();
	Entity GetPrimaryListenerEntity();
	Entity GetEntityByName(const std::string& name);
	Entity GetEntityByPath(const std::string& path);
	Entity GetEntityByID(const Uuid& id);

	std::tuple<Matrix4x4, Matrix4x4> GetPrimaryCameraViewProjection();

	void SetShowDebug(bool show);

	Vector2f& GetGravity() { return m_Gravity; }
	void SetGravity(const Vector2f& gravity);

	uint32_t GetPixelsPerUnit()const { return m_PixelsPerUnit; }
	void SetPixelsPerUnit(uint32_t pixels) { m_PixelsPerUnit = pixels; }

	LightingSettings& GetLighting() { return m_Lighting; }
	const LightingSettings& GetLighting() const { return m_Lighting; }
	void SetLighting(const LightingSettings& lighting) { m_Lighting = lighting; }

	// Every light with a transform that isn't hidden, in registration order: directional, point, then spot
	std::vector<Lighting::SceneLight> GatherLights();

	HitResult2D RayCast2D(Vector2f begin, Vector2f end);

	std::vector<HitResult2D> MultiRayCast2D(Vector2f begin, Vector2f end);

	// Every entity with a 2D collider whose shape (not just its broad-phase bounding box) contains
	// point - the natural way to pick up an object with the mouse (see Scene::ScreenToWorldPoint).
	std::vector<Entity> QueryPoint(Vector2f point);

	// Unprojects a screen-pixel coordinate (as returned by Input::GetMousePos(), origin top-left, Y
	// down) into world space, on the worldZ plane, using the primary camera. Only meaningful when the
	// screen coordinate is in the same space as the application window (i.e. in Runtime, or the
	// Editor's own Game window) - the Editor viewport is a sub-region of the window, not the whole thing.
	Vector3f ScreenToWorldPoint(Vector2f screenPosition, float worldZ = 0.0f);
	Vector3f WorldToScreenPoint(Vector3f worldPosition);

	// Play a clip once at a world position; only while the scene is running
	void PlaySoundAtLocation(const Ref<AudioClip>& clip, const Vector3f& position, float volume = 1.0f);

	void OnEntityDestroyed(Entity entity);

private:
	// Call while m_IsUpdating is set, so entities destroyed from OnDestroy wait for the next call
	void DestroyMarkedEntities();
	void RunDeferredActions();

	// Keep m_EntitiesByID up to date as IDComponents are added and removed
	void OnIDAdded(entt::registry& registry, entt::entity entity);
	void OnIDRemoved(entt::registry& registry, entt::entity entity);
	// Lets the loader give a repeated ID to the first entity in the file that has it
	void SwapIDs(Entity a, Entity b);

	// Copy entities and their children through the serializer in one load: new UUIDs and no runtime state
	std::vector<Entity> CloneEntities(const std::vector<Entity>& sources);
	// Under parent, keeping a copy with a physics body where it is in the world while running
	void PlaceCopy(Entity copy, Entity parent);
	// While running, set up physics for the roots, then scripts, behaviour trees and state machines for them and their children
	void StartRuntimeState(const std::vector<Entity>& roots);

	std::vector<std::function<void()>> m_DeferredActions;

	// Cleared, never replaced, so its IDComponent signals stay connected
	entt::registry m_Registry;
	std::unordered_map<Uuid, entt::entity> m_EntitiesByID;

	entt::entity m_FirstRoot = entt::null;
	entt::entity m_LastRoot = entt::null;

	std::filesystem::path m_Filepath;
	// Set when the scene was loaded from a file in a newer format, which saving won't overwrite
	std::filesystem::path m_NewerFormatFile;

	uint32_t m_ViewportWidth = 0;
	uint32_t m_ViewportHeight = 0;

	bool m_Dirty = false;

	bool m_IsRunning = false;
	bool m_IsUpdating = false;
	bool m_IsSaving = false;

	entt::sigh<void(const Reflection::PropertyChanged&)> m_PropertyChanged;

	Vector2f m_Gravity = { 0.0f, -9.81f };

	Ref<ma_engine> m_AudioEngine;

	struct OneShotSound
	{
		Ref<ma_sound> sound;
		Ref<BundleAudioStream> bundleStream;
	};
	std::vector<OneShotSound> m_OneShotSounds;

	uint32_t m_PixelsPerUnit = 16;

	LightingSettings m_Lighting;

	// Written at Play and read back at Stop
	Scope<tinyxml2::XMLDocument> m_Snapshot;

	entt::entity m_HoveredWidget = entt::null;
	entt::entity m_PressedWidget = entt::null;

	friend class Entity;
	friend class SceneSerializer;
	friend class SceneGraph;

	// Last, so the systems are destroyed while the registry is still there
	std::tuple<Scope<AnimationSystem>, Scope<ScriptSystem>, Scope<BehaviourTreeSystem>, Scope<StateMachineSystem>,
		Scope<PhysicsSystem>, Scope<WorldTransformSystem>, Scope<PhysicsSyncSystem>> m_Systems;
};
