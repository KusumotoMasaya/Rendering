#include "core/TileLightCuller.h"
#include "core/directx/DX12Renderer.h"
#include "core/Scene.h"
#include "core/DLSS.h"
#include "core/DeferredLighter.h"

namespace
{
    enum : UINT
    {
        C_PointLightCount = 0,
        C_SpotLightCount,
        C_PointLightBufferIndex,
        C_SpotLightBufferIndex,
        C_TileLightCountBufferIndex,
        C_TilePointLightIndexBufferIndex,
        C_TileSpotLightIndexBufferIndex,
        C_TileCountX,
        C_TileCountY,
        C_TileSize,
        C_MaxLightsPerTile,
    };
}

bool TileLightCuller::Initialize()
{
    auto& device = DX12::Renderer::GetDevice();

    DX12::Shader cs;
    cs.Compile(L"CS_TileLightCulling.hlsl", L"main", L"cs_6_8");

    DX12::RootParameters rp;
    rp.CreateAsRootCBV(0);
    rp.CreateAsRootCBV(1);
    rp.CreateAsConstants(2, ConstantCount);

    rootSignature.Serialize(rp);
    rootSignature.Create(device);

    pipelineState.Create(device, cs, rootSignature);

	auto& descHeap = DX12::Renderer::GetDescriptorHeap();
    const UINT tileCountX = (Scene::GetRenderWidth() + TileSize - 1) / TileSize;
    const UINT tileCountY = (Scene::GetRenderHeight() + TileSize - 1) / TileSize;
    const UINT tileCount = tileCountX * tileCountY;

    const UINT tileLightIndexCount = tileCount * MaxLightsPerTile;

    if (!tileLightCountBuffer.Create(tileCount)
        || !tilePointLightIndexBuffer.Create(tileLightIndexCount)
        || !tileSpotLightIndexBuffer.Create(tileLightIndexCount))
    {
        return false;
    }

    if (!descHeap.Allocate(tileLightCountBuffer)
        || !descHeap.Allocate(tilePointLightIndexBuffer)
        || !descHeap.Allocate(tileSpotLightIndexBuffer))
    {
        return false;
    }


    return true;
}

void TileLightCuller::Cull(UINT backBufferIndex, DX12::CommandList& commandList)
{
    auto& cl = commandList;

    DX12::ResourceBarriers bs;
    bs += DX12::ResourceBarriers::Transition(tileLightCountBuffer, D3D12_RESOURCE_STATE_UNORDERED_ACCESS);
	bs += DX12::ResourceBarriers::Transition(tilePointLightIndexBuffer, D3D12_RESOURCE_STATE_UNORDERED_ACCESS);
	bs += DX12::ResourceBarriers::Transition(tileSpotLightIndexBuffer, D3D12_RESOURCE_STATE_UNORDERED_ACCESS);
    if (!bs.empty()) cl->ResourceBarrier(static_cast<UINT>(bs.size()), bs);

	UINT renderWidth = Scene::GetRenderWidth();
	UINT renderHeight = Scene::GetRenderHeight();

    UINT tileCountX = (renderWidth + TileSize - 1) / TileSize;
    UINT tileCountY = (renderHeight + TileSize - 1) / TileSize;

    UINT constants[ConstantCount] = {};
    constants[C_PointLightCount] = static_cast<UINT>(Scene::GetPointLights().size());
    constants[C_SpotLightCount] = static_cast<UINT>(Scene::GetSpotLights().size());
    constants[C_PointLightBufferIndex] = Scene::GetPointLightBuffer().ResourceDescriptorHeapIndex(backBufferIndex);
    constants[C_SpotLightBufferIndex] = Scene::GetSpotLightBuffer().ResourceDescriptorHeapIndex(backBufferIndex);
    constants[C_TileLightCountBufferIndex] = tileLightCountBuffer.UAVResourceDescriptorHeapIndex();
    constants[C_TilePointLightIndexBufferIndex] = tilePointLightIndexBuffer.UAVResourceDescriptorHeapIndex();
    constants[C_TileSpotLightIndexBufferIndex] = tileSpotLightIndexBuffer.UAVResourceDescriptorHeapIndex();
    constants[C_TileCountX] = tileCountX;
    constants[C_TileCountY] = tileCountY;
    constants[C_TileSize] = TileSize;
    constants[C_MaxLightsPerTile] = MaxLightsPerTile;

    assert(_countof(constants) == ConstantCount);

    cl->SetPipelineState(pipelineState);
    cl->SetDescriptorHeaps(1, &DX12::Renderer::GetDescriptorHeap());
    cl->SetComputeRootSignature(rootSignature);

    cl->SetComputeRootConstantBufferView(0, Scene::GetCBData().GetGPUVirtualAddress(backBufferIndex));
    cl->SetComputeRootConstantBufferView(1, Scene::GetCamera().GetCBData().GetGPUVirtualAddress(backBufferIndex));
    cl->SetComputeRoot32BitConstants(2, ConstantCount, constants, 0);
    cl->Dispatch(tileCountX, tileCountY, 1);

    {
		auto uav0 = CD3DX12_RESOURCE_BARRIER::UAV(tileLightCountBuffer);
		auto uav1 = CD3DX12_RESOURCE_BARRIER::UAV(tilePointLightIndexBuffer);
		auto uav2 = CD3DX12_RESOURCE_BARRIER::UAV(tileSpotLightIndexBuffer);
		D3D12_RESOURCE_BARRIER uavs[] = { uav0, uav1, uav2 };
		cl->ResourceBarrier(_countof(uavs), uavs);
    }
}
