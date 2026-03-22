#include "core/DeferredLighter.h"
#include "core/directx/DX12Renderer.h"
#include "core/Scene.h"
#include "core/TileLightCuller.h"
#include "core/DLSS.h"
#include "core/TextureManager.h"
#include "core/AssetPaths.h"
#include "core/MeshletRenderer.h"

#include <bit>

namespace
{
    enum : UINT
    {
        C_AlbedoIndex = 0,
        C_NormalIndex,
        C_EmissiveIndex,
        C_DepthIndex,
        C_OutputIndex,
        C_PointLightBufferIndex,
        C_SpotLightBufferIndex,
        C_TileLightCountBufferIndex,
        C_TilePointLightIndexBufferIndex,
        C_TileSpotLightIndexBufferIndex,
        C_PointLightCount,
        C_SpotLightCount,
        C_TileCountX,
        C_TileCountY,
        C_TileSize,
        C_MaxLightsPerTile,
        C_TextureBufferIndex,
        C_DiffuseHDRTextureIndex,
        C_SpecularHDRTextureIndex,
        C_BrdfTextureIndex,
    };
}

bool DeferredLighter::Initialize()
{
    auto& device = DX12::Renderer::GetDevice();

    FLOAT clearColor[] = { 0.0f, 0.0f, 0.0f, 0.0f };
    if (!lightingTarget.Create(L"LightingTarget", device, DXGI_FORMAT_R16G16B16A16_FLOAT, Scene::GetRenderWidth(), Scene::GetRenderHeight(), clearColor)) return false;
    if (!DX12::Renderer::GetDescriptorHeap(D3D12_DESCRIPTOR_HEAP_TYPE_RTV).Allocate(lightingTarget)) return false;
    if (!DX12::Renderer::GetDescriptorHeap(D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV).Allocate(lightingTarget)) return false;


    DX12::Shader cs;
    cs.Compile(L"CS_DeferredLighting.hlsl", L"main", L"cs_6_8", nullptr);

    DX12::RootParameters rp;
    rp.CreateAsRootCBV(0);
    rp.CreateAsRootCBV(1);
    rp.CreateAsRootCBV(2);
    rp.CreateAsRootCBV(3);
    rp.CreateAsConstants(4, ConstantCount);

    DX12::StaticSamplers ss;
    ss.Add(
        D3D12_FILTER_MIN_MAG_MIP_LINEAR,
        D3D12_TEXTURE_ADDRESS_MODE_CLAMP,
        D3D12_TEXTURE_ADDRESS_MODE_CLAMP,
        D3D12_TEXTURE_ADDRESS_MODE_CLAMP,
        0
    );
    rootSignature.Serialize(rp, ss);
    rootSignature.Create(device);

    pipelineState.Create(device, cs, rootSignature);

    diffuseHDRTextureBufferIndex = TextureManager::Load(AP_DiffuseHDR);
    specularHDRTextureBufferIndex = TextureManager::Load(AP_SpecularHDR);
    brdfTextureBufferIndex = TextureManager::Load(AP_Brdf);

    return true;
}

DX12::RenderTarget& DeferredLighter::Lighting(UINT backBufferIndex, DX12::CommandList& commandList)
{
    auto& cl = commandList;

	auto& albedoTarget = Scene::GetAlbedoTarget();
	auto& normalTarget = Scene::GetNormalTarget();
	auto& emissiveTarget = Scene::GetEmissiveTarget();
	auto& depthTarget = Scene::GetDepthTarget();

	auto& tileLightCountBuffer = TileLightCuller::GetTileLightCountBuffer();
	auto& tilePointLightIndexBuffer = TileLightCuller::GetTilePointLightIndexBuffer();
	auto& tileSpotLightIndexBuffer = TileLightCuller::GetTileSpotLightIndexBuffer();

    DX12::ResourceBarriers bs;
    bs += DX12::ResourceBarriers::Transition(albedoTarget, D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE);
	bs += DX12::ResourceBarriers::Transition(normalTarget, D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE);
	bs += DX12::ResourceBarriers::Transition(emissiveTarget, D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE);
    bs += DX12::ResourceBarriers::Transition(depthTarget, D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE);
    bs += DX12::ResourceBarriers::Transition(lightingTarget, D3D12_RESOURCE_STATE_UNORDERED_ACCESS);
    bs += DX12::ResourceBarriers::Transition(tileLightCountBuffer, D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE);
    bs += DX12::ResourceBarriers::Transition(tilePointLightIndexBuffer, D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE);
    bs += DX12::ResourceBarriers::Transition(tileSpotLightIndexBuffer, D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE);
    if (!bs.empty()) cl->ResourceBarrier(static_cast<UINT>(bs.size()), bs);

    constexpr UINT TileSize = TileLightCuller::GetTileSize();
    UINT renderWidth = Scene::GetRenderWidth();
    UINT renderHeight = Scene::GetRenderHeight();
    UINT tileCountX = (renderWidth + TileSize - 1) / TileSize;
    UINT tileCountY = (renderHeight + TileSize - 1) / TileSize;

    UINT constants[ConstantCount] = {};
    constants[C_AlbedoIndex] = Scene::GetAlbedoTarget().SRVResourceDescriptorHeapIndex();
    constants[C_NormalIndex] = Scene::GetNormalTarget().SRVResourceDescriptorHeapIndex();
    constants[C_EmissiveIndex] = Scene::GetEmissiveTarget().SRVResourceDescriptorHeapIndex();
    constants[C_DepthIndex] = Scene::GetDepthTarget().SRVResourceDescriptorHeapIndex();
    constants[C_OutputIndex] = lightingTarget.UAVResourceDescriptorHeapIndex();
    constants[C_PointLightBufferIndex] = Scene::GetPointLightBuffer().ResourceDescriptorHeapIndex(backBufferIndex);
    constants[C_SpotLightBufferIndex] = Scene::GetSpotLightBuffer().ResourceDescriptorHeapIndex(backBufferIndex);
    constants[C_TileLightCountBufferIndex] = TileLightCuller::GetTileLightCountBuffer().SRVResourceDescriptorHeapIndex();
    constants[C_TilePointLightIndexBufferIndex] = TileLightCuller::GetTilePointLightIndexBuffer().SRVResourceDescriptorHeapIndex();
    constants[C_TileSpotLightIndexBufferIndex] = TileLightCuller::GetTileSpotLightIndexBuffer().SRVResourceDescriptorHeapIndex();
    constants[C_PointLightCount] = static_cast<UINT>(Scene::GetPointLights().size());
    constants[C_SpotLightCount] = static_cast<UINT>(Scene::GetSpotLights().size());
    constants[C_TileCountX] = tileCountX;
    constants[C_TileCountY] = tileCountY;
    constants[C_TileSize] = TileSize;
    constants[C_MaxLightsPerTile] = TileLightCuller::GetMaxLightsPerTile();
    constants[C_TextureBufferIndex] = TextureManager::GetTextureBuffer().ResourceDescriptorHeapIndex();
    constants[C_DiffuseHDRTextureIndex] = diffuseHDRTextureBufferIndex;
    constants[C_SpecularHDRTextureIndex] = specularHDRTextureBufferIndex;
    constants[C_BrdfTextureIndex] = brdfTextureBufferIndex;

	assert(_countof(constants) == ConstantCount);

    cl->SetPipelineState(pipelineState);
    cl->SetDescriptorHeaps(1, &DX12::Renderer::GetDescriptorHeap());
    cl->SetComputeRootSignature(rootSignature);

    cl->SetComputeRootConstantBufferView(0, Scene::GetCBData().GetGPUVirtualAddress(backBufferIndex));
    cl->SetComputeRootConstantBufferView(1, Scene::GetCamera().GetCBData().GetGPUVirtualAddress(backBufferIndex));
    cl->SetComputeRootConstantBufferView(2, Scene::GetDirectionalLightBuffer().GetGPUVirtualAddress(backBufferIndex));
    cl->SetComputeRootConstantBufferView(3, Scene::GetAmbientLightBuffer().GetGPUVirtualAddress(backBufferIndex));
    cl->SetComputeRoot32BitConstants(4, ConstantCount, constants, 0);

    UINT dispatchCountX = (renderWidth + GroupSize - 1) / GroupSize;
    UINT dispatchCountY = (renderHeight + GroupSize - 1) / GroupSize;
    cl->Dispatch(dispatchCountX, dispatchCountY, 1);

    {
		auto uav = CD3DX12_RESOURCE_BARRIER::UAV(lightingTarget);
		cl->ResourceBarrier(1, &uav);
    }

    return lightingTarget;
}
