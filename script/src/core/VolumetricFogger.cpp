#include "core/VolumetricFogger.h"
#include "core/directx/DX12Renderer.h"
#include "core/Scene.h"
#include "core/DLSS.h"
#include "core/TileLightCuller.h"
#include "third_party/imgui/imgui.h"
#include "core/TextureManager.h"
#include "core/AssetPaths.h"

#include <algorithm>

namespace
{
    constexpr float WindDirEpsilon = 1e-6f;
    const DirectX::XMFLOAT3 DefaultWindDirection = DirectX::XMFLOAT3{ 1.0f, 0.0f, 0.0f };

    enum : UINT
    {
        C_Mode = 0,
        C_InputA,
        C_InputB,
        C_Output,
        C_PointLightBufferIndex,
        C_PointLightCount,
        C_SpotLightBufferIndex,
        C_SpotLightCount,
        C_TileLightCountBufferIndex,
        C_TilePointLightIndexBufferIndex,
        C_TileSpotLightIndexBufferIndex,
        C_TileCountX,
        C_TileCountY,
        C_TileSize,
        C_MaxLightsPerTile,
        C_TextureBufferIndex,
        C_Noise3DTextureBufferIndex,
    };
    static_assert(VolumetricFogger::ConstantCount == 17);

    void NormalizeWindDirection(DirectX::XMFLOAT3& direction)
    {
        DirectX::XMVECTOR dir = DirectX::XMLoadFloat3(&direction);
        if (DirectX::XMVectorGetX(DirectX::XMVector3LengthSq(dir)) < WindDirEpsilon)
        {
            direction = DefaultWindDirection;
            return;
        }
        dir = DirectX::XMVector3Normalize(dir);
        DirectX::XMStoreFloat3(&direction, dir);
    }
}

bool VolumetricFogger::Initialize()
{
    auto& device = DX12::Renderer::GetDevice();
	auto& rtvDescHeap = DX12::Renderer::GetDescriptorHeap(D3D12_DESCRIPTOR_HEAP_TYPE_RTV);
	auto& resDescHeap = DX12::Renderer::GetDescriptorHeap(D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);

    FLOAT clearColor[] = { 0.0f, 0.0f, 0.0f, 0.0f };
    if (!fogVolumeTarget.Create(L"FogVolumeTarget", device, DXGI_FORMAT_R16G16B16A16_FLOAT, Scene::GetRenderWidth(), Scene::GetRenderHeight(), clearColor)) return false;
	if (!fogTarget.Create(L"FogTarget", device, DXGI_FORMAT_R16G16B16A16_FLOAT, Scene::GetOutputWidth(), Scene::GetOutputHeight(), clearColor)) return false;
	if (!resDescHeap.Allocate(fogVolumeTarget)) return false;
    if (!rtvDescHeap.Allocate(fogTarget)) return false;
    if (!resDescHeap.Allocate(fogTarget)) return false;


    DX12::Shader cs;
    cs.Compile(L"CS_VolumetricFog.hlsl", L"main", L"cs_6_8");

    DX12::RootParameters rp;
    rp.CreateAsRootCBV(0);                 // SceneCB
    rp.CreateAsRootCBV(1);                 // CameraCB
    rp.CreateAsConstants(2, ConstantCount);// VolumetricConstants
    rp.CreateAsRootCBV(3);                 // Parameters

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

    parameters.Create(device);
    resDescHeap.Allocate(parameters);

	noise3DTextureBufferIndex = TextureManager::Load(AP_Noise3D);

    return true;
}

DX12::RenderTarget& VolumetricFogger::Render(UINT backBufferIndex, DX12::CommandList& commandList, DX12::RenderTarget& renderTarget)
{
    auto& cl = commandList;

#ifdef DEVELOPMENT
    if (ImGui::BeginTabItem("Volumetric Fog"))
    {
        ImGui::SeparatorText("Density");
        ImGui::SliderFloat("density", &parameters->density, 0.0f, 0.2f, "%.4f");
        ImGui::SliderFloat("densityScatter", &parameters->densityScatter, 0.0f, 0.2f, "%.4f");
        ImGui::SliderFloat("densityAbsorb", &parameters->densityAbsorb, 0.0f, 0.2f, "%.4f");

        ImGui::SeparatorText("Scattering");
        ImGui::SliderFloat("anisoG", &parameters->anisoG, -0.99f, 0.99f, "%.3f");
        ImGui::SliderFloat("scatteringScale", &parameters->scatteringScale, 0.0f, 4.0f, "%.3f");

        ImGui::SeparatorText("Distance");
        ImGui::SliderFloat("maxDistance", &parameters->maxDistance, 0.0f, 1000.0f, "%.1f");

        ImGui::SeparatorText("Marching");
        UINT minSteps = 1u, maxSteps = 512u;
        ImGui::SliderScalar("steps", ImGuiDataType_U32, &parameters->steps, &minSteps, &maxSteps);

        ImGui::SeparatorText("Noise");
        ImGui::SliderFloat("noiseWorldScale", &parameters->noiseWorldScale, 0.001f, 0.2f, "%.4f");
        ImGui::SliderFloat("noiseStrength", &parameters->noiseStrength, 0.0f, 1.5f, "%.3f");
        ImGui::SliderFloat("noiseTimeScale", &parameters->noiseTimeScale, 0.0f, 5.0f, "%.3f");

        ImGui::SeparatorText("Wind");
        bool changedDir = ImGui::DragFloat3("direction", &parameters->windDirection.x, 0.01f, -1.0f, 1.0f, "%.3f");
        ImGui::SliderFloat("strength", &parameters->windStrength, 0.0f, 20.0f, "%.3f");
        if (changedDir)
        {
            NormalizeWindDirection(parameters->windDirection);
        }

        ImGui::EndTabItem();
    }
#endif
    parameters.Setup(backBufferIndex);

	auto& depthTarget = Scene::GetDepthTarget();
	auto& tileLightCountBuffer = TileLightCuller::GetTileLightCountBuffer();
	auto& tilePointLightIndexBuffer = TileLightCuller::GetTilePointLightIndexBuffer();
	auto& tileSpotLightIndexBuffer = TileLightCuller::GetTileSpotLightIndexBuffer();

    cl->SetPipelineState(pipelineState);
    cl->SetDescriptorHeaps(1, &DX12::Renderer::GetDescriptorHeap());
    cl->SetComputeRootSignature(rootSignature);

    cl->SetComputeRootConstantBufferView(0, Scene::GetCBData().GetGPUVirtualAddress(backBufferIndex));
    cl->SetComputeRootConstantBufferView(1, Scene::GetCamera().GetCBData().GetGPUVirtualAddress(backBufferIndex));
    cl->SetComputeRootConstantBufferView(3, parameters.GetGPUVirtualAddress(backBufferIndex));

    constexpr UINT TileSize = TileLightCuller::GetTileSize();
    constexpr UINT MaxLightsPerTile = TileLightCuller::GetMaxLightsPerTile();
	UINT renderWidth = Scene::GetRenderWidth();
	UINT renderHeight = Scene::GetRenderHeight();
	UINT outputWidth = Scene::GetOutputWidth();
	UINT outputHeight = Scene::GetOutputHeight();
    UINT tileCountX = (renderWidth  + TileSize - 1) / TileSize;
    UINT tileCountY = (renderHeight + TileSize - 1) / TileSize;

    // mode 0
    {
        DX12::ResourceBarriers bs;
        bs += DX12::ResourceBarriers::Transition(depthTarget, D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE);
        bs += DX12::ResourceBarriers::Transition(fogVolumeTarget, D3D12_RESOURCE_STATE_UNORDERED_ACCESS);
        bs += DX12::ResourceBarriers::Transition(tileLightCountBuffer, D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE);
        bs += DX12::ResourceBarriers::Transition(tilePointLightIndexBuffer, D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE);
        bs += DX12::ResourceBarriers::Transition(tileSpotLightIndexBuffer, D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE);
        if (!bs.empty()) cl->ResourceBarrier(static_cast<UINT>(bs.size()), bs);

        UINT constants[ConstantCount] = {};
        constants[C_Mode] = 0u;
        constants[C_InputA] = depthTarget.SRVResourceDescriptorHeapIndex();
        constants[C_InputB] = 0;
        constants[C_Output] = fogVolumeTarget.UAVResourceDescriptorHeapIndex();
        constants[C_PointLightBufferIndex] = Scene::GetPointLightBuffer().ResourceDescriptorHeapIndex(backBufferIndex);
        constants[C_PointLightCount] = static_cast<UINT>(Scene::GetPointLights().size());
        constants[C_SpotLightBufferIndex] = Scene::GetSpotLightBuffer().ResourceDescriptorHeapIndex(backBufferIndex);
        constants[C_SpotLightCount] = static_cast<UINT>(Scene::GetSpotLights().size());
        constants[C_TileLightCountBufferIndex] = tileLightCountBuffer.SRVResourceDescriptorHeapIndex();
        constants[C_TilePointLightIndexBufferIndex] = tilePointLightIndexBuffer.SRVResourceDescriptorHeapIndex();
        constants[C_TileSpotLightIndexBufferIndex] = tileSpotLightIndexBuffer.SRVResourceDescriptorHeapIndex();
        constants[C_TileCountX] = tileCountX;
        constants[C_TileCountY] = tileCountY;
        constants[C_TileSize] = TileSize;
        constants[C_MaxLightsPerTile] = MaxLightsPerTile;
        constants[C_TextureBufferIndex] = TextureManager::GetTextureBuffer().ResourceDescriptorHeapIndex();
        constants[C_Noise3DTextureBufferIndex] = noise3DTextureBufferIndex;

        assert(_countof(constants) == ConstantCount);
        cl->SetComputeRoot32BitConstants(2, ConstantCount, constants, 0);

        const UINT dispatchX = (static_cast<UINT>(fogVolumeTarget.GetWidth()) + GroupSize - 1) / GroupSize;
        const UINT dispatchY = (fogVolumeTarget.GetHeight() + GroupSize - 1) / GroupSize;
        cl->Dispatch(dispatchX, dispatchY, 1);
    }

    {
        auto uav = CD3DX12_RESOURCE_BARRIER::UAV(fogVolumeTarget);
        cl->ResourceBarrier(1, &uav);
    }

    // mode 1
    {
        DX12::ResourceBarriers bs;
        bs += DX12::ResourceBarriers::Transition(fogVolumeTarget, D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE);
        bs += DX12::ResourceBarriers::Transition(renderTarget, D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE);
		bs += DX12::ResourceBarriers::Transition(fogTarget, D3D12_RESOURCE_STATE_UNORDERED_ACCESS);
        if (!bs.empty()) cl->ResourceBarrier(static_cast<UINT>(bs.size()), bs);

        UINT constants[ConstantCount] = {};
        constants[C_Mode] = 1u;
        constants[C_InputA] = fogVolumeTarget.SRVResourceDescriptorHeapIndex();
        constants[C_InputB] = renderTarget.SRVResourceDescriptorHeapIndex();
        constants[C_Output] = fogTarget.UAVResourceDescriptorHeapIndex();
        constants[C_PointLightBufferIndex] = Scene::GetPointLightBuffer().ResourceDescriptorHeapIndex(backBufferIndex);
        constants[C_PointLightCount] = static_cast<UINT>(Scene::GetPointLights().size());
        constants[C_SpotLightBufferIndex] = Scene::GetSpotLightBuffer().ResourceDescriptorHeapIndex(backBufferIndex);
        constants[C_SpotLightCount] = static_cast<UINT>(Scene::GetSpotLights().size());
        constants[C_TileLightCountBufferIndex] = tileLightCountBuffer.SRVResourceDescriptorHeapIndex();
        constants[C_TilePointLightIndexBufferIndex] = tilePointLightIndexBuffer.SRVResourceDescriptorHeapIndex();
        constants[C_TileSpotLightIndexBufferIndex] = tileSpotLightIndexBuffer.SRVResourceDescriptorHeapIndex();
        constants[C_TileCountX] = tileCountX;
        constants[C_TileCountY] = tileCountY;
        constants[C_TileSize] = TileSize;
        constants[C_MaxLightsPerTile] = MaxLightsPerTile;
        constants[C_TextureBufferIndex] = TextureManager::GetTextureBuffer().ResourceDescriptorHeapIndex();
        constants[C_Noise3DTextureBufferIndex] = noise3DTextureBufferIndex;

        assert(_countof(constants) == ConstantCount);
        cl->SetComputeRoot32BitConstants(2, ConstantCount, constants, 0);

        const UINT dispatchX = (outputWidth  + GroupSize - 1) / GroupSize;
        const UINT dispatchY = (outputHeight + GroupSize - 1) / GroupSize;
        cl->Dispatch(dispatchX, dispatchY, 1);
    }

    {
        auto uav = CD3DX12_RESOURCE_BARRIER::UAV(fogTarget);
        cl->ResourceBarrier(1, &uav);
    }
    
    return fogTarget;
}

VolumetricFogger::ParameterData VolumetricFogger::GetParameterData()
{
    ParameterData data{};
    data.density = parameters->density;
    data.anisoG = parameters->anisoG;
    data.maxDistance = parameters->maxDistance;
    data.scatteringScale = parameters->scatteringScale;
    data.steps = parameters->steps;
    data.densityScatter = parameters->densityScatter;
    data.densityAbsorb = parameters->densityAbsorb;
    data.noiseWorldScale = parameters->noiseWorldScale;
    data.noiseStrength = parameters->noiseStrength;
    data.noiseTimeScale = parameters->noiseTimeScale;
    data.windDirection = parameters->windDirection;
    data.windStrength = parameters->windStrength;
    return data;
}

void VolumetricFogger::ApplyParameterData(const ParameterData& data)
{
    parameters->density = data.density;
    parameters->anisoG = data.anisoG;
    parameters->maxDistance = data.maxDistance;
    parameters->scatteringScale = data.scatteringScale;
    parameters->steps = data.steps;
    parameters->densityScatter = data.densityScatter;
    parameters->densityAbsorb = data.densityAbsorb;
    parameters->noiseWorldScale = data.noiseWorldScale;
    parameters->noiseStrength = data.noiseStrength;
    parameters->noiseTimeScale = data.noiseTimeScale;
    parameters->windDirection = data.windDirection;
    parameters->windStrength = data.windStrength;
    NormalizeWindDirection(parameters->windDirection);
}
