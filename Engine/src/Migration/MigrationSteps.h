#pragma once

#include "Migration.h"

#include <vector>

namespace Migration
{
	// The current FormatVersion of each type. When raising one, replace that type's step with the one from the
	// previous format.
	constexpr int currentSceneVersion = 2;
	constexpr int currentStateMachineVersion = 2;
	constexpr int currentTilesetVersion = 2;
	// The .proj's own format, which has no steps
	constexpr int currentProjectVersion = 2;

	// The step from each type's previous format, or none while it's at 1
	std::vector<Step> SceneSteps();
	std::vector<Step> StateMachineSteps();
	std::vector<Step> TilesetSteps();
}
