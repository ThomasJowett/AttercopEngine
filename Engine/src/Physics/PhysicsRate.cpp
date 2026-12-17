#include "PhysicsRate.h"

#include "TinyXml2/tinyxml2.h"

#include <algorithm>

namespace PhysicsRate
{
	int Clamp(int stepsPerSecond)
	{
		return std::clamp(stepsPerSecond, s_Min, s_Max);
	}

	int Read(const tinyxml2::XMLElement* projectRoot)
	{
		const tinyxml2::XMLElement* physics = projectRoot ? projectRoot->FirstChildElement("Physics") : nullptr;
		return Clamp(physics ? physics->IntAttribute("StepsPerSecond", s_Default) : s_Default);
	}

	void Write(tinyxml2::XMLElement* projectRoot, int stepsPerSecond)
	{
		projectRoot->InsertNewChildElement("Physics")->SetAttribute("StepsPerSecond", Clamp(stepsPerSecond));
	}

	int ReadFromData(const std::vector<uint8_t>& data)
	{
		tinyxml2::XMLDocument doc;
		if (data.empty() || doc.Parse(reinterpret_cast<const char*>(data.data()), data.size()) != tinyxml2::XML_SUCCESS)
			return s_Default;
		return Read(doc.FirstChildElement("Project"));
	}
}
