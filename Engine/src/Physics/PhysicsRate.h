#pragma once

#include <cstdint>
#include <vector>

namespace tinyxml2
{
	class XMLElement;
}

// The project's physics steps per second, saved in the .proj as <Physics StepsPerSecond="100"/>
namespace PhysicsRate
{
	static constexpr int s_Default = 100;
	static constexpr int s_Min = 30;
	static constexpr int s_Max = 240;

	int Clamp(int stepsPerSecond);
	// The default when the project has none
	int Read(const tinyxml2::XMLElement* projectRoot);
	void Write(tinyxml2::XMLElement* projectRoot, int stepsPerSecond);
	// From a .proj file's contents, such as the copy in an exported game's bundle
	int ReadFromData(const std::vector<uint8_t>& data);
}
