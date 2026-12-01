#include "AssetReferenceUtils.h"

#include "Core/Application.h"
#include "Logging/Instrumentor.h"
#include "TinyXml2/tinyxml2.h"
#include "Scene/SceneManager.h"
#include "Scene/Scene.h"
#include "Scene/AssetManager.h"
#include "Scene/Components/SpriteComponent.h"
#include "Scene/Components/AnimatedSpriteComponent.h"
#include "Scene/Components/BehaviourTreeComponent.h"
#include "Scene/Components/StateMachineComponent.h"
#include "Scene/Components/UIWidgets/ButtonComponent.h"
#include "Utilities/FileUtils.h"
#include "Utilities/MeshSerializer.h"
#include "Asset/Material.h"
#include "Asset/SpriteSheet.h"
#include "Asset/Tileset.h"
#include "Asset/StaticMesh.h"

#include <fstream>
#include <iterator>
#include <optional>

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
		auto followRename = [&](std::filesystem::path& path)
		{
			if (std::optional<std::filesystem::path> renamed = FileUtils::RenamedPath(path, oldPath, newPath, projectDirectory))
				path = *renamed;
		};

		entt::registry& registry = scene.GetRegistry();
		registry.view<SpriteComponent>().each([&](SpriteComponent& sprite) { followRename(sprite.texturePath); });
		registry.view<BehaviourTreeComponent>().each([&](BehaviourTreeComponent& behaviourTree) { followRename(behaviourTree.filepath); });
		registry.view<StateMachineComponent>().each([&](StateMachineComponent& stateMachine) { followRename(stateMachine.filepath); });

		if (std::optional<std::filesystem::path> renamed = FileUtils::RenamedPath(scene.GetFilepath(), oldPath, newPath, projectDirectory))
			scene.SetFilepath(*renamed);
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
