#include "LuaScriptInstance.h"
#include "Asset/LuaScript.h"
#include "Core/Application.h"
#include "Logging/Instrumentor.h"
#include "Logging/Logger.h"
#include "Scripting/Lua/LuaCoroutines.h"
#include "Scripting/Lua/LuaErrorEvent.h"
#include "Scripting/Lua/LuaManager.h"

#include <string>
#include <string_view>

namespace Lua
{
	sol::environment CreateScriptEnvironment(const LuaScript& script, const Ref<CoroutineScheduler>& coroutines)
	{
		sol::state& lua = LuaManager::GetState();
		sol::environment environment(lua, sol::create, lua.globals());
		if (coroutines)
			InstallCoroutines(environment, coroutines);
		// Lets errors from functions defined in this script be reported against its file
		environment["__ScriptFile"] = script.GetFilepath().string();
		return environment;
	}

	static void ReportError(const LuaScript& script, const char* error)
	{
		CLIENT_ERROR("Failed to run lua script {0}: {1}", script.GetFilepath(), error);
		LuaErrorEvent event(script.GetFilepath().string(), error);
		Application::CallEvent(event);
	}

	bool RunScript(LuaScript& script, sol::environment& environment)
	{
		PROFILE_FUNCTION();
		if (!script.Compile())
			return false;

		// Loading the bytecode gives a new closure with its own _ENV, unlike sharing one function between instances
		sol::state& lua = LuaManager::GetState();
		sol::load_result chunk = lua.load(std::string_view(script.GetBytecode()), script.GetChunkName(), sol::load_mode::binary);
		if (!chunk.valid())
		{
			sol::error error = chunk;
			ReportError(script, error.what());
			return false;
		}

		sol::protected_function function = chunk;
		sol::set_environment(environment, function);
		sol::protected_function_result result = function();
		if (!result.valid())
		{
			sol::error error = result;
			ReportError(script, error.what());
			return false;
		}
		return true;
	}
}
