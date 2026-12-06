#pragma once

#include "Asset/Shader.h"
#include "Texture.h"
#include "Asset/Asset.h"

#include "Core/Application.h"

#include "Utilities/FileUtils.h"
#include "Core/Colour.h"
#include "Core/core.h"
#include "math/Vector2f.h"

#include <cstdint>
#include <filesystem>
#include <string>
#include <unordered_map>
#include <vector>

namespace tinyxml2
{
class XMLDocument;
}

class Material : public Asset
{
public:
	// How a texture slot is sampled, saved with the material
	struct TextureSampling
	{
		Texture::FilterMethod filterMethod = Texture::FilterMethod::Nearest;
		Texture::WrapMethod wrapMethod = Texture::WrapMethod::Repeat;
	};

	Material();
	Material(const std::filesystem::path& filepath);
	Material(const std::filesystem::path& filepath, const std::vector<uint8_t>& data);
	Material(const std::string& shader, Colour tint = Colours::WHITE);

	const std::string& GetShader() const { return m_Shader; }
	void SetShader(const std::string& shader) { m_Shader = shader; }
	Ref<Texture2D> GetTexture(uint32_t slot);

	void AddTexture(Ref<Texture2D>, uint32_t slot);
	TextureSampling& GetTextureSampling(uint32_t slot) { return m_TextureSampling[slot]; }

	void SetTint(const Colour& tint) { m_Tint = tint; }
	Colour GetTint() const { return m_Tint; }

	virtual bool Load(const std::filesystem::path& filepath) override;
	virtual bool Load(const std::filesystem::path& filepath, const std::vector<uint8_t>& data) override;

	bool SaveMaterial(const std::filesystem::path& filepath) const;
	bool SaveMaterial() const;
	// The file's contents as SaveMaterial writes them
	std::string SaveToText() const;

	bool IsTwoSided() const { return m_TwoSided; }
	void SetTwoSided(bool twoSided) { m_TwoSided = twoSided; }

	bool IsTransparent() const { return m_Transparent; }
	void SetTransparency(bool transparent) { m_Transparent = transparent; }

	bool CastsShadows() const { return m_CastShadows; }
	void SetCastShadows(bool castShadows) { m_CastShadows = castShadows; }

	float GetTilingFactor() const { return m_TilingFactor; }
	void SetTilingFactor(float tilingFactor) { m_TilingFactor = tilingFactor; }

	Vector2f GetTextureOffset() { return m_TextureOffset; }
	void SetTextureOffset(Vector2f textureOffset) { m_TextureOffset = textureOffset; }

	static Ref<Material> GetDefaultMaterial();
	// The default material's path in scenes and meshes; it has no file
	static constexpr const char* DefaultFilepath = "DefaultMaterial";

	// The missing-texture checker, for placeholders such as a mesh that failed to load
	static Ref<Material> GetMissingMaterial();

	void MakeMissing(const std::filesystem::path& filepath) override;

private:

	std::string m_Shader = "Standard";

	std::unordered_map<uint32_t, Ref<Texture2D>> m_Textures;
	std::unordered_map<uint32_t, TextureSampling> m_TextureSampling;

	Colour m_Tint{ Colours::WHITE };

	bool m_TwoSided = false;
	bool m_Transparent = false;
	bool m_CastShadows = true;

	float m_TilingFactor = 1.0f;
	Vector2f m_TextureOffset;

	static Ref<Material> s_DefaultMaterial;
	static Ref<Material> s_MissingMaterial;

	bool LoadXML(tinyxml2::XMLDocument* doc);
	void SaveXML(tinyxml2::XMLDocument& doc) const;
};