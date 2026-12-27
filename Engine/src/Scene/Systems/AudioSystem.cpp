#include "AudioSystem.h"

#include "Asset/AudioClip.h"
#include "Core/Application.h"
#include "Logging/Instrumentor.h"
#include "Logging/Logger.h"
#include "Scene/AssetManager.h"
#include "Scene/Components/AudioListenerComponent.h"
#include "Scene/Components/AudioSourceComponent.h"
#include "Scene/Components/RigidBody2DComponent.h"
#include "Scene/Components/TransformComponent.h"
#include "Scene/Entity.h"
#include "Scene/Scene.h"
#include "Utilities/BundleAudioStream.h"
#include "math/Vector2f.h"

#include "miniaudio/miniaudio.h"

#include <algorithm>
#include <filesystem>
#include <system_error>
#include <utility>
#include <vector>

// Load a clip into sound, from the bundle when there is one, otherwise from the project directory
static bool InitSound(ma_engine* engine, const AudioClip& clip, ma_uint32 flags, ma_sound* sound, Ref<BundleAudioStream>& bundleStream)
{
	ma_result result;
	if (AssetManager::HasBundle())
	{
		bundleStream = CreateRef<BundleAudioStream>();
		bundleStream->Init(clip.GetFilepath(), (flags & MA_RESOURCE_MANAGER_DATA_SOURCE_FLAG_STREAM) != 0);
		result = ma_sound_init_from_data_source(engine, bundleStream->GetDataSource(), flags, NULL, sound);
	}
	else
	{
		std::filesystem::path absolutePath = std::filesystem::absolute(Application::GetOpenDocumentDirectory() / clip.GetFilepath());
		// miniaudio leaks its data source when it can't open the file
		std::error_code error;
		if (!std::filesystem::is_regular_file(absolutePath, error))
		{
			ENGINE_ERROR("Audio file not found: {0}", clip.GetFilepath());
			return false;
		}
		result = ma_sound_init_from_file(engine, absolutePath.string().c_str(), flags, NULL, NULL, sound);
	}

	if (result != MA_SUCCESS)
	{
		ENGINE_ERROR("Failed to load audio file: {0}", clip.GetFilepath());
		return false;
	}
	return true;
}

AudioSystem::AudioSystem(Scene& scene)
	: SceneSystem(scene)
{
}

AudioSystem::~AudioSystem()
{
	// A scene destroyed while running never had OnRuntimeStop, and the audio thread would read the freed engine
	if (m_Engine)
		AudioSystem::OnRuntimeStop();
}

void AudioSystem::OnRuntimeStart()
{
	PROFILE_SCOPE("AudioSystem::OnRuntimeStart");
	m_Engine = CreateScope<ma_engine>();
	if (ma_engine_init(nullptr, m_Engine.get()) != MA_SUCCESS) {
		ENGINE_CRITICAL("Failed to initialize MiniAudio engine");
	}

	m_Scene.GetRegistry().view<AudioSourceComponent>().each(
		[this](const auto entity, auto& audioSourceComponent) { StartSource(Entity{ entity, &m_Scene }, audioSourceComponent); });
}

void AudioSystem::OnEntitiesAdded(const std::vector<Entity>& roots)
{
	PROFILE_SCOPE("AudioSystem::OnEntitiesAdded");
	for (Entity& entity : WithDescendants(roots))
	{
		if (AudioSourceComponent* audioSourceComponent = entity.TryGetComponent<AudioSourceComponent>())
			StartSource(entity, *audioSourceComponent);
	}
}

// A sound of its own, even for a copy of a running source, which shares the original's
void AudioSystem::StartSource(Entity entity, AudioSourceComponent& audioSourceComponent)
{
	audioSourceComponent.sound.reset();
	audioSourceComponent.bundleStream.reset();
	if (!audioSourceComponent.audioClip)
		return;

	Ref<ma_sound> sound = CreateRef<ma_sound>();
	ma_uint32 flags = audioSourceComponent.stream ? MA_RESOURCE_MANAGER_DATA_SOURCE_FLAG_STREAM : MA_RESOURCE_MANAGER_DATA_SOURCE_FLAG_DECODE;
	if (audioSourceComponent.loop)
		flags |= MA_RESOURCE_MANAGER_DATA_SOURCE_FLAG_LOOPING;
	if (!InitSound(m_Engine.get(), *audioSourceComponent.audioClip, flags, sound.get(), audioSourceComponent.bundleStream))
		return;
	audioSourceComponent.sound = sound;

	ma_sound_set_volume(sound.get(), audioSourceComponent.volume);
	ma_sound_set_pitch(sound.get(), audioSourceComponent.pitch);
	ma_sound_set_min_distance(sound.get(), audioSourceComponent.minDistance);
	ma_sound_set_max_distance(sound.get(), audioSourceComponent.maxDistance);
	ma_sound_set_rolloff(sound.get(), audioSourceComponent.rolloff);
	ma_sound_set_attenuation_model(sound.get(), ma_attenuation_model_linear);

	if (TransformComponent* transformComponent = entity.TryGetComponent<TransformComponent>())
	{
		Vector3f position = transformComponent->GetWorldPosition();
		ma_sound_set_position(sound.get(), position.x, position.y, position.z);
	}
	else
	{
		ma_sound_set_spatialization_enabled(sound.get(), false);
	}

	if (audioSourceComponent.playOnStart)
		audioSourceComponent.play = true;
}

void AudioSystem::OnRuntimeStop()
{
	PROFILE_SCOPE("AudioSystem::OnRuntimeStop");
	m_Scene.GetRegistry().view<AudioSourceComponent>().each(
		[](const auto entity, auto& audioSourceComponent)
		{
			if (audioSourceComponent.audioClip)
			{
				ma_sound_uninit(audioSourceComponent.sound.get());
			}
		});

	for (OneShotSound& oneShot : m_OneShotSounds)
		ma_sound_uninit(oneShot.sound.get());
	m_OneShotSounds.clear();

	ma_engine_uninit(m_Engine.get());
	m_Engine.reset();
}

void AudioSystem::OnUpdate(float deltaTime)
{
	PROFILE_SCOPE("AudioSystem::OnUpdate");
	entt::registry& registry = m_Scene.GetRegistry();
	registry.view<AudioSourceComponent>(entt::exclude<DestroyMarker>).each([this, &registry](auto entity, auto& audioSourceComponent)
		{
			if (audioSourceComponent.play) {
				if (!ma_sound_is_playing(audioSourceComponent.sound.get()))
				{
					ma_sound_start(audioSourceComponent.sound.get());
				}
				audioSourceComponent.play = false;
				audioSourceComponent.pause = false;
				audioSourceComponent.stop = false;
			}
			if (audioSourceComponent.pause) {
				if (ma_sound_is_playing(audioSourceComponent.sound.get()))
				{
					ma_sound_stop(audioSourceComponent.sound.get());
				}
				audioSourceComponent.pause = false;
				audioSourceComponent.play = false;
			}
			if (audioSourceComponent.stop) {
				ma_sound_stop(audioSourceComponent.sound.get());
				ma_sound_seek_to_pcm_frame(audioSourceComponent.sound.get(), 0);
				audioSourceComponent.stop = false;
				audioSourceComponent.play = false;
				audioSourceComponent.pause = false;
			}

			ma_sound_set_volume(audioSourceComponent.sound.get(), audioSourceComponent.volume);
			ma_sound_set_pitch(audioSourceComponent.sound.get(), audioSourceComponent.pitch);
			ma_sound_set_min_distance(audioSourceComponent.sound.get(), audioSourceComponent.minDistance);
			ma_sound_set_max_distance(audioSourceComponent.sound.get(), audioSourceComponent.maxDistance);
			ma_sound_set_rolloff(audioSourceComponent.sound.get(), audioSourceComponent.rolloff);

			if (auto* transformComponent = registry.try_get<TransformComponent>(entity))
			{
				auto position = transformComponent->GetWorldPosition();
				ma_sound_set_position(audioSourceComponent.sound.get(), position.x, position.y, position.z);
			}

			if (RigidBody2DComponent* rigidBody2DComp = registry.try_get<RigidBody2DComponent>(entity))
			{
				Vector2f velocity = rigidBody2DComp->GetLinearVelocity(m_Scene);
				ma_sound_set_velocity(audioSourceComponent.sound.get(), velocity.x, velocity.y, 0.0f);
			}
		});

	Entity primaryListenerEntity = m_Scene.GetPrimaryListenerEntity();

	if (primaryListenerEntity)
	{
		auto [transformComp, audioListenerComp] = primaryListenerEntity.GetComponents<TransformComponent, AudioListenerComponent>();
		Vector3f listenerPosition = transformComp.GetWorldPosition();
		ma_engine_listener_set_position(m_Engine.get(), 0, listenerPosition.x, listenerPosition.y, listenerPosition.z);

		if (RigidBody2DComponent* rigidBody2DComp = primaryListenerEntity.TryGetComponent<RigidBody2DComponent>()) {
			Vector2f velocity = rigidBody2DComp->GetLinearVelocity(m_Scene);
			ma_engine_listener_set_velocity(m_Engine.get(), 0, velocity.x, velocity.y, 0.0f);
		}
	}

	m_OneShotSounds.erase(std::remove_if(m_OneShotSounds.begin(), m_OneShotSounds.end(), [](OneShotSound& oneShot)
		{
			if (!ma_sound_at_end(oneShot.sound.get()))
				return false;
			ma_sound_uninit(oneShot.sound.get());
			return true;
		}), m_OneShotSounds.end());
}

void AudioSystem::PlaySoundAtLocation(const Ref<AudioClip>& clip, const Vector3f& position, float volume)
{
	if (!m_Engine)
	{
		ENGINE_WARN("PlaySoundAtLocation: the scene isn't running");
		return;
	}
	if (!clip)
	{
		ENGINE_ERROR("PlaySoundAtLocation: no audio clip given");
		return;
	}

	OneShotSound oneShot{ CreateRef<ma_sound>() };
	if (!InitSound(m_Engine.get(), *clip, MA_RESOURCE_MANAGER_DATA_SOURCE_FLAG_DECODE, oneShot.sound.get(), oneShot.bundleStream))
		return;

	// Same attenuation as an AudioSourceComponent's defaults
	AudioSourceComponent defaults;
	ma_sound_set_volume(oneShot.sound.get(), volume);
	ma_sound_set_min_distance(oneShot.sound.get(), defaults.minDistance);
	ma_sound_set_max_distance(oneShot.sound.get(), defaults.maxDistance);
	ma_sound_set_rolloff(oneShot.sound.get(), defaults.rolloff);
	ma_sound_set_attenuation_model(oneShot.sound.get(), ma_attenuation_model_linear);
	ma_sound_set_position(oneShot.sound.get(), position.x, position.y, position.z);
	ma_sound_start(oneShot.sound.get());

	m_OneShotSounds.push_back(std::move(oneShot));
}

void AudioSystem::OnEntityDestroyed(Entity entity)
{
	if (entity.HasComponent<AudioSourceComponent>())
	{
		auto& audioSourceComponent = entity.GetComponent<AudioSourceComponent>();
		if (audioSourceComponent.sound)
		{
			ma_sound_uninit(audioSourceComponent.sound.get());
		}
	}
}
