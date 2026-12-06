#include "vendor/doctest.h"
#include "TestHelpers.h"

#include "Math/Frustum.h"
#include "Renderer/Lighting.h"
#include "Scene/Components.h"
#include "Scene/Entity.h"
#include "Scene/Scene.h"
#include "Scene/SceneGraph.h"
#include "Scene/SceneSerializer.h"
#include "Scripting/Lua/LuaManager.h"

#include "TinyXml2/tinyxml2.h"
#include "math/Quaternion.h"
#include "math/Vector2f.h"
#include "math/Vector3f.h"
#include "sol/sol.hpp"

#include <cmath>
#include <cstddef>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>
#include <ios>

// The light buffer, choosing the lights, the CPU side of the shading maths and the scene's lighting settings

namespace LightingTests
{
	using Lighting::LightType;
	using Lighting::SceneLight;

	// A camera at the origin looking down -Z with a 90 degree field of view, from 1 to 100
	Frustum CameraFrustum()
	{
		return Frustum(Matrix4x4::PerspectiveRH((float)PIDIV2, 1.0f, 1.0f, 100.0f));
	}

	SceneLight Light(LightType type, const Vector3f& position, float range = 10.0f)
	{
		SceneLight light;
		light.type = type;
		light.position = position;
		light.range = range;
		light.intensity = 800.0f;
		return light;
	}

	bool Near(const Vector3f& a, const Vector3f& b)
	{
		return (a - b).Magnitude() < 1e-5f;
	}

	std::filesystem::path TempScene(const char* name)
	{
		std::filesystem::path directory = std::filesystem::temp_directory_path() / "AttercopLightingTests";
		std::filesystem::create_directories(directory);
		return directory / name;
	}

	void WriteFile(const std::filesystem::path& path, const std::string& text)
	{
		std::ofstream file(path, std::ios::binary);
		file << text;
	}
}

using namespace LightingTests;

TEST_CASE("The light buffer's offsets match Lighting.slang's std140 layout")
{
	CHECK(sizeof(Lighting::GpuLight) == 64);
	CHECK(offsetof(Lighting::GpuLight, positionRange) == 0);
	CHECK(offsetof(Lighting::GpuLight, directionType) == 16);
	CHECK(offsetof(Lighting::GpuLight, colourIntensity) == 32);
	CHECK(offsetof(Lighting::GpuLight, spotCosines) == 48);

	CHECK(offsetof(Lighting::GpuLighting, ambient) == 0);
	CHECK(offsetof(Lighting::GpuLighting, exposure) == 16);
	CHECK(offsetof(Lighting::GpuLighting, lightCount) == 20);
	CHECK(offsetof(Lighting::GpuLighting, lit) == 24);
	CHECK(offsetof(Lighting::GpuLighting, lights) == 32);
	CHECK(sizeof(Lighting::GpuLighting) == 32 + 64 * 16);
	CHECK(Lighting::k_MaxLights == 16);
}

TEST_CASE("Exposure, lumens to candela, the range window and the spot cosines match hand-worked values")
{
	// 1 / (1.2 x 2^15) = 1 / 39321.6
	CHECK(Lighting::ExposureFromEV100(15.0f) == doctest::Approx(2.5431315e-5).epsilon(1e-6));
	CHECK(Lighting::ExposureFromEV100(0.0f) == doctest::Approx(1.0 / 1.2));
	CHECK(Lighting::ExposureFromEV100(7.0f) == doctest::Approx(1.0 / 153.6));

	// 800 / 4 pi
	CHECK(Lighting::LumensToCandela(800.0f) == doctest::Approx(63.661977));
	CHECK(Lighting::LumensToCandela(0.0f) == 0.0f);

	// saturate(1 - (d / r)^4)^2
	CHECK(Lighting::RangeWindow(0.0f, 10.0f) == 1.0f);
	CHECK(Lighting::RangeWindow(5.0f, 10.0f) == doctest::Approx(0.87890625)); // (15/16)^2
	CHECK(Lighting::RangeWindow(10.0f, 10.0f) == 0.0f);
	CHECK(Lighting::RangeWindow(15.0f, 10.0f) == 0.0f);
	CHECK(Lighting::RangeWindow(9.999f, 10.0f) > 0.0f);
	CHECK(Lighting::RangeWindow(1.0f, 0.0f) == 0.0f);

	// cos 60 = 0.5, cos 0 = 1, so 1 / (1 - 0.5) = 2
	const Vector2f cosines = Lighting::SpotCosines(0.0f, (float)(PI / 3.0));
	CHECK(cosines.x == doctest::Approx(0.5));
	CHECK(cosines.y == doctest::Approx(2.0));
	// Equal angles give a hard edge rather than a division by zero
	const Vector2f equal = Lighting::SpotCosines(0.5f, 0.5f);
	CHECK(equal.y == doctest::Approx(10000.0));

	CHECK(Lighting::SrgbToLinear(0.0f) == 0.0f);
	CHECK(Lighting::SrgbToLinear(1.0f) == doctest::Approx(1.0));
	CHECK(Lighting::SrgbToLinear(0.5f) == doctest::Approx(0.21404114));
	CHECK(Lighting::LinearToSrgb(Lighting::SrgbToLinear(0.5f)) == doctest::Approx(0.5));
}

TEST_CASE("At the defaults a white surface facing a new sun gives 0.81 before tone mapping, and ambient adds 0.08")
{
	const LightingSettings defaults;
	const float exposure = Lighting::ExposureFromEV100(defaults.exposure);
	CHECK(100000.0f / (float)PI * exposure == doctest::Approx(0.8095).epsilon(1e-3));
	CHECK(defaults.ambientIlluminance / (float)PI * exposure == doctest::Approx(0.08095).epsilon(1e-3));
	CHECK(DirectionalLightComponent().intensity == 100000.0f);
}

TEST_CASE("Directional lights come first in order, then point and spot lights nearest first, left out past the view")
{
	std::vector<SceneLight> lights = {
		Light(LightType::Point, Vector3f(0.0f, 0.0f, -30.0f)),				// 0: in view, 20 from its surface
		Light(LightType::Directional, Vector3f(0.0f, 0.0f, 500.0f)),		// 1: everywhere
		Light(LightType::Spot, Vector3f(0.0f, 0.0f, -12.0f)),				// 2: in view, 2 from its surface
		Light(LightType::Point, Vector3f(0.0f, 0.0f, 30.0f)),				// 3: behind the camera, out of reach
		Light(LightType::Point, Vector3f(0.0f, 0.0f, 5.0f)),				// 4: behind, but its range reaches into view
		Light(LightType::Directional, Vector3f()),							// 5
		Light(LightType::Point, Vector3f(200.0f, 0.0f, -50.0f)),			// 6: off to the side
		Light(LightType::Point, Vector3f(0.0f, 0.0f, -20.0f), 0.0f),		// 7: no range lights nothing
	};

	const Lighting::Choice choice = Lighting::Choose(lights, CameraFrustum(), Vector3f());
	CHECK(choice.drawn == std::vector<size_t>{ 1, 5, 4, 2, 0 });
	CHECK(choice.inView == 5);

	SUBCASE("Unlit chooses none")
	{
		const Lighting::Choice unlit = Lighting::Choose(lights, CameraFrustum(), Vector3f(), ViewportShadingMode::Unlit);
		CHECK(unlit.drawn.empty());
		CHECK(unlit.inView == 0);
	}
}

TEST_CASE("At most 16 lights are drawn, the furthest left out, and every one in view is counted")
{
	std::vector<SceneLight> lights;
	for (int i = 0; i < 20; ++i)
		lights.push_back(Light(LightType::Point, Vector3f(0.0f, 0.0f, -20.0f - (float)i), 1.0f));
	lights.push_back(Light(LightType::Directional, Vector3f()));

	const Lighting::Choice choice = Lighting::Choose(lights, CameraFrustum(), Vector3f());
	REQUIRE(choice.drawn.size() == 16);
	CHECK(choice.inView == 21);
	CHECK(choice.drawn.front() == 20);
	for (size_t i = 1; i < 16; ++i)
		CHECK(choice.drawn[i] == i - 1);
}

TEST_CASE("The buffer holds linear colours times lux or candela, the type, and the spot cosines")
{
	SceneLight sun = Light(LightType::Directional, Vector3f());
	sun.direction = Vector3f(0.0f, -1.0f, 0.0f);
	sun.colour = Colour(0.5f, 1.0f, 0.0f, 1.0f);
	sun.intensity = 1000.0f;
	SceneLight spot = Light(LightType::Spot, Vector3f(1.0f, 2.0f, 3.0f), 7.0f);
	spot.innerAngle = 0.0f;
	spot.outerAngle = (float)(PI / 3.0);

	LightingSettings settings;
	settings.ambientColour = Colour(0.5f, 0.5f, 0.5f, 1.0f);
	settings.ambientIlluminance = 100.0f;
	settings.exposure = 0.0f;

	const Lighting::GpuLighting buffer = Lighting::Build({ sun, spot }, { 1, 0 }, settings);
	CHECK(buffer.lightCount == 2);
	CHECK(buffer.exposure == doctest::Approx(1.0 / 1.2));
	CHECK(buffer.ambient[0] == doctest::Approx(21.404114));

	const Lighting::GpuLight& first = buffer.lights[0];
	CHECK(first.positionRange[0] == 1.0f);
	CHECK(first.positionRange[3] == 7.0f);
	CHECK(first.directionType[3] == 2.0f);
	CHECK(first.colourIntensity[0] == doctest::Approx(63.661977));
	CHECK(first.spotCosines[0] == doctest::Approx(0.5));
	CHECK(first.spotCosines[1] == doctest::Approx(2.0));

	const Lighting::GpuLight& second = buffer.lights[1];
	CHECK(second.directionType[1] == -1.0f);
	CHECK(second.directionType[3] == 0.0f);
	CHECK(second.colourIntensity[0] == doctest::Approx(214.04114));
	CHECK(second.colourIntensity[1] == doctest::Approx(1000.0));
	CHECK(second.colourIntensity[2] == 0.0f);

	CHECK(buffer.lit == 1);
	CHECK(Lighting::Build({}, {}, settings).lightCount == 0);

	const Lighting::GpuLighting unlit = Lighting::Build({ sun, spot }, { 1, 0 }, settings, false);
	CHECK(unlit.lit == 0);
	CHECK(unlit.lightCount == 0);
}

TEST_CASE("A scene with lights stays lit with none in view, and is unlit with no lights or in Unlit")
{
	const std::vector<SceneLight> behind = { Light(LightType::Point, Vector3f(0.0f, 0.0f, 50.0f), 1.0f) };
	CHECK(Lighting::Choose(behind, CameraFrustum(), Vector3f()).drawn.empty());
	CHECK(Lighting::IsLit(behind, ViewportShadingMode::Lit));
	CHECK_FALSE(Lighting::IsLit(behind, ViewportShadingMode::Unlit));
	CHECK_FALSE(Lighting::IsLit({}, ViewportShadingMode::Lit));
}

TEST_CASE("A scene gathers its lights from their world transforms, leaving out hidden ones")
{
	RegisterComponents();
	Scene scene("");
	const Vector3f down45 = Vector3f(0.0f, -1.0f, -1.0f).GetNormalized();

	Entity sun = scene.CreateEntity("Sun");
	sun.AddComponent<TransformComponent>(Vector3f(), AtRunTime(Vector3f((float)(-PI / 4.0), 0.0f, 0.0f)), Vector3f(1.0f, 1.0f, 1.0f));
	sun.AddComponent<DirectionalLightComponent>();

	// A spot light under a parent turned a quarter turn around Y and scaled
	Entity parent = scene.CreateEntity("Parent");
	parent.AddComponent<TransformComponent>(Vector3f(10.0f, 0.0f, 0.0f), AtRunTime(Vector3f(0.0f, (float)PIDIV2, 0.0f)), Vector3f(2.0f, 2.0f, 2.0f));
	Entity spot = scene.CreateEntity("Spot");
	spot.AddComponent<TransformComponent>(Vector3f(0.0f, 1.0f, 0.0f));
	SpotLightComponent& spotComp = spot.AddComponent<SpotLightComponent>();
	spotComp.innerAngle = 1.6f;
	spotComp.outerAngle = 1.7f;
	parent.AddChild(spot);

	// A parent flipped along Z turns its child's -Z to +Z
	Entity flipped = scene.CreateEntity("Flipped");
	flipped.AddComponent<TransformComponent>(Vector3f(), Vector3f(), Vector3f(1.0f, 1.0f, -1.0f));
	Entity mirrored = scene.CreateEntity("Mirrored");
	mirrored.AddComponent<TransformComponent>();
	mirrored.AddComponent<SpotLightComponent>();
	flipped.AddChild(mirrored);

	Entity hidden = scene.CreateEntity("Hidden");
	hidden.AddComponent<TransformComponent>();
	hidden.AddComponent<PointLightComponent>();
	hidden.AddComponent<HiddenComponent>();

	Entity bulb = scene.CreateEntity("Bulb");
	bulb.AddComponent<TransformComponent>(Vector3f(1.0f, 2.0f, 3.0f));
	bulb.AddComponent<PointLightComponent>().range = 4.0f;

	// No transform, so nowhere to shine from
	scene.CreateEntity("Loose").AddComponent<PointLightComponent>();

	SceneGraph::Traverse(scene.GetRegistry());
	const std::vector<SceneLight> lights = scene.GatherLights();
	REQUIRE(lights.size() == 4);

	// Directional first, then point, then spot
	CHECK(lights[0].type == LightType::Directional);
	CHECK(Near(lights[0].direction, down45));
	CHECK(lights[0].intensity == 100000.0f);

	CHECK(lights[1].type == LightType::Point);
	CHECK(Near(lights[1].position, Vector3f(1.0f, 2.0f, 3.0f)));
	CHECK(lights[1].range == 4.0f);

	CHECK(lights[2].type == LightType::Spot);
	CHECK(lights[3].type == LightType::Spot);
	const bool turnedFirst = Near(lights[2].position, Vector3f(10.0f, 2.0f, 0.0f));
	const SceneLight& turned = turnedFirst ? lights[2] : lights[3];
	const SceneLight& mirror = turnedFirst ? lights[3] : lights[2];

	// -Z turned a quarter turn around Y is -X, and the scale doesn't change the direction's length
	CHECK(Near(turned.position, Vector3f(10.0f, 2.0f, 0.0f)));
	CHECK(Near(turned.direction, Vector3f(-1.0f, 0.0f, 0.0f)));
	// Clamped: the outer to 89 degrees, the inner to the outer
	CHECK(turned.outerAngle == doctest::Approx(Lighting::MaxSpotAngle()));
	CHECK(turned.innerAngle == turned.outerAngle);

	CHECK(Near(mirror.direction, Vector3f(0.0f, 0.0f, 1.0f)));
	CHECK(mirror.innerAngle == SpotLightComponent().innerAngle);
	CHECK(mirror.outerAngle == SpotLightComponent().outerAngle);
}

TEST_CASE("The scene's lighting is saved in <Lighting>, and a scene without it loads the daylight defaults")
{
	RegisterComponents();
	const LightingSettings defaults;
	CHECK(defaults.exposure == 15.0f);
	CHECK(defaults.ambientIlluminance == 10000.0f);
	CHECK(defaults.ambientColour == Colour(1.0f, 1.0f, 1.0f, 1.0f));

	const std::filesystem::path path = TempScene("Lit.scene");
	{
		Scene scene(path);
		scene.GetLighting().ambientColour = Colour(0.25f, 0.5f, 0.75f, 1.0f);
		scene.GetLighting().ambientIlluminance = 300.0f;
		scene.GetLighting().exposure = 7.5f;
		scene.Save(path);
	}

	tinyxml2::XMLDocument document;
	REQUIRE(document.LoadFile(path.string().c_str()) == tinyxml2::XML_SUCCESS);
	const tinyxml2::XMLElement* element = document.RootElement()->FirstChildElement("Lighting");
	REQUIRE(element);
	CHECK(std::string(element->Attribute("AmbientIlluminance")) == "300");
	CHECK(std::string(element->Attribute("Exposure")) == "7.5");
	const tinyxml2::XMLElement* colour = element->FirstChildElement("AmbientColour");
	REQUIRE(colour);
	CHECK(std::string(colour->Attribute("R")) == "0.25");
	CHECK(std::string(colour->Attribute("G")) == "0.5");
	CHECK(std::string(colour->Attribute("B")) == "0.75");
	CHECK(std::string(colour->Attribute("A")) == "1");

	{
		Scene loaded(path);
		REQUIRE(loaded.Load());
		CHECK(loaded.GetLighting().ambientColour == Colour(0.25f, 0.5f, 0.75f, 1.0f));
		CHECK(loaded.GetLighting().ambientIlluminance == 300.0f);
		CHECK(loaded.GetLighting().exposure == 7.5f);
	}

	SUBCASE("Missing gives the defaults")
	{
		const std::filesystem::path unlit = TempScene("Unlit.scene");
		WriteFile(unlit, R"xml(<Scene FormatVersion="2"><Gravity X="0" Y="-9.8"/></Scene>)xml");
		Scene scene(unlit);
		scene.GetLighting().exposure = 3.0f;
		REQUIRE(scene.Load());
		CHECK(scene.GetLighting() == defaults);
	}

	SUBCASE("A missing attribute or channel keeps its default, and a number that isn't one is warned about")
	{
		const std::filesystem::path partial = TempScene("Partial.scene");
		WriteFile(partial, R"xml(<Scene FormatVersion="2"><Lighting Exposure="dark" Fog="1"><AmbientColour G="0.5"/><Sky/></Lighting></Scene>)xml");
		WarningCapture warnings;
		Scene scene(partial);
		REQUIRE(scene.Load());
		CHECK(scene.GetLighting().exposure == defaults.exposure);
		CHECK(scene.GetLighting().ambientIlluminance == defaults.ambientIlluminance);
		CHECK(scene.GetLighting().ambientColour == Colour(1.0f, 0.5f, 1.0f, 1.0f));
		const std::string text = warnings.Text();
		CHECK(text.find("Exposure") != std::string::npos);
		CHECK(text.find("Fog") != std::string::npos);
		CHECK(text.find("<Sky>") != std::string::npos);
	}
}

TEST_CASE("Lua reads and sets the scene's ambient colour, ambient illuminance and exposure")
{
	RegisterComponents();
	Scene scene("");
	LuaManager::Init();
	LuaManager::GetState()["scene"] = &scene;
	sol::protected_function_result result = LuaManager::GetState().safe_script(R"(
		assert(scene.Exposure == 15 and scene.AmbientIlluminance == 10000 and scene.AmbientColour.r == 1)
		scene.Exposure = 6.5
		scene.AmbientIlluminance = -20
		scene.AmbientColour = Colour.new(0.25, 0.5, 0.75, 1)
		exposure = scene.Exposure
	)", sol::script_pass_on_error);
	if (!result.valid())
	{
		sol::error error = result;
		FAIL_CHECK(error.what());
	}
	CHECK(LuaManager::GetState()["exposure"].get<float>() == 6.5f);
	LuaManager::Shutdown();

	CHECK(scene.GetLighting().exposure == 6.5f);
	// Illuminance can't go below zero
	CHECK(scene.GetLighting().ambientIlluminance == 0.0f);
	CHECK(scene.GetLighting().ambientColour == Colour(0.25f, 0.5f, 0.75f, 1.0f));
}

TEST_CASE("The play-mode snapshot puts back lighting a script changed")
{
	RegisterComponents();
	Scene scene("");
	scene.GetLighting().exposure = 7.0f;
	scene.GetLighting().ambientIlluminance = 50.0f;
	const LightingSettings before = scene.GetLighting();

	tinyxml2::XMLDocument snapshot;
	SceneSerializer::WriteSnapshot(&scene, snapshot);
	scene.GetLighting().exposure = 12.0f;
	scene.GetLighting().ambientColour = Colour(0.0f, 0.0f, 1.0f, 1.0f);
	SceneSerializer::ReadSnapshot(&scene, snapshot);
	CHECK(scene.GetLighting() == before);
}
