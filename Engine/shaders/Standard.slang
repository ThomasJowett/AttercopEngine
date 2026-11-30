#include "ShaderBindings.h"
import Camera;
import Model;
import Lighting;

[[vk::binding(BINDING_ALBEDO)]] Sampler2D u_Albedo;

struct VertexOutput
{
	float4 position : SV_Position;
	float3 worldPosition;
	float2 texCoord;
	float3 normal;
};

struct FragmentOutput
{
	float4 colour : SV_Target0;
	int entityId : SV_Target1;
};

[shader("vertex")]
VertexOutput vs_main(MeshInput input)
{
	VertexOutput output;
	float4 world = mul(u_Model.modelMatrix, float4(input.position, 1.0));
	output.position = mul(u_Camera.viewProjection, world);
	output.worldPosition = world.xyz;
	output.texCoord = (input.texCoord + u_Model.textureOffset) * u_Model.tilingFactor;
	// Normalised in the fragment shader, where a zero normal is caught
	output.normal = mul(u_Model.modelMatrix, float4(input.normal, 0.0)).xyz;
	return output;
}

[shader("fragment")]
FragmentOutput fs_main(VertexOutput input, bool frontFacing : SV_IsFrontFace)
{
	FragmentOutput output;
	// Sampled before any branch, as WGSL needs uniform control flow for derivatives
	output.colour = u_Albedo.Sample(input.texCoord) * u_Model.colour;
	if (output.colour.a <= 0.0001)
		discard;

	if (u_Lighting.lit != 0)
	{
		float length2 = dot(input.normal, input.normal);
		float3 n = length2 > 1e-12 ? input.normal * rsqrt(length2) : float3(0.0, 0.0, 0.0);
		// Only two-sided materials draw back faces
		if (!frontFacing)
			n = -n;
		output.colour.rgb = Shade(output.colour.rgb, input.worldPosition, n);
	}

	output.entityId = u_Model.entityId;
	return output;
}
