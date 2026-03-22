#include "core/MeshletRenderer.h"
#include "core/directx/DX12Renderer.h"
#include "core/Scene.h"
#include "core/TextureManager.h"
#include "core/gltf/GltfLoader.h"
#include "core/AssetPaths.h"

#include <d3dx12.h>
#include <algorithm>
#include <cassert>
#include <cmath>

namespace
{
    constexpr UINT LightCullingConstantCount = 13;

    enum : UINT
    {
        C_TextureBufferIndex = 0,
        C_MeshletGroupCount,
        C_MeshletGroupBufferIndex,
        C_MeshletBufferIndex,
        C_MeshletVertexBufferIndex,
        C_MeshletTriangleBufferIndex,
        C_MeshVertexBufferIndex,
        C_HiZTextureIndex,
        C_HiZMipLevels,
        C_HiZWidth,
        C_HiZHeight,
        C_InteriorBufferIndex,
    };
}

using namespace DirectX;

namespace
{
    UINT CalculateMipCount(UINT width, UINT height)
    {
        return static_cast<UINT>(std::floor(std::log2(std::max(width, height)))) + 1;
    }
}

void MeshletRenderer::Initialize()
{
	auto& device = DX12::Renderer::GetDevice();

    DX12::Shader as;
    as.Compile(L"AS_Default.hlsl", L"main", L"as_6_8");
    DX12::Shader ms;
    ms.Compile(L"MS_Default.hlsl", L"main", L"ms_6_8");
    DX12::Shader ps;
    ps.Compile(L"PS_Default.hlsl", L"main", L"ps_6_8");

    DX12::RootParameters rp;
    rp.CreateAsRootCBV(0);
    rp.CreateAsRootCBV(1);
    rp.CreateAsConstants(2, ConstantCount);

    rootSignature.Serialize(rp);
    rootSignature.Create(device);

    DXGI_FORMAT rtvFormats[] = 
    {
        Scene::GetAlbedoTarget().GetFormat(),
        Scene::GetNormalTarget().GetFormat(),
        Scene::GetEmissiveTarget().GetFormat(),
        Scene::GetMotionVectorTarget().GetFormat(),
        Scene::GetDepthTarget().GetFormat()
    };
    pipelineState.Create(device, as, ms, ps, rootSignature, rtvFormats, _countof(rtvFormats));

    meshletBuffer.Create(180000);            // 177936 * 80 = 14,234,880 = 約14.2M
    meshletGroupBuffer.Create(8000);
    meshletVertexBuffer.Create(11500000);    // 11075087 * 4 = 44,300,348 = 約44.3M
    meshletTriangleBuffer.Create(5500000);   // 5169687 * 12 = 62,036,244 = 約62.0M
    meshVertexBuffer.Create(11500000);       // 11133668 * 48 = 532,216,064 = 約532.2M

    auto& descHeap = DX12::Renderer::GetDescriptorHeap();
    descHeap.Allocate(meshletGroupBuffer);
    descHeap.Allocate(meshletBuffer);
    descHeap.Allocate(meshletVertexBuffer);
    descHeap.Allocate(meshletTriangleBuffer);
    descHeap.Allocate(meshVertexBuffer);

    scene.Initialize(GltfLoader::Load(AP_Scene));
}

void MeshletRenderer::Registry(
    std::vector<Meshlet> meshletBuffer,
    std::vector<MeshletGroup> meshletGroupBuffer,
    std::vector<unsigned int> meshletVertexBuffer,
    std::vector<unsigned char> meshletTriangleBuffer,
    const std::vector<MeshletVertex>& vertices
)
{
    if (static_cast<size_t>(meshletCounts) + meshletBuffer.size() > MeshletRenderer::meshletBuffer.GetNumElements()
        || static_cast<size_t>(meshletGroupCounts) + meshletGroupBuffer.size() > MeshletRenderer::meshletGroupBuffer.GetNumElements()
        || static_cast<size_t>(meshletVertexOffsets) + meshletVertexBuffer.size() > MeshletRenderer::meshletVertexBuffer.GetNumElements()
        || static_cast<size_t>(meshletTriangleOffsets) + (meshletTriangleBuffer.size() / 3) > MeshletRenderer::meshletTriangleBuffer.GetNumElements()
        || static_cast<size_t>(meshVertexOffsets) + vertices.size() > MeshletRenderer::meshVertexBuffer.GetNumElements())
    {
        assert(false && "MeshletManager::Registry exceeded static shader resource capacity.");
        return;
    }

    for (auto& m : meshletBuffer)
    {
        m.meshlet.triangle_offset += meshletTriangleOffsets;
        m.meshlet.vertex_offset += meshletVertexOffsets;
    }

    for (auto& g : meshletGroupBuffer)
    {
        g.baseMeshlet += meshletCounts;
    }

    for (auto& index : meshletVertexBuffer)
    {
        index += meshVertexOffsets;
    }

    std::vector<MeshletTriangle> triangles;
    triangles.reserve(meshletTriangleBuffer.size() / 3);
    for (size_t i = 0; i + 2 < meshletTriangleBuffer.size(); i += 3)
    {
        MeshletTriangle tri{};
        tri.i0 = meshletTriangleBuffer[i + 0];
        tri.i1 = meshletTriangleBuffer[i + 1];
        tri.i2 = meshletTriangleBuffer[i + 2];
        triangles.emplace_back(tri);
    }

    MeshletRenderer::meshletGroupBuffer.Add(meshletGroupBuffer);
    MeshletRenderer::meshletBuffer.Add(meshletBuffer);
    MeshletRenderer::meshletVertexBuffer.Add(meshletVertexBuffer);
    MeshletRenderer::meshletTriangleBuffer.Add(triangles);
    MeshletRenderer::meshVertexBuffer.Add(vertices);

    meshletTriangleOffsets += static_cast<UINT>(triangles.size());
    meshletVertexOffsets += static_cast<UINT>(meshletVertexBuffer.size());
    meshletGroupCounts += static_cast<UINT>(meshletGroupBuffer.size());
    meshletCounts += static_cast<UINT>(meshletBuffer.size());
    meshVertexOffsets += static_cast<UINT>(vertices.size());
}

void MeshletRenderer::Render(UINT backBufferIndex, DX12::CommandList& commandList)
{
    auto& cl = commandList;

	auto& albedoTarget = Scene::GetAlbedoTarget();
	auto& normalTarget = Scene::GetNormalTarget();
	auto& emissiveTarget = Scene::GetEmissiveTarget();
	auto& motionVectorTarget = Scene::GetMotionVectorTarget();
	auto& depthTarget = Scene::GetDepthTarget();
    auto& depthStencil = Scene::GetDepthStencil();

    DX12::ResourceBarriers bs;
    bs += DX12::ResourceBarriers::Transition(albedoTarget,       D3D12_RESOURCE_STATE_RENDER_TARGET);
    bs += DX12::ResourceBarriers::Transition(normalTarget,       D3D12_RESOURCE_STATE_RENDER_TARGET);
    bs += DX12::ResourceBarriers::Transition(emissiveTarget,     D3D12_RESOURCE_STATE_RENDER_TARGET);
    bs += DX12::ResourceBarriers::Transition(motionVectorTarget, D3D12_RESOURCE_STATE_RENDER_TARGET);
    bs += DX12::ResourceBarriers::Transition(depthTarget,        D3D12_RESOURCE_STATE_RENDER_TARGET);
    bs += DX12::ResourceBarriers::Transition(depthStencil,       D3D12_RESOURCE_STATE_DEPTH_WRITE);
	if (!bs.empty()) cl->ResourceBarrier(static_cast<UINT>(bs.size()), bs);

    D3D12_CPU_DESCRIPTOR_HANDLE rtvs[] =
    {
        albedoTarget.GetRTVCPUHandle(),
        normalTarget.GetRTVCPUHandle(),
        emissiveTarget.GetRTVCPUHandle(),
        motionVectorTarget.GetRTVCPUHandle(),
		depthTarget.GetRTVCPUHandle()
    };
    cl->OMSetRenderTargets(_countof(rtvs), rtvs, FALSE, &depthStencil.GetDSVCPUHandle());

    UINT renderWidth = Scene::GetRenderWidth();
    UINT renderHeight = Scene::GetRenderHeight();
    D3D12_VIEWPORT viewport{ 0.0f, 0.0f, static_cast<FLOAT>(renderWidth), static_cast<FLOAT>(renderHeight), 0.0f, 1.0f };
    D3D12_RECT scissorRect{ 0, 0, static_cast<LONG>(renderWidth), static_cast<LONG>(renderHeight) };
    cl->RSSetViewports(1, &viewport);
    cl->RSSetScissorRects(1, &scissorRect);

    cl->SetDescriptorHeaps(1, &DX12::Renderer::GetDescriptorHeap());
    cl->SetGraphicsRootSignature(rootSignature);
    cl->SetPipelineState(pipelineState);

    UINT data[ConstantCount] = {};
    data[C_TextureBufferIndex] = TextureManager::GetTextureBuffer().ResourceDescriptorHeapIndex();
    data[C_MeshletGroupCount] = meshletGroupCounts;
    data[C_MeshletGroupBufferIndex] = meshletGroupBuffer.ResourceDescriptorHeapIndex();
    data[C_MeshletBufferIndex] = meshletBuffer.ResourceDescriptorHeapIndex();
    data[C_MeshletVertexBufferIndex] = meshletVertexBuffer.ResourceDescriptorHeapIndex();
    data[C_MeshletTriangleBufferIndex] = meshletTriangleBuffer.ResourceDescriptorHeapIndex();
    data[C_MeshVertexBufferIndex] = meshVertexBuffer.ResourceDescriptorHeapIndex();
    data[C_HiZTextureIndex] = Scene::GetHiZTexture().SRVResourceDescriptorHeapIndex();
    data[C_HiZMipLevels] = Scene::GetHiZTexture().GetMipLevels();
    data[C_HiZWidth] = static_cast<UINT>(Scene::GetHiZTexture().GetWidth());
    data[C_HiZHeight] = static_cast<UINT>(Scene::GetHiZTexture().GetHeight());
    data[C_InteriorBufferIndex] = Scene::GetInteriorBuffer().ResourceDescriptorHeapIndex();

    assert(_countof(data) == ConstantCount);

    cl->SetGraphicsRootConstantBufferView(0, Scene::GetCBData().GetGPUVirtualAddress(backBufferIndex));
    cl->SetGraphicsRootConstantBufferView(1, Scene::GetCamera().GetCBData().GetGPUVirtualAddress(backBufferIndex));
    cl->SetGraphicsRoot32BitConstants(2, ConstantCount, data, 0);
    cl->DispatchMesh(meshletGroupCounts, 1, 1);

}
