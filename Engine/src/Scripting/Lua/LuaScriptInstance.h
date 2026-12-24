#pragma once
#include "sol/sol.hpp"
#include "Core/core.h"

class LuaScript;

namespace Lua
{
	class CoroutineScheduler;

	// An instance's own globals, falling back to the shared ones, with __ScriptFile and, if given, coroutines
	sol::environment CreateScriptEnvironment(const LuaScript& script, const Ref<CoroutineScheduler>& coroutines = nullptr);

	// Runs the script's compiled chunk in the environment as a new function, so the functions it defines see only
	// this environment. Errors are reported against the script's file
	bool RunScript(LuaScript& script, sol::environment& environment);
}
