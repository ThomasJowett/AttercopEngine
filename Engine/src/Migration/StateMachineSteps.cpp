#include "Migration/MigrationSteps.h"

#include "TinyXml2/tinyxml2.h"
#include "Migration/Migration.h"

#include <vector>

namespace Migration
{
	namespace
	{
		// How far below the Entry node the Any State node is placed
		constexpr float k_AnyStateOffsetY = 120.0f;

		// An empty blackboard first, and an Any State node below Entry; every <Transition> is kept as a manual one
		bool AddBlackboardAndAnyState(tinyxml2::XMLDocument& document, Report&)
		{
			tinyxml2::XMLElement* root = document.RootElement();

			if (!root->FirstChildElement("Blackboard"))
				root->InsertFirstChild(document.NewElement("Blackboard"));

			if (!root->FirstChildElement("AnyState"))
			{
				tinyxml2::XMLElement* anyState = document.NewElement("AnyState");
				tinyxml2::XMLElement* entry = root->FirstChildElement("Entry");
				anyState->SetAttribute("x", entry ? entry->FloatAttribute("x") : 0.0f);
				anyState->SetAttribute("y", (entry ? entry->FloatAttribute("y") : 0.0f) + k_AnyStateOffsetY);
				root->InsertAfterChild(entry ? entry : root->FirstChildElement("Blackboard"), anyState);
			}
			return true;
		}
	}

	std::vector<Step> StateMachineSteps()
	{
		return {
			{ FileType::StateMachine, 1, "Arrows are now transitions: a blackboard and an Any State node added, and ChangeState only follows drawn arrows", &AddBlackboardAndAnyState },
		};
	}
}
