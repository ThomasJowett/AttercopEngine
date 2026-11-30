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
#include "Utilities/AssetReferenceUtils.h"
#include "Utilities/FileUtils.h"
#include "ComponentFixture.h"

#include <filesystem>
#include <fstream>
#include <string>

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
