#pragma once
#include "Renderer/FrameBuffer.h"
#include "Asset/Texture.h"
#include "Core/core.h"

#include <cstddef>
#include <cstdint>
#include <vector>

class OpenGLFrameBuffer :
	public FrameBuffer
{
public:
	OpenGLFrameBuffer(const FrameBufferSpecification& specification);
	virtual ~OpenGLFrameBuffer();
	virtual void Bind() override;
	virtual void UnBind() override;

	virtual void Generate() override;
	virtual void Destroy() override;

	virtual void Resize(uint32_t width, uint32_t height) override;

	virtual int ReadPixel(uint32_t attachmentIndex, int x, int y) override;
	virtual bool ReadPixels(uint32_t attachmentIndex, std::vector<uint8_t>& rgba) override;

	virtual Ref<Texture> GetColourAttachment(size_t index) override;
	virtual Ref<Texture> GetDepthAttachment() override;

	virtual void BlitDepthTo(Ref<FrameBuffer> target) override;
	virtual void BlitColourTo(Ref<FrameBuffer> target, uint32_t srcAttachmentIndex, uint32_t dstAttachmentIndex) override;

	virtual void ResolveTo(Ref<FrameBuffer> target) override;

	virtual const FrameBufferSpecification& GetSpecification() const override { return m_Specification; }

	virtual void ClearAttachment(size_t index, int value) override;

	uint32_t GetRendererID() const { return m_RendererID; }
private:

	uint32_t m_RendererID;
	std::vector<Ref<Texture>> m_ColourAttachments;
	Ref<Texture> m_DepthAttachment;

	FrameBufferSpecification m_Specification;
	std::vector<FrameBufferTextureSpecification> m_ColourAttachmentSpecifications;
	FrameBufferTextureSpecification m_DepthAttachmentSpecification;
};