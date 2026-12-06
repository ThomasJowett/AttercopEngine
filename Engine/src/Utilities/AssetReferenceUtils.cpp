#include "AssetReferenceUtils.h"

#include "Core/Application.h"
#include "Logging/Instrumentor.h"
#include "TinyXml2/tinyxml2.h"
#include "Scene/SceneManager.h"
#include "Scene/Scene.h"
#include "Scene/AssetManager.h"
#include "Scene/Components/SpriteComponent.h"
#include "Scene/Components/AnimatedSpriteComponent.h"
#include "Scene/Components/IDComponent.h"
#include "Scene/Components/NameComponent.h"
#include "Scene/Components/UIWidgets/ButtonComponent.h"
#include "Scene/Entity.h"
#include "Reflection/Reflection.h"
#include "Utilities/FileUtils.h"
#include "Utilities/MeshSerializer.h"
#include "Utilities/SerializationUtils.h"
#include "Asset/Material.h"
#include "Asset/SpriteSheet.h"
#include "Asset/Tileset.h"
#include "Asset/StaticMesh.h"
#include "Asset/Texture.h"
#include "Logging/Logger.h"
#include "Reflection/ComponentType.h"
#include "Reflection/Value.h"

#include <algorithm>
#include <fstream>
#include <iterator>
#include <optional>
#include <cstddef>
#include <cstdint>
#include <ios>
#include <system_error>

namespace
{
	using FileUtils::NormalisePath;
	using FileUtils::MatchReference;

	// Every asset reference uses the "Filepath" attribute (SerializationUtils::Encode/Decode),
	// whichever element it's on and whatever it points at
	bool VisitFilepathAttributesRecursive(const std::filesystem::path& file, tinyxml2::XMLElement* element, const AssetReferenceUtils::ReferenceVisitor& visit)
	{
		bool changed = false;

		if (const char* attribute = element->Attribute("Filepath"))
			changed = visit(file, element, attribute);

		for (tinyxml2::XMLElement* child = element->FirstChildElement(); child; child = child->NextSiblingElement())
		{
			if (VisitFilepathAttributesRecursive(file, child, visit))
				changed = true;
		}

		return changed;
	}

	static const char* s_ScannedExtensions[] = { ".material", ".scene", ".spritesheet", ".tileset", ".proj", ".behaviourtree", ".statemachine" };

	bool IsScannedExtension(const std::filesystem::path& extension)
	{
		for (const char* candidate : s_ScannedExtensions)
		{
			if (extension == candidate)
				return true;
		}
		return false;
	}
}

namespace AssetReferenceUtils
{
	void ForEachReference(const std::filesystem::path& projectDirectory, const ReferenceVisitor& visit)
	{
		PROFILE_FUNCTION();

		std::error_code errorCode;
		for (auto& entry : std::filesystem::recursive_directory_iterator(projectDirectory, errorCode))
		{
			if (!entry.is_regular_file())
				continue;

			// Meshes keep their references in an XML header in front of the binary data
			if (entry.path().extension() == ".staticmesh")
			{
				std::ifstream file(entry.path(), std::ios::binary);
				std::vector<uint8_t> data((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
				file.close();

				std::string header;
				size_t binaryStart = 0;
				if (!MeshSerializer::SplitHeader(data, header, binaryStart))
					continue;

				tinyxml2::XMLDocument document;
				if (document.Parse(header.c_str(), header.size()) != tinyxml2::XML_SUCCESS)
					continue;

				tinyxml2::XMLElement* root = document.RootElement();
				if (root && VisitFilepathAttributesRecursive(entry.path(), root, visit))
				{
					tinyxml2::XMLPrinter printer;
					document.Print(&printer);
					MeshSerializer::WriteWithHeader(entry.path(), printer.CStr(), data, binaryStart);
				}
				continue;
			}

			if (!IsScannedExtension(entry.path().extension()))
				continue;

			tinyxml2::XMLDocument document;
			if (document.LoadFile(entry.path().string().c_str()) != tinyxml2::XML_SUCCESS)
				continue;

			tinyxml2::XMLElement* root = document.RootElement();
			if (root && VisitFilepathAttributesRecursive(entry.path(), root, visit))
				document.SaveFile(entry.path().string().c_str());
		}
	}

	std::vector<std::filesystem::path> FindReferences(const std::filesystem::path& path)
	{
		return FindReferences(path, Application::GetOpenDocumentDirectory());
	}

	std::vector<std::filesystem::path> FindReferences(const std::filesystem::path& path, const std::filesystem::path& projectDirectory)
	{
		PROFILE_FUNCTION();

		std::string pathString = NormalisePath(path);
		std::vector<std::filesystem::path> references;

		ForEachReference(projectDirectory, [&](const std::filesystem::path& file, tinyxml2::XMLElement*, const char* referencedPath)
			{
				if (MatchReference(NormalisePath(referencedPath), pathString) && (references.empty() || references.back() != file))
					references.push_back(file);
				return false;
			});

		return references;
	}

	std::vector<std::filesystem::path> UpdateReferences(const std::filesystem::path& oldPath, const std::filesystem::path& newPath)
	{
		return UpdateReferences(oldPath, newPath, Application::GetOpenDocumentDirectory());
	}

	std::vector<std::filesystem::path> UpdateReferences(const std::filesystem::path& oldPath, const std::filesystem::path& newPath, const std::filesystem::path& projectDirectory)
	{
		return UpdateReferences(std::vector<Move>{ { oldPath, newPath } }, projectDirectory);
	}

	bool UpdateReferencesInText(std::string& text, const std::filesystem::path& oldPath, const std::filesystem::path& newPath)
	{
		tinyxml2::XMLDocument doc;
		if (doc.Parse(text.c_str(), text.size()) != tinyxml2::XML_SUCCESS || !doc.RootElement())
			return false;

		const std::string oldPathString = NormalisePath(oldPath);
		const std::string newPathString = NormalisePath(newPath);
		const bool changed = VisitFilepathAttributesRecursive({}, doc.RootElement(),
			[&](const std::filesystem::path&, tinyxml2::XMLElement* element, const char* referencedPath)
			{
				std::optional<std::string> rest = MatchReference(NormalisePath(referencedPath), oldPathString);
				if (!rest)
					return false;
				element->SetAttribute("Filepath", (newPathString + *rest).c_str());
				return true;
			});

		if (changed)
			text = SerializationUtils::ToText(doc);
		return changed;
	}

	std::vector<std::filesystem::path> UpdateReferences(const std::vector<Move>& moves)
	{
		return UpdateReferences(moves, Application::GetOpenDocumentDirectory());
	}

	std::vector<std::filesystem::path> UpdateReferences(const std::vector<Move>& moves, const std::filesystem::path& projectDirectory)
	{
		PROFILE_FUNCTION();

		std::vector<std::pair<std::string, std::string>> normalisedMoves;
		for (const Move& move : moves)
			normalisedMoves.emplace_back(NormalisePath(move.first), NormalisePath(move.second));

		std::vector<std::filesystem::path> updatedFiles;

		ForEachReference(projectDirectory, [&](const std::filesystem::path& file, tinyxml2::XMLElement* element, const char* referencedPath)
			{
				std::string reference = NormalisePath(referencedPath);
				bool changed = false;
				for (const auto& [oldPathString, newPathString] : normalisedMoves)
				{
					if (std::optional<std::string> rest = MatchReference(reference, oldPathString))
					{
						reference = newPathString + *rest;
						changed = true;
					}
				}
				if (!changed)
					return false;

				element->SetAttribute("Filepath", reference.c_str());
				if (updatedFiles.empty() || updatedFiles.back() != file)
				{
					updatedFiles.push_back(file);
					ENGINE_INFO("Updated asset references in {0}", file.string());
				}
				return true;
			});

		return updatedFiles;
	}

	std::optional<std::vector<Move>> RenameFiles(const std::vector<Move>& moves, const std::filesystem::path& projectDirectory, std::string* error)
	{
		PROFILE_FUNCTION();

		auto fail = [error](const std::string& message) -> std::optional<std::vector<Move>>
		{
			ENGINE_ERROR("{0}", message);
			if (error)
				*error = message;
			return std::nullopt;
		};
		auto toAbsolute = [&projectDirectory](const std::filesystem::path& path)
		{
			return (path.is_absolute() ? path : std::filesystem::absolute(projectDirectory / path)).lexically_normal();
		};

		std::vector<Move> absoluteMoves;
		for (const Move& move : moves)
		{
			std::filesystem::path from = toAbsolute(move.first);
			std::filesystem::path to = toAbsolute(move.second);
			if (from == to)
				continue;

			std::error_code errorCode;
			if (!std::filesystem::exists(from, errorCode))
				return fail("Can't rename " + from.filename().string() + ": it doesn't exist");
			// A change of case only is the same file on case-insensitive file systems
			if (std::filesystem::exists(to, errorCode) && !std::filesystem::equivalent(from, to, errorCode))
				return fail("Can't rename " + from.filename().string() + ": " + to.filename().string() + " already exists");
			if (MatchReference(NormalisePath(to), NormalisePath(from)))
				return fail("Can't move " + from.filename().string() + " into itself");
			for (const Move& earlier : absoluteMoves)
			{
				if (earlier.second == to)
					return fail("Can't move two files to " + to.filename().string());
			}
			absoluteMoves.emplace_back(from, to);
		}

		// Earlier moves go back if one fails, so nothing is left half done
		for (size_t i = 0; i < absoluteMoves.size(); ++i)
		{
			std::error_code errorCode;
			std::filesystem::rename(absoluteMoves[i].first, absoluteMoves[i].second, errorCode);
			if (!errorCode)
				continue;

			for (size_t undone = i; undone-- > 0;)
			{
				std::error_code undoError;
				std::filesystem::rename(absoluteMoves[undone].second, absoluteMoves[undone].first, undoError);
				if (undoError)
					ENGINE_ERROR("Could not move {0} back to {1}: {2}", absoluteMoves[undone].second, absoluteMoves[undone].first, undoError.message());
			}
			return fail("Could not rename " + absoluteMoves[i].first.filename().string() + ": " + errorCode.message());
		}

		std::vector<Move> relativeMoves;
		for (const Move& move : absoluteMoves)
			relativeMoves.emplace_back(FileUtils::RelativePath(move.first, projectDirectory), FileUtils::RelativePath(move.second, projectDirectory));

		UpdateReferences(relativeMoves, projectDirectory);
		for (const Move& move : relativeMoves)
			AssetManager::RenameAssets(move.first, move.second);

		return relativeMoves;
	}

	void UpdateCurrentSceneTextureReferences(const std::filesystem::path& oldPath, const std::filesystem::path& newPath)
	{
		PROFILE_FUNCTION();

		Scene* currentScene = SceneManager::CurrentScene();
		if (!currentScene)
			return;

		std::string oldPathString = NormalisePath(oldPath);

		// Resolved lazily, only once a real match is found - loading newPath as a texture up front
		// meant renaming any non-texture asset tried to load it as an image regardless.
		bool replacementResolved = false;
		Ref<Texture2D> replacement;
		auto getReplacement = [&]() -> Ref<Texture2D>
		{
			if (!replacementResolved)
			{
				replacement = newPath.empty() ? nullptr : AssetManager::GetTexture(newPath);
				replacementResolved = true;
			}
			return replacement;
		};

		auto matches = [&](const Ref<Texture2D>& texture)
		{
			return texture && NormalisePath(texture->GetFilepath()) == oldPathString;
		};

		bool changed = false;

		currentScene->GetRegistry().view<SpriteComponent>().each([&](SpriteComponent& sprite)
			{
				if (matches(sprite.texture) || (!sprite.texture && NormalisePath(sprite.texturePath) == oldPathString))
				{
					sprite.texture = getReplacement();
					sprite.texturePath = sprite.texture ? sprite.texture->GetFilepath() : std::filesystem::path();
					changed = true;
				}
			});

		currentScene->GetRegistry().view<ButtonComponent>().each([&](ButtonComponent& button)
			{
				if (matches(button.icon)) { button.icon = getReplacement(); changed = true; }
				if (matches(button.normalTexture)) { button.normalTexture = getReplacement(); changed = true; }
				if (matches(button.hoveredTexture)) { button.hoveredTexture = getReplacement(); changed = true; }
				if (matches(button.clickedTexture)) { button.clickedTexture = getReplacement(); changed = true; }
				if (matches(button.disabledTexture)) { button.disabledTexture = getReplacement(); changed = true; }
			});

		if (changed)
			currentScene->MakeDirty();
	}

	void UpdateScenePaths(Scene& scene, const std::filesystem::path& oldPath, const std::filesystem::path& newPath)
	{
		PROFILE_FUNCTION();

		const std::filesystem::path& projectDirectory = Application::GetOpenDocumentDirectory();
		const std::string newPathString = NormalisePath(newPath);

		// True if the value should be set again: a path followed the rename, or a loaded asset is in its new place
		auto followRename = [&](Reflection::AssetValue& asset)
		{
			if (asset.asset)
				return MatchReference(NormalisePath(asset.asset->GetFilepath()), newPathString).has_value();
			std::optional<std::filesystem::path> renamed = FileUtils::RenamedPath(asset.path, oldPath, newPath, projectDirectory);
			if (renamed)
				asset.path = *renamed;
			return renamed.has_value();
		};

		entt::registry& registry = scene.GetRegistry();
		for (entt::entity handle : registry.view<IDComponent>())
		{
			for (const Reflection::ComponentType* type : Reflection::Components())
			{
				void* component = type->tryGet(registry, handle);
				if (!component)
					continue;

				for (const Reflection::FieldInfo& field : type->fields)
				{
					const bool holdsAssets = field.type == Reflection::ValueType::Asset
						|| (field.type == Reflection::ValueType::List && field.itemType == Reflection::ValueType::Asset);
					if (!holdsAssets || !field.get || !field.set)
						continue;

					Reflection::Value value = field.get(component);
					bool changed = false;
					if (value.Is<Reflection::AssetValue>())
					{
						changed = followRename(value.As<Reflection::AssetValue>());
					}
					else if (value.Is<Reflection::ValueList>())
					{
						for (Reflection::Value& item : value.As<Reflection::ValueList>())
						{
							if (item.Is<Reflection::AssetValue>() && followRename(item.As<Reflection::AssetValue>()))
								changed = true;
						}
					}

					if (changed)
						field.set(component, value);
				}
			}
		}

		if (std::optional<std::filesystem::path> renamed = FileUtils::RenamedPath(scene.GetFilepath(), oldPath, newPath, projectDirectory))
			scene.SetFilepath(*renamed);
	}

	namespace
	{
		// The default material has no file
		bool AssetFileExists(const std::filesystem::path& path)
		{
			if (path == Material::DefaultFilepath)
				return true;
			std::error_code error;
			return std::filesystem::exists(Application::GetOpenDocumentDirectory() / path, error)
				|| (AssetManager::HasBundle() && AssetManager::FileExistsInBundle(path));
		}

		void CollectFilepaths(const tinyxml2::XMLElement* element, std::vector<std::filesystem::path>& paths)
		{
			if (const char* filepath = element->Attribute("Filepath"))
				paths.emplace_back(filepath);
			for (const tinyxml2::XMLElement* child = element->FirstChildElement(); child; child = child->NextSiblingElement())
				CollectFilepaths(child, paths);
		}
	}

	std::vector<MissingAsset> FindMissingAssets(Scene& scene)
	{
		PROFILE_FUNCTION();

		std::vector<MissingAsset> missingAssets;
		auto addMissing = [&missingAssets](const std::filesystem::path& path, const std::string& entityName)
		{
			const std::string pathString = NormalisePath(path);
			auto it = std::find_if(missingAssets.begin(), missingAssets.end(),
				[&pathString](const MissingAsset& missing) { return NormalisePath(missing.path) == pathString; });
			if (it == missingAssets.end())
				it = missingAssets.insert(missingAssets.end(), MissingAsset{ path, {} });
			if (std::find(it->entities.begin(), it->entities.end(), entityName) == it->entities.end())
				it->entities.push_back(entityName);
		};
		auto checkAsset = [&](const Reflection::Value& value, const std::string& entityName)
		{
			const Reflection::AssetValue* asset = value.TryAs<Reflection::AssetValue>();
			if (!asset)
				return;
			if (asset->asset ? asset->asset->IsMissing() : (!asset->path.empty() && !AssetFileExists(asset->path)))
				addMissing(asset->asset ? asset->asset->GetFilepath() : asset->path, entityName);
		};

		entt::registry& registry = scene.GetRegistry();
		for (entt::entity handle : registry.view<IDComponent>())
		{
			const NameComponent* name = registry.try_get<NameComponent>(handle);
			const std::string entityName = name ? name->name : std::string();

			for (const Reflection::ComponentType* type : Reflection::Components())
			{
				void* component = type->tryGet(registry, handle);
				if (!component)
					continue;

				for (const Reflection::FieldInfo& field : type->fields)
				{
					if (field.IsCustom())
					{
						// Custom fields keep their references as Filepath attributes, like the files they're saved in
						if (!field.save)
							continue;
						tinyxml2::XMLDocument document;
						tinyxml2::XMLElement* element = document.NewElement("Field");
						document.InsertFirstChild(element);
						field.save(component, element);
						std::vector<std::filesystem::path> paths;
						CollectFilepaths(element, paths);
						for (const std::filesystem::path& path : paths)
						{
							if (!AssetFileExists(path))
								addMissing(path, entityName);
						}
						continue;
					}

					if (!field.get)
						continue;
					if (field.type == Reflection::ValueType::Asset)
					{
						checkAsset(field.get(component), entityName);
					}
					else if (field.type == Reflection::ValueType::List && field.itemType == Reflection::ValueType::Asset)
					{
						Reflection::Value list = field.get(component);
						if (const Reflection::ValueList* items = list.TryAs<Reflection::ValueList>())
						{
							for (const Reflection::Value& item : *items)
								checkAsset(item, entityName);
						}
					}
				}
			}
		}
		return missingAssets;
	}

	void UpdateCurrentSceneAnimationReferences(const Ref<SpriteSheet>& spriteSheet, const std::string& oldName, const std::string& newName)
	{
		PROFILE_FUNCTION();

		Scene* currentScene = SceneManager::CurrentScene();
		if (!currentScene || !spriteSheet)
			return;

		bool changed = false;

		currentScene->GetRegistry().view<AnimatedSpriteComponent>().each([&](AnimatedSpriteComponent& animatedSprite)
			{
				if (animatedSprite.spriteSheet == spriteSheet && animatedSprite.animation == oldName)
				{
					animatedSprite.animation = newName;
					changed = true;
				}
			});

		if (changed)
			currentScene->MakeDirty();
	}

	void ReloadAffectedNonSceneAssets(const std::vector<std::filesystem::path>& affectedFiles)
	{
		PROFILE_FUNCTION();

		for (const std::filesystem::path& file : affectedFiles)
		{
			std::filesystem::path relativePath = FileUtils::RelativePath(file, Application::GetOpenDocumentDirectory());
			std::filesystem::path extension = file.extension();

			if (extension == ".material")
			{
				if (Ref<Material> material = AssetManager::GetAsset<Material>(relativePath))
					material->Reload();
			}
			else if (extension == ".spritesheet")
			{
				if (Ref<SpriteSheet> spriteSheet = AssetManager::GetAsset<SpriteSheet>(relativePath))
					spriteSheet->Reload();
			}
			else if (extension == ".tileset")
			{
				if (Ref<Tileset> tileset = AssetManager::GetAsset<Tileset>(relativePath))
					tileset->Reload();
			}
			else if (extension == ".staticmesh")
			{
				if (Ref<StaticMesh> mesh = AssetManager::GetAsset<StaticMesh>(relativePath))
					mesh->Reload();
			}
		}
	}
}
