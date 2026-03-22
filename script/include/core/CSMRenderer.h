#pragma once
#include "core/directx/DX12Object.h"
#include "core/Light.h"

#include <DirectXMath.h>

using namespace DirectX;

class CSMRenderer
{
private:
	struct LightCameraData
	{
		XMFLOAT4X4 view;
		XMFLOAT4X4 invView;
		XMFLOAT4X4 projection;
		XMFLOAT4X4 invProjection;
		XMFLOAT4X4 viewProjection;
		XMFLOAT4 frustumPlanes[6];
	};
        inline static DX12::ConstantBuffer<LightCameraData> lcData[CascadeCount];

    inline static constexpr UINT ConstantCount = 10;
	inline static constexpr UINT GroupSize = 32;
	inline static DX12::RootSignature rootSignature;
	inline static DX12::DepthOnlyPipelineState pipelineState;

public:
	static bool Initialize();
	static void Render(UINT backBufferIndex, DirectionalLight& light, DX12::CommandList& commandList);
};

