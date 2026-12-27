#pragma once

#include "Core/core.h"
#include "Scene/Systems/SceneSystem.h"
#include "math/Vector3f.h"

#include <vector>

class AudioClip;
class BundleAudioStream;
class Entity;
class Scene;
struct AudioSourceComponent;
struct ma_engine;
struct ma_sound;

// Owns the audio engine while the scene runs: plays the audio sources, moves the listener and plays one-shot sounds
class AudioSystem : public SceneSystem
{
public:
	explicit AudioSystem(Scene& scene);
	~AudioSystem() override;

	// Creates the audio engine and loads every audio source's clip
	void OnRuntimeStart() override;
	// Loads the clips of audio sources instantiated while running
	void OnEntitiesAdded(const std::vector<Entity>& roots) override;
	void OnRuntimeStop() override;

	void OnUpdate(float deltaTime) override;

	// Null unless the scene is running
	ma_engine* GetEngine() { return m_Engine.get(); }

	// Play a clip once at a world position; only while the scene is running
	void PlaySoundAtLocation(const Ref<AudioClip>& clip, const Vector3f& position, float volume);

	void OnEntityDestroyed(Entity entity);

private:
	void StartSource(Entity entity, AudioSourceComponent& audioSourceComponent);

	Scope<ma_engine> m_Engine;

	struct OneShotSound
	{
		Ref<ma_sound> sound;
		Ref<BundleAudioStream> bundleStream;
	};
	std::vector<OneShotSound> m_OneShotSounds;
};
