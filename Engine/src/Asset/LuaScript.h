#pragma once
#include "Asset/Asset.h"

#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

class LuaScript : public Asset
{
public:
	LuaScript() = default;
	LuaScript(const std::filesystem::path& filepath);
	LuaScript(const std::filesystem::path& filepath, const std::vector<uint8_t>& data);
	// Inherited via Asset
	bool Load(const std::filesystem::path& filepath) override;
	bool Load(const std::filesystem::path& filepath, const std::vector<uint8_t>& data) override;

	const std::string& GetSource() const { return m_Source; }

	// Compiles the source on first use and after a reload; a compile error is reported once per run
	bool Compile();
	// The compiled chunk, which each instance loads as a function of its own; empty until compiled
	const std::string& GetBytecode() const { return m_Bytecode; }
	const std::string& GetCompileError() const { return m_CompileError; }
	// The name errors from this script are reported under
	std::string GetChunkName() const { return m_Filepath.generic_string(); }

	// A new run, e.g. Play, whose error list needs compile errors reported again
	static void ReportErrorsAgain() { ++s_Run; }

private:
	void ClearCompiled();

	std::string m_Source;
	std::string m_Bytecode;
	std::string m_CompileError;
	bool m_Compiled = false;
	uint32_t m_ReportedRun = 0;

	static uint32_t s_Run;
};
