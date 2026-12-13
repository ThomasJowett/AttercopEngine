#include "vendor/doctest.h"

#include "Core/InputParser.h"

#include <filesystem>
#include <initializer_list>
#include <string>
#include <vector>

namespace InputParserTests
{
	// Holds the argv strings for as long as the parser is used
	struct Arguments
	{
		Arguments(std::initializer_list<std::string> arguments)
			: strings(arguments)
		{
			for (std::string& argument : strings)
				pointers.push_back(argument.data());
		}

		int Count() const { return (int)pointers.size(); }
		char** Values() { return pointers.data(); }

		std::vector<std::string> strings;
		std::vector<char*> pointers;
	};

	void AddTestOptions(InputParser& parser)
	{
		parser.AddOption("--headless", "", "Run without a window");
		parser.AddOption("--log", "<path>", "Write the log here");
		parser.AddOption("--version", "", "Print the version", "-v");
	}
}

using namespace InputParserTests;

TEST_CASE("InputParser reads flags and values")
{
	Arguments arguments{ "Program", "--log", "out.txt", "-v" };
	InputParser parser(arguments.Count(), arguments.Values());
	AddTestOptions(parser);

	CHECK(parser.CmdOptionExists("--log"));
	CHECK(parser.GetCmdOption("--log") == "out.txt");
	CHECK(parser.CmdOptionExists("--version"));
	CHECK_FALSE(parser.CmdOptionExists("--headless"));
	CHECK(parser.GetCmdOption("--headless").empty());
	CHECK(parser.UnknownArguments().empty());
}

TEST_CASE("InputParser reports arguments that aren't registered")
{
	Arguments arguments{ "Program", "--headless", "--auto-play", "--log", "--profile" };
	InputParser parser(arguments.Count(), arguments.Values());
	AddTestOptions(parser);

	// --profile is --log's value, so only --auto-play is unknown
	CHECK(parser.UnknownArguments() == std::vector<std::string>{ "--auto-play" });
}

TEST_CASE("InputParser accepts a file as the first argument only")
{
	std::string file = std::filesystem::absolute(__FILE__).string();
	Arguments first{ "Program", file, "--headless" };
	InputParser firstParser(first.Count(), first.Values());
	AddTestOptions(firstParser);

	std::string found;
	CHECK(firstParser.File(found));
	CHECK(found == file);
	CHECK(firstParser.UnknownArguments().empty());

	Arguments later{ "Program", "--headless", file };
	InputParser laterParser(later.Count(), later.Values());
	AddTestOptions(laterParser);

	CHECK_FALSE(laterParser.File(found));
	CHECK(laterParser.UnknownArguments() == std::vector<std::string>{ file });

	Arguments missing{ "Program", "NotAFile.proj" };
	InputParser missingParser(missing.Count(), missing.Values());
	CHECK(missingParser.UnknownArguments() == std::vector<std::string>{ "NotAFile.proj" });
}

TEST_CASE("InputParser builds its help from the registered options")
{
	Arguments arguments{ "Program" };
	InputParser parser(arguments.Count(), arguments.Values());
	parser.SetAbout("About text");
	parser.SetUsage("[file] [options]");
	AddTestOptions(parser);

	std::string help = parser.Help();
	CHECK(help.find("About text") == 0);
	CHECK(help.find("usage: Program [file] [options]") != std::string::npos);
	CHECK(help.find("-h, --help") != std::string::npos);
	CHECK(help.find("-v, --version") != std::string::npos);
	CHECK(help.find("--log <path>") != std::string::npos);
	CHECK(help.find("Write the log here") != std::string::npos);
	CHECK(help.find("Run without a window") != std::string::npos);
}
