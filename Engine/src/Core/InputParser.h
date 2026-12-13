#pragma once

#include <algorithm>
#include <cassert>
#include <cstddef>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

// Command-line arguments. Every option is registered with AddOption, which --help is built from
class InputParser
{
public:
	struct Option
	{
		std::string name;
		std::string shortName;
		// The value's placeholder, e.g. "<path>", or empty for a flag
		std::string value;
		std::string description;
	};

	InputParser(int argc, char** argv)
	{
		for (int i = 1; i < argc; ++i)
			m_Tokens.push_back(std::string(argv[i]));
		m_WorkingDirectory = argv[0];
		AddOption("--help", "", "Show this help and quit", "-h");
	}

	const std::string& RetrieveWorkingDirectory() const
	{
		return m_WorkingDirectory;
	}

	void AddOption(const std::string& name, const std::string& value, const std::string& description, const std::string& shortName = {})
	{
		assert(FindOption(name) == nullptr && "Option registered twice");
		m_Options.push_back({ name, shortName, value, description });
	}

	// Printed above the usage line in --help
	void SetAbout(const std::string& about) { m_About = about; }

	// What follows the program name in --help's usage line
	void SetUsage(const std::string& usage) { m_Usage = usage; }

	// The value after the option, or empty when it isn't given
	const std::string& GetCmdOption(const std::string& option) const
	{
		auto itr = FindToken(option);
		if (itr != m_Tokens.end() && ++itr != m_Tokens.end())
			return *itr;
		static const std::string s_EmptyString;
		return s_EmptyString;
	}

	bool CmdOptionExists(const std::string& option) const
	{
		return FindToken(option) != m_Tokens.end();
	}

	// The first argument, when it is a file that can be opened
	bool File(std::string& filename) const
	{
		if (m_Tokens.empty() || m_Tokens[0].rfind("-", 0) == 0 || !std::filesystem::is_regular_file(m_Tokens[0]))
			return false;

		std::ifstream file(m_Tokens[0]);
		if (!file.good())
			return false;

		filename = m_Tokens[0];
		return true;
	}

	// Arguments that aren't a registered option, an option's value or the file
	std::vector<std::string> UnknownArguments() const
	{
		std::vector<std::string> unknown;
		std::string file;
		for (size_t i = (File(file) ? 1 : 0); i < m_Tokens.size(); ++i)
		{
			const Option* option = FindOption(m_Tokens[i]);
			if (!option)
				unknown.push_back(m_Tokens[i]);
			else if (!option->value.empty())
				++i;
		}
		return unknown;
	}

	std::string Help() const
	{
		std::vector<std::string> names;
		size_t width = 0;
		for (const Option& option : m_Options)
		{
			std::string name = option.shortName.empty() ? "    " + option.name : option.shortName + ", " + option.name;
			if (!option.value.empty())
				name += " " + option.value;
			width = std::max(width, name.size());
			names.push_back(name);
		}

		std::ostringstream help;
		if (!m_About.empty())
			help << m_About << "\n\n";
		help << "usage: " << std::filesystem::path(m_WorkingDirectory).filename().string() << " " << m_Usage << "\n\noptions:\n";
		for (size_t i = 0; i < m_Options.size(); ++i)
			help << "  " << names[i] << std::string(width - names[i].size() + 2, ' ') << m_Options[i].description << "\n";
		return help.str();
	}

private:
	const Option* FindOption(const std::string& name) const
	{
		for (const Option& option : m_Options)
		{
			if (option.name == name || (!option.shortName.empty() && option.shortName == name))
				return &option;
		}
		return nullptr;
	}

	std::vector<std::string>::const_iterator FindToken(const std::string& option) const
	{
		const Option* registered = FindOption(option);
		assert(registered && "Option not registered with AddOption");
		if (!registered)
			return m_Tokens.end();

		return std::find_if(m_Tokens.begin(), m_Tokens.end(), [registered](const std::string& token)
			{
				return token == registered->name || (!registered->shortName.empty() && token == registered->shortName);
			});
	}

	std::vector<std::string> m_Tokens;
	std::string m_WorkingDirectory;
	std::vector<Option> m_Options;
	std::string m_About;
	std::string m_Usage = "[options]";
};
