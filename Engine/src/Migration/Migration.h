#pragma once

#include <filesystem>
#include <string>
#include <vector>

namespace tinyxml2
{
class XMLDocument;
class XMLElement;
}

// Upgrades scene, state machine, tileset and project files from older formats
namespace Migration
{
	enum class FileType { Scene, StateMachine, Project, Tileset };

	// What an upgrade did
	struct Report
	{
		std::vector<std::string> steps;	// descriptions of the steps applied, in order
		std::vector<std::string> warnings;
		std::vector<std::string> errors;
	};

	struct Step
	{
		FileType type;
		int from;	// upgrades from this version to from + 1
		const char* description;	// listed in the console, e.g. "Enums saved by name"
		bool (*apply)(tinyxml2::XMLDocument& document, Report& report);
	};

	// Each type keeps only the step from its previous format, so older files may not upgrade correctly
	struct StepList
	{
		int sceneVersion = 1;	// the current scene FormatVersion
		int stateMachineVersion = 1;
		std::vector<Step> steps;	// scene steps first, each type's in version order
		int projectVersion = 1;	// the .proj's own format, which has no steps
		int tilesetVersion = 1;
	};

	const StepList& Steps();

	// The FormatVersion a type is saved in now
	int CurrentVersion(FileType type, const StepList& steps = Steps());

	// The root's FormatVersion, 1 when it has none
	int GetVersion(const tinyxml2::XMLElement* root);

	// Sets FormatVersion after EngineVersion when there is one, otherwise last
	void SetVersion(tinyxml2::XMLElement* root, int version);

	enum class Result { UpToDate, Upgraded, TooNew, Failed };

	// Runs every step from the document's version to the current one, in place. Scene documents have a
	// <Scene> root, or an <Entity> root when pasted. A document more than one format behind gets a warning
	// and the steps that are kept. Warnings and errors are logged naming the file.
	Result Upgrade(FileType type, tinyxml2::XMLDocument& document, const std::filesystem::path& file, Report& report,
		const StepList& steps = Steps());

	struct ProjectReport
	{
		struct File
		{
			std::filesystem::path path;	// relative to the project folder
			std::vector<std::string> steps;	// the steps applied, or why it failed
			std::vector<std::string> warnings;
		};

		std::vector<File> upgraded;
		std::vector<File> failed;
		bool filesChecked = false;	// the project's files were read
		bool projectRaised = false;	// the .proj was written with this engine's EngineVersion

		bool Succeeded() const { return failed.empty(); }
	};

	enum class Sweep
	{
		WhenOlder,	// only when the .proj's EngineVersion is older than this engine, or missing
		Always
	};

	// Upgrades and writes back every .scene, .statemachine and .tileset file in the project, then, if none failed, sets the
	// .proj's EngineVersion to this engine's, which marks the project as upgraded by it
	ProjectReport UpgradeProject(const std::filesystem::path& projectFile, const StepList& steps = Steps(), Sweep sweep = Sweep::WhenOlder);
}
