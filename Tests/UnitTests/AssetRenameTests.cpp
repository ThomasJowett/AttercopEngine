#include "vendor/doctest.h"

#include "Scene/AssetManager.h"
#include "Scene/Components.h"
#include "Scene/Entity.h"
#include "Scene/Scene.h"
#include "Scene/SceneSerializer.h"
#include "Asset/Material.h"
#include "Asset/StaticMesh.h"
#include "Asset/SpriteSheet.h"
#include "Asset/Tileset.h"
#include "Asset/PhysicsMaterial.h"
#include "Asset/LuaScript.h"
#include "Asset/SpriteAtlas.h"
#include "Reflection/Describe.h"
#include "Reflection/Reflection.h"
#include "Utilities/AssetReferenceUtils.h"
#include "Utilities/FileUtils.h"
#include "ComponentFixture.h"
#include "Asset/Texture.h"
#include "Core/core.h"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <string>
#include <cstddef>
#include <ios>
#include <iterator>
#include <map>
#include <optional>
#include <system_error>
#include <vector>

namespace AssetRenameTests
{
	struct TemporaryProject
	{
		std::filesystem::path directory = std::filesystem::temp_directory_path() / "AttercopRenameTests";
		std::filesystem::path previousCurrentPath;

		TemporaryProject()
		{
			std::error_code ec;
			std::filesystem::remove_all(directory, ec);
			std::filesystem::create_directories(directory, ec);
			previousCurrentPath = std::filesystem::current_path();
			std::filesystem::current_path(directory, ec);
			AssetManager::CleanUp();
		}

		~TemporaryProject()
		{
			AssetManager::CleanUp();
			std::error_code ec;
			std::filesystem::current_path(previousCurrentPath, ec);
			std::filesystem::remove_all(directory, ec);
		}

		void Write(const std::filesystem::path& relativePath, const std::string& contents) const
		{
			std::filesystem::path fullPath = directory / relativePath;
			std::filesystem::create_directories(fullPath.parent_path());
			std::ofstream file(fullPath, std::ios::binary);
			file << contents;
		}

		std::string Read(const std::filesystem::path& relativePath) const
		{
			std::ifstream file(directory / relativePath, std::ios::binary);
			return std::string(std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>());
		}
	};

	// The fixture's entity, with the sprite drawn from the atlas so only its path is kept
	Entity CreateWithPathFields(Scene& scene)
	{
		Entity root = ComponentFixture::Create(scene);
		root.GetComponent<SpriteComponent>().texture = nullptr;
		scene.MakeClean();
		return root;
	}

	bool Contains(const std::string& text, const std::string& part) { return text.find(part) != std::string::npos; }

	// A material, a scene and a project file that reference textures, a material and a folder
	void WriteReferencingFiles(const TemporaryProject& project, const std::filesystem::path& folder)
	{
		project.Write(folder / "Materials/Wall.material",
			R"(<Material><Texture Slot="0" Filepath="Textures/Brick.png"/><Texture Slot="1" Filepath="Textures/Moss.png"/></Material>)");
		project.Write(folder / "Levels/Forest.scene",
			R"(<Scene><Entity><Sprite><Texture Filepath="Textures/Brick.png"/></Sprite><Mesh Filepath="Materials/Wall.material"/></Entity></Scene>)");
		project.Write(folder / "Game.proj", R"(<Project><DefaultScene Filepath="Levels/Forest.scene"/></Project>)");
	}

	// A path field, and a list of them, beside the ones the engine's components have
	struct PathFields
	{
		std::filesystem::path level;
		std::vector<std::filesystem::path> extras;

		static void Describe(Reflection::Builder<PathFields>& c)
		{
			c.Name("AssetRenameTestPaths").Category("Tests").Description("Path fields for the rename tests").Internal();
			c.Field<&PathFields::level>("Level", "A path field").AssetType("Scene");
			c.Field<&PathFields::extras>("Extras", "A list of path fields").Item("Extra");
		}
	};
}

TEST_CASE("AssetRename: One asset renamed returns same object, updates filepath, un-caches old path")
{
	AssetRenameTests::TemporaryProject project;
	project.Write("Materials/Wall.material", "<Material/>");

	Ref<Material> mat = AssetManager::GetAsset<Material>("Materials/Wall.material");
	REQUIRE(mat);
	CHECK(mat->GetFilepath() == std::filesystem::path("Materials/Wall.material").make_preferred());

	std::filesystem::rename(project.directory / "Materials/Wall.material", project.directory / "Materials/Stone.material");

	size_t moved = AssetManager::RenameAssets("Materials/Wall.material", "Materials/Stone.material");
	CHECK(moved == 1);

	Ref<Material> renamed = AssetManager::GetAsset<Material>("Materials/Stone.material");
	CHECK(renamed == mat);
	CHECK(mat->GetFilepath() == std::filesystem::path("Materials/Stone.material").make_preferred());
	CHECK_FALSE(AssetManager::Exists("Materials/Wall.material"));
}

TEST_CASE("AssetRename: Folder renamed moves assets inside, leaves similar prefix alone")
{
	AssetRenameTests::TemporaryProject project;

	Ref<Texture2D> texA = AssetManager::GetTexture("Textures/A.png");
	Ref<Texture2D> texB = AssetManager::GetTexture("Textures/Sub/B.png");
	Ref<Texture2D> texC = AssetManager::GetTexture("Textures2/C.png");
	REQUIRE(texA);
	REQUIRE(texB);
	REQUIRE(texC);

	size_t moved = AssetManager::RenameAssets("Textures", "Art/Textures");
	CHECK(moved == 2);

	CHECK(AssetManager::Exists("Art/Textures/A.png"));
	CHECK(AssetManager::Exists("Art/Textures/Sub/B.png"));
	CHECK_FALSE(AssetManager::Exists("Textures/A.png"));
	CHECK_FALSE(AssetManager::Exists("Textures/Sub/B.png"));

	CHECK(AssetManager::Exists("Textures2/C.png"));
	CHECK_FALSE(AssetManager::Exists("Art/Textures2/C.png"));

	CHECK(AssetManager::GetTexture("Art/Textures/A.png") == texA);
	CHECK(AssetManager::GetTexture("Art/Textures/Sub/B.png") == texB);
	CHECK(AssetManager::GetTexture("Textures2/C.png") == texC);

	CHECK(texA->GetFilepath() == std::filesystem::path("Art/Textures/A.png").make_preferred());
	CHECK(texB->GetFilepath() == std::filesystem::path("Art/Textures/Sub/B.png").make_preferred());
	CHECK(texC->GetFilepath() == std::filesystem::path("Textures2/C.png").make_preferred());
}

TEST_CASE("AssetRename: Missing placeholder at new path reloads and both holders share loaded asset")
{
	AssetRenameTests::TemporaryProject project;
	project.Write("Materials/Orig.material", "<Material/>");

	Ref<Material> orig = AssetManager::GetAsset<Material>("Materials/Orig.material");
	REQUIRE(orig);
	CHECK_FALSE(orig->IsMissing());

	Ref<Material> placeholder = AssetManager::GetAsset<Material>("Materials/Target.material");
	REQUIRE(placeholder);
	CHECK(placeholder->IsMissing());

	std::filesystem::rename(project.directory / "Materials/Orig.material", project.directory / "Materials/Target.material");

	size_t moved = AssetManager::RenameAssets("Materials/Orig.material", "Materials/Target.material");
	CHECK(moved == 1);

	CHECK(orig->GetFilepath() == std::filesystem::path("Materials/Target.material").make_preferred());
	CHECK_FALSE(orig->IsMissing());
	CHECK_FALSE(placeholder->IsMissing());

	Ref<Material> target = AssetManager::GetAsset<Material>("Materials/Target.material");
	CHECK(target == orig);
	CHECK_FALSE(AssetManager::Exists("Materials/Orig.material"));
}

TEST_CASE("AssetRename: Texture used by sprite and material is the same object after rename")
{
	AssetRenameTests::TemporaryProject project;

	Ref<Texture2D> tex = AssetManager::GetTexture("Textures/Shared.png");
	REQUIRE(tex);

	SpriteComponent sprite;
	sprite.texture = tex;

	Ref<Material> mat = CreateRef<Material>();
	mat->AddTexture(tex, 0);

	size_t moved = AssetManager::RenameAssets("Textures/Shared.png", "Textures/SharedRenamed.png");
	CHECK(moved == 1);

	Ref<Texture2D> renamedTex = AssetManager::GetTexture("Textures/SharedRenamed.png");
	REQUIRE(renamedTex);
	CHECK(renamedTex == tex);
	CHECK(sprite.texture == renamedTex);
	CHECK(mat->GetTexture(0) == renamedTex);
	CHECK(tex->GetFilepath() == std::filesystem::path("Textures/SharedRenamed.png").make_preferred());
}

TEST_CASE("AssetRename: Scene components with assets save new paths after rename")
{
	AssetRenameTests::TemporaryProject project;

	Scene scene("");
	Entity root = ComponentFixture::Create(scene);

	AssetManager::RenameAssets("Materials/Wall.material", "Materials/Wall2.material");
	AssetManager::RenameAssets("Materials/Moss.material", "Materials/Moss2.material");
	AssetManager::RenameAssets("Meshes/Rock.staticmesh", "Meshes/Rock2.staticmesh");
	AssetManager::RenameAssets("Sprites/Hero.spritesheet", "Sprites/Hero2.spritesheet");
	AssetManager::RenameAssets("Tilesets/Grass.tileset", "Tilesets/Grass2.tileset");
	AssetManager::RenameAssets("Scripts/Player.lua", "Scripts/Player2.lua");
	AssetManager::RenameAssets("Materials/Bouncy.physicsmaterial", "Materials/Bouncy2.physicsmaterial");

	std::string xml = SceneSerializer::SerializeEntity(root);

	CHECK(xml.find("Materials/Wall.material") == std::string::npos);
	CHECK(xml.find("Materials/Moss.material") == std::string::npos);
	CHECK(xml.find("Meshes/Rock.staticmesh") == std::string::npos);
	CHECK(xml.find("Sprites/Hero.spritesheet") == std::string::npos);
	CHECK(xml.find("Tilesets/Grass.tileset") == std::string::npos);
	CHECK(xml.find("Scripts/Player.lua") == std::string::npos);
	CHECK(xml.find("Materials/Bouncy.physicsmaterial") == std::string::npos);

	CHECK(xml.find("Materials/Wall2.material") != std::string::npos);
	CHECK(xml.find("Materials/Moss2.material") != std::string::npos);
	CHECK(xml.find("Meshes/Rock2.staticmesh") != std::string::npos);
	CHECK(xml.find("Sprites/Hero2.spritesheet") != std::string::npos);
	CHECK(xml.find("Tilesets/Grass2.tileset") != std::string::npos);
	CHECK(xml.find("Scripts/Player2.lua") != std::string::npos);
	CHECK(xml.find("Materials/Bouncy2.physicsmaterial") != std::string::npos);
}

TEST_CASE("AssetRename: A new file renamed onto a missing asset's path makes it load")
{
	AssetRenameTests::TemporaryProject project;

	Ref<Material> placeholder = AssetManager::GetAsset<Material>("Materials/Lost.material");
	REQUIRE(placeholder);
	CHECK(placeholder->IsMissing());

	project.Write("Materials/New Material.material", "<Material/>");
	std::filesystem::rename(project.directory / "Materials/New Material.material", project.directory / "Materials/Lost.material");

	CHECK(AssetManager::RenameAssets("Materials/New Material.material", "Materials/Lost.material") == 0);
	CHECK_FALSE(placeholder->IsMissing());
	CHECK(AssetManager::GetAsset<Material>("Materials/Lost.material") == placeholder);
}

TEST_CASE("AssetRename: Path fields in the open scene save the new paths after each file is renamed")
{
	AssetRenameTests::TemporaryProject project;

	Scene scene("");
	Entity root = AssetRenameTests::CreateWithPathFields(scene);
	REQUIRE_FALSE(root.GetComponent<SpriteComponent>().texture);

	AssetReferenceUtils::UpdateScenePaths(scene, "Textures/Brick.png", "Textures/Bricks.png");
	AssetReferenceUtils::UpdateScenePaths(scene, "AI/Enemy.behaviourtree", "AI/Guard.behaviourtree");
	AssetReferenceUtils::UpdateScenePaths(scene, "AI/Door.statemachine", "AI/Gate.statemachine");

	CHECK_FALSE(scene.IsDirty());
	CHECK(ComponentFixture::SamePath(root.GetComponent<SpriteComponent>().texturePath, "Textures/Bricks.png"));
	CHECK_FALSE(root.GetComponent<SpriteComponent>().texture);

	std::string xml = SceneSerializer::SerializeEntity(root);

	CHECK_FALSE(AssetRenameTests::Contains(xml, "Textures/Brick.png"));
	CHECK_FALSE(AssetRenameTests::Contains(xml, "AI/Enemy.behaviourtree"));
	CHECK_FALSE(AssetRenameTests::Contains(xml, "AI/Door.statemachine"));

	CHECK(AssetRenameTests::Contains(xml, "Textures/Bricks.png"));
	CHECK(AssetRenameTests::Contains(xml, "AI/Guard.behaviourtree"));
	CHECK(AssetRenameTests::Contains(xml, "AI/Gate.statemachine"));
}

TEST_CASE("AssetRename: Path fields in the open scene save the new paths after a folder holding them is renamed")
{
	AssetRenameTests::TemporaryProject project;

	Scene scene("");
	Entity root = AssetRenameTests::CreateWithPathFields(scene);

	AssetManager::RenameAssets("Textures", "Art/Textures");
	AssetReferenceUtils::UpdateScenePaths(scene, "Textures", "Art/Textures");
	AssetReferenceUtils::UpdateScenePaths(scene, "AI", "Logic/AI");

	CHECK_FALSE(scene.IsDirty());

	std::string xml = SceneSerializer::SerializeEntity(root);

	CHECK_FALSE(AssetRenameTests::Contains(xml, "\"Textures/"));
	CHECK_FALSE(AssetRenameTests::Contains(xml, "\"AI/"));

	CHECK(AssetRenameTests::Contains(xml, "\"Art/Textures/Brick.png\""));
	CHECK(AssetRenameTests::Contains(xml, "\"Logic/AI/Enemy.behaviourtree\""));
	CHECK(AssetRenameTests::Contains(xml, "\"Logic/AI/Door.statemachine\""));
}

TEST_CASE("AssetRename: Similar names outside the renamed folder keep their paths")
{
	AssetRenameTests::TemporaryProject project;

	Scene scene("");
	Entity root = AssetRenameTests::CreateWithPathFields(scene);

	AssetReferenceUtils::UpdateScenePaths(scene, "A", "B");
	AssetReferenceUtils::UpdateScenePaths(scene, "AI/Enemy", "AI/Guard");

	CHECK(ComponentFixture::SamePath(root.GetComponent<BehaviourTreeComponent>().filepath, "AI/Enemy.behaviourtree"));
	CHECK(ComponentFixture::SamePath(root.GetComponent<StateMachineComponent>().filepath, "AI/Door.statemachine"));
}

TEST_CASE("AssetRename: The open scene renamed saves to the new file")
{
	AssetRenameTests::TemporaryProject project;

	const std::filesystem::path projectDirectory = std::filesystem::current_path();
	Scene scene(projectDirectory / "Levels/Main.scene");
	scene.CreateEntity("Player");
	scene.Save();
	REQUIRE(std::filesystem::exists(projectDirectory / "Levels/Main.scene"));

	std::filesystem::rename(projectDirectory / "Levels/Main.scene", projectDirectory / "Levels/First.scene");
	AssetReferenceUtils::UpdateScenePaths(scene, "Levels/Main.scene", "Levels/First.scene");

	CHECK_FALSE(scene.IsDirty());
	CHECK(scene.GetFilepath() == (projectDirectory / "Levels/First.scene").make_preferred());

	scene.Save();
	CHECK(std::filesystem::exists(projectDirectory / "Levels/First.scene"));
	CHECK_FALSE(std::filesystem::exists(projectDirectory / "Levels/Main.scene"));
	CHECK(AssetRenameTests::Contains(project.Read("Levels/First.scene"), "Player"));
}

TEST_CASE("AssetRename: The open scene's folder renamed saves to the new file")
{
	AssetRenameTests::TemporaryProject project;

	const std::filesystem::path projectDirectory = std::filesystem::current_path();
	Scene scene(projectDirectory / "Levels/Forest/Main.scene");
	scene.CreateEntity("Player");
	scene.Save();
	REQUIRE(std::filesystem::exists(projectDirectory / "Levels/Forest/Main.scene"));

	std::filesystem::rename(projectDirectory / "Levels", projectDirectory / "Maps");
	AssetReferenceUtils::UpdateScenePaths(scene, "Levels", "Maps");

	CHECK_FALSE(scene.IsDirty());
	CHECK(scene.GetFilepath() == (projectDirectory / "Maps/Forest/Main.scene").make_preferred());

	scene.Save();
	CHECK(std::filesystem::exists(projectDirectory / "Maps/Forest/Main.scene"));
	CHECK_FALSE(std::filesystem::exists(projectDirectory / "Levels"));
}

TEST_CASE("AssetRename: Re-keying a map of open files by the rename")
{
	AssetRenameTests::TemporaryProject project;

	const std::filesystem::path projectDirectory = std::filesystem::current_path();
	const std::filesystem::path absoluteKey = projectDirectory / "Materials/Absolute.material";

	std::map<std::filesystem::path, int> viewers;
	viewers["Materials/Wall.material"] = 1;
	viewers["Materials/Sub/Moss.material"] = 2;
	viewers["Materials2/Other.material"] = 3;
	viewers[absoluteKey] = 4;
	viewers["Art/Materials/Taken.material"] = 5;
	viewers["Materials/Taken.material"] = 6;

	std::vector<std::filesystem::path> moved = FileUtils::RenameKeys(viewers, "Materials", "Art/Materials", projectDirectory);
	CHECK(moved.size() == 3);

	CHECK(viewers.at(std::filesystem::path("Art/Materials/Wall.material").make_preferred()) == 1);
	CHECK(viewers.at(std::filesystem::path("Art/Materials/Sub/Moss.material").make_preferred()) == 2);
	CHECK(viewers.at(std::filesystem::path("Materials2/Other.material")) == 3);
	CHECK(viewers.at((projectDirectory / "Art/Materials/Absolute.material").make_preferred()) == 4);

	// One already at the new path is left where it was
	CHECK(viewers.at(std::filesystem::path("Art/Materials/Taken.material")) == 5);
	CHECK(viewers.at(std::filesystem::path("Materials/Taken.material")) == 6);

	CHECK(viewers.count("Materials/Wall.material") == 0);
	CHECK(viewers.count(absoluteKey) == 0);
	CHECK(viewers.size() == 6);
}

TEST_CASE("AssetRename: One batch of reference updates gives the same files as one call per move")
{
	AssetRenameTests::TemporaryProject project;
	AssetRenameTests::WriteReferencingFiles(project, "Batch");
	AssetRenameTests::WriteReferencingFiles(project, "Single");

	// The third move follows the first, as a cut of a folder and a rename inside it would
	const std::vector<AssetReferenceUtils::Move> moves = {
		{ "Textures", "Art/Textures" },
		{ "Materials/Wall.material", "Materials/Stone.material" },
		{ "Art/Textures/Moss.png", "Art/Textures/Lichen.png" },
		{ "Levels", "Maps" },
	};

	AssetReferenceUtils::UpdateReferences(moves, project.directory / "Batch");
	for (const AssetReferenceUtils::Move& move : moves)
		AssetReferenceUtils::UpdateReferences(move.first, move.second, project.directory / "Single");

	for (const char* file : { "Materials/Wall.material", "Levels/Forest.scene", "Game.proj" })
	{
		INFO(file);
		CHECK(project.Read(std::filesystem::path("Batch") / file) == project.Read(std::filesystem::path("Single") / file));
	}

	const std::string material = project.Read("Batch/Materials/Wall.material");
	CHECK(AssetRenameTests::Contains(material, "Art/Textures/Brick.png"));
	CHECK(AssetRenameTests::Contains(material, "Art/Textures/Lichen.png"));
	const std::string scene = project.Read("Batch/Levels/Forest.scene");
	CHECK(AssetRenameTests::Contains(scene, "Materials/Stone.material"));
	CHECK(AssetRenameTests::Contains(project.Read("Batch/Game.proj"), "Maps/Forest.scene"));
}

TEST_CASE("AssetRename: A folder and several files move in one batch, with their references and cached assets")
{
	AssetRenameTests::TemporaryProject project;
	AssetRenameTests::WriteReferencingFiles(project, "");
	project.Write("Textures/Brick.png", "");
	project.Write("Textures/Moss.png", "");
	project.Write("Materials/Floor.material", "<Material/>");

	Ref<Material> wall = AssetManager::GetAsset<Material>("Materials/Wall.material");
	REQUIRE(wall);

	std::optional<std::vector<AssetReferenceUtils::Move>> moved = AssetReferenceUtils::RenameFiles({
		{ "Textures", "Art" },
		{ "Materials/Wall.material", "Levels/Wall.material" },
		{ project.directory / "Materials/Floor.material", project.directory / "Levels/Floor.material" },
	}, project.directory);
	REQUIRE(moved);
	CHECK(moved->size() == 3);

	CHECK(std::filesystem::exists(project.directory / "Art/Brick.png"));
	CHECK(std::filesystem::exists(project.directory / "Art/Moss.png"));
	CHECK(std::filesystem::exists(project.directory / "Levels/Wall.material"));
	CHECK(std::filesystem::exists(project.directory / "Levels/Floor.material"));
	CHECK_FALSE(std::filesystem::exists(project.directory / "Textures"));
	CHECK_FALSE(std::filesystem::exists(project.directory / "Materials/Wall.material"));

	const std::string material = project.Read("Levels/Wall.material");
	CHECK(AssetRenameTests::Contains(material, "\"Art/Brick.png\""));
	CHECK(AssetRenameTests::Contains(material, "\"Art/Moss.png\""));
	CHECK(AssetRenameTests::Contains(project.Read("Levels/Forest.scene"), "\"Levels/Wall.material\""));

	CHECK(wall->GetFilepath() == std::filesystem::path("Levels/Wall.material").make_preferred());
	CHECK(AssetManager::GetAsset<Material>("Levels/Wall.material") == wall);
}

TEST_CASE("AssetRename: A batch with a target that exists changes nothing")
{
	AssetRenameTests::TemporaryProject project;
	AssetRenameTests::WriteReferencingFiles(project, "");
	project.Write("Textures/Brick.png", "");
	project.Write("Materials/Stone.material", "<Material/>");
	const std::string material = project.Read("Materials/Wall.material");
	const std::string scene = project.Read("Levels/Forest.scene");

	std::string error;
	CHECK_FALSE(AssetReferenceUtils::RenameFiles({
		{ "Textures/Brick.png", "Textures/Bricks.png" },
		{ "Materials/Wall.material", "Materials/Stone.material" },
	}, project.directory, &error));
	CHECK(AssetRenameTests::Contains(error, "already exists"));

	CHECK(std::filesystem::exists(project.directory / "Textures/Brick.png"));
	CHECK_FALSE(std::filesystem::exists(project.directory / "Textures/Bricks.png"));
	CHECK(project.Read("Materials/Wall.material") == material);
	CHECK(project.Read("Levels/Forest.scene") == scene);
}

TEST_CASE("AssetRename: A batch whose rename fails part way puts the earlier moves back")
{
	AssetRenameTests::TemporaryProject project;
	AssetRenameTests::WriteReferencingFiles(project, "");
	project.Write("Textures/Brick.png", "");
	const std::string material = project.Read("Materials/Wall.material");
	const std::string scene = project.Read("Levels/Forest.scene");

	Ref<Material> wall = AssetManager::GetAsset<Material>("Materials/Wall.material");
	REQUIRE(wall);

	// The second target's folder doesn't exist, so the rename itself fails after the first has moved
	std::string error;
	CHECK_FALSE(AssetReferenceUtils::RenameFiles({
		{ "Materials/Wall.material", "Materials/Stone.material" },
		{ "Textures/Brick.png", "Nowhere/Deeper/Brick.png" },
	}, project.directory, &error));
	CHECK_FALSE(error.empty());

	CHECK(std::filesystem::exists(project.directory / "Materials/Wall.material"));
	CHECK_FALSE(std::filesystem::exists(project.directory / "Materials/Stone.material"));
	CHECK(std::filesystem::exists(project.directory / "Textures/Brick.png"));
	CHECK(project.Read("Materials/Wall.material") == material);
	CHECK(project.Read("Levels/Forest.scene") == scene);
	CHECK(wall->GetFilepath() == std::filesystem::path("Materials/Wall.material").make_preferred());
	CHECK(AssetManager::Exists("Materials/Wall.material"));
}

TEST_CASE("AssetRename: Every holder of a missing asset keeps its path, saves it unchanged and is listed")
{
	AssetRenameTests::TemporaryProject project;

	// No asset file exists, so each loads as missing
	Scene source("");
	Entity sourceRoot = AssetRenameTests::CreateWithPathFields(source);
	const std::string saved = SceneSerializer::SerializeEntity(sourceRoot);

	Scene loaded("");
	Entity root = SceneSerializer::DeserializeEntity(&loaded, saved);
	CHECK(SceneSerializer::SerializeEntity(root) == saved);

	const SpriteComponent& sprite = root.GetComponent<SpriteComponent>();
	CHECK(ComponentFixture::SamePath(sprite.texturePath, "Textures/Brick.png"));
	CHECK(ComponentFixture::SamePath(root.GetComponent<BehaviourTreeComponent>().filepath, "AI/Enemy.behaviourtree"));
	CHECK(ComponentFixture::SamePath(root.GetComponent<StateMachineComponent>().filepath, "AI/Door.statemachine"));

	const TextComponent& text = root.GetComponent<TextComponent>();
	REQUIRE(text.font);
	CHECK(text.font->IsMissing());
	CHECK(ComponentFixture::HasAsset(text.font, "Fonts/Title.ttf"));

	const AudioSourceComponent& audio = root.GetComponent<AudioSourceComponent>();
	REQUIRE(audio.audioClip);
	CHECK(audio.audioClip->IsMissing());
	CHECK(ComponentFixture::HasAsset(audio.audioClip, "Audio/Jump.wav"));

	const StaticMeshComponent& staticMesh = root.GetComponent<StaticMeshComponent>();
	REQUIRE(staticMesh.mesh);
	CHECK(staticMesh.mesh->IsMissing());
	REQUIRE(staticMesh.materialOverrides.size() == 3);
	CHECK(ComponentFixture::HasAsset(staticMesh.materialOverrides[2], "Materials/Moss.material"));
	CHECK(staticMesh.materialOverrides[2]->IsMissing());

	const LuaScriptComponent& script = root.GetComponent<LuaScriptComponent>();
	REQUIRE(script.script);
	CHECK(script.script->IsMissing());
	CHECK(ComponentFixture::HasAsset(script.script, "Scripts/Player.lua"));

	std::vector<AssetReferenceUtils::MissingAsset> missing = AssetReferenceUtils::FindMissingAssets(loaded);
	auto find = [&missing](const char* path)
	{
		return std::find_if(missing.begin(), missing.end(),
			[path](const AssetReferenceUtils::MissingAsset& asset) { return ComponentFixture::SamePath(asset.path, path); });
	};
	for (const char* path : { "Textures/Brick.png", "AI/Enemy.behaviourtree", "AI/Door.statemachine", "Fonts/Title.ttf",
		"Audio/Jump.wav", "Meshes/Rock.staticmesh", "Materials/Moss.material", "Scripts/Player.lua" })
	{
		INFO(path);
		auto it = find(path);
		REQUIRE(it != missing.end());
		CHECK(std::find(it->entities.begin(), it->entities.end(), "Root") != it->entities.end());
	}

	// Each path is one row, whichever components and entities share it
	for (const AssetReferenceUtils::MissingAsset& asset : missing)
		CHECK(std::count_if(missing.begin(), missing.end(), [&asset](const AssetReferenceUtils::MissingAsset& other) { return other.path == asset.path; }) == 1);
}

TEST_CASE("AssetRename: A sprite whose texture exists isn't listed as missing")
{
	AssetRenameTests::TemporaryProject project;
	project.Write("Textures/Hero.png", "");

	Scene scene("");
	Entity entity = scene.CreateEntity("Hero");
	entity.AddComponent<SpriteComponent>().texturePath = "Textures/Hero.png";

	CHECK(AssetReferenceUtils::FindMissingAssets(scene).empty());
}

TEST_CASE("AssetRename: A path field outside the engine's components follows a rename through reflection")
{
	AssetRenameTests::TemporaryProject project;
	RegisterComponents();
	Reflection::Register<AssetRenameTests::PathFields>();

	Scene scene("");
	Entity entity = scene.CreateEntity("Paths");
	AssetRenameTests::PathFields& fields = scene.GetRegistry().emplace<AssetRenameTests::PathFields>(entity.GetHandle());
	fields.level = "Levels/Forest.scene";
	fields.extras = { "Levels/Cave.scene", "Other/Keep.scene" };
	scene.MakeClean();

	int changes = 0;
	struct Counter
	{
		int* count;
		void OnChanged(const Reflection::PropertyChanged&) { ++*count; }
	} counter{ &changes };
	scene.OnPropertyChanged().connect<&Counter::OnChanged>(counter);

	AssetReferenceUtils::UpdateScenePaths(scene, "Levels", "Maps");

	CHECK(ComponentFixture::SamePath(fields.level, "Maps/Forest.scene"));
	REQUIRE(fields.extras.size() == 2);
	CHECK(ComponentFixture::SamePath(fields.extras[0], "Maps/Cave.scene"));
	CHECK(ComponentFixture::SamePath(fields.extras[1], "Other/Keep.scene"));

	CHECK(changes == 0);
	CHECK_FALSE(scene.IsDirty());
	scene.OnPropertyChanged().disconnect(counter);
}

TEST_CASE("AssetRename: A loaded sprite texture's path follows a rename, for the atlas")
{
	AssetRenameTests::TemporaryProject project;

	Scene scene("");
	Entity entity = scene.CreateEntity("Hero");
	SpriteComponent& sprite = entity.AddComponent<SpriteComponent>();
	sprite.texturePath = "Textures/Hero.png";
	sprite.GetTexture();
	REQUIRE(sprite.texture);
	scene.MakeClean();

	AssetManager::RenameAssets("Textures", "Art");
	AssetReferenceUtils::UpdateScenePaths(scene, "Textures", "Art");

	CHECK(ComponentFixture::SamePath(sprite.texturePath, "Art/Hero.png"));
	CHECK(ComponentFixture::SamePath(sprite.texture->GetFilepath(), "Art/Hero.png"));
	CHECK_FALSE(scene.IsDirty());
}

TEST_CASE("AssetRename: The sprite atlas finds a renamed texture's region under its new path")
{
	AssetRenameTests::TemporaryProject project;
	project.Write("Generated/Atlas.atlas", R"(<SpriteAtlas PageSize="256"><Page Index="0" File="Page0.png"/>)"
		R"(<Region Path="Textures/Hero.png" Page="0" X="0" Y="0" W="16" H="16"/>)"
		R"(<Region Path="Textures/Sub/Tree.png" Page="0" X="16" Y="0" W="16" H="16"/>)"
		R"(<Region Path="Other/Rock.png" Page="0" X="32" Y="0" W="16" H="16"/></SpriteAtlas>)");

	SpriteAtlas atlas;
	REQUIRE(atlas.Load("Generated/Atlas.atlas"));
	REQUIRE(atlas.GetRegion("Textures/Hero.png"));

	atlas.RenameSources("Textures", "Art");

	CHECK_FALSE(atlas.GetRegion("Textures/Hero.png"));
	CHECK(atlas.GetRegion(std::filesystem::path("Art/Hero.png").make_preferred()));
	CHECK(atlas.GetRegion(std::filesystem::path("Art/Sub/Tree.png").make_preferred()));
	CHECK(atlas.GetRegion("Other/Rock.png"));
	CHECK(std::count_if(atlas.GetSources().begin(), atlas.GetSources().end(),
		[](const SpriteAtlas::SourceRecord& source) { return ComponentFixture::SamePath(source.path, "Art/Hero.png"); }) == 1);
}
