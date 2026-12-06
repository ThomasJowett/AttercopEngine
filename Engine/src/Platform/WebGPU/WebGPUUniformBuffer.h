#pragma once

#include "Renderer/UniformBuffer.h"
#include "WebGPUContext.h"
#include "Core/core.h"
#include <webgpu/webgpu.hpp>
#include <cstdint>

class WebGPUUniformBuffer : public UniformBuffer
{
public:
	WebGPUUniformBuffer(uint32_t size, uint32_t binding);
	virtual ~WebGPUUniformBuffer();

	virtual void SetData(const void* data, uint32_t size, uint32_t offset = 0) override;
	virtual void Bind() const override;

	wgpu::Buffer GetBuffer() const { return m_UniformBuffer; }
	uint64_t GetSize() const { return m_BufferDesc.size; }
private:
	wgpu::BufferDescriptor m_BufferDesc;
	wgpu::Buffer m_UniformBuffer;

	Ref<WebGPUContext> m_WebGPUContext;
};
