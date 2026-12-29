#pragma once
#include <Events/Event.h>
#include <cctype>
#include <cstddef>
#include <filesystem>
#include <sstream>
#include <string>
#include "Logging/Instrumentor.h"

class LuaErrorEvent : public Event
{
public:
	LuaErrorEvent(int line, const std::string& file, const std::string& errorMessage)
		: m_Line(line), m_File(file), m_Message(errorMessage) {
	}

	// file is the script whose code failed. The row points at where the error is, which can be another file, such as a
	// required module; then the message starts with the script it came from. Only the first line is kept, not the traceback
	LuaErrorEvent(const std::string& file, const char* luaError)
		: m_Line(1), m_File(file)
	{
		PROFILE_FUNCTION();
		std::string text = luaError ? luaError : "";
		text = text.substr(0, text.find('\n'));

		std::string location;
		int line = 1;
		std::string rest;
		if (!SplitLocation(text, location, line, rest))
		{
			m_Message = text;
			return;
		}

		m_Line = line;
		if (SameFile(location, file))
		{
			m_Message = rest;
			return;
		}
		m_Message = std::filesystem::path(file).filename().string() + " -> " + std::filesystem::path(location).filename().string()
			+ ":" + std::to_string(line) + ": " + rest;
		m_File = location;
	}

	// "[string "Script.lua"]:3: message" or "Scripts/Module.lua:3: message"
	static bool SplitLocation(const std::string& text, std::string& location, int& line, std::string& rest)
	{
		size_t locationEnd = std::string::npos;
		size_t lineStart = std::string::npos;
		if (text.rfind("[string \"", 0) == 0)
		{
			const size_t close = text.find("\"]:");
			if (close == std::string::npos)
				return false;
			location = text.substr(9, close - 9);
			lineStart = close + 3;
		}
		else
		{
			for (size_t at = text.find(".lua:"); at != std::string::npos; at = text.find(".lua:", at + 1))
			{
				if (at + 5 < text.size() && std::isdigit((unsigned char)text[at + 5]))
				{
					locationEnd = at + 4;
					break;
				}
			}
			if (locationEnd == std::string::npos)
				return false;
			location = text.substr(0, locationEnd);
			lineStart = locationEnd + 1;
		}

		size_t lineEnd = lineStart;
		while (lineEnd < text.size() && std::isdigit((unsigned char)text[lineEnd]))
			lineEnd++;
		if (lineEnd == lineStart || lineEnd >= text.size() || text[lineEnd] != ':')
			return false;

		line = std::stoi(text.substr(lineStart, lineEnd - lineStart));
		const size_t messageStart = text.find_first_not_of(' ', lineEnd + 1);
		rest = messageStart == std::string::npos ? std::string() : text.substr(messageStart);
		return true;
	}

	// The same file, or one path the end of the other, e.g. "Scripts/A.lua" and "C:/Game/Scripts/A.lua"
	static bool SameFile(const std::string& a, const std::string& b)
	{
		const std::string x = std::filesystem::path(a).lexically_normal().generic_string();
		const std::string y = std::filesystem::path(b).lexically_normal().generic_string();
		auto endsWith = [](const std::string& path, const std::string& end)
		{
			return path.size() >= end.size() && path.compare(path.size() - end.size(), end.size(), end) == 0
				&& (path.size() == end.size() || path[path.size() - end.size() - 1] == '/');
		};
		return endsWith(x, y) || endsWith(y, x);
	}

	inline int GetLine() const { return m_Line; }
	inline const std::string& GetFile() const { return m_File; }
	inline const std::string& GetErrorMessage() const { return m_Message; }

	std::string to_string() const override
	{
		std::stringstream ss;
		ss << "LuaErrorEvent: " << m_File << ":(" << m_Line << ") " << m_Message;
		return ss.str();
	}

	EVENT_CLASS_TYPE(LUA_ERROR);
	EVENT_CLASS_CATEGORY(EventCategory::APPLICATION);
private:
	int m_Line;
	std::string m_File;
	std::string m_Message;
};