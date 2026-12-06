#pragma once

#include "Asset/Asset.h"
#include "Renderer/Mesh.h"
#include "Core/core.h"
#include "Math/BoundingBox.h"

#include <cstdint>
#include <filesystem>
#include <vector>

class StaticMesh : public Asset
{
public:
	StaticMesh() = default;
	StaticMesh(const std::filesystem::path& filepath);
	StaticMesh(const std::filesystem::path& filepath, const std::vector<uint8_t>& data);
	// Inherited via Asset
	virtual bool Load(const std::filesystem::path& filepath) override;
	virtual bool Load(const std::filesystem::path& filepath, const std::vector<uint8_t>& data) override;

	const BoundingBox& GetBounds() { return m_Mesh->GetBounds(); }

	const Ref<Mesh>& GetMesh() const { return m_Mesh; }

	// A cube with the missing-texture checker
	void MakeMissing(const std::filesystem::path& filepath) override;

private:
	Ref<Mesh> m_Mesh;
};
