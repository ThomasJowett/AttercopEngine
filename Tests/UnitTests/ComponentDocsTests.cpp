#include "vendor/doctest.h"
#include "TestHelpers.h"

#include "AI/StateMachineSerializer.h"
#include "Asset/AudioClip.h"
#include "Asset/Font.h"
#include "Asset/LuaScript.h"
#include "Asset/Material.h"
#include "Asset/PhysicsMaterial.h"
#include "Asset/SpriteSheet.h"
#include "Asset/StaticMesh.h"
#include "Asset/Tileset.h"
#include "Core/Application.h"
#include "Reflection/Reflection.h"
#include "Scene/AssetManager.h"
#include "Scene/Components.h"
#include "Scene/Entity.h"
#include "Scene/Scene.h"
#include "Scene/SceneSerializer.h"

#include "TinyXml2/tinyxml2.h"
#include <stb/stb_image_write.h>
#include "AI/StateMachine.h"
#include "Asset/Asset.h"
#include "Core/UUID.h"
#include "Core/core.h"
#include "Reflection/ComponentType.h"

#include <algorithm>
#include <cctype>
#include <cstring>
#include <fstream>
#include <string>
#include <vector>
#include <cstdint>
#include <filesystem>
#include <ios>
#include <optional>

// Loads every ```xml example on the component pages, as a scene would, and checks it loads without warnings and that
// what it says survives a save
namespace ComponentDocsTests
{
	struct Example
	{
		std::filesystem::path page;	// relative to the repository
		int line = 0;	// of the ```xml fence
		std::string xml;
	};

	std::vector<Example> FindExamples()
	{
		std::vector<std::filesystem::path> pages;
		for (const auto& entry : std::filesystem::recursive_directory_iterator(RepositoryPath("docs/Components")))
		{
			if (entry.is_regular_file() && entry.path().extension() == ".md")
				pages.push_back(entry.path());
		}
		std::sort(pages.begin(), pages.end());

		std::vector<Example> examples;
		for (const std::filesystem::path& page : pages)
		{
			std::ifstream file(page);
			std::string line;
			int number = 0;
			Example* open = nullptr;
			while (std::getline(file, line))
			{
				++number;
				if (!line.empty() && line.back() == '\r')
					line.pop_back();
				if (!open && line == "```xml")
				{
					examples.push_back({ page.lexically_relative(RepositoryPath("")), number, {} });
					open = &examples.back();
				}
				else if (open && line.rfind("```", 0) == 0)
					open = nullptr;
				else if (open)
					open->xml += line + "\n";
			}
		}
		return examples;
	}

	// A temporary project folder that the engine loads assets from, restoring the open document afterwards
	struct TemporaryProject
	{
		std::filesystem::path directory = std::filesystem::temp_directory_path() / "AttercopComponentDocsTests";
		std::filesystem::path previous = Application::GetOpenDocument();

		TemporaryProject()
		{
			std::filesystem::remove_all(directory);
			std::filesystem::create_directories(directory);
			std::ofstream(directory / "Docs.scene") << "<Scene/>";
			Application::SetOpenDocument(directory / "Docs.scene");
		}
		~TemporaryProject()
		{
			if (!previous.empty())
				Application::SetOpenDocument(previous);
			std::filesystem::remove_all(directory);
		}
	};

	void Collect(const tinyxml2::XMLElement* element, std::vector<const tinyxml2::XMLElement*>& elements)
	{
		elements.push_back(element);
		for (const tinyxml2::XMLElement* child = element->FirstChildElement(); child; child = child->NextSiblingElement())
			Collect(child, elements);
	}

	std::string Extension(const char* path)
	{
		std::string extension = std::filesystem::path(path).extension().string();
		std::transform(extension.begin(), extension.end(), extension.begin(), [](unsigned char c) { return (char)std::tolower(c); });
		return extension;
	}

	void WriteFile(const std::filesystem::path& path, const std::string& text)
	{
		std::filesystem::create_directories(path.parent_path());
		std::ofstream(path, std::ios::binary) << text;
	}

	// The sprite sheet an <Animation> example is loaded in
	constexpr const char* sheetTexture = "Sprites/Sheet.png";

	// Every asset the example names: a placeholder held in the asset manager, or for files read straight from disk an
	// empty one written to the project. False for a file type the test doesn't know
	bool ProvideAssets(const tinyxml2::XMLElement* root, const std::filesystem::path& project, std::vector<Ref<Asset>>& held,
		std::string& unknown)
	{
		if (std::strcmp(root->Name(), "Animation") == 0)
			held.push_back(AssetManager::GetTexture(sheetTexture));

		std::vector<const tinyxml2::XMLElement*> elements;
		Collect(root, elements);
		for (const tinyxml2::XMLElement* element : elements)
		{
			const char* path = element->Attribute("Filepath");
			if (!path)
				continue;
			const std::string extension = Extension(path);
			const std::filesystem::path target = project / path;
			if (extension == ".png")
			{
				// A tileset's image, big enough for its tiles
				if (std::strcmp(root->Name(), "Tileset") == 0 && !std::filesystem::exists(target))
				{
					const std::vector<uint8_t> pixels(64 * 64 * 4, 255);
					std::filesystem::create_directories(target.parent_path());
					stbi_write_png(target.string().c_str(), 64, 64, 4, pixels.data(), 64 * 4);
				}
				held.push_back(AssetManager::GetTexture(path));
			}
			else if (extension == ".spritesheet")
				held.push_back(AssetManager::GetAsset<SpriteSheet>(path));
			else if (extension == ".staticmesh")
				held.push_back(AssetManager::GetAsset<StaticMesh>(path));
			else if (extension == ".material")
				held.push_back(AssetManager::GetAsset<Material>(path));
			else if (extension == ".physicsmaterial")
				held.push_back(AssetManager::GetAsset<PhysicsMaterial>(path));
			else if (extension == ".ttf")
				held.push_back(AssetManager::GetAsset<Font>(path));
			else if (extension == ".tileset")
				held.push_back(AssetManager::GetAsset<Tileset>(path));
			else if (extension == ".mp3" || extension == ".wav" || extension == ".ogg")
				held.push_back(AssetManager::GetAsset<AudioClip>(path));
			else if (extension == ".lua")
				held.push_back(AssetManager::GetAsset<LuaScript>(path));
			else if (extension == ".behaviourtree")
				WriteFile(target, "<BehaviourTree>\n    <Blackboard/>\n    <Root/>\n</BehaviourTree>\n");
			else if (extension == ".statemachine")
			{
				StateMachine empty;
				WriteFile(target, StateMachineSerializer::SerializeToString(&empty));
			}
			else
			{
				unknown = path;
				return false;
			}
		}
		return true;
	}

	// Each entity a reference points at, made with the ID and name the example gives
	void ProvideReferencedEntities(const tinyxml2::XMLElement* root, Scene& scene)
	{
		std::vector<const tinyxml2::XMLElement*> elements;
		Collect(root, elements);
		for (const tinyxml2::XMLElement* element : elements)
		{
			const char* id = element->Attribute("ID");
			if (!id || std::strcmp(element->Name(), "Entity") == 0)
				continue;
			if (std::optional<Uuid> parsed = Uuid::Parse(id))
				scene.CreateEntity(*parsed, element->Attribute("Name") ? element->Attribute("Name") : "Target");
		}
	}

	// All the element's own text, wherever it is among its children, without whitespace
	std::string TextOf(const tinyxml2::XMLElement* element)
	{
		std::string result;
		for (const tinyxml2::XMLNode* node = element->FirstChild(); node; node = node->NextSibling())
		{
			const tinyxml2::XMLText* text = node->ToText();
			for (const char* c = text ? text->Value() : ""; *c; ++c)
			{
				if (!std::isspace((unsigned char)*c))
					result += *c;
			}
		}
		return result;
	}

	// What's in expected that actual lacks or has differently, as "<Element> Name=..." lines; children are matched by
	// name, in order
	void Compare(const tinyxml2::XMLElement* expected, const tinyxml2::XMLElement* actual, const std::string& path,
		std::string& differences)
	{
		for (const tinyxml2::XMLAttribute* attribute = expected->FirstAttribute(); attribute; attribute = attribute->Next())
		{
			const char* saved = actual->Attribute(attribute->Name());
			if (!saved || std::strcmp(saved, attribute->Value()) != 0)
			{
				differences += path + " " + attribute->Name() + "=\"" + attribute->Value() + "\" saved as "
					+ (saved ? std::string("\"") + saved + "\"" : "nothing") + "\n";
			}
		}
		const std::string expectedText = TextOf(expected);
		if (!expectedText.empty() && expectedText != TextOf(actual))
			differences += path + " text \"" + expectedText + "\" saved as \"" + TextOf(actual) + "\"\n";

		std::vector<std::string> seen;
		for (const tinyxml2::XMLElement* child = expected->FirstChildElement(); child; child = child->NextSiblingElement())
		{
			const size_t index = (size_t)std::count(seen.begin(), seen.end(), child->Name());
			seen.push_back(child->Name());
			const tinyxml2::XMLElement* match = actual->FirstChildElement(child->Name());
			for (size_t i = 0; match && i < index; ++i)
				match = match->NextSiblingElement(child->Name());
			const std::string childPath = path + " <" + child->Name() + ">";
			if (match)
				Compare(child, match, childPath, differences);
			else
				differences += childPath + " isn't saved\n";
		}
	}

	std::string CompareWithSaved(const tinyxml2::XMLElement* expected, const std::string& savedXml)
	{
		tinyxml2::XMLDocument saved;
		if (saved.Parse(savedXml.c_str()) != tinyxml2::XML_SUCCESS || !saved.RootElement())
			return "the saved XML doesn't parse\n";
		std::string differences;
		Compare(expected, saved.RootElement(), std::string("<") + expected->Name() + ">", differences);
		return differences;
	}

	// The example as an entity tree: itself if it's an <Entity>, otherwise a component inside one
	void LoadAsEntity(const tinyxml2::XMLElement* root, std::string& differences)
	{
		const bool isEntity = std::strcmp(root->Name(), "Entity") == 0;
		tinyxml2::XMLDocument entityDocument;
		tinyxml2::XMLElement* entityElement = nullptr;
		if (isEntity)
			entityElement = root->DeepClone(&entityDocument)->ToElement();
		else
		{
			entityElement = entityDocument.NewElement("Entity");
			entityElement->SetAttribute("Name", "Example");
			entityElement->SetAttribute("ID", "4242-4242");
			entityElement->InsertEndChild(root->DeepClone(&entityDocument));
		}
		entityDocument.InsertEndChild(entityElement);

		Scene scene("");
		ProvideReferencedEntities(root, scene);
		Entity entity = SceneSerializer::DeserializeEntity(&scene, entityElement, false);
		REQUIRE(entity);

		const std::string saved = SceneSerializer::SerializeEntity(entity);
		if (isEntity)
			differences = CompareWithSaved(root, saved);
		else
		{
			tinyxml2::XMLDocument savedEntity;
			REQUIRE(savedEntity.Parse(saved.c_str()) == tinyxml2::XML_SUCCESS);
			const tinyxml2::XMLElement* component = savedEntity.RootElement()->FirstChildElement(root->Name());
			if (!component)
				differences = std::string("<") + root->Name() + "> isn't saved\n";
			else
			{
				tinyxml2::XMLPrinter printer;
				component->Accept(&printer);
				differences = CompareWithSaved(root, printer.CStr());
			}
		}
	}

	// A whole .statemachine file
	void LoadStateMachine(const std::string& xml, std::string& differences)
	{
		const std::vector<uint8_t> data(xml.begin(), xml.end());
		Ref<StateMachine> stateMachine = StateMachineSerializer::Deserialize("Example.statemachine", data);
		REQUIRE(stateMachine);
		tinyxml2::XMLDocument expected;
		REQUIRE(expected.Parse(xml.c_str()) == tinyxml2::XML_SUCCESS);
		differences = CompareWithSaved(expected.RootElement(), StateMachineSerializer::SerializeToString(stateMachine.get()));
	}

	// A whole .tileset file
	void LoadTileset(const std::string& xml, const tinyxml2::XMLElement* root, std::string& differences)
	{
		Tileset tileset;
		CHECK(tileset.Load("Example.tileset", std::vector<uint8_t>(xml.begin(), xml.end())));
		differences = CompareWithSaved(root, tileset.SaveToText());
	}

	// An <Animation> from a .spritesheet, in a sprite sheet of its own
	void LoadAnimation(const tinyxml2::XMLElement* root)
	{
		tinyxml2::XMLDocument sheet;
		tinyxml2::XMLElement* sheetElement = sheet.NewElement("SpriteSheet");
		sheetElement->SetAttribute("SpriteWidth", 16);
		sheetElement->SetAttribute("SpriteHeight", 16);
		sheetElement->InsertNewChildElement("Texture")->SetAttribute("Filepath", sheetTexture);
		sheetElement->InsertEndChild(root->DeepClone(&sheet));
		sheet.InsertEndChild(sheetElement);
		tinyxml2::XMLPrinter printer;
		sheet.Accept(&printer);
		const std::string text = printer.CStr();

		SpriteSheet spriteSheet;
		CHECK(spriteSheet.Load("Example.spritesheet", std::vector<uint8_t>(text.begin(), text.end())));
	}

	TEST_CASE("Every XML example on the component pages loads without warnings and survives a save")
	{
		RegisterComponents();
		const std::vector<Example> examples = FindExamples();
		REQUIRE(examples.size() > 30);

		TemporaryProject project;
		for (const Example& example : examples)
		{
			INFO(example.page.generic_string() << ", line " << example.line << ":\n" << example.xml);

			tinyxml2::XMLDocument document;
			if (document.Parse(example.xml.c_str()) != tinyxml2::XML_SUCCESS || !document.RootElement())
			{
				FAIL_CHECK("doesn't parse: " << document.ErrorStr());
				continue;
			}
			const tinyxml2::XMLElement* root = document.RootElement();
			const std::string rootName = root->Name();

			std::vector<Ref<Asset>> held;
			std::string unknown;
			if (!ProvideAssets(root, project.directory, held, unknown))
			{
				FAIL_CHECK("the test doesn't know what asset " << unknown << " is");
				continue;
			}

			const Reflection::ComponentType* component = Reflection::FindComponent(rootName);
			std::string differences;
			WarningCapture warnings;
			if (root->Attribute("FormatVersion") && rootName == "StateMachine")
				LoadStateMachine(example.xml, differences);
			else if (rootName == "Entity" || (component && !component->IsInternal()))
				LoadAsEntity(root, differences);
			else if (rootName == "Animation")
				LoadAnimation(root);
			else if (rootName == "Tileset")
				LoadTileset(example.xml, root, differences);
			else
			{
				FAIL_CHECK("<" << rootName << "> isn't a component, an entity, or a file the test knows");
				continue;
			}

			CHECK_MESSAGE(warnings.Text().empty(), warnings.Text());
			CHECK_MESSAGE(differences.empty(), differences);
		}
	}
}
