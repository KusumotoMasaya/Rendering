#include "core/HiZBuilder.h"
#include "core/directx/DX12Renderer.h"
#include "core/Scene.h"
#include <core/Window.h>
#include <unordered_map>

namespace
{
    enum : UINT
    {
        C_InputIndex = 0,
        C_OutputIndex,
        C_Slice,
        C_SourceWidth,
        C_SourceHeight,
        C_DestinationWidth,
        C_DestinationHeight,
        C_UseDepth,
        C_SourceWidthOdd,
        C_SourceHeightOdd,
    };
}

void HiZBuilder::Initialize()
{
    auto& device = DX12::Renderer::GetDevice();

    DX12::Shader cs;
    cs.Compile(L"CS_BuildHiZ.hlsl", L"main", L"cs_6_8");

    DX12::RootParameters rp;
    rp.CreateAsRootCBV(0);
    rp.CreateAsConstants(1, ConstantCount);

    rootSignature.Serialize(rp);
    rootSignature.Create(device);

    pipelineState.Create(device, cs, rootSignature);
}

void HiZBuilder::Build(UINT backBufferIndex, DX12::DepthStencil& depthStencil, DX12::RenderTarget& hiZTexture, DX12::CommandList& commandList)
{
	Debug::Assert(depthStencil.GetDepthOrArraySize() == hiZTexture.GetDepthOrArraySize(),
                  "DepthStencil と HiZTexture の配列サイズが一致しません。");

    auto& cl = commandList;

    cl->SetDescriptorHeaps(1, &DX12::Renderer::GetDescriptorHeap());
    cl->SetPipelineState(pipelineState);
    cl->SetComputeRootSignature(rootSignature);

    {
        DX12::ResourceBarriers bs;
        bs += DX12::ResourceBarriers::Transition(depthStencil, D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE);
        bs += DX12::ResourceBarriers::Transition(hiZTexture, D3D12_RESOURCE_STATE_UNORDERED_ACCESS);
        if (!bs.empty()) cl->ResourceBarrier(static_cast<UINT>(bs.size()), bs);
    }

    for (UINT slice = 0; slice < depthStencil.GetDepthOrArraySize(); ++slice)
    {
        // mip0 は DepthStencil からそのままコピー（reversed-Z 値を保持）
        {
            UINT constants[ConstantCount] = {};
            constants[C_InputIndex] = depthStencil.SRVResourceDescriptorHeapIndex();
            constants[C_OutputIndex] = hiZTexture.UAVResourceDescriptorHeapIndex(0);
            constants[C_Slice] = slice;
            constants[C_SourceWidth] = static_cast<UINT>(depthStencil.GetWidth());
            constants[C_SourceHeight] = static_cast<UINT>(depthStencil.GetHeight());
            constants[C_DestinationWidth] = static_cast<UINT>(hiZTexture.GetWidth());
            constants[C_DestinationHeight] = static_cast<UINT>(hiZTexture.GetHeight());
            constants[C_UseDepth] = 1;
            constants[C_SourceWidthOdd] = 0;
            constants[C_SourceHeightOdd] = 0;
            cl->SetComputeRootConstantBufferView(0, Scene::GetCBData().GetGPUVirtualAddress(backBufferIndex));
            cl->SetComputeRoot32BitConstants(1, _countof(constants), constants, 0);

            const UINT dispatchX = (static_cast<UINT>(hiZTexture.GetWidth()) + GroupSize - 1) / GroupSize;
            const UINT dispatchY = (static_cast<UINT>(hiZTexture.GetHeight()) + GroupSize - 1) / GroupSize;
            cl->Dispatch(dispatchX, dispatchY, 1);
        }

        // UAV書き込みの順序保証 + mip0 を SRV として読める状態へ遷移
        {
            D3D12_RESOURCE_BARRIER uavBarrier = CD3DX12_RESOURCE_BARRIER::UAV(hiZTexture);
            cl->ResourceBarrier(1, &uavBarrier);

            DX12::ResourceBarriers bs;
            bs += DX12::ResourceBarriers::Transition(hiZTexture, D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE, 0);
            if (!bs.empty()) cl->ResourceBarrier(static_cast<UINT>(bs.size()), bs);
        }

        for (UINT mip = 1; mip < hiZTexture.GetMipLevels(); ++mip)
        {
            const UINT srcWidth = std::max(static_cast<UINT>(hiZTexture.GetWidth()) >> (mip - 1), 1u);
            const UINT srcHeight = std::max(static_cast<UINT>(hiZTexture.GetHeight()) >> (mip - 1), 1u);
            const UINT dstWidth = std::max(static_cast<UINT>(hiZTexture.GetWidth()) >> mip, 1u);
            const UINT dstHeight = std::max(static_cast<UINT>(hiZTexture.GetHeight()) >> mip, 1u);

            {
                DX12::ResourceBarriers bs;
                bs += DX12::ResourceBarriers::Transition(hiZTexture, D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE, mip - 1);
                bs += DX12::ResourceBarriers::Transition(hiZTexture, D3D12_RESOURCE_STATE_UNORDERED_ACCESS, mip);
                if (!bs.empty()) cl->ResourceBarrier(static_cast<UINT>(bs.size()), bs);
            }

            UINT mipConstants[ConstantCount] = {};
            // RenderTarget の SRV は mip ごとに 1 レベルずつ作られているため、
            // 1 つ前の mip を入力として選び、shader 側は常に mip0 を読む。
            mipConstants[C_InputIndex] = hiZTexture.SRVResourceDescriptorHeapIndex(mip - 1);
            mipConstants[C_OutputIndex] = hiZTexture.UAVResourceDescriptorHeapIndex(mip);
            mipConstants[C_Slice] = slice;
            mipConstants[C_SourceWidth] = srcWidth;
            mipConstants[C_SourceHeight] = srcHeight;
            mipConstants[C_DestinationWidth] = dstWidth;
            mipConstants[C_DestinationHeight] = dstHeight;
            mipConstants[C_UseDepth] = 0;
            mipConstants[C_SourceWidthOdd] = srcWidth % 2;
            mipConstants[C_SourceHeightOdd] = srcHeight % 2;
            cl->SetComputeRootConstantBufferView(0, Scene::GetCBData().GetGPUVirtualAddress(backBufferIndex));
            cl->SetComputeRoot32BitConstants(1, _countof(mipConstants), mipConstants, 0);

            const UINT dispatchX = (dstWidth + GroupSize - 1) / GroupSize;
            const UINT dispatchY = (dstHeight + GroupSize - 1) / GroupSize;
            cl->Dispatch(dispatchX, dispatchY, 1);

            // UAV書き込みの順序保証
            {
                auto b = CD3DX12_RESOURCE_BARRIER::UAV(hiZTexture);
                cl->ResourceBarrier(1, &b);
            }
        }
    }

    {
        DX12::ResourceBarriers bs;
        bs += DX12::ResourceBarriers::Transition(hiZTexture, D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE);
        if (!bs.empty()) cl->ResourceBarrier(static_cast<UINT>(bs.size()), bs);
    }
}
