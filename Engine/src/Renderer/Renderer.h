#pragma once

#include "RendererAPI.h"
#include "Camera.h"
#include "Asset/Shader.h"
#include "Asset/Material.h"
#include "Mesh.h"
#include "PostProcess.h"
#include "Lighting.h"
#include "Pipeline.h"

#include "Scene/Components/StaticMeshComponent.h"
#include "Core/core.h"
#include "Renderer/UniformBuffer.h"
#include "math/Matrix.h"

#include <cstdint>
#include <string>
#include <vector>

class Scene;
class Frustum;
class FrameBuffer;
class Renderer
{
public:
	static bool Init();
	static void Shutdown();
	static void OnWindowResize(uint32_t width, uint32_t height);
	static void BeginScene(const Matrix4x4& transform, const Matrix4x4& projection);
	static void EndScene();

	// The lights Standard draws with until the next BeginScene; Unlit or a scene with no lights draws unlit
	static void SetLights(const std::vector<Lighting::SceneLight>& lights, const LightingSettings& settings, ViewportShadingMode shading);

	static Ref<UniformBuffer> GetConstantUniformBuffer();

	// Camera frustum of the current scene, set by BeginScene
	static const Frustum& GetFrustum();

	// Sample count new mesh pipelines are created with - callers must set this before submitting
	// any draws that need it (it does not retroactively rebuild already-cached pipelines).
	static void SetTargetSamples(uint32_t samples);

	static void Submit(const Ref<Mesh> mesh, const Ref<Material> material, const Matrix4x4& transform = Matrix4x4(), int entityId = -1, uint32_t indexCount = 0, uint32_t startIndex = 0, uint32_t vertexOffset = 0);
	static void Submit(const Ref<Mesh> mesh, const Matrix4x4& transform = Matrix4x4(), int entityId = -1);
	static void Submit(const Ref<Mesh> mesh, const std::vector<Ref<Material>>& materials, const Matrix4x4& transform = Matrix4x4(), int entityId = -1);

	static void RenderScene(Scene* scene);
	static void RenderScene(Scene* scene, const Matrix4x4& view, const Matrix4x4& projection, Ref<FrameBuffer> finalOutputTarget = nullptr,
		ViewportShadingMode shading = ViewportShadingMode::Lit);

	static Ref<Shader> GetShader(const std::string& name);

	// Pipelines are shared between specs with the same key
	static std::string PipelineCacheKey(const Pipeline::Spec& spec);

	static void AddPostProcessEffect(const Ref<PostProcessEffect>& effect);
	static void RemovePostProcessEffect(const Ref<PostProcessEffect>& effect);
	static void ClearPostProcessEffects();

	inline static RendererAPI::API GetAPI() { return RendererAPI::GetAPI(); }

	struct Stats
	{
		uint32_t drawCalls = 0;
		uint32_t meshCount = 0;
		// Meshes and submeshes skipped for being off screen
		uint32_t culledMeshCount = 0;
		// From the last SetLights: directional lights plus point and spot lights in view, and how many of them were drawn
		uint32_t lightsInView = 0;
		uint32_t lightsDrawn = 0;
	};

	static const Stats& GetStats();
	static void ResetStats();
};