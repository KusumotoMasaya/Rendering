#include "core/GlobalIlluminator.h"
#include "core/Scene.h"
#include "core/directx/DX12Renderer.h"
#include "core/TextureManager.h"
#include "core/AssetPaths.h"
#include "third_party/imgui/imgui.h"

namespace
{
    enum : UINT
    {
        C_Mode = 0,
        C_InputA,
        C_InputB,
        C_InputC,
        C_Output,
        C_InputD,
        C_HiZW,
        C_HiZH,
        C_HiZMips,
        C_TextureBufferIndex,
        C_BlueNoiseIndex,
        C_ResetHistory,
    };
    static_assert(GlobalIlluminator::ConstantCount == 12);

    static UINT CeilDiv(UINT a, UINT b) { return (a + b - 1u) / b; }

}

bool GlobalIlluminator::Initialize()
{
    auto& device = DX12::Renderer::GetDevice();
    FLOAT clearColor[] = { 0.0f, 0.0f, 0.0f, 1.0f };

    const UINT fullW = Scene::GetRenderWidth();
    const UINT fullH = Scene::GetRenderHeight();
    const UINT halfW = CeilDiv(fullW, 2);
    const UINT halfH = CeilDiv(fullH, 2);
    const UINT quarterW = CeilDiv(fullW, 4);
    const UINT quarterH = CeilDiv(fullH, 4);
    const UINT eighthW = CeilDiv(fullW, 8);
    const UINT eighthH = CeilDiv(fullH, 8);
    const UINT sixteenthW = CeilDiv(fullW, 16);
    const UINT sixteenthH = CeilDiv(fullH, 16);

    if (!illuminateTarget.Create(L"IlluminateTarget", device, DXGI_FORMAT_R16G16B16A16_FLOAT, fullW, fullH, clearColor)) return false;
    if (!DX12::Renderer::GetDescriptorHeap(D3D12_DESCRIPTOR_HEAP_TYPE_RTV).Allocate(illuminateTarget)) return false;
    if (!DX12::Renderer::GetDescriptorHeap().Allocate(illuminateTarget)) return false;


    if (!rawIlluminateTarget.Create(L"RawIlluminateTarget", device, DXGI_FORMAT_R16G16B16A16_FLOAT, quarterW, quarterH, clearColor)) return false;
    if (!DX12::Renderer::GetDescriptorHeap().Allocate(rawIlluminateTarget)) return false;

    if (!giEighth.Create(L"GIEighth", device, DXGI_FORMAT_R16G16B16A16_FLOAT, eighthW, eighthH, clearColor)) return false;
    if (!DX12::Renderer::GetDescriptorHeap().Allocate(giEighth)) return false;

    if (!giSixteenth.Create(L"GISixteenth", device, DXGI_FORMAT_R16G16B16A16_FLOAT, sixteenthW, sixteenthH, clearColor)) return false;
    if (!DX12::Renderer::GetDescriptorHeap().Allocate(giSixteenth)) return false;

    if (!giSixteenthBlur.Create(L"GISixteenthBlur", device, DXGI_FORMAT_R16G16B16A16_FLOAT, sixteenthW, sixteenthH, clearColor)) return false;
    if (!DX12::Renderer::GetDescriptorHeap().Allocate(giSixteenthBlur)) return false;

    if (!giEighthBlur.Create(L"GIEighthBlur", device, DXGI_FORMAT_R16G16B16A16_FLOAT, eighthW, eighthH, clearColor)) return false;
    if (!DX12::Renderer::GetDescriptorHeap().Allocate(giEighthBlur)) return false;

    if (!giQuarterBlur.Create(L"GIQuaterBlur", device, DXGI_FORMAT_R16G16B16A16_FLOAT, quarterW, quarterH, clearColor)) return false;
    if (!DX12::Renderer::GetDescriptorHeap().Allocate(giQuarterBlur)) return false;

    if (!giHalfBlur.Create(L"GIHalfBlur", device, DXGI_FORMAT_R16G16B16A16_FLOAT, halfW, halfH, clearColor)) return false;
    if (!DX12::Renderer::GetDescriptorHeap().Allocate(giHalfBlur)) return false;

    if (!denoisedTarget.Create(L"DenoisedTarget", device, DXGI_FORMAT_R16G16B16A16_FLOAT, fullW, fullH, clearColor)) return false;
    if (!DX12::Renderer::GetDescriptorHeap().Allocate(denoisedTarget)) return false;

    if (!giHistoryA.Create(L"GIHistoryA", device, DXGI_FORMAT_R16G16B16A16_FLOAT, fullW, fullH, clearColor)) return false;
    if (!DX12::Renderer::GetDescriptorHeap().Allocate(giHistoryA)) return false;

    if (!giHistoryB.Create(L"GIHistoryB", device, DXGI_FORMAT_R16G16B16A16_FLOAT, fullW, fullH, clearColor)) return false;
    if (!DX12::Renderer::GetDescriptorHeap().Allocate(giHistoryB)) return false;

    parameters.Create(device);
    DX12::Renderer::GetDescriptorHeap().Allocate(parameters);

    DX12::Shader cs;
    cs.Compile(L"CS_GlobalIllumination.hlsl", L"main", L"cs_6_8", nullptr);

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

    ss.Add(
        D3D12_FILTER_MIN_MAG_MIP_POINT,
        D3D12_TEXTURE_ADDRESS_MODE_CLAMP,
        D3D12_TEXTURE_ADDRESS_MODE_CLAMP,
        D3D12_TEXTURE_ADDRESS_MODE_CLAMP,
        1
    );

    rootSignature.Serialize(rp, ss);
    rootSignature.Create(device);

    pipelineState.Create(device, cs, rootSignature);

    blueNoiseTextureBufferIndex = TextureManager::Load(AP_BlueNoise);

    return true;
}

DX12::RenderTarget& GlobalIlluminator::Illuminate(UINT backBufferIndex, DX12::CommandList& commandList, DX12::RenderTarget& renderTarget)
{
    auto& cl = commandList;

    auto& hizTexture = Scene::GetHiZTexture();

#ifdef DEVELOPMENT
    if (ImGui::BeginTabItem("GlobalIllumination"))
    {
        ImGui::SeparatorText("Trace");
        ImGui::SliderFloat("stepSize", &parameters->stepSize, 0.05f, 1.0f, "%.3f");
        ImGui::SliderFloat("maxDistance", &parameters->maxDistance, 1.0f, 200.0f, "%.1f");
        ImGui::SliderFloat("thickness", &parameters->thickness, 0.01f, 1.0f, "%.3f");
        ImGui::SliderFloat("tMin", &parameters->tMin, 0.0f, 1.0f, "%.3f");
        ImGui::SliderFloat("giIntensity", &parameters->giIntensity, 0.0f, 10.0f, "%.3f");
        ImGui::SliderFloat("rayMissFallback", &parameters->rayMissFallback, 0.0f, 1.0f, "%.3f");

        {
            UINT minSteps = 1u, maxSteps = 512u;
            ImGui::SliderScalar("maxSteps", ImGuiDataType_U32, &parameters->maxSteps, &minSteps, &maxSteps);
        }

        ImGui::SliderFloat("normalOffset", &parameters->normalOffset, 0.0f, 1.0f, "%.4f");

        ImGui::SeparatorText("Temporal");
        ImGui::SliderFloat("temporalAlpha", &parameters->temporalAlpha, 0.0f, 1.0f, "%.3f");
        ImGui::SliderFloat("temporalDepthThreshold", &parameters->temporalDepthThreshold, 0.0f, 1.0f, "%.3f");
        ImGui::EndTabItem();
    }
#endif
    parameters.Setup(backBufferIndex);

    cl->SetPipelineState(pipelineState);
    cl->SetDescriptorHeaps(1, &DX12::Renderer::GetDescriptorHeap());
    cl->SetComputeRootSignature(rootSignature);

    const UINT currentFrame = Scene::GetFrameIndex();

    cl->SetComputeRootConstantBufferView(0, Scene::GetCBData().GetGPUVirtualAddress(backBufferIndex));
    cl->SetComputeRootConstantBufferView(1, Scene::GetCamera().GetCBData().GetGPUVirtualAddress(backBufferIndex));
    cl->SetComputeRootConstantBufferView(3, parameters.GetGPUVirtualAddress(backBufferIndex));

    auto Dispatch = [&](UINT(&c)[ConstantCount], ID3D12Resource* uavResource, UINT dispatchW, UINT dispatchH)
    {
        cl->SetComputeRoot32BitConstants(2, ConstantCount, c, 0);
        cl->Dispatch((dispatchW + GroupSize - 1) / GroupSize, (dispatchH + GroupSize - 1) / GroupSize, 1);
        if (uavResource)
        {
            D3D12_RESOURCE_BARRIER uavBarrier = CD3DX12_RESOURCE_BARRIER::UAV(uavResource);
            cl->ResourceBarrier(1, &uavBarrier);
        }
    };

    UINT fullW = Scene::GetRenderWidth();
    UINT fullH = Scene::GetRenderHeight();
    UINT halfW = CeilDiv(fullW, 2);
    UINT halfH = CeilDiv(fullH, 2);
    UINT quarterW = CeilDiv(fullW, 4);
    UINT quarterH = CeilDiv(fullH, 4);
    UINT eighthW = CeilDiv(fullW, 8);
    UINT eighthH = CeilDiv(fullH, 8);
    UINT sixteenthW = CeilDiv(fullW, 16);
    UINT sixteenthH = CeilDiv(fullH, 16);

    auto& normalTarget = Scene::GetNormalTarget();
    auto& depthTarget = Scene::GetDepthTarget();

    // mode 0
    {
        DX12::ResourceBarriers bs;
		bs += DX12::ResourceBarriers::Transition(normalTarget, D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE);
		bs += DX12::ResourceBarriers::Transition(depthTarget, D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE);
		bs += DX12::ResourceBarriers::Transition(renderTarget, D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE);
		bs += DX12::ResourceBarriers::Transition(rawIlluminateTarget, D3D12_RESOURCE_STATE_UNORDERED_ACCESS);
		if (!bs.empty()) cl->ResourceBarrier(static_cast<UINT>(bs.size()), bs);

        UINT constants[ConstantCount] = {};
        constants[C_InputA] = normalTarget.SRVResourceDescriptorHeapIndex();
        constants[C_InputB] = depthTarget.SRVResourceDescriptorHeapIndex();
        constants[C_InputC] = renderTarget.SRVResourceDescriptorHeapIndex();
        constants[C_Output] = rawIlluminateTarget.UAVResourceDescriptorHeapIndex();
        constants[C_Mode] = 0;
        constants[C_TextureBufferIndex] = TextureManager::GetTextureBuffer().ResourceDescriptorHeapIndex();
        constants[C_BlueNoiseIndex] = blueNoiseTextureBufferIndex;

        Dispatch(constants, rawIlluminateTarget, quarterW, quarterH);
    }

    // mode 1
    {
		DX12::ResourceBarriers bs;
		bs += DX12::ResourceBarriers::Transition(rawIlluminateTarget, D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE);
		bs += DX12::ResourceBarriers::Transition(giEighth, D3D12_RESOURCE_STATE_UNORDERED_ACCESS);
		if (!bs.empty()) cl->ResourceBarrier(static_cast<UINT>(bs.size()), bs);

        UINT constants[ConstantCount] = {};
        constants[C_InputA] = rawIlluminateTarget.SRVResourceDescriptorHeapIndex();
        constants[C_Output] = giEighth.UAVResourceDescriptorHeapIndex();
        constants[C_Mode] = 1;
        Dispatch(constants, giEighth, eighthW, eighthH);
    }

    // mode 1
    {
		DX12::ResourceBarriers bs;
		bs += DX12::ResourceBarriers::Transition(giEighth, D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE);
		bs += DX12::ResourceBarriers::Transition(giSixteenth, D3D12_RESOURCE_STATE_UNORDERED_ACCESS);
		if (!bs.empty()) cl->ResourceBarrier(static_cast<UINT>(bs.size()), bs);

        UINT constants[ConstantCount] = {};
        constants[C_InputA] = giEighth.SRVResourceDescriptorHeapIndex();
        constants[C_Output] = giSixteenth.UAVResourceDescriptorHeapIndex();
        constants[C_Mode] = 2;
        Dispatch(constants, giSixteenth, sixteenthW, sixteenthH);
    }


    {
		DX12::ResourceBarriers bs;
		bs += DX12::ResourceBarriers::Transition(giSixteenth, D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE);
		bs += DX12::ResourceBarriers::Transition(depthTarget, D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE);
		bs += DX12::ResourceBarriers::Transition(normalTarget, D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE);
		bs += DX12::ResourceBarriers::Transition(giSixteenthBlur, D3D12_RESOURCE_STATE_UNORDERED_ACCESS);
		if (!bs.empty()) cl->ResourceBarrier(static_cast<UINT>(bs.size()), bs);

        UINT constants[ConstantCount] = {};
        constants[C_InputA] = giSixteenth.SRVResourceDescriptorHeapIndex();
        constants[C_InputB] = depthTarget.SRVResourceDescriptorHeapIndex();
        constants[C_InputC] = normalTarget.SRVResourceDescriptorHeapIndex();
        constants[C_Output] = giSixteenthBlur.UAVResourceDescriptorHeapIndex();
        constants[C_Mode] = 3;
        Dispatch(constants, giSixteenthBlur, sixteenthW, sixteenthH);
    }

    // Stage3: SixteenthBlur -> Eighth (upsample + bilateral)
    {
		DX12::ResourceBarriers bs;
		bs += DX12::ResourceBarriers::Transition(giSixteenthBlur, D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE);
		bs += DX12::ResourceBarriers::Transition(depthTarget, D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE);
		bs += DX12::ResourceBarriers::Transition(normalTarget, D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE);
		bs += DX12::ResourceBarriers::Transition(giEighthBlur, D3D12_RESOURCE_STATE_UNORDERED_ACCESS);
		if (!bs.empty()) cl->ResourceBarrier(static_cast<UINT>(bs.size()), bs);

        UINT constants[ConstantCount] = {};
        constants[C_InputA] = giSixteenthBlur.SRVResourceDescriptorHeapIndex();
        constants[C_InputB] = depthTarget.SRVResourceDescriptorHeapIndex();
        constants[C_InputC] = normalTarget.SRVResourceDescriptorHeapIndex();
        constants[C_Output] = giEighthBlur.UAVResourceDescriptorHeapIndex();
        constants[C_Mode] = 4;
        Dispatch(constants, giEighthBlur, eighthW, eighthH);
    }


    {
		DX12::ResourceBarriers bs;
		bs += DX12::ResourceBarriers::Transition(giEighthBlur, D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE);
		bs += DX12::ResourceBarriers::Transition(depthTarget, D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE);
		bs += DX12::ResourceBarriers::Transition(normalTarget, D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE);
		bs += DX12::ResourceBarriers::Transition(giQuarterBlur, D3D12_RESOURCE_STATE_UNORDERED_ACCESS);
		if (!bs.empty()) cl->ResourceBarrier(static_cast<UINT>(bs.size()), bs);
        
        UINT constants[ConstantCount] = {};
        constants[C_InputA] = giEighthBlur.SRVResourceDescriptorHeapIndex();
        constants[C_InputB] = depthTarget.SRVResourceDescriptorHeapIndex();
        constants[C_InputC] = normalTarget.SRVResourceDescriptorHeapIndex();
        constants[C_Output] = giQuarterBlur.UAVResourceDescriptorHeapIndex();
        constants[C_Mode] = 5;
        Dispatch(constants, giQuarterBlur, quarterW, quarterH);
    }


    {
		DX12::ResourceBarriers bs;
		bs += DX12::ResourceBarriers::Transition(giQuarterBlur, D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE);
		bs += DX12::ResourceBarriers::Transition(depthTarget, D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE);
		bs += DX12::ResourceBarriers::Transition(normalTarget, D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE);
		bs += DX12::ResourceBarriers::Transition(giHalfBlur, D3D12_RESOURCE_STATE_UNORDERED_ACCESS);
		if (!bs.empty()) cl->ResourceBarrier(static_cast<UINT>(bs.size()), bs);

        UINT constants[ConstantCount] = {};
        constants[C_InputA] = giQuarterBlur.SRVResourceDescriptorHeapIndex();
        constants[C_InputB] = depthTarget.SRVResourceDescriptorHeapIndex();
        constants[C_InputC] = normalTarget.SRVResourceDescriptorHeapIndex();
        constants[C_Output] = giHalfBlur.UAVResourceDescriptorHeapIndex();
        constants[C_Mode] = 6;
        Dispatch(constants, giHalfBlur, halfW, halfH);
    }


    {
		DX12::ResourceBarriers bs;
		bs += DX12::ResourceBarriers::Transition(giHalfBlur, D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE);
		bs += DX12::ResourceBarriers::Transition(depthTarget, D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE);
		bs += DX12::ResourceBarriers::Transition(normalTarget, D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE);
		bs += DX12::ResourceBarriers::Transition(denoisedTarget, D3D12_RESOURCE_STATE_UNORDERED_ACCESS);
		if (!bs.empty()) cl->ResourceBarrier(static_cast<UINT>(bs.size()), bs);

        UINT constants[ConstantCount] = {};
        constants[C_InputA] = giHalfBlur.SRVResourceDescriptorHeapIndex();
        constants[C_InputB] = depthTarget.SRVResourceDescriptorHeapIndex();
        constants[C_InputC] = normalTarget.SRVResourceDescriptorHeapIndex();
        constants[C_Output] = denoisedTarget.UAVResourceDescriptorHeapIndex();
        constants[C_Mode] = 7;
        Dispatch(constants, denoisedTarget, fullW, fullH);
    }

    // ============================================================
    // mode3: temporal accumulation
    // ============================================================
    auto& historyPrev = historyPing ? giHistoryB : giHistoryA;
    auto& historyNext = historyPing ? giHistoryA : giHistoryB;

    {
		DX12::ResourceBarriers bs;
		bs += DX12::ResourceBarriers::Transition(denoisedTarget, D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE);
		bs += DX12::ResourceBarriers::Transition(historyPrev, D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE);
		bs += DX12::ResourceBarriers::Transition(depthTarget, D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE);
		bs += DX12::ResourceBarriers::Transition(hizTexture, D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE);
		bs += DX12::ResourceBarriers::Transition(historyNext, D3D12_RESOURCE_STATE_UNORDERED_ACCESS);
		if (!bs.empty()) cl->ResourceBarrier(static_cast<UINT>(bs.size()), bs);

        UINT constants[ConstantCount] = {};
        constants[C_InputA] = denoisedTarget.SRVResourceDescriptorHeapIndex();
        constants[C_InputB] = historyPrev.SRVResourceDescriptorHeapIndex();
        constants[C_InputC] = depthTarget.SRVResourceDescriptorHeapIndex();
        constants[C_InputD] = hizTexture.SRVResourceDescriptorHeapIndex();
        constants[C_Output] = historyNext.UAVResourceDescriptorHeapIndex();
        constants[C_Mode] = 8;
        constants[C_HiZW] = static_cast<UINT>(hizTexture.GetWidth());
        constants[C_HiZH] = hizTexture.GetHeight();
        constants[C_HiZMips] = hizTexture.GetMipLevels();
        constants[C_ResetHistory] = (currentFrame <= 2 ? 1u : 0u);
        Dispatch(constants, historyNext, fullW, fullH);
    }


    {
		DX12::ResourceBarriers bs;
		bs += DX12::ResourceBarriers::Transition(historyNext, D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE);
		bs += DX12::ResourceBarriers::Transition(renderTarget, D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE);
		bs += DX12::ResourceBarriers::Transition(illuminateTarget, D3D12_RESOURCE_STATE_UNORDERED_ACCESS);
		if (!bs.empty()) cl->ResourceBarrier(static_cast<UINT>(bs.size()), bs);

        UINT constants[ConstantCount] = {};
        constants[C_InputA] = historyNext.SRVResourceDescriptorHeapIndex();
        constants[C_InputB] = renderTarget.SRVResourceDescriptorHeapIndex();
        constants[C_Output] = illuminateTarget.UAVResourceDescriptorHeapIndex();
        constants[C_Mode] = 9;
        Dispatch(constants, illuminateTarget, fullW, fullH);
    }

    historyPing = !historyPing;

    return illuminateTarget;
}

GlobalIlluminator::ParameterData GlobalIlluminator::GetParameterData()
{
    ParameterData data{};
    data.stepSize = parameters->stepSize;
    data.maxDistance = parameters->maxDistance;
    data.thickness = parameters->thickness;
    data.tMin = parameters->tMin;
    data.maxSteps = parameters->maxSteps;
    data.normalOffset = parameters->normalOffset;
    data.giIntensity = parameters->giIntensity;
    data.rayMissFallback = parameters->rayMissFallback;
    data.temporalAlpha = parameters->temporalAlpha;
    data.temporalDepthThreshold = parameters->temporalDepthThreshold;
    return data;
}

void GlobalIlluminator::ApplyParameterData(const ParameterData& data)
{
    parameters->stepSize = data.stepSize;
    parameters->maxDistance = data.maxDistance;
    parameters->thickness = data.thickness;
    parameters->tMin = data.tMin;
    parameters->maxSteps = data.maxSteps;
    parameters->normalOffset = data.normalOffset;
    parameters->giIntensity = data.giIntensity;
    parameters->rayMissFallback = data.rayMissFallback;
    parameters->temporalAlpha = data.temporalAlpha;
    parameters->temporalDepthThreshold = data.temporalDepthThreshold;
}
