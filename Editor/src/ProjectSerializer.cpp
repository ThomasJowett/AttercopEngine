#include "ProjectSerializer.h"

#include "TinyXml2/tinyxml2.h"
#include "Utilities/SerializationUtils.h"
#include "Logging/Logger.h"
#include "Migration/Migration.h"
#include "Physics/PhysicsRate.h"
#include "ProjectData.h"

#include <cstdint>

namespace ProjectSerializer
{
	// Overwrites an unreadable project file with a default project
	static bool ReplaceWithDefaultProject(ProjectData& data, const std::filesystem::path& filepath)
	{
		ENGINE_WARN("Replacing {0} with a new project file", filepath.string());
		data = ProjectData();
		// The project's other files may be old, so the next open upgrades them
		data.engineVersion = 0;
		return Serialize(data, filepath);
	}

	bool Serialize(const ProjectData& data, const std::filesystem::path& filepath)
	{
		if (data.formatVersion > Migration::CurrentVersion(Migration::FileType::Project))
		{
			ENGINE_ERROR("Not saving {0}: it was saved by a newer version of Attercop, and saving would lose what this version can't read", filepath.string());
			return false;
		}

		tinyxml2::XMLDocument doc;
		tinyxml2::XMLElement* pRoot = doc.NewElement("Project");
		doc.InsertFirstChild(pRoot);

		if (data.engineVersion > 0)
			pRoot->SetAttribute("EngineVersion", data.engineVersion);
		pRoot->SetAttribute("FormatVersion", Migration::CurrentVersion(Migration::FileType::Project));

		if (!data.defaultScene.empty())
			SerializationUtils::Encode(pRoot->InsertNewChildElement("DefaultScene"), std::filesystem::path(data.defaultScene));

		if (!data.icon.empty())
			SerializationUtils::Encode(pRoot->InsertNewChildElement("Icon"), std::filesystem::path(data.icon));

		pRoot->InsertNewChildElement("Description")->SetText(data.description.c_str());
		pRoot->InsertNewChildElement("SpriteAtlasPageSize")->SetText(data.spriteAtlasPageSize);
		PhysicsRate::Write(pRoot, data.physicsStepsPerSecond);

		return doc.SaveFile(filepath.string().c_str()) == tinyxml2::XML_SUCCESS;
	}

	bool Deserialize(ProjectData& data, const std::filesystem::path& filepath)
	{
		if (filepath.empty() || !std::filesystem::exists(filepath))
		{
			ENGINE_ERROR("Could not find project file: {0}", filepath.string());
			return false;
		}

		tinyxml2::XMLDocument doc;
		if (doc.LoadFile(filepath.string().c_str()) != tinyxml2::XML_SUCCESS)
		{
			ENGINE_ERROR("Could not load project file: {0}, {1} on line {2}", filepath.string(), doc.ErrorName(), doc.ErrorLineNum());
			return ReplaceWithDefaultProject(data, filepath);
		}

		tinyxml2::XMLElement* pRoot = doc.FirstChildElement("Project");
		if (!pRoot)
		{
			ENGINE_ERROR("Not a valid project file, could not find the Project node: {0}", filepath.string());
			return ReplaceWithDefaultProject(data, filepath);
		}

		const int formatVersion = Migration::GetVersion(pRoot);
		const int engineVersion = pRoot->IntAttribute("EngineVersion", 0);
		Migration::Report report;
		Migration::Upgrade(Migration::FileType::Project, doc, filepath, report);
		pRoot = doc.FirstChildElement("Project");
		if (!pRoot)
			return false;

		data = ProjectData();
		data.formatVersion = formatVersion;
		data.engineVersion = engineVersion;

		std::filesystem::path defaultScene;
		SerializationUtils::Decode(pRoot->FirstChildElement("DefaultScene"), defaultScene);
		data.defaultScene = defaultScene.string();

		std::filesystem::path icon;
		SerializationUtils::Decode(pRoot->FirstChildElement("Icon"), icon);
		data.icon = icon.string();

		if (const tinyxml2::XMLElement* pDescription = pRoot->FirstChildElement("Description"); pDescription && pDescription->GetText())
			data.description = pDescription->GetText();

		data.spriteAtlasPageSize = pRoot->FirstChildElement("SpriteAtlasPageSize") ? (uint32_t)pRoot->FirstChildElement("SpriteAtlasPageSize")->IntText(2048) : 2048;
		data.physicsStepsPerSecond = PhysicsRate::Read(pRoot);

		return true;
	}
}
