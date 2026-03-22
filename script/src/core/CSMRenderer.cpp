#include "core/CSMRenderer.h"
#include "core/directx/DX12Renderer.h"
#include "core/Scene.h"
#include "core/HiZBuilder.h"
#include "core/TextureManager.h"
#include "core/MeshletRenderer.h"

namespace
{
    enum : UINT
    {
        C_MeshletGroupCount = 0,
        C_MeshletGroupBufferIndex,
        C_MeshletBufferIndex,
        C_MeshletVertexBufferIndex,
        C_MeshletTriangleBufferIndex,
        C_MeshVertexBufferIndex,
        C_HiZTextureIndex,
        C_HiZMipLevels,
        C_HiZWidth,
        C_HiZHeight,
    };

    void ExtractFrustumPlanes(XMFLOAT4 planes[6], const XMFLOAT4X4& m)
    {
        // Left
        XMStoreFloat4(&planes[0], XMPlaneNormalize(XMVectorSet(
            m._14 + m._11,
            m._24 + m._21,
            m._34 + m._31,
            m._44 + m._41)));

        // Right
        XMStoreFloat4(&planes[1], XMPlaneNormalize(XMVectorSet(
            m._14 - m._11,
            m._24 - m._21,
            m._34 - m._31,
            m._44 - m._41)));

        // Top
        XMStoreFloat4(&planes[2], XMPlaneNormalize(XMVectorSet(
            m._14 - m._12,
            m._24 - m._22,
            m._34 - m._32,
            m._44 - m._42)));

        // Bottom
        XMStoreFloat4(&planes[3], XMPlaneNormalize(XMVectorSet(
            m._14 + m._12,
            m._24 + m._22,
            m._34 + m._32,
            m._44 + m._42)));

        // Near
        XMStoreFloat4(&planes[4], XMPlaneNormalize(XMVectorSet(
            m._13,
            m._23,
            m._33,
            m._43)));

        // Far
        XMStoreFloat4(&planes[5], XMPlaneNormalize(XMVectorSet(
            m._14 - m._13,
            m._24 - m._23,
            m._34 - m._33,
            m._44 - m._43)));
    }
}

bool CSMRenderer::Initialize()
{
	auto& device = DX12::Renderer::GetDevice();

    DX12::Shader as;
    as.Compile(L"AS_CSM.hlsl", L"main", L"as_6_8");
    DX12::Shader ms;
    ms.Compile(L"MS_CSM.hlsl", L"main", L"ms_6_8");

    DX12::RootParameters rp;
    rp.CreateAsRootCBV(0);
    rp.CreateAsRootCBV(1);
    rp.CreateAsConstants(2, ConstantCount);

    rootSignature.Serialize(rp);
    rootSignature.Create(device);

    pipelineState.Create(device, as, ms, rootSignature);

	auto& descHeap = DX12::Renderer::GetDescriptorHeap();
	for (UINT i = 0; i < CascadeCount; ++i)
    {
        lcData[i].Create(device);
        descHeap.Allocate(lcData[i]);
    }

    return true;
}

void CSMRenderer::Render(UINT backBufferIndex, DirectionalLight& light, DX12::CommandList& commandList)
{
    auto& cl = commandList;

    DX12::ResourceBarriers bs;
    bs += DX12::ResourceBarriers::Transition(light.hiZTexture, D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE);
    if (!bs.empty()) cl->ResourceBarrier(static_cast<UINT>(bs.size()), bs);

    UINT constants[ConstantCount] = {};
    constants[C_MeshletGroupCount] = MeshletRenderer::GetMeshletGroupCount();
    constants[C_MeshletGroupBufferIndex] = MeshletRenderer::GetMeshletGroupBuffer().ResourceDescriptorHeapIndex();
    constants[C_MeshletBufferIndex] = MeshletRenderer::GetMeshletBuffer().ResourceDescriptorHeapIndex();
    constants[C_MeshletVertexBufferIndex] = MeshletRenderer::GetMeshletVertexBuffer().ResourceDescriptorHeapIndex();
    constants[C_MeshletTriangleBufferIndex] = MeshletRenderer::GetMeshletTriangleBuffer().ResourceDescriptorHeapIndex();
    constants[C_MeshVertexBufferIndex] = MeshletRenderer::GetMeshVertexBuffer().ResourceDescriptorHeapIndex();
    constants[C_HiZTextureIndex] = light.hiZTexture.SRVResourceDescriptorHeapIndex();
    constants[C_HiZMipLevels] = light.hiZTexture.GetMipLevels();
    constants[C_HiZWidth] = static_cast<UINT>(light.hiZTexture.GetWidth());
    constants[C_HiZHeight] = light.hiZTexture.GetHeight();
    
	assert(_countof(constants) == ConstantCount);

    D3D12_RESOURCE_DESC csmDesc = light.csm->GetDesc();
    D3D12_VIEWPORT viewport = { 0.0f, 0.0f, static_cast<FLOAT>(csmDesc.Width), static_cast<FLOAT>(csmDesc.Height), 0.0f, 1.0f };
    D3D12_RECT scissor = { 0, 0, static_cast<LONG>(csmDesc.Width), static_cast<LONG>(csmDesc.Height) };
    cl->RSSetViewports(1, &viewport);
    cl->RSSetScissorRects(1, &scissor);

    cl->SetDescriptorHeaps(1, &DX12::Renderer::GetDescriptorHeap());
    cl->SetGraphicsRootSignature(rootSignature);
    cl->SetPipelineState(pipelineState);
    cl->SetGraphicsRootConstantBufferView(0, Scene::GetCBData().GetGPUVirtualAddress(backBufferIndex));
    cl->SetGraphicsRoot32BitConstants(2, ConstantCount, constants, 0);

    for (UINT i = 0; i < CascadeCount; ++i)
    {
        lcData[i]->view = light.srData.cascades[i].lightView;
        lcData[i]->projection = light.srData.cascades[i].lightProjection;
        XMMATRIX viewMatrix = XMLoadFloat4x4(&lcData[i]->view);
        XMMATRIX projectionMatrix = XMLoadFloat4x4(&lcData[i]->projection);
        XMStoreFloat4x4(&lcData[i]->invView, XMMatrixInverse(nullptr, viewMatrix));
        XMStoreFloat4x4(&lcData[i]->invProjection, XMMatrixInverse(nullptr, projectionMatrix));
        XMStoreFloat4x4(&lcData[i]->viewProjection, viewMatrix * projectionMatrix);
		ExtractFrustumPlanes(lcData[i]->frustumPlanes, lcData[i]->viewProjection);
        lcData[i].Setup(backBufferIndex);

        cl->SetGraphicsRootConstantBufferView(1, lcData[i].GetGPUVirtualAddress(backBufferIndex));
        cl->ClearDepthStencilView(light.csm.GetDSVCPUHandle(i), D3D12_CLEAR_FLAG_DEPTH, 0.0f, 0, 0, nullptr);
        cl->OMSetRenderTargets(0, nullptr, FALSE, &light.csm.GetDSVCPUHandle(i));
        cl->DispatchMesh(MeshletRenderer::GetMeshletGroupCount(), 1, 1);
    }
}
