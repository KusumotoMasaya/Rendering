#include "core/Rain.h"

#include "core/AssetPaths.h"
#include "core/Scene.h"
#include "core/TextureManager.h"
#include "core/directx/DX12Renderer.h"
#include "third_party/imgui/imgui.h"

#include <d3dx12.h>
#include <algorithm>

namespace
{
    inline bool particleBufferCleared = false;

    enum : UINT
    {
        C_Mode = 0,
        C_ParticleBufferIndex,
        C_AliveIndexBufferIndex,
        C_CounterBufferIndex,
        C_ArgsBufferIndex,
        C_MaxParticleCount,
        C_IndexCountPerInstance,
        C_DepthBufferIndex,
    };

    enum : UINT
    {
        C_DrawParticleBufferIndex = 0,
        C_DrawAliveIndexBufferIndex,
        C_DrawTextureBufferIndex,
        C_DrawRainPointCv0TextureIndex,
        C_DrawRainPointCv20TextureIndex,
        C_DrawRainPointCv40TextureIndex,
        C_DrawRainPointCv60TextureIndex,
        C_DrawRainPointCv80TextureIndex,
        C_DrawRainEnvCv0TextureIndex,
        C_DrawRainEnvCv20TextureIndex,
        C_DrawRainEnvCv40TextureIndex,
        C_DrawRainEnvCv60TextureIndex,
        C_DrawRainEnvCv80TextureIndex,
        C_DrawPointLightBufferIndex,
        C_DrawSpotLightBufferIndex,
        C_DrawPointLightCount,
        C_DrawSpotLightCount,
    };
    static_assert(Rain::RainConstantCount == 8);
    static_assert(Rain::DrawConstantCount == 17);
}

bool Rain::Initialize()
{
    auto& device = DX12::Renderer::GetDevice();
    auto& descHeap = DX12::Renderer::GetDescriptorHeap();

    parameters.Create(device);
    descHeap.Allocate(parameters);

    DX12::Shader rainCs;
    rainCs.Compile(L"CS_Rain.hlsl", L"main", L"cs_6_8");
    DX12::Shader vs;
    vs.Compile(L"VS_Rain.hlsl", L"main", L"vs_6_8");
    DX12::Shader ps;
    ps.Compile(L"PS_Rain.hlsl", L"main", L"ps_6_8");
    DX12::RootParameters computeRp;
    computeRp.CreateAsRootCBV(0);
    computeRp.CreateAsRootCBV(1);
    computeRp.CreateAsConstants(2, RainConstantCount);
    computeRp.CreateAsRootCBV(3);
    computeRootSignature.Serialize(computeRp);
    computeRootSignature.Create(device);

    DX12::RootParameters drawRp;
    drawRp.CreateAsRootCBV(0);
    drawRp.CreateAsRootCBV(1);
    drawRp.CreateAsConstants(2, DrawConstantCount);
    drawRp.CreateAsRootCBV(3);

    DX12::StaticSamplers samplers;
    samplers.Add(
        D3D12_FILTER_MIN_MAG_MIP_LINEAR,
        D3D12_TEXTURE_ADDRESS_MODE_CLAMP,
        D3D12_TEXTURE_ADDRESS_MODE_CLAMP,
        D3D12_TEXTURE_ADDRESS_MODE_CLAMP,
        0
    );

    drawRootSignature.Serialize(drawRp, samplers);
    drawRootSignature.Create(device);

    computePipelineState.Create(device, rainCs, computeRootSignature);

    DX12::InputElements inputElements;
    inputElements.Add("POSITION", 0, DXGI_FORMAT_R32G32_FLOAT);
    inputElements.Add("TEXCOORD", 0, DXGI_FORMAT_R32G32_FLOAT);

    DXGI_FORMAT rtvFormats[] = { DXGI_FORMAT_R16G16B16A16_FLOAT };
	D3D12_DEPTH_STENCIL_DESC depthStencilDesc = {};
    depthStencilDesc.DepthEnable = FALSE;
    drawPipelineState.Create(
        device,
        vs, ps,
        inputElements,
        drawRootSignature,
        rtvFormats,
        _countof(rtvFormats),
        D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE,
        nullptr,
        nullptr,
        &depthStencilDesc
    );

    Vertex vertices[] =
    {
        { DirectX::XMFLOAT2(-0.5f, 0.0f), DirectX::XMFLOAT2(0.0f, 1.0f) },
        { DirectX::XMFLOAT2( 0.5f, 0.0f), DirectX::XMFLOAT2(1.0f, 1.0f) },
        { DirectX::XMFLOAT2( 0.5f, 1.0f), DirectX::XMFLOAT2(1.0f, 0.0f) },
        { DirectX::XMFLOAT2(-0.5f, 1.0f), DirectX::XMFLOAT2(0.0f, 0.0f) }
    };

    vertexBuffer.Create(_countof(vertices));
    vertexBuffer = vertices;

    uint16_t indices[] = { 0, 1, 2, 0, 2, 3 };
    indexBuffer.Create(device, _countof(indices));
    indexBuffer = indices;

    rainPointCv0TextureIndex = TextureManager::Load(AP_RainPointCv0);
    rainPointCv20TextureIndex = TextureManager::Load(AP_RainPointCv20);
    rainPointCv40TextureIndex = TextureManager::Load(AP_RainPointCv40);
    rainPointCv60TextureIndex = TextureManager::Load(AP_RainPointCv60);
    rainPointCv80TextureIndex = TextureManager::Load(AP_RainPointCv80);
    rainEnvCv0TextureIndex = TextureManager::Load(AP_RainEnvCv0);
    rainEnvCv20TextureIndex = TextureManager::Load(AP_RainEnvCv20);
    rainEnvCv40TextureIndex = TextureManager::Load(AP_RainEnvCv40);
    rainEnvCv60TextureIndex = TextureManager::Load(AP_RainEnvCv60);
    rainEnvCv80TextureIndex = TextureManager::Load(AP_RainEnvCv80);

	auto heapProp = CD3DX12_HEAP_PROPERTIES(D3D12_HEAP_TYPE_UPLOAD);
	auto resDesc = CD3DX12_RESOURCE_DESC::Buffer(sizeof(UINT), D3D12_RESOURCE_FLAG_NONE);
    device->CreateCommittedResource(
        &heapProp,
        D3D12_HEAP_FLAG_NONE,
        &resDesc,
        D3D12_RESOURCE_STATE_GENERIC_READ,
        nullptr,
        IID_PPV_ARGS(zeroBuffer.ReleaseAndGetAddressOf())
    );

    if (!particleBuffer.Create(device, MaxParticleCount, false)) return false;
    if (!aliveIndexBuffer.Create(device, MaxParticleCount)) return false;
    if (!indirectArgsBuffer.Create(device, sizeof(D3D12_DRAW_INDEXED_ARGUMENTS) / sizeof(UINT), false, true)) return false;
    if (!descHeap.Allocate(particleBuffer)) return false;
    if (!descHeap.Allocate(aliveIndexBuffer)) return false;
    if (!descHeap.Allocate(indirectArgsBuffer)) return false;

    D3D12_INDIRECT_ARGUMENT_DESC argsDesc = {};
    argsDesc.Type = D3D12_INDIRECT_ARGUMENT_TYPE_DRAW_INDEXED;
    commandSignature.Create(device, nullptr, &argsDesc, 1, sizeof(D3D12_DRAW_INDEXED_ARGUMENTS));

    return true;
}

void Rain::Render(UINT backBufferIndex, DX12::CommandList& commandList, DX12::RenderTarget& renderTarget)
{
    auto& cl = commandList;

#ifdef DEVELOPMENT
    if (ImGui::BeginTabItem("Rain"))
    {
        ImGui::SeparatorText("Wind");
        ImGui::SliderFloat("Strength", &parameters->windStrength, 0.0f, 20.0f, "%.3f");
        if (ImGui::DragFloat3("Direction", &parameters->windDirection.x, 0.01f, -1.0f, 1.0f, "%.3f"))
        {
            DirectX::XMVECTOR dir = DirectX::XMLoadFloat3(&parameters->windDirection);
            if (DirectX::XMVectorGetX(DirectX::XMVector3LengthSq(dir)) < 1e-6f)
            {
                parameters->windDirection = DirectX::XMFLOAT3{ 1.0f, 0.0f, 0.0f };
                return;
            }
            dir = DirectX::XMVector3Normalize(dir);
            DirectX::XMStoreFloat3(&parameters->windDirection, dir);
        }

        ImGui::SeparatorText("Spawn");
        ImGui::SliderFloat("Amount", &parameters->amount, 0.0f, 1.0f, "%.3f");
        ImGui::SliderFloat("Distance", &parameters->spawnDepth, 0.0f, 500.0f, "%.2f");
        ImGui::SliderFloat("Width", &parameters->spawnWidth, 0.0f, 500.0f, "%.2f");
        ImGui::SliderFloat("Height", &parameters->spawnHeight, 0.0f, 300.0f, "%.2f");
        ImGui::SliderFloat("Fall Speed", &parameters->fallSpeed, 0.0f, 100.0f, "%.2f");
        ImGui::DragFloat3("Gravity", &parameters->gravity.x, 0.1f, -50.0f, 50.0f, "%.2f");
        ImGui::SliderFloat("Collision Bias", &parameters->collisionBias, 0.0f, 1.0f, "%.4f");

        ImGui::SeparatorText("Streak");
        ImGui::SliderFloat("Streak Width", &parameters->streakWidth, 0.0f, 1.0f, "%.4f");
        ImGui::SliderFloat("Streak Length Base", &parameters->streakLengthBase, 0.0f, 5.0f, "%.3f");
        ImGui::SliderFloat("Streak Length Scale", &parameters->streakLengthScale, 0.0f, 1.0f, "%.4f");
        ImGui::SliderFloat("Alpha Scale", &parameters->alphaScale, 0.0f, 10.0f, "%.3f");
        ImGui::SliderFloat("Color Scale", &parameters->colorScale, 0.0f, 10.0f, "%.3f");
        ImGui::EndTabItem();
    }
#endif

    const DirectX::XMFLOAT4X4& invView = Scene::GetCamera().GetCBData()->invViewMatrix;
    parameters->cameraPos = DirectX::XMFLOAT3(invView._41, invView._42, invView._43);
    parameters->spawnHalfSize = DirectX::XMFLOAT3{ parameters->spawnWidth * 0.5f, parameters->spawnHeight * 0.5f, parameters->spawnDepth * 0.5f };;
    parameters.Setup(backBufferIndex);

    cl->CopyBufferRegion(
        aliveIndexBuffer.GetCounterResource(),
        0,
        zeroBuffer.Get(),
        0,
        sizeof(UINT)
    );

	auto& depthTarget = Scene::GetDepthTarget();
    
    DX12::ResourceBarriers bs;
	bs += DX12::ResourceBarriers::Transition(depthTarget, D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE);
	if (!bs.empty()) cl->ResourceBarrier(static_cast<UINT>(bs.size()), bs);

    cl->SetPipelineState(computePipelineState);
    cl->SetDescriptorHeaps(1, &DX12::Renderer::GetDescriptorHeap());
    cl->SetComputeRootSignature(computeRootSignature);

    UINT updateConstants[RainConstantCount] = {};
    updateConstants[C_Mode] = 0;
    updateConstants[C_ParticleBufferIndex] = particleBuffer.UAVResourceDescriptorHeapIndex();
    updateConstants[C_AliveIndexBufferIndex] = aliveIndexBuffer.UAVResourceDescriptorHeapIndex();
    updateConstants[C_CounterBufferIndex] = aliveIndexBuffer.CounterSRVResourceDescriptorHeapIndex();
    updateConstants[C_ArgsBufferIndex] = indirectArgsBuffer.UAVResourceDescriptorHeapIndex();
    updateConstants[C_MaxParticleCount] = MaxParticleCount;
    updateConstants[C_IndexCountPerInstance] = 6;
    updateConstants[C_DepthBufferIndex] = depthTarget.SRVResourceDescriptorHeapIndex();

    cl->SetComputeRootConstantBufferView(0, Scene::GetCBData().GetGPUVirtualAddress(backBufferIndex));
    cl->SetComputeRootConstantBufferView(1, Scene::GetCamera().GetCBData().GetGPUVirtualAddress(backBufferIndex));
    cl->SetComputeRoot32BitConstants(2, RainConstantCount, updateConstants, 0);
    cl->SetComputeRootConstantBufferView(3, parameters.GetGPUVirtualAddress(backBufferIndex));

    const UINT dispatchCount = (MaxParticleCount + UpdateGroupSize - 1) / UpdateGroupSize;
    cl->Dispatch(dispatchCount, 1, 1);

    D3D12_RESOURCE_BARRIER updateUavBarriers[] =
    {
        CD3DX12_RESOURCE_BARRIER::UAV(particleBuffer.GetResource()),
        CD3DX12_RESOURCE_BARRIER::UAV(aliveIndexBuffer.GetResource())
    };
    cl->ResourceBarrier(_countof(updateUavBarriers), updateUavBarriers);

    cl->SetPipelineState(computePipelineState);
    cl->SetComputeRootSignature(computeRootSignature);

    UINT buildArgsConstants[RainConstantCount] = {};
    buildArgsConstants[C_Mode] = 1;
    buildArgsConstants[C_ParticleBufferIndex] = particleBuffer.UAVResourceDescriptorHeapIndex();
    buildArgsConstants[C_AliveIndexBufferIndex] = aliveIndexBuffer.UAVResourceDescriptorHeapIndex();
    buildArgsConstants[C_CounterBufferIndex] = aliveIndexBuffer.CounterSRVResourceDescriptorHeapIndex();
    buildArgsConstants[C_ArgsBufferIndex] = indirectArgsBuffer.UAVResourceDescriptorHeapIndex();
    buildArgsConstants[C_MaxParticleCount] = MaxParticleCount;
    buildArgsConstants[C_IndexCountPerInstance] = 6;
    buildArgsConstants[C_DepthBufferIndex] = 0;

    cl->SetComputeRootConstantBufferView(0, Scene::GetCBData().GetGPUVirtualAddress(backBufferIndex));
    cl->SetComputeRootConstantBufferView(1, Scene::GetCamera().GetCBData().GetGPUVirtualAddress(backBufferIndex));
    cl->SetComputeRoot32BitConstants(2, RainConstantCount, buildArgsConstants, 0);
    cl->SetComputeRootConstantBufferView(3, parameters.GetGPUVirtualAddress(backBufferIndex));
    cl->Dispatch(1, 1, 1);

    auto argsUavBarrier = CD3DX12_RESOURCE_BARRIER::UAV(indirectArgsBuffer.GetResource());
    cl->ResourceBarrier(1, &argsUavBarrier);

    {
        DX12::ResourceBarriers bs;
		bs += DX12::ResourceBarriers::Transition(renderTarget, D3D12_RESOURCE_STATE_RENDER_TARGET);
		if (!bs.empty()) cl->ResourceBarrier(static_cast<UINT>(bs.size()), bs);
    }

    UINT outputWidth = Scene::GetOutputWidth();
	UINT outputHeight = Scene::GetOutputHeight();
    D3D12_VIEWPORT viewport{ 0.0f, 0.0f, static_cast<FLOAT>(outputWidth), static_cast<FLOAT>(outputHeight), 0.0f, 1.0f };
    D3D12_RECT scissorRect{ 0, 0, static_cast<LONG>(outputWidth), static_cast<LONG>(outputHeight) };
    cl->RSSetViewports(1, &viewport);
    cl->RSSetScissorRects(1, &scissorRect);
    cl->OMSetRenderTargets(1, &renderTarget.GetRTVCPUHandle(), FALSE, nullptr);

	cl->SetDescriptorHeaps(1, &DX12::Renderer::GetDescriptorHeap());
    cl->SetGraphicsRootSignature(drawRootSignature);
    cl->SetPipelineState(drawPipelineState);

    UINT drawConstants[DrawConstantCount] = {};
    drawConstants[C_DrawParticleBufferIndex] = particleBuffer.SRVResourceDescriptorHeapIndex();
    drawConstants[C_DrawAliveIndexBufferIndex] = aliveIndexBuffer.SRVResourceDescriptorHeapIndex();
    drawConstants[C_DrawTextureBufferIndex] = TextureManager::GetTextureBuffer().ResourceDescriptorHeapIndex();
    drawConstants[C_DrawRainPointCv0TextureIndex] = rainPointCv0TextureIndex;
    drawConstants[C_DrawRainPointCv20TextureIndex] = rainPointCv20TextureIndex;
    drawConstants[C_DrawRainPointCv40TextureIndex] = rainPointCv40TextureIndex;
    drawConstants[C_DrawRainPointCv60TextureIndex] = rainPointCv60TextureIndex;
    drawConstants[C_DrawRainPointCv80TextureIndex] = rainPointCv80TextureIndex;
    drawConstants[C_DrawRainEnvCv0TextureIndex] = rainEnvCv0TextureIndex;
    drawConstants[C_DrawRainEnvCv20TextureIndex] = rainEnvCv20TextureIndex;
    drawConstants[C_DrawRainEnvCv40TextureIndex] = rainEnvCv40TextureIndex;
    drawConstants[C_DrawRainEnvCv60TextureIndex] = rainEnvCv60TextureIndex;
    drawConstants[C_DrawRainEnvCv80TextureIndex] = rainEnvCv80TextureIndex;
    drawConstants[C_DrawPointLightBufferIndex] = Scene::GetPointLightBuffer().ResourceDescriptorHeapIndex(backBufferIndex);
    drawConstants[C_DrawSpotLightBufferIndex] = Scene::GetSpotLightBuffer().ResourceDescriptorHeapIndex(backBufferIndex);
    drawConstants[C_DrawPointLightCount] = static_cast<UINT>(Scene::GetPointLights().size());
    drawConstants[C_DrawSpotLightCount] = static_cast<UINT>(Scene::GetSpotLights().size());

    cl->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    cl->IASetVertexBuffers(0, 1, &vertexBuffer.View());
    cl->IASetIndexBuffer(&indexBuffer.View());
    cl->SetGraphicsRootConstantBufferView(0, Scene::GetCBData().GetGPUVirtualAddress(backBufferIndex));
    cl->SetGraphicsRootConstantBufferView(1, Scene::GetCamera().GetCBData().GetGPUVirtualAddress(backBufferIndex));
    cl->SetGraphicsRoot32BitConstants(2, DrawConstantCount, drawConstants, 0);
    cl->SetGraphicsRootConstantBufferView(3, parameters.GetGPUVirtualAddress(backBufferIndex));

    cl->ExecuteIndirect(commandSignature, 1, indirectArgsBuffer.GetResource(), 0, nullptr, 0);
}

Rain::ParameterData Rain::GetParameterData()
{
    ParameterData data{};
    data.amount = parameters->amount;
    data.spawnWidth = parameters->spawnWidth;
    data.spawnDepth = parameters->spawnDepth;
    data.spawnHeight = parameters->spawnHeight;
    data.fallSpeed = parameters->fallSpeed;
    data.gravity = parameters->gravity;
    data.collisionBias = parameters->collisionBias;
    data.streakWidth = parameters->streakWidth;
    data.streakLengthBase = parameters->streakLengthBase;
    data.streakLengthScale = parameters->streakLengthScale;
    data.alphaScale = parameters->alphaScale;
    data.colorScale = parameters->colorScale;
    data.envAlphaScale = parameters->envAlphaScale;
    data.envColorScale = parameters->envColorScale;
    data.envTintR = parameters->envTintR;
    data.envTintG = parameters->envTintG;
    data.envTintB = parameters->envTintB;
    data.windDirection = parameters->windDirection;
    data.windStrength = parameters->windStrength;
    return data;
}

void Rain::ApplyParameterData(const ParameterData& data)
{
    parameters->amount = data.amount;
    parameters->spawnWidth = data.spawnWidth;
    parameters->spawnDepth = data.spawnDepth;
    parameters->spawnHeight = data.spawnHeight;
    parameters->fallSpeed = data.fallSpeed;
    parameters->gravity = data.gravity;
    parameters->collisionBias = data.collisionBias;
    parameters->streakWidth = data.streakWidth;
    parameters->streakLengthBase = data.streakLengthBase;
    parameters->streakLengthScale = data.streakLengthScale;
    parameters->alphaScale = data.alphaScale;
    parameters->colorScale = data.colorScale;
    parameters->envAlphaScale = data.envAlphaScale;
    parameters->envColorScale = data.envColorScale;
    parameters->envTintR = data.envTintR;
    parameters->envTintG = data.envTintG;
    parameters->envTintB = data.envTintB;
    parameters->windDirection = data.windDirection;
    parameters->windStrength = data.windStrength;
}
