#include "vendor/doctest.h"

#include "Renderer/Renderer.h"
#include "Asset/Shader.h"
#include "Core/core.h"
#include "Renderer/Buffer.h"
#include "Renderer/Pipeline.h"

#include <string>

namespace PipelineCacheKeyTests
{
	// Only its name goes into the key, so no GPU is needed
	class StubShader : public Shader
	{
	public:
		void Bind() const override {}
		void UnBind() const override {}
		std::string GetName() const override { return "Stub"; }
	};

	Pipeline::Spec MakeSpec(const BufferLayout& layout)
	{
		Pipeline::Spec spec;
		spec.shader = CreateRef<StubShader>();
		spec.layout = layout;
		return spec;
	}
}

TEST_CASE("Pipeline cache key")
{
	using namespace PipelineCacheKeyTests;

	BufferLayout floats = { { ShaderDataType::Float3, "a_Position" }, { ShaderDataType::Float4, "a_Colour" } };

	SUBCASE("Matches for the same layout")
	{
		BufferLayout same = { { ShaderDataType::Float3, "a_Position" }, { ShaderDataType::Float4, "a_Colour" } };
		CHECK(Renderer::PipelineCacheKey(MakeSpec(floats)) == Renderer::PipelineCacheKey(MakeSpec(same)));
	}

	SUBCASE("Differs when only an element's type differs")
	{
		BufferLayout ints = { { ShaderDataType::Float3, "a_Position" }, { ShaderDataType::Int4, "a_Colour" } };
		REQUIRE(floats.GetStride() == ints.GetStride());
		CHECK(Renderer::PipelineCacheKey(MakeSpec(floats)) != Renderer::PipelineCacheKey(MakeSpec(ints)));
	}

	SUBCASE("Differs when the elements are reordered")
	{
		BufferLayout swapped = { { ShaderDataType::Float4, "a_Colour" }, { ShaderDataType::Float3, "a_Position" } };
		CHECK(Renderer::PipelineCacheKey(MakeSpec(floats)) != Renderer::PipelineCacheKey(MakeSpec(swapped)));
	}

	SUBCASE("Differs when only normalisation differs")
	{
		BufferLayout normalized = { { ShaderDataType::Float3, "a_Position" }, { ShaderDataType::Float4, "a_Colour", true } };
		CHECK(Renderer::PipelineCacheKey(MakeSpec(floats)) != Renderer::PipelineCacheKey(MakeSpec(normalized)));
	}

	SUBCASE("Ignores element names")
	{
		BufferLayout renamed = { { ShaderDataType::Float3, "a_Pos" }, { ShaderDataType::Float4, "a_Col" } };
		CHECK(Renderer::PipelineCacheKey(MakeSpec(floats)) == Renderer::PipelineCacheKey(MakeSpec(renamed)));
	}
}
