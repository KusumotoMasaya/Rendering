#include "core/Reflector.h"
#include "core/Scene.h"
#include "core/DLSS.h"
#include "core/directx/DX12Renderer.h"
#include "core/MeshletRenderer.h"
#include "third_party/imgui/imgui.h"

namespace
{
    enum : UINT
    {
        C_SceneColorIndex = 0,
        C_AlbedoIndex,
        C_NormalIndex,
        C_EmissiveIndex,
        C_DepthIndex,
        C_OutputIndex,
    };
}

bool Reflector::Initialize()
{
    auto& device = DX12::Renderer::GetDevice();
	auto& rtvDescHeap = DX12::Renderer::GetDescriptorHeap(D3D12_DESCRIPTOR_HEAP_TYPE_RTV);
	auto& resDescHeap = DX12::Renderer::GetDescriptorHeap(D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);

    FLOAT clearColor[] = { 0.0f, 0.0f, 0.0f, 1.0f };
    if (!reflectTarget.Create(L"ReflectTarget", device, DXGI_FORMAT_R16G16B16A16_FLOAT, Scene::GetRenderWidth(), Scene::GetRenderHeight(), clearColor)) return false;
    if (!rtvDescHeap.Allocate(reflectTarget)) return false;
    if (!resDescHeap.Allocate(reflectTarget)) return false;

    DX12::Shader cs;
    cs.Compile(L"CS_Reflection.hlsl", L"main", L"cs_6_8");

    DX12::RootParameters rp;
    rp.CreateAsRootCBV(0);
    rp.CreateAsRootCBV(1);
    rp.CreateAsConstants(2, ConstantCount);
    rp.CreateAsRootCBV(3);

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

    return true;
}

DX12::RenderTarget& Reflector::Composite(UINT backBufferIndex, DX12::CommandList& commandList, DX12::RenderTarget& renderTarget)
{
    auto& cl = commandList;

#ifdef DEVELOPMENT
    if (ImGui::BeginTabItem("Reflection"))
    {
        ImGui::SeparatorText("Trace");
        ImGui::SliderFloat("thickness", &parameters->thickness, 0.0f, 1.0f, "%.4f");
        ImGui::SliderFloat("stride", &parameters->stride, 0.0f, 10.0f, "%.4f");
        ImGui::SliderFloat("traceMaxDist", &parameters->traceMaxDist, 0.0f, 5000.0f, "%.1f");
        ImGui::SliderFloat("strideGrowth", &parameters->strideGrowth, 0.0f, 1.0f, "%.4f");
        ImGui::SliderFloat("strideMax", &parameters->strideMax, 0.0f, 50.0f, "%.4f");

        {
            UINT minStepsU = 1, maxStepsU = 4096;
            ImGui::SliderScalar("maxSteps", ImGuiDataType_U32, &parameters->maxSteps, &minStepsU, &maxStepsU);

            UINT minBinU = 0, maxBinU = 32;
            ImGui::SliderScalar("binarySearchSteps", ImGuiDataType_U32, &parameters->binarySearchSteps, &minBinU, &maxBinU);
        }

        ImGui::SeparatorText("Fade");
        ImGui::SliderFloat("edgeFadePixels", &parameters->edgeFadePixels, 0.0f, 512.0f, "%.1f");
        ImGui::SliderFloat("distFadeStartNorm", &parameters->distFadeStartNorm, 0.0f, 1.0f, "%.3f");
        ImGui::SliderFloat("distFadeEndNorm", &parameters->distFadeEndNorm, 0.0f, 1.0f, "%.3f");

        ImGui::EndTabItem();
    }
 #endif
    parameters.Setup(backBufferIndex);

	auto& albedoTarget = Scene::GetAlbedoTarget();
	auto& normalTarget = Scene::GetNormalTarget();
	auto& emissiveTarget = Scene::GetEmissiveTarget();
	auto& depthTarget = Scene::GetDepthTarget();

    DX12::ResourceBarriers bs;
	bs += DX12::ResourceBarriers::Transition(renderTarget, D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE);
	bs += DX12::ResourceBarriers::Transition(albedoTarget, D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE);
	bs += DX12::ResourceBarriers::Transition(normalTarget, D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE);
	bs += DX12::ResourceBarriers::Transition(emissiveTarget, D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE);
	bs += DX12::ResourceBarriers::Transition(depthTarget, D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE);
	bs += DX12::ResourceBarriers::Transition(reflectTarget, D3D12_RESOURCE_STATE_UNORDERED_ACCESS);
    if (!bs.empty()) cl->ResourceBarrier(static_cast<UINT>(bs.size()), bs);
    
    UINT constants[ConstantCount] = {};
    constants[C_SceneColorIndex] = renderTarget.SRVResourceDescriptorHeapIndex();
    constants[C_AlbedoIndex] = albedoTarget.SRVResourceDescriptorHeapIndex();
    constants[C_NormalIndex] = normalTarget.SRVResourceDescriptorHeapIndex();
    constants[C_EmissiveIndex] = emissiveTarget.SRVResourceDescriptorHeapIndex();
    constants[C_DepthIndex] = depthTarget.SRVResourceDescriptorHeapIndex();
    constants[C_OutputIndex] = reflectTarget.UAVResourceDescriptorHeapIndex();

	assert(_countof(constants) == ConstantCount);

    cl->SetPipelineState(pipelineState);
    cl->SetDescriptorHeaps(1, &DX12::Renderer::GetDescriptorHeap());
    cl->SetComputeRootSignature(rootSignature);

    cl->SetComputeRootConstantBufferView(0, Scene::GetCBData().GetGPUVirtualAddress(backBufferIndex));
    cl->SetComputeRootConstantBufferView(1, Scene::GetCamera().GetCBData().GetGPUVirtualAddress(backBufferIndex));
    cl->SetComputeRoot32BitConstants(2, ConstantCount, &constants, 0);
    cl->SetComputeRootConstantBufferView(3, parameters.GetGPUVirtualAddress(backBufferIndex));

    const UINT dispatchX = (Scene::GetRenderWidth()  + GroupSize - 1) / GroupSize;
    const UINT dispatchY = (Scene::GetRenderHeight() + GroupSize - 1) / GroupSize;
    cl->Dispatch(dispatchX, dispatchY, 1);

    {
        auto uav = CD3DX12_RESOURCE_BARRIER::UAV(reflectTarget);
		cl->ResourceBarrier(1, &uav);
    }

    return reflectTarget;
}

Reflector::ParameterData Reflector::GetParameterData()
{
    ParameterData data{};
    data.thickness = parameters->thickness;
    data.stride = parameters->stride;
    data.traceMaxDist = parameters->traceMaxDist;
    data.strideGrowth = parameters->strideGrowth;
    data.strideMax = parameters->strideMax;
    data.edgeFadePixels = parameters->edgeFadePixels;
    data.distFadeStartNorm = parameters->distFadeStartNorm;
    data.distFadeEndNorm = parameters->distFadeEndNorm;
    data.maxSteps = parameters->maxSteps;
    data.binarySearchSteps = parameters->binarySearchSteps;
    return data;
}

void Reflector::ApplyParameterData(const ParameterData& data)
{
    parameters->thickness = data.thickness;
    parameters->stride = data.stride;
    parameters->traceMaxDist = data.traceMaxDist;
    parameters->strideGrowth = data.strideGrowth;
    parameters->strideMax = data.strideMax;
    parameters->edgeFadePixels = data.edgeFadePixels;
    parameters->distFadeStartNorm = data.distFadeStartNorm;
    parameters->distFadeEndNorm = data.distFadeEndNorm;
    parameters->maxSteps = data.maxSteps;
    parameters->binarySearchSteps = data.binarySearchSteps;
}
