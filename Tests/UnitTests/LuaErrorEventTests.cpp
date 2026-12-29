#include "vendor/doctest.h"

#include "Scripting/Lua/LuaErrorEvent.h"
#include "Scripting/Lua/LuaManager.h"

#include "sol/sol.hpp"

#include <string>

TEST_SUITE("Lua error events")
{
	TEST_CASE("An error in the failing script points at its line, without the traceback")
	{
		LuaErrorEvent event("Scripts/Player.lua", "[string \"Scripts/Player.lua\"]:12: attempt to call a nil value (global 'Jump')\nstack traceback:\n\t[string \"Scripts/Player.lua\"]:12: in function");
		CHECK(event.GetFile() == "Scripts/Player.lua");
		CHECK(event.GetLine() == 12);
		CHECK(event.GetErrorMessage() == "attempt to call a nil value (global 'Jump')");
	}

	TEST_CASE("An error in a required module points at the module, after the script it came from")
	{
		LuaErrorEvent event("Scripts/Pathfinding/Goals.lua", "Scripts/Pathfinding/Common.lua:62: attempt to index a nil value (global 'Test')\nstack traceback:\n\tScripts/Pathfinding/Common.lua:62: in upvalue 'NextGoal'");
		CHECK(event.GetFile() == "Scripts/Pathfinding/Common.lua");
		CHECK(event.GetLine() == 62);
		CHECK(event.GetErrorMessage() == "Goals.lua -> Common.lua:62: attempt to index a nil value (global 'Test')");
	}

	TEST_CASE("Paths with drive letters and spaces are read, and a path ending in the script's is the same file")
	{
		LuaErrorEvent module("Scripts/Goals.lua", "C:/My Games/Scripts/Common.lua:7: boom");
		CHECK(module.GetFile() == "C:/My Games/Scripts/Common.lua");
		CHECK(module.GetLine() == 7);
		CHECK(module.GetErrorMessage() == "Goals.lua -> Common.lua:7: boom");

		LuaErrorEvent same("Scripts/Goals.lua", "C:/My Games/Scripts/Goals.lua:3: boom");
		CHECK(same.GetFile() == "Scripts/Goals.lua");
		CHECK(same.GetLine() == 3);
		CHECK(same.GetErrorMessage() == "boom");

		// Only whole folder names count
		CHECK_FALSE(LuaErrorEvent::SameFile("Scripts/MyGoals.lua", "Goals.lua"));
	}

	TEST_CASE("An error without a location is kept, on the script's first line")
	{
		LuaErrorEvent event("Scripts/Player.lua", "not enough memory\nstack traceback:");
		CHECK(event.GetFile() == "Scripts/Player.lua");
		CHECK(event.GetLine() == 1);
		CHECK(event.GetErrorMessage() == "not enough memory");
	}

	TEST_CASE("Outside SceneTest, using Test says it's only there under SceneTest, at the calling line")
	{
		LuaManager::Init();
		sol::state& lua = LuaManager::GetState();
		const std::string error = lua.script(R"(
			local ok, message = pcall(function()
				Test.Equal(1, 1, "same")
			end)
			return message
		)", "Caller.lua").get<std::string>();
		CHECK(error.find("Test.Equal is only available when SceneTest runs the scene") != std::string::npos);
		CHECK(error.find("Caller.lua\"]:3:") != std::string::npos);

		// SceneTest's own table replaces it
		lua.create_named_table("Test")["Pass"] = []() { return true; };
		CHECK(lua.script("return Test.Pass()").get<bool>());
	}
}
