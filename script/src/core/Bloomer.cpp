#include "core/Bloomer.h"
#include "core/directx/DX12Renderer.h"
#include "third_party/imgui/imgui.h"
#include "core/Scene.h"
#include <algorithm>
#include <cmath>
#include <vector>

namespace
{
    UINT CalculateMipCount(UINT width, UINT height)
    {
        return static_cast<UINT>(std::floor(std::log2(std::max(width, height)))) + 1;
    }

    constexpr UINT ConstantCount = 11;

    enum : UINT
    {
        C_Mode = 0,
        C_InputA = 1,
        C_InputB = 2,
        C_Output = 3,
        C_DstW = 4,
        C_DstH = 5,
        C_SrcW = 6,
        C_SrcH = 7,
        C_SrcMip = 8,
        C_DstMip = 9,
    };
}

bool Bloomer::Initialize()
{
    auto& device = DX12::Renderer::GetDevice();
    auto& descHeap = DX12::Renderer::GetDescriptorHeap();
    const UINT renderWidth = Scene::GetOutputWidth();
    const UINT renderHeight = Scene::GetOutputHeight();

    FLOAT clearColor[] = { 0.0f, 0.0f, 0.0f, 1.0f };
    UINT mipLevels = CalculateMipCount(renderWidth, renderHeight);

	// 高mipのぼかしが大きくなりすぎるため、mip数を半分に制限する
    if (!bloomTarget.Create(L"BloomTarget", device, DXGI_FORMAT_R16G16B16A16_FLOAT,
                            renderWidth, renderHeight, clearColor, mipLevels / 2)) return false;

    if (!scratchTarget.Clone(bloomTarget)) return false;

    if (!descHeap.Allocate(bloomTarget)) return false;
    if (!descHeap.Allocate(scratchTarget)) return false;

    DX12::Shader cs;
    cs.Compile(L"CS_Bloom.hlsl", L"main", L"cs_6_8");

    DX12::RootParameters rp;
    rp.CreateAsRootCBV(0);                  // b0
    rp.CreateAsConstants(1, ConstantCount); // b1
    rp.CreateAsRootCBV(2);                  // b2

    DX12::StaticSamplers ss;
    ss.Add(
        D3D12_FILTER_MIN_MAG_MIP_LINEAR,
        D3D12_TEXTURE_ADDRESS_MODE_CLAMP,
        D3D12_TEXTURE_ADDRESS_MODE_CLAMP,
        D3D12_TEXTURE_ADDRESS_MODE_CLAMP,
        0,
        D3D12_SHADER_VISIBILITY_ALL,
        D3D12_COMPARISON_FUNC_NEVER
	);

    rootSignature.Serialize(rp, ss);
    rootSignature.Create(device);

    pipelineState.Create(device, cs, rootSignature);

    parameters.Create(device);
    descHeap.Allocate(parameters);

    return true;
}

DX12::RenderTarget& Bloomer::Bloom(UINT backBufferIndex, DX12::CommandList& commandList, DX12::RenderTarget& renderTarget)
{
    auto& cl = commandList;

#ifdef DEVELOPMENT
    if (ImGui::BeginTabItem("Bloom"))
    {
        ImGui::SeparatorText("Bloom");
        ImGui::SliderFloat("intensity", &parameters->intensity, 0.0f, 20.0f, "%.4f");
        ImGui::SliderFloat("threshold", &parameters->threshold, 0.0f, 20.0f, "%.3f");
        ImGui::SliderFloat("softThreshold", &parameters->softThreshold, 0.0f, 20.0f, "%.3f");
		ImGui::SliderFloat("offsetPx", &parameters->offsetPx, 0.0f, 20.0f, " % .3f");

        ImGui::EndTabItem();
    }
#endif

    parameters.Setup(backBufferIndex);

    cl->SetPipelineState(pipelineState);
    cl->SetDescriptorHeaps(1, &DX12::Renderer::GetDescriptorHeap());
    cl->SetComputeRootSignature(rootSignature);



    UINT mipLevels = bloomTarget.GetMipLevels();

    std::vector<UINT> mipW(bloomTarget.GetMipLevels());
    std::vector<UINT> mipH(bloomTarget.GetMipLevels());
    mipW[0] = static_cast<UINT>(bloomTarget.GetWidth());
    mipH[0] = bloomTarget.GetHeight();
    for (UINT i = 1; i < mipLevels; ++i)
    {
        mipW[i] = std::max(1u, mipW[i - 1] / 2);
        mipH[i] = std::max(1u, mipH[i - 1] / 2);
    }

    auto DispatchCS = [&](const UINT c[ConstantCount], ID3D12Resource* uavResource)
    {
        cl->SetComputeRootConstantBufferView(0, Scene::GetCBData().GetGPUVirtualAddress(backBufferIndex));
        cl->SetComputeRoot32BitConstants(1, ConstantCount, c, 0);
        cl->SetComputeRootConstantBufferView(2, parameters.GetGPUVirtualAddress(backBufferIndex));

        const UINT dispatchX = (c[C_DstW] + GroupSize - 1) / GroupSize;
        const UINT dispatchY = (c[C_DstH] + GroupSize - 1) / GroupSize;
        cl->Dispatch(dispatchX, dispatchY, 1);

        D3D12_RESOURCE_BARRIER uavBarrier = CD3DX12_RESOURCE_BARRIER::UAV(uavResource);
        cl->ResourceBarrier(1, &uavBarrier);
    };

    // 0) Extract -> bloomTarget mip0
    {
        DX12::ResourceBarriers bs;
        bs += DX12::ResourceBarriers::Transition(renderTarget, D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE);
		bs += DX12::ResourceBarriers::Transition(bloomTarget, D3D12_RESOURCE_STATE_UNORDERED_ACCESS, 0);
        if (!bs.empty()) cl->ResourceBarrier(static_cast<UINT>(bs.size()), bs);

        UINT c[ConstantCount] = {};
        c[C_InputA] = renderTarget.SRVResourceDescriptorHeapIndex();
        c[C_Output] = bloomTarget.UAVResourceDescriptorHeapIndex(0);
        c[C_DstW] = mipW[0];
        c[C_DstH] = mipH[0];
        c[C_SrcW] = mipW[0];
        c[C_SrcH] = mipH[0];
        c[C_Mode] = 0;
        c[C_SrcMip] = 0;
        c[C_DstMip] = 0;
        DispatchCS(c, bloomTarget);
    }

    // 1) Downsample pyramid: bloomTarget (mip-1) -> bloomTarget (mip)
    {
        for (UINT dstMip = 1; dstMip < mipLevels; ++dstMip)
        {
            UINT srcMip = dstMip - 1;

            DX12::ResourceBarriers bs;
            bs += DX12::ResourceBarriers::Transition(bloomTarget, D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE, srcMip);
            bs += DX12::ResourceBarriers::Transition(bloomTarget, D3D12_RESOURCE_STATE_UNORDERED_ACCESS, dstMip);
            if (!bs.empty()) cl->ResourceBarrier(static_cast<UINT>(bs.size()), bs);

            UINT c[ConstantCount] = {};
            c[C_InputA] = bloomTarget.SRVResourceDescriptorHeapIndex(srcMip);
            c[C_Output] = bloomTarget.UAVResourceDescriptorHeapIndex(dstMip);
            c[C_DstW] = mipW[dstMip];
            c[C_DstH] = mipH[dstMip];
            c[C_SrcW] = mipW[srcMip];
            c[C_SrcH] = mipH[srcMip];
            c[C_Mode] = 1;
            c[C_SrcMip] = srcMip;

            DispatchCS(c, bloomTarget);
        }
    }

    {
		UINT maxMip = mipLevels - 1;

        DX12::ResourceBarriers bs;
        bs += DX12::ResourceBarriers::Transition(bloomTarget, D3D12_RESOURCE_STATE_COPY_SOURCE, maxMip);
        bs += DX12::ResourceBarriers::Transition(scratchTarget, D3D12_RESOURCE_STATE_COPY_DEST, maxMip);
        if (!bs.empty()) cl->ResourceBarrier(static_cast<UINT>(bs.size()), bs);
														 
        D3D12_TEXTURE_COPY_LOCATION src{};
        src.pResource = bloomTarget;
        src.Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;
        src.SubresourceIndex = maxMip;

        D3D12_TEXTURE_COPY_LOCATION dst{};
        dst.pResource = scratchTarget;
        dst.Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;
        dst.SubresourceIndex = maxMip;

        cl->CopyTextureRegion(&dst, 0, 0, 0, &src, nullptr);
    }

    // 2) Upsample-add
    {
        for (UINT srcMip = mipLevels - 1; srcMip > 0; --srcMip)
        {
            UINT dstMip = (srcMip - 1u);

            DX12::ResourceBarriers bs;
            bs += DX12::ResourceBarriers::Transition(scratchTarget, D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE, srcMip);
            bs += DX12::ResourceBarriers::Transition(bloomTarget, D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE, srcMip);
            bs += DX12::ResourceBarriers::Transition(scratchTarget, D3D12_RESOURCE_STATE_UNORDERED_ACCESS, dstMip);
            if (!bs.empty()) cl->ResourceBarrier(static_cast<UINT>(bs.size()), bs);

            UINT c[ConstantCount] = {};
            c[C_InputA] = scratchTarget.SRVResourceDescriptorHeapIndex(srcMip);                                  // low（最初 bloom、以降 readScratch）
            c[C_InputB] = bloomTarget.SRVResourceDescriptorHeapIndex(srcMip);
            c[C_Output] = scratchTarget.UAVResourceDescriptorHeapIndex(dstMip);

            c[C_DstW] = mipW[dstMip];
            c[C_DstH] = mipH[dstMip];

            c[C_SrcW] = mipW[srcMip];
            c[C_SrcH] = mipH[srcMip];

            c[C_Mode] = 2;
            c[C_SrcMip] = srcMip;
            c[C_DstMip] = dstMip;

            DispatchCS(c, scratchTarget);
        }
    }


    // 3) Composite: lighting + bloom*bloomIntensity -> bloomTarget mip0
    {
        DX12::ResourceBarriers bs;
        bs += DX12::ResourceBarriers::Transition(renderTarget, D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE);
        bs += DX12::ResourceBarriers::Transition(scratchTarget, D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE, 0);
        bs += DX12::ResourceBarriers::Transition(bloomTarget, D3D12_RESOURCE_STATE_UNORDERED_ACCESS, 0);
        if (!bs.empty()) cl->ResourceBarrier(static_cast<UINT>(bs.size()), bs);

        UINT c[ConstantCount] = {};
        c[C_InputA] = renderTarget.SRVResourceDescriptorHeapIndex();
        c[C_InputB] = scratchTarget.SRVResourceDescriptorHeapIndex();
        c[C_Output] = bloomTarget.UAVResourceDescriptorHeapIndex();

        c[C_DstW] = mipW[0];
        c[C_DstH] = mipH[0];
        c[C_SrcW] = mipW[0];
        c[C_SrcH] = mipH[0];

        c[C_Mode] = 3;
        c[C_SrcMip] = 0;
        c[C_DstMip] = 0;

        DispatchCS(c, bloomTarget);
    }

    return bloomTarget;
}

Bloomer::ParameterData Bloomer::GetParameterData()
{
    ParameterData data{};
    data.intensity = parameters->intensity;
    data.threshold = parameters->threshold;
    data.softThreshold = parameters->softThreshold;
    return data;
}

void Bloomer::ApplyParameterData(const ParameterData& data)
{
    parameters->intensity = data.intensity;
    parameters->threshold = data.threshold;
	parameters->softThreshold = data.softThreshold;
}
