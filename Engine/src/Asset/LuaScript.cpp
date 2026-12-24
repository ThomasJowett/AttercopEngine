#include "LuaScript.h"
#include "Core/Application.h"
#include "Logging/Instrumentor.h"
#include "Logging/Logger.h"
#include "Scripting/Lua/LuaErrorEvent.h"
#include "Scripting/Lua/LuaManager.h"
#include "sol/sol.hpp"

#include <fstream>
#include <sstream>

uint32_t LuaScript::s_Run = 1;

LuaScript::LuaScript(const std::filesystem::path& filepath)
{
	Load(filepath);
}

LuaScript::LuaScript(const std::filesystem::path& filepath, const std::vector<uint8_t>& data)
{
	Load(filepath, data);
}

bool LuaScript::Load(const std::filesystem::path& filepath)
{
	std::filesystem::path absolutePath = std::filesystem::absolute(Application::GetOpenDocumentDirectory() / filepath);
	std::ifstream file(absolutePath);
	if (!file.is_open()) {
		ENGINE_ERROR("Failed to open Lua script file: {0}", absolutePath.string());
		return false;
	}

	std::stringstream buffer;
	buffer << file.rdbuf();
	m_Source = buffer.str();
	ClearCompiled();

	m_Filepath = filepath;
	m_Filepath.make_preferred();
	return true;
}

bool LuaScript::Load(const std::filesystem::path& filepath, const std::vector<uint8_t>& data)
{
	m_Source = std::string(data.begin(), data.end());
	ClearCompiled();
	m_Filepath = filepath;
	m_Filepath.make_preferred();
	return true;
}

void LuaScript::ClearCompiled()
{
	m_Compiled = false;
	m_Bytecode.clear();
	m_CompileError.clear();
}

static int AppendBytecode(lua_State*, const void* data, size_t size, void* bytecode)
{
	static_cast<std::string*>(bytecode)->append(static_cast<const char*>(data), size);
	return 0;
}

bool LuaScript::Compile()
{
	PROFILE_FUNCTION();
	if (!m_Compiled)
	{
		if (!LuaManager::IsValid())
			return false;

		m_Compiled = true;
		m_ReportedRun = 0;
		lua_State* state = LuaManager::GetState().lua_state();
		const std::string chunkName = GetChunkName();
		if (luaL_loadbufferx(state, m_Source.data(), m_Source.size(), chunkName.c_str(), nullptr) == LUA_OK)
		{
			// With debug information, for line numbers and names in errors
			lua_dump(state, AppendBytecode, &m_Bytecode, 0);
		}
		else
		{
			const char* error = lua_tostring(state, -1);
			m_CompileError = error ? error : "Failed to compile the script";
		}
		lua_pop(state, 1);
	}

	if (m_CompileError.empty())
		return true;

	if (m_ReportedRun != s_Run)
	{
		m_ReportedRun = s_Run;
		CLIENT_ERROR("Failed to compile lua script {0}: {1}", m_Filepath, m_CompileError);
		LuaErrorEvent event(m_Filepath.string(), m_CompileError.c_str());
		Application::CallEvent(event);
	}
	return false;
}
