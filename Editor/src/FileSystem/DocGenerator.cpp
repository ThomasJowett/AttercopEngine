#include "DocGenerator.h"
#include "Scripting/Lua/LuaManager.h"
#include "Core/Colour.h"
#include "Scripting/Lua/LuaApiEntry.h"
#include "Reflection/ComponentType.h"
#include "Reflection/Reflection.h"
#include "Reflection/SceneXml.h"
#include "Reflection/Value.h"

#include <fstream>
#include <memory>
#include <map>
#include <set>
#include <algorithm>
#include <iostream>
#include <cctype>
#include <cstdio>
#include <string>
#include <vector>

namespace
{
	void WriteEntry(std::ofstream& file, const LuaApiEntry& entry)
	{
		if (entry.kind == LuaApiEntry::Kind::Property)
			file << "- **" << entry.name << "** (`" << entry.type << "`): " << entry.description << "\n";
		else if (entry.kind == LuaApiEntry::Kind::Function || entry.kind == LuaApiEntry::Kind::ComponentAccessor)
		{
			file << "- **" << entry.name << entry.FormatParameters() << (entry.type.empty() ? "" : " → " + entry.type) << "**: " << entry.description << "\n";
			if (std::find(entry.parameters.begin(), entry.parameters.end(), "unknown") != entry.parameters.end())
				std::cerr << "Warning: " << (entry.component.empty() ? "" : entry.component + ".") << entry.name << " takes a type with no Lua name - add a LUA_TYPE_NAME for it" << std::endl;
		}
		else
			file << "- **" << entry.name << "**: " << entry.description << "\n";
	}

	void SortByName(std::vector<LuaApiEntry>& entries)
	{
		std::sort(entries.begin(), entries.end(), [](const LuaApiEntry& a, const LuaApiEntry& b) { return a.name < b.name; });
	}

	void SortByValue(std::vector<LuaApiEntry>& entries)
	{
		std::stable_sort(entries.begin(), entries.end(), [](const LuaApiEntry& a, const LuaApiEntry& b) { return std::stoi(a.description) < std::stoi(b.description); });
	}

	bool IsEnum(const std::vector<LuaApiEntry>& entries)
	{
		return !entries.empty() && std::all_of(entries.begin(), entries.end(), [](const LuaApiEntry& e) { return e.kind == LuaApiEntry::Kind::EnumValue; });
	}

	const char* const indexTitle = "# Lua API Reference";

	// The Lua type of a field that isn't bound to Lua
	std::string TypeName(const Reflection::FieldInfo& field)
	{
		using Reflection::ValueType;
		switch (field.type)
		{
		case ValueType::Bool: return "boolean";
		case ValueType::Int:
		case ValueType::UInt: return "integer";
		case ValueType::Float: return "number";
		case ValueType::String: return "string";
		case ValueType::Enum: return field.enumType ? field.enumType->name : "string";
		case ValueType::Asset: return field.assetType.empty() ? "asset" : field.assetType;
		case ValueType::Layer: return "collision layer";
		case ValueType::Mask: return "collision mask";
		case ValueType::List: return "list";
		default: return Reflection::ValueTypeName(field.type);
		}
	}

	// Markdown table cells can't hold a bar or a line break
	std::string Cell(std::string text)
	{
		std::string escaped;
		for (char c : text)
		{
			if (c == '|')
				escaped += "\\|";
			else
				escaped += c == '\n' ? ' ' : c;
		}
		return escaped;
	}

	// One row per field: its type, its default, where the scene file keeps it and what it does
	void WriteFieldTable(const std::filesystem::path& path, const Reflection::ComponentType& type, const std::vector<LuaApiEntry>& properties)
	{
		std::ofstream file(path);
		std::vector<const Reflection::FieldInfo*> fields;
		for (const Reflection::FieldInfo& field : type.fields)
		{
			if (field.IsSaved() || !field.Has(Reflection::FieldFlags::NoLua))
				fields.push_back(&field);
		}
		if (fields.empty())
			return;

		std::shared_ptr<void> defaults = type.create();
		file << "### Properties\n\n";
		file << "Scripts read and set these as properties of the component, as the type shown.\n\n";
		file << "| Name | Type | Default | Scene file | Description |\n";
		file << "| --- | --- | --- | --- | --- |\n";
		for (const Reflection::FieldInfo* field : fields)
		{
			auto lua = std::find_if(properties.begin(), properties.end(), [&](const LuaApiEntry& entry) { return entry.name == field->name; });
			std::string typeText = lua != properties.end() ? "`" + lua->type + "`" : field->IsCustom() ? "--" : "`" + TypeName(*field) + "`";
			if (field->type == Reflection::ValueType::Enum && field->enumType)
			{
				const std::vector<Reflection::EnumType::Entry>& entries = field->enumType->entries;
				for (size_t i = 0; i < entries.size(); ++i)
					typeText += (i == 0 ? ": " : i + 1 == entries.size() ? " or " : ", ") + std::string("`") + entries[i].name + "`";
			}
			if (field->type == Reflection::ValueType::Layer)
				typeText += ", the name of a [collision layer](../../collision-layers.md)";
			else if (field->type == Reflection::ValueType::Mask)
				typeText += ", written in the file as layer names separated by `, `, or `Everything` or `Nothing`";
			if (field->hasRange)
				typeText += ", " + Reflection::SceneXml::FloatToText(field->min) + " to " + Reflection::SceneXml::FloatToText(field->max);
			if (field->Has(Reflection::FieldFlags::SavedInDegrees))
				typeText += ", degrees in the file and radians in Lua";
			else if (field->Has(Reflection::FieldFlags::Degrees))
				typeText += ", in radians";

			const std::string defaultText = field->get && !field->IsCustom()
				? Reflection::SceneXml::DescribeValue(*field, field->get(defaults.get())) : "--";
			std::string placement = Reflection::SceneXml::DescribePlacement(type, *field);
			std::string description = field->description;
			if (lua == properties.end())
				description += ". Not in Lua";
			else if (field->Has(Reflection::FieldFlags::ReadOnly))
				description += ". Read-only";

			file << "| `" << field->name << "` | " << Cell(typeText) << " | " << Cell(defaultText) << " | "
				<< Cell(placement.empty() ? "not saved" : placement) << " | " << Cell(description) << " |\n";
		}
		file << "\n";
	}

	// Pages for types or enums that are no longer generated would otherwise be left behind.
	// Only clears a folder holding a previous output, in case the path points at hand-written docs.
	void RemovePreviousPages(const std::filesystem::path& outputDirectory)
	{
		std::ifstream index(outputDirectory / "index.md");
		std::string firstLine;
		if (!std::getline(index, firstLine) || firstLine != indexTitle)
			return;
		index.close();

		for (const auto& dirEntry : std::filesystem::directory_iterator(outputDirectory))
		{
			if (dirEntry.is_regular_file() && dirEntry.path().extension() == ".md")
				std::filesystem::remove(dirEntry.path());
		}
	}

	struct Enum
	{
		LuaApiEntry entry;
		std::vector<LuaApiEntry> values;	// in value order
	};

	// A small square of the colour, for the Colours values
	std::string ColourSwatch(const LuaApiEntry& value)
	{
		if (value.name == "Random")
			return "";
		Colour colour((Colours)std::stoi(value.description));
		char hex[8];
		snprintf(hex, sizeof(hex), "#%02x%02x%02x", (int)(colour.r * 255.0f + 0.5f), (int)(colour.g * 255.0f + 0.5f), (int)(colour.b * 255.0f + 0.5f));
		return std::string("<span style=\"display:inline-block;width:0.9em;height:0.9em;vertical-align:-0.1em;border:1px solid #8888;border-radius:2px;background:") + hex + "\"></span> ";
	}

	// The names only; the numbers behind them aren't something scripts should need
	void WriteEnum(std::ofstream& file, const Enum& e, const std::string& heading)
	{
		file << heading << " " << e.entry.name << "\n\n" << e.entry.description << "\n\n";
		for (const LuaApiEntry& value : e.values)
			file << "- " << (e.entry.name == "Colours" ? ColourSwatch(value) : "") << "`" << e.entry.name << "." << value.name << "`\n";
		file << "\n";
	}
}

void DocGenerator::Generate(const std::filesystem::path& outputDirectory)
{
	RemovePreviousPages(outputDirectory);
	std::filesystem::create_directories(outputDirectory);

	const std::vector<LuaApiEntry>& entries = LuaManager::GetIdentifiers();

	std::map<std::string, std::vector<LuaApiEntry>> byComponent;	// std::map, not unordered_map - alphabetical iteration gives stable page ordering below
	std::vector<LuaApiEntry> globalFunctions;	// bare functions with no owning table, e.g. ChangeScene()
	std::set<std::string> allComponentNames;	// every ECS component RegisterComponent<T> has run for, migrated to REFLECT_LUA_* or not

	for (const LuaApiEntry& entry : entries)
	{
		if (entry.kind == LuaApiEntry::Kind::ComponentAccessor)
		{
			allComponentNames.insert(entry.component);
			continue;
		}
		if (entry.kind == LuaApiEntry::Kind::Global)
			continue;
		if (entry.component.empty())
			globalFunctions.push_back(entry);
		else
			byComponent[entry.component].push_back(entry);
	}

	// A Kind::Global entry whose name matches a page generated above (e.g. "Log", added via
	// AddIdentifier("Log", ...) right where the Log table's own methods are registered) names
	// a globally-accessible table, not a plain value - link to its page instead of listing it
	// as a bullet. Anything left (e.g. CurrentEntity) is a genuine bare value.
	std::vector<LuaApiEntry> globalTables, globalEnums, globalValues;
	std::map<std::string, Enum> enums;
	for (const LuaApiEntry& entry : entries)
	{
		if (entry.kind != LuaApiEntry::Kind::Global)
			continue;
		if (!byComponent.count(entry.name))
			globalValues.push_back(entry);
		else if (IsEnum(byComponent[entry.name]))
		{
			globalEnums.push_back(entry);
			enums[entry.name] = { entry, byComponent[entry.name] };
			SortByValue(enums[entry.name].values);
		}
		else
			globalTables.push_back(entry);
	}

	SortByName(globalFunctions);
	SortByName(globalTables);
	SortByName(globalEnums);
	SortByName(globalValues);

	{
		std::ofstream file(outputDirectory / "Globals.md");
		file << "# Globals\n\n";
		file << "Functions and values available to every Lua script without going through an entity/component.\n\n";

		if (!globalFunctions.empty())
		{
			file << "## Functions\n\n";
			for (const LuaApiEntry& entry : globalFunctions)
				WriteEntry(file, entry);
			file << "\n";
		}

		if (!globalValues.empty())
		{
			file << "## Values\n\n";
			for (const LuaApiEntry& entry : globalValues)
				WriteEntry(file, entry);
			file << "\n";
		}

		if (!globalTables.empty())
		{
			file << "## Tables\n\n";
			file << "Always-available tables, called directly (e.g. `Log.Debug(...)`) rather than through an entity.\n\n";
			for (const LuaApiEntry& entry : globalTables)
				file << "- [" << entry.name << "](" << entry.name << ".md): " << entry.description << "\n";
			file << "\n";
		}

	}

	// Hand-written component pages live under docs/Components/<category>/<Name>.md. Found by
	// filename, so the generator doesn't need to know which category each component is in.
	const std::filesystem::path outputDir = outputDirectory.lexically_normal();
	const std::filesystem::path docsDir = (outputDir / "..").lexically_normal();
	std::map<std::string, std::filesystem::path> componentPages;	// component name -> page path relative to docs/
	if (std::filesystem::exists(docsDir / "Components"))
	{
		for (const auto& dirEntry : std::filesystem::recursive_directory_iterator(docsDir / "Components"))
		{
			if (dirEntry.is_regular_file() && dirEntry.path().extension() == ".md")
				componentPages[dirEntry.path().stem().string()] = dirEntry.path().lexically_normal().lexically_relative(docsDir);
		}
	}

	// Link from a page at docsRelativeFrom (relative to docs/) to docsRelativeTo
	auto linkBetween = [](const std::filesystem::path& docsRelativeFrom, const std::filesystem::path& docsRelativeTo)
	{
		return docsRelativeTo.lexically_relative(docsRelativeFrom.parent_path()).generic_string();
	};

	for (const std::string& componentName : allComponentNames)
	{
		if (!componentPages.count(componentName))
			std::cerr << "Warning: no documentation page for " << componentName << " - add docs/Components/<category>/" << componentName << ".md" << std::endl;
	}

	// Where each enum is listed: on the page it's documented on, or a page of its own
	std::map<std::string, std::filesystem::path> enumPages;	// enum name -> page path relative to docs/
	std::map<std::string, std::vector<const Enum*>> enumsOnPage;	// host page name -> enums listed on it
	for (const auto& [name, e] : enums)
	{
		const std::string& host = e.entry.documentedOn;
		bool hostIsComponent = allComponentNames.count(host) && componentPages.count(host);
		bool hostIsTable = !allComponentNames.count(host) && byComponent.count(host) && !IsEnum(byComponent[host]);
		if (!host.empty() && (hostIsComponent || hostIsTable))
		{
			enumPages[name] = hostIsComponent ? componentPages[host] : std::filesystem::path("LuaAPI") / (host + ".md");
			enumsOnPage[host].push_back(&e);
		}
		else
		{
			if (!host.empty())
				std::cerr << "Warning: " << name << " is documented on " << host << ", which has no page - giving it a page of its own" << std::endl;
			enumPages[name] = std::filesystem::path("LuaAPI") / (name + ".md");
		}
	}

	auto listedOnAnotherPage = [&](const std::string& name)
	{
		return enums.count(name) && enumPages[name] != std::filesystem::path("LuaAPI") / (name + ".md");
	};

	auto anchor = [](std::string name)
	{
		std::transform(name.begin(), name.end(), name.begin(), [](unsigned char c) { return (char)std::tolower(c); });
		return name;
	};

	{
		std::ofstream file(outputDirectory / "Globals.md", std::ios::app);
		if (!globalEnums.empty())
		{
			file << "## Enums\n\n";
			file << "Named values, used like `BodyType.Dynamic`.\n\n";
			for (const LuaApiEntry& entry : globalEnums)
			{
				std::string link = linkBetween("LuaAPI/Globals.md", enumPages[entry.name]);
				if (listedOnAnotherPage(entry.name))
					link += "#" + anchor(entry.name);
				file << "- [" << entry.name << "](" << link << "): " << entry.description << "\n";
			}
			file << "\n";
		}
	}

	for (auto& [component, componentEntries] : byComponent)
	{
		if (allComponentNames.count(component))
			continue;	// written as a fragment of the component's own page below
		if (listedOnAnotherPage(component))
			continue;

		std::vector<LuaApiEntry> properties, functions;
		for (const LuaApiEntry& entry : componentEntries)
			(entry.kind == LuaApiEntry::Kind::Property ? properties : functions).push_back(entry);

		SortByName(properties);
		SortByName(functions);

		std::ofstream file(outputDir / (component + ".md"));

		if (enums.count(component))
		{
			WriteEnum(file, enums[component], "#");
			continue;
		}

		file << "# " << component << "\n\n";

		if (!properties.empty())
		{
			file << "## Properties\n\n";
			for (const LuaApiEntry& entry : properties)
				WriteEntry(file, entry);
			file << "\n";
		}

		if (!functions.empty())
		{
			file << "## Functions\n\n";
			for (const LuaApiEntry& entry : functions)
				WriteEntry(file, entry);
			file << "\n";
		}

		if (enumsOnPage.count(component))
		{
			file << "## Enums\n\n";
			for (const Enum* e : enumsOnPage[component])
				WriteEnum(file, *e, "###");
		}

		// Entity is the one page that also needs to explain and index the generic
		// Add/Get/Has/Remove/GetOrAdd pattern every component gets - see the comment on
		// LuaApiEntry::Kind::ComponentAccessor for why those aren't listed on each
		// component's own page instead.
		if (component == "Entity" && !allComponentNames.empty())
		{
			file << "## Components\n\n";
			file << "Every component below can be added to/read from any entity via `entity:Add<Name>()`, "
				"`entity:Get<Name>()`, `entity:GetOrAdd<Name>()`, `entity:Has<Name>()` and `entity:Remove<Name>()` "
				"- e.g. `entity:AddTilemapComponent()`.\n\n";
			for (const std::string& componentName : allComponentNames)
			{
				if (componentPages.count(componentName))
					file << "- [" << componentName << "](" << linkBetween("LuaAPI/Entity.md", componentPages[componentName]) << ")\n";
				else
					file << "- " << componentName << "\n";
			}
			file << "\n";
		}
	}

	// Each component's Lua section and property table, pulled into its hand-written page with pymdownx.snippets.
	// Written for every component, bound or not, so every page can include one unconditionally.
	const std::filesystem::path fragmentsDir = outputDir / "_fragments";
	std::filesystem::remove_all(fragmentsDir);
	std::filesystem::create_directories(fragmentsDir);
	for (const std::string& componentName : allComponentNames)
	{
		std::vector<LuaApiEntry> properties, functions;
		if (auto it = byComponent.find(componentName); it != byComponent.end())
		{
			for (const LuaApiEntry& entry : it->second)
				(entry.kind == LuaApiEntry::Kind::Property ? properties : functions).push_back(entry);
		}
		SortByName(properties);
		SortByName(functions);

		std::ofstream file(fragmentsDir / (componentName + ".md"));

		// The table covers the fields; only the properties it doesn't are listed under Lua
		const Reflection::ComponentType* type = nullptr;
		for (const Reflection::ComponentType* candidate : Reflection::Components())
		{
			if (candidate->luaName == componentName)
				type = candidate;
		}
		if (type)
		{
			WriteFieldTable(fragmentsDir / (componentName + ".properties.md"), *type, properties);
			properties.erase(std::remove_if(properties.begin(), properties.end(),
				[type](const LuaApiEntry& entry) { return type->FindField(entry.name) >= 0; }), properties.end());
		}

		if (properties.empty() && functions.empty() && !enumsOnPage.count(componentName))
		{
			if (!type)
				file << "## Lua scripting\n\nNo properties or functions of this component are exposed to Lua.\n\n";
			continue;
		}
		file << "## Lua scripting\n\n";

		if (!properties.empty())
		{
			file << "### Properties\n\n";
			for (const LuaApiEntry& entry : properties)
				WriteEntry(file, entry);
			file << "\n";
		}

		if (!functions.empty())
		{
			file << "### Functions\n\n";
			for (const LuaApiEntry& entry : functions)
				WriteEntry(file, entry);
			file << "\n";
		}

		if (enumsOnPage.count(componentName))
		{
			file << "### Enums\n\n";
			for (const Enum* e : enumsOnPage[componentName])
				WriteEnum(file, *e, "####");
		}
	}

	{
		// index.md, not Home.md - MkDocs' convention for a section's landing page.
		std::ofstream file(outputDir / "index.md");
		file << indexTitle << "\n\n";
		file << "- [Globals](Globals.md)\n";
		for (auto& [component, componentEntries] : byComponent)
		{
			if (!allComponentNames.count(component) && !listedOnAnotherPage(component))
				file << "- [" << component << "](" << component << ".md)\n";
		}
		file << "\n## Components\n\n";
		file << "Each component's Lua properties and functions are listed on its own page.\n\n";
		for (const std::string& componentName : allComponentNames)
		{
			if (componentPages.count(componentName))
				file << "- [" << componentName << "](" << linkBetween("LuaAPI/index.md", componentPages[componentName]) << ")\n";
			else
				file << "- " << componentName << "\n";
		}
	}
}
