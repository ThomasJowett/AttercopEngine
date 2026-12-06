#pragma once

#include "Renderer/Pipeline.h"
#include "WebGPUContext.h"
#include "Asset/Shader.h"
#include "Asset/Texture.h"
#include "Core/core.h"
#include "Renderer/Buffer.h"
#include "Renderer/Sampler.h"
#include "Renderer/UniformBuffer.h"
#include <webgpu/webgpu.hpp>
#include <unordered_map>
#include <vector>
#include <cstdint>

class WebGPUPipeline : public Pipeline
{
public:
	WebGPUPipeline(const Spec& spec);
	~WebGPUPipeline();

	// Inherited via Pipeline
	virtual void Invalidate() override;
	virtual void SetUniformBuffer(Ref<UniformBuffer> uniformBuffer, uint32_t binding, uint32_t set) override;
	virtual void SetTexture(Ref<Texture> texture, uint32_t binding, Ref<Sampler> sampler = nullptr, uint32_t set = 0) override;
	virtual void SetTextureArray(const std::vector<Ref<Texture>>& textures, uint32_t firstBinding, Ref<Sampler> sampler, uint32_t set) override;
	virtual void Bind() override;
	virtual bool IsValid() const override { return (bool)m_Pipeline; }

	void CommitBindGroups();
private:
	struct Binding
	{
		// TextureArrayElement: a Texture with no implicit sampler entry. Sampler: an explicit
		// standalone sampler. Used together by SetTextureArray for multi-texture batches.
		enum class Type { UniformBuffer, Texture, TextureArrayElement, Sampler };
		Type type;
		uint32_t binding;
		Ref<void> resource;
		// Texture only: replaces the texture's own sampler when set
		Ref<Sampler> sampler;
	};
	std::unordered_map<uint32_t, std::vector<Binding>> m_Bindings; // set -> bindings

	//uint32_t m_VertexArray = -1;
	BufferLayout m_VertexBufferLayout;

	Ref<Shader> m_Shader = nullptr;

	wgpu::RenderPipeline m_Pipeline;

	Ref<WebGPUContext> m_WebGPUContext;
};
