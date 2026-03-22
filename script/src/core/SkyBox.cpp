#include "core/SkyBox.h"
#include "core/directx/DX12Renderer.h"
#include "core/Scene.h"
#include "core/TextureManager.h"
#include "core/AssetPaths.h"

namespace
{
    enum : UINT
    {
        C_TextureBufferIndex = 0,
        C_SkyBoxTextureIndex,
    };
}

static constexpr float SkyboxScale = 1000.0f;

bool SkyBox::Initialize()
{
	auto& device = DX12::Renderer::GetDevice();
	DX12::Shader vs;
	vs.Compile(L"VS_SkyBox.hlsl", L"main", L"vs_6_8");
	DX12::Shader ps;
	ps.Compile(L"PS_SkyBox.hlsl", L"main", L"ps_6_8");
    DX12::RootParameters rp;
    rp.CreateAsRootCBV(0);
    rp.CreateAsRootCBV(1);
    rp.CreateAsConstants(2, ConstantCount);

	DX12::InputElements ie;
	ie.Add("POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT);

	DX12::StaticSamplers ss;
	ss.Add(
		D3D12_FILTER_MIN_MAG_MIP_LINEAR,
		D3D12_TEXTURE_ADDRESS_MODE_CLAMP,
		D3D12_TEXTURE_ADDRESS_MODE_CLAMP,
		D3D12_TEXTURE_ADDRESS_MODE_CLAMP,
		0
	);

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

	pipelineState.Create(device, vs, ps, ie, rootSignature, rtvFormats, _countof(rtvFormats));

	// 8頂点（原点中心）
	Vertex vertices[] =
	{
		{ DirectX::XMFLOAT3(-SkyboxScale, -SkyboxScale, -SkyboxScale) }, // 0
		{ DirectX::XMFLOAT3(-SkyboxScale, +SkyboxScale, -SkyboxScale) }, // 1
		{ DirectX::XMFLOAT3(+SkyboxScale, +SkyboxScale, -SkyboxScale) }, // 2
		{ DirectX::XMFLOAT3(+SkyboxScale, -SkyboxScale, -SkyboxScale) }, // 3
		{ DirectX::XMFLOAT3(-SkyboxScale, -SkyboxScale, +SkyboxScale) }, // 4
		{ DirectX::XMFLOAT3(-SkyboxScale, +SkyboxScale, +SkyboxScale) }, // 5
		{ DirectX::XMFLOAT3(+SkyboxScale, +SkyboxScale, +SkyboxScale) }, // 6
		{ DirectX::XMFLOAT3(+SkyboxScale, -SkyboxScale, +SkyboxScale) }, // 7
	};

	Index indices[] =
	{
		// -Z
		0,1,2,  0,2,3,
		// +Z
		4,6,5,  4,7,6,
		// -X
		4,5,1,  4,1,0,
		// +X
		3,2,6,  3,6,7,
		// +Y
		1,5,6,  1,6,2,
		// -Y
		4,0,3,  4,3,7,
	};

	vertexBuffer.Create(_countof(vertices));
	vertexBuffer = vertices;

	indexBuffer.Create(device, _countof(indices));
	indexBuffer = indices;

	skyBoxTextureIndex = TextureManager::Load(AP_SkyBox);

	return true;
}

void SkyBox::Render(UINT backBufferIndex, DX12::CommandList& commandList)
{
	auto& cl = commandList;

	auto& albedoTarget = Scene::GetAlbedoTarget();
	auto& normalTarget = Scene::GetNormalTarget();
	auto& emissiveTarget = Scene::GetEmissiveTarget();
	auto& motionVectorTarget = Scene::GetMotionVectorTarget();
	auto& depthTarget = Scene::GetDepthTarget();
	auto& depthStencil = Scene::GetDepthStencil();

	DX12::ResourceBarriers bs;
	bs += DX12::ResourceBarriers::Transition(albedoTarget, D3D12_RESOURCE_STATE_RENDER_TARGET);
	bs += DX12::ResourceBarriers::Transition(normalTarget, D3D12_RESOURCE_STATE_RENDER_TARGET);
	bs += DX12::ResourceBarriers::Transition(emissiveTarget, D3D12_RESOURCE_STATE_RENDER_TARGET);
	bs += DX12::ResourceBarriers::Transition(motionVectorTarget, D3D12_RESOURCE_STATE_RENDER_TARGET);
	bs += DX12::ResourceBarriers::Transition(depthTarget, D3D12_RESOURCE_STATE_RENDER_TARGET);
	bs += DX12::ResourceBarriers::Transition(depthStencil, D3D12_RESOURCE_STATE_DEPTH_WRITE);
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
	data[C_SkyBoxTextureIndex] = skyBoxTextureIndex;

	assert(_countof(data) == ConstantCount);

	cl->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
	cl->IASetVertexBuffers(0, 1, &vertexBuffer.View());
	cl->IASetIndexBuffer(&indexBuffer.View());
    cl->SetGraphicsRootConstantBufferView(0, Scene::GetCBData().GetGPUVirtualAddress(backBufferIndex));
    cl->SetGraphicsRootConstantBufferView(1, Scene::GetCamera().GetCBData().GetGPUVirtualAddress(backBufferIndex));
    cl->SetGraphicsRoot32BitConstants(2, ConstantCount, data, 0);
	cl->DrawIndexedInstanced(indexBuffer.Size(), 1, 0, 0, 0);
}
