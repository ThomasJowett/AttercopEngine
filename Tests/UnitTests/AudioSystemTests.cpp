#include "vendor/doctest.h"
#include "TestHelpers.h"

#include "Asset/AudioClip.h"
#include "Core/Application.h"
#include "Core/core.h"
#include "Scene/AssetManager.h"
#include "Scene/Components/AudioSourceComponent.h"
#include "Scene/Components/TransformComponent.h"
#include "Scene/Entity.h"
#include "Scene/Scene.h"
#include "Scripting/Lua/LuaManager.h"
#include "math/Vector3f.h"

#include <cstdint>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

namespace AudioSystemTests
{
	// A mono 16-bit WAV with a few silent samples
	std::vector<uint8_t> SilentWav()
	{
		const uint32_t sampleRate = 8000;
		const uint16_t channels = 1;
		const uint16_t bitsPerSample = 16;
		const uint32_t dataSize = 16;
		const uint32_t byteRate = sampleRate * channels * bitsPerSample / 8;
		const uint16_t blockAlign = channels * bitsPerSample / 8;
		const uint32_t riffSize = 36 + dataSize;
		const uint32_t fmtSize = 16;
		const uint16_t pcm = 1;

		std::vector<uint8_t> wav;
		auto append = [&wav](const void* data, size_t size)
			{
				const uint8_t* bytes = static_cast<const uint8_t*>(data);
				wav.insert(wav.end(), bytes, bytes + size);
			};
		append("RIFF", 4); append(&riffSize, 4); append("WAVE", 4);
		append("fmt ", 4); append(&fmtSize, 4); append(&pcm, 2); append(&channels, 2);
		append(&sampleRate, 4); append(&byteRate, 4); append(&blockAlign, 2); append(&bitsPerSample, 2);
		append("data", 4); append(&dataSize, 4);
		wav.resize(wav.size() + dataSize, 0);
		return wav;
	}

	// Silence.wav in a temporary project, so copies of entities find it by path
	struct AudioProject
	{
		std::filesystem::path directory = std::filesystem::temp_directory_path() / "AttercopAudioSystemTests";
		std::filesystem::path previous = Application::GetOpenDocument();

		AudioProject()
		{
			std::filesystem::remove_all(directory);
			std::filesystem::create_directories(directory);
			std::ofstream(directory / "Level.scene") << "<Scene/>";
			const std::vector<uint8_t> wav = SilentWav();
			std::ofstream(directory / "Silence.wav", std::ios::binary).write(reinterpret_cast<const char*>(wav.data()), (std::streamsize)wav.size());
			Application::SetOpenDocument(directory / "Level.scene");
		}

		~AudioProject()
		{
			AssetManager::RemoveAsset("Silence.wav");
			AssetManager::RemoveAsset("Missing.wav");
			if (!previous.empty())
				Application::SetOpenDocument(previous);
			std::filesystem::remove_all(directory);
		}
	};

	Entity AudioSource(Scene& scene, const std::string& clip)
	{
		Entity entity = scene.CreateEntity("Source");
		entity.AddComponent<TransformComponent>();
		entity.AddComponent<AudioSourceComponent>().audioClip = AssetManager::GetAsset<AudioClip>(clip);
		return entity;
	}
}

using namespace AudioSystemTests;

TEST_CASE("An audio source instantiated while running gets a sound of its own")
{
	AudioProject project;
	LuaManager::Init();
	Scene scene("");
	Entity prefab = AudioSource(scene, "Silence.wav");
	scene.OnRuntimeStart(false);
	REQUIRE(prefab.GetComponent<AudioSourceComponent>().sound);

	Entity copy = scene.InstantiateEntity(prefab, Vector3f(1.0f, 0.0f, 0.0f));
	REQUIRE(copy);
	const AudioSourceComponent& copySource = copy.GetComponent<AudioSourceComponent>();
	CHECK(copySource.sound);
	CHECK(copySource.sound != prefab.GetComponent<AudioSourceComponent>().sound);

	scene.OnRuntimeStop();
}

TEST_CASE("An audio source whose file is missing has no sound, and miniaudio isn't asked to open it")
{
	AudioProject project;
	LuaManager::Init();
	Scene scene("");
	Entity source = AudioSource(scene, "Missing.wav");

	{
		WarningCapture errors;
		scene.OnRuntimeStart(false);
		CHECK(errors.Text().find("Audio file not found: Missing.wav") != std::string::npos);
	}
	CHECK_FALSE(source.GetComponent<AudioSourceComponent>().sound);
	scene.OnUpdate(0.01f);
	scene.OnRuntimeStop();
}
