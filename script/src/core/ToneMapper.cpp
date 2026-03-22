#include "core/ToneMapper.h"
#include "core/directx/DX12Renderer.h"
#include "core/Window.h"
#include "core/Scene.h"
#include "third_party/imgui/imgui.h"

namespace
{
    enum : UINT
    {
        C_Input = 0,
        C_Output,
    };
}

bool ToneMapper::Initialize()
{
    auto& device = DX12::Renderer::GetDevice();
	auto& rtvDescHeap = DX12::Renderer::GetDescriptorHeap(D3D12_DESCRIPTOR_HEAP_TYPE_RTV);
	auto& resDescHeap = DX12::Renderer::GetDescriptorHeap(D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);

    FLOAT clearColor[] = { 0.0f, 0.0f, 0.0f, 1.0f };
    if (!toneMappingTarget.Create(L"ToneMappingTarget", device, DXGI_FORMAT_R8G8B8A8_UNORM, Scene::GetOutputWidth(), Scene::GetOutputHeight(), clearColor)) return false;
    if (!rtvDescHeap.Allocate(toneMappingTarget)) return false;
    if (!resDescHeap.Allocate(toneMappingTarget)) return false;

    DX12::Shader cs;
    cs.Compile(L"CS_ToneMapping.hlsl", L"main", L"cs_6_8", nullptr);

    DX12::RootParameters rp;
    rp.CreateAsRootCBV(0);
    rp.CreateAsConstants(1, ConstantCount);
    rp.CreateAsRootCBV(2);

    rootSignature.Serialize(rp);
    rootSignature.Create(device);

    pipelineState.Create(device, cs, rootSignature);

    parameters.Create(device);
    resDescHeap.Allocate(parameters);

    return true;
}

DX12::RenderTarget& ToneMapper::Map(UINT backBufferIndex, DX12::CommandList& commandList, DX12::RenderTarget& renderTarget)
{
    auto& cl = commandList;

#ifdef DEVELOPMENT
    if (ImGui::BeginTabItem("ToneMapping"))
    {
        ImGui::SliderFloat("Exposure (EV)", &parameters->exposureEV, -10.0f, 10.0f, "%.2f");

        ImGui::Spacing();
        if (ImGui::Button("Reset Defaults"))
        {
            parameters = Parameters{};
        }

        ImGui::EndTabItem();
    }
#endif

    parameters.Setup(backBufferIndex);

    DX12::ResourceBarriers bs;
    bs += DX12::ResourceBarriers::Transition(renderTarget, D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE);
    bs += DX12::ResourceBarriers::Transition(toneMappingTarget, D3D12_RESOURCE_STATE_UNORDERED_ACCESS);
    if (!bs.empty()) cl->ResourceBarrier(static_cast<UINT>(bs.size()), bs);

	UINT outputWidth = static_cast<UINT>(toneMappingTarget.GetWidth());
	UINT outputHeight = static_cast<UINT>(toneMappingTarget.GetHeight());

    UINT constants[ConstantCount] = {};
    constants[C_Input] = renderTarget.SRVResourceDescriptorHeapIndex();
    constants[C_Output] = toneMappingTarget.UAVResourceDescriptorHeapIndex();

    assert(_countof(constants) == ConstantCount);

    cl->SetPipelineState(pipelineState);
    cl->SetDescriptorHeaps(1, &DX12::Renderer::GetDescriptorHeap());
    cl->SetComputeRootSignature(rootSignature);

    cl->SetComputeRootConstantBufferView(0, Scene::GetCBData().GetGPUVirtualAddress(backBufferIndex));
    cl->SetComputeRoot32BitConstants(1, ConstantCount, constants, 0);
    cl->SetComputeRootConstantBufferView(2, parameters.GetGPUVirtualAddress(backBufferIndex));

    const UINT dispatchX = (outputWidth  + GroupSize - 1) / GroupSize;
    const UINT dispatchY = (outputHeight + GroupSize - 1) / GroupSize;
    cl->Dispatch(dispatchX, dispatchY, 1);

    {
		auto uav = CD3DX12_RESOURCE_BARRIER::UAV(toneMappingTarget);
		cl->ResourceBarrier(1, &uav);
    }

    return toneMappingTarget;
}

ToneMapper::ParameterData ToneMapper::GetParameterData()
{
    ParameterData data{};
    data.exposureEV = parameters->exposureEV;
    return data;
}

void ToneMapper::ApplyParameterData(const ParameterData& data)
{
    parameters->exposureEV = data.exposureEV;
}
