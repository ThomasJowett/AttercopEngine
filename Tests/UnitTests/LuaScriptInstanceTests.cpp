#include "vendor/doctest.h"

#include "AI/StateMachine.h"
#include "Asset/LuaScript.h"
#include "Core/Application.h"
#include "Core/core.h"
#include "Logging/Logger.h"
#include "Scene/Components/LuaScriptComponent.h"
#include "Scene/AssetManager.h"
#include "Scene/Components/TransformComponent.h"
#include "Scene/Entity.h"
#include "Scene/Scene.h"
#include "Scripting/Lua/LuaManager.h"
#include "math/Vector3f.h"

#include "sol/sol.hpp"
#include <spdlog/sinks/ostream_sink.h>

#include <algorithm>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <memory>
#include <sstream>
#include <string>
#include <vector>

namespace LuaScriptInstanceTests
{
	// Scripts written to a temporary project, so copies of entities find them by path
	struct ScriptProject
	{
		std::filesystem::path directory = std::filesystem::temp_directory_path() / "AttercopLuaScriptInstanceTests";
		std::filesystem::path previous = Application::GetOpenDocument();
		std::vector<std::filesystem::path> scripts;

		ScriptProject()
		{
			std::filesystem::remove_all(directory);
			std::filesystem::create_directories(directory);
			std::ofstream(directory / "Level.scene") << "<Scene/>";
			Application::SetOpenDocument(directory / "Level.scene");
		}

		~ScriptProject()
		{
			for (const std::filesystem::path& script : scripts)
				AssetManager::RemoveAsset(script);
			if (!previous.empty())
				Application::SetOpenDocument(previous);
			std::filesystem::remove_all(directory);
		}

		Ref<LuaScript> Write(const std::string& name, const std::string& source)
		{
			std::ofstream(directory / name, std::ios::binary) << source;
			scripts.push_back(name);
			return AssetManager::GetAsset<LuaScript>(name);
		}
	};

	// The script errors logged to the Console while it exists, which are sent to the Error List with them
	struct ScriptErrorCapture
	{
		std::ostringstream stream;
		std::shared_ptr<spdlog::sinks::ostream_sink_mt> sink = std::make_shared<spdlog::sinks::ostream_sink_mt>(stream);

		ScriptErrorCapture()
		{
			sink->set_level(spdlog::level::err);
			sink->set_pattern("%v");
			Logger::GetClientLogger()->sinks().push_back(sink);
		}
		~ScriptErrorCapture()
		{
			std::vector<spdlog::sink_ptr>& sinks = Logger::GetClientLogger()->sinks();
			sinks.erase(std::remove(sinks.begin(), sinks.end(), sink), sinks.end());
		}
		std::vector<std::string> Lines()
		{
			Logger::GetClientLogger()->flush();
			std::vector<std::string> lines;
			std::istringstream text(stream.str());
			// Not the traceback lines after each
			for (std::string line; std::getline(text, line);)
				if (line.rfind("Failed to", 0) == 0)
					lines.push_back(line);
			return lines;
		}
	};

	std::vector<std::string> s_Reports;

	void ResetReports()
	{
		s_Reports.clear();
		LuaManager::GetState().set_function("Report", [](const std::string& report) { s_Reports.push_back(report); });
	}

	std::vector<std::string> SortedReports()
	{
		std::vector<std::string> reports = s_Reports;
		std::sort(reports.begin(), reports.end());
		return reports;
	}

	// Top-level code, OnCreate and a function called later each read the instance's own globals
	const char* s_NamedScript = R"(
Name = CurrentEntity:GetName()
local upvalue = Name
function OnCreate() Created = Name .. " created" end
function Describe() return Name .. "|" .. tostring(Created) .. "|" .. upvalue end
function OnUpdate() Report(Describe()) end
)";

	Entity Named(Scene& scene, const std::string& name, const Ref<LuaScript>& script)
	{
		Entity entity = scene.CreateEntity(name);
		entity.AddComponent<TransformComponent>();
		entity.AddComponent<LuaScriptComponent>().script = script;
		return entity;
	}

	// A typical gameplay script: tables, helpers and callbacks
	const char* s_BenchmarkScript = R"(
local speed = 4.0
local jumpHeight = 2.5
local states = { idle = 1, walking = 2, jumping = 3, falling = 4 }
local state = states.idle
local timer = 0.0
local health = { current = 100, max = 100 }
local inventory = {}

local function Clamp(value, low, high)
	if value < low then return low end
	if value > high then return high end
	return value
end

local function Damage(amount)
	health.current = Clamp(health.current - amount, 0, health.max)
	return health.current == 0
end

local function AddItem(name, count)
	inventory[name] = (inventory[name] or 0) + count
end

function OnCreate()
	Created()
	timer = 0.0
	AddItem("coin", 0)
end

function OnUpdate(deltaTime)
	timer = timer + deltaTime
	if state == states.idle and timer > 1.0 then
		state = states.walking
	elseif state == states.walking then
		local move = speed * deltaTime
		if move > jumpHeight then
			state = states.jumping
		end
	end
end

function OnBeginContact(other)
	if Damage(10) then
		state = states.idle
	end
end

function OnDestroy()
	inventory = {}
end
)";
}

using namespace LuaScriptInstanceTests;

TEST_CASE("Lua script cost: 1,000 entities instantiated with one script while running" * doctest::skip())
{
	ScriptProject project;
	LuaManager::Init();
	int created = 0;
	LuaManager::GetState().set_function("Created", [&created]() { ++created; });
	Scene scene("");
	Entity prefab = scene.CreateEntity("Prefab");
	prefab.AddComponent<TransformComponent>();
	prefab.AddComponent<LuaScriptComponent>().script = project.Write("Benchmark.lua", s_BenchmarkScript);
	scene.OnRuntimeStart(false);

	created = 0;
	const size_t before = LuaManager::GetState().memory_used();
	const auto start = std::chrono::steady_clock::now();
	for (int i = 0; i < 1000; ++i)
		scene.InstantiateEntity(prefab, Vector3f((float)i, 0.0f, 0.0f));
	const auto instantiated = std::chrono::steady_clock::now();
	// Runs each OnCreate
	scene.OnUpdate(0.01f);
	const auto updated = std::chrono::steady_clock::now();
	const size_t after = LuaManager::GetState().memory_used();
	LuaManager::GetState().collect_garbage();
	const size_t collected = LuaManager::GetState().memory_used();

	ENGINE_INFO("Instantiate 1,000: {0:.2f} ms, first update: {1:.2f} ms",
		std::chrono::duration<double, std::milli>(instantiated - start).count(),
		std::chrono::duration<double, std::milli>(updated - instantiated).count());
	ENGINE_INFO("Lua memory: {0} KB before, {1} KB after, {2} KB after a full collection",
		before / 1024, after / 1024, collected / 1024);

	CHECK(created == 1000);
	CHECK(scene.GetRegistry().view<LuaScriptComponent>().size() == 1001);
	scene.OnRuntimeStop();
}

TEST_CASE("Instances of one script each keep their own globals, set in top-level code and OnCreate")
{
	ScriptProject project;
	LuaManager::Init();
	ResetReports();
	Ref<LuaScript> script = project.Write("Named.lua", s_NamedScript);

	Scene scene("");
	Named(scene, "A", script);
	Entity b = Named(scene, "B", script);
	scene.OnRuntimeStart(false);

	// A's functions run after B was created
	scene.OnUpdate(0.01f);
	CHECK(SortedReports() == std::vector<std::string>{ "A|A created|A", "B|B created|B" });

	// One instantiated while running, whose copy is set up for its own entity
	REQUIRE(scene.InstantiateEntity(b, Vector3f(1.0f, 0.0f, 0.0f)));
	ResetReports();
	scene.OnUpdate(0.01f);
	CHECK(SortedReports() == std::vector<std::string>{ "A|A created|A", "B|B created|B", "B|B created|B" });

	// Globals set by a script stay out of the shared table
	CHECK(LuaManager::GetState()["Name"] == sol::lua_nil);
	scene.OnRuntimeStop();
}

TEST_CASE("State machine states using one script each keep their own globals")
{
	ScriptProject project;
	LuaManager::Init();
	ResetReports();
	project.Write("State.lua", R"(
Name = CurrentEntity:GetName()
function OnStateEntry() Entered = Name end
function OnStateUpdate() Report(Name .. "|" .. Entered) end
)");

	Scene scene("");
	Ref<StateMachine> first = CreateRef<StateMachine>();
	Ref<StateMachine> second = CreateRef<StateMachine>();
	LuaState firstState("Run", "State.lua");
	LuaState secondState("Run", "State.lua");
	REQUIRE(firstState.Bind(scene.CreateEntity("First"), first.get()));
	firstState.Enter();
	REQUIRE(secondState.Bind(scene.CreateEntity("Second"), second.get()));
	secondState.Enter();

	firstState.During(0.01f);
	secondState.During(0.01f);
	CHECK(s_Reports == std::vector<std::string>{ "First|First", "Second|Second" });
}

TEST_CASE("A script that doesn't compile is reported once against its file, however many instances use it")
{
	ScriptProject project;
	LuaManager::Init();
	Ref<LuaScript> script = project.Write("Broken.lua", "local x = 1\nfunction OnCreate(\nend\n");

	Scene scene("");
	for (const char* name : { "A", "B", "C" })
		Named(scene, name, script);

	{
		ScriptErrorCapture errors;
		scene.OnRuntimeStart(false);
		scene.OnUpdate(0.01f);
		const std::vector<std::string> lines = errors.Lines();
		REQUIRE(lines.size() == 1);
		CHECK(lines[0].find(R"(Broken.lua: [string "Broken.lua"]:3:)") != std::string::npos);
		scene.OnRuntimeStop();
	}

	// Again on the next run, whose error list was cleared
	{
		ScriptErrorCapture errors;
		scene.OnRuntimeStart(false);
		CHECK(errors.Lines().size() == 1);
		scene.OnRuntimeStop();
	}

	// A reload compiles the new source
	std::ofstream(project.directory / "Broken.lua") << "function OnCreate() end";
	REQUIRE(script->Reload());
	CHECK(script->Compile());
	CHECK(script->GetCompileError().empty());
}

TEST_CASE("Errors in a script's top-level code are reported against its file for each instance")
{
	ScriptProject project;
	LuaManager::Init();
	Ref<LuaScript> script = project.Write("Throws.lua", "\n\nerror('top level')\n");

	Scene scene("");
	Named(scene, "A", script);
	Named(scene, "B", script);

	ScriptErrorCapture errors;
	scene.OnRuntimeStart(false);
	const std::vector<std::string> lines = errors.Lines();
	REQUIRE(lines.size() == 2);
	for (const std::string& line : lines)
		CHECK(line.find(R"(Throws.lua: [string "Throws.lua"]:3: top level)") != std::string::npos);
	scene.OnRuntimeStop();
}
