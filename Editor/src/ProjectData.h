#pragma once

#include <string>
#include <cstdint>

#include "Core/Version.h"
#include "Migration/Migration.h"
#include "Physics/PhysicsRate.h"

struct ProjectData
{
	std::string defaultScene;

	std::string description;

	// Project-relative path to a PNG
	std::string icon;

	uint32_t spriteAtlasPageSize = 2048;

	int physicsStepsPerSecond = PhysicsRate::s_Default;

	// The .proj's FormatVersion as read, so one from a newer Attercop isn't saved over
	int formatVersion = Migration::CurrentVersion(Migration::FileType::Project);

	// The engine the project was last upgraded by, 0 if none; only Migration::UpgradeProject raises it
	int engineVersion = VERSION;
};
