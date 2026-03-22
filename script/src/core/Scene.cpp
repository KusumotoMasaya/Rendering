#include "core/Scene.h"
#include "core/AssetPaths.h"
#include "core/MeshletRenderer.h"
#include "core/directx/DX12Renderer.h"
#include "core/utility/String.hpp"
#include "core/Window.h"
#include "core/utility/Chrono.hpp"
#include "core/DeferredLighter.h"
#include "core/TileLightCuller.h"
#include "core/HiZBuilder.h"
#include "core/CSMRenderer.h"
#include "core/Bloomer.h"
#include "core/ToneMapper.h"
#include "core/TextureManager.h"
#include "core/Reflector.h"
#include "core/VolumetricFogger.h"
#include "core/Rain.h"
#include <core/ImGuiManager.h>
#include "core/GlobalIlluminator.h"
#include "core/DLSS.h"
#include "Serialization/LightsSerializer.h"
#include "Serialization/SettingsSerializer.h"
#include <core/SkyBox.h>

namespace
{
    UINT CalculateMipCount(UINT width, UINT height)
    {
        return static_cast<UINT>(std::floor(std::log2(std::max(width, height)))) + 1;
    };
}

void Scene::SetupDirectionalLightResources(DirectionalLight& light)
{
    auto& device = DX12::Renderer::GetDevice();
	auto& dsvDescHeap = DX12::Renderer::GetDescriptorHeap(D3D12_DESCRIPTOR_HEAP_TYPE_DSV);
	auto& resDescHeap = DX12::Renderer::GetDescriptorHeap(D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);

    constexpr UINT64 width = 1024;
    constexpr UINT height = 1024;

    light.csm.Create(
        L"Cascaded Shadow Map",
        device,
        width,
        height,
        (UINT16)CascadeCount,
        0.0f
    );

    resDescHeap.Allocate(light.csm);
    dsvDescHeap.Allocate(light.csm);
    light.srData.csmResourceDescriptorHeap = light.csm.SRVResourceDescriptorHeapIndex();

    FLOAT clearColor[] = { 0.0f, 0.0f, 0.0f, 0.0f };
    light.hiZTexture.Create(
		L"Directional-HiZTexture",
        device,
        DXGI_FORMAT_R16G16_FLOAT,
        width, height,
        clearColor,
        CalculateMipCount(width, height),
        CascadeCount
    );
    resDescHeap.Allocate(light.hiZTexture);
}


bool Scene::Initialize()
{
	renderWidth = static_cast<UINT>(Window::GetWidth() * RenderScale);
	renderHeight = static_cast<UINT>(Window::GetHeight() * RenderScale);
    outputWidth = Window::GetWidth();
	outputHeight = Window::GetHeight();

	auto& rtvDescHeap = DX12::Renderer::GetDescriptorHeap(D3D12_DESCRIPTOR_HEAP_TYPE_RTV);
    auto& resDescHeap = DX12::Renderer::GetDescriptorHeap(D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);
    auto& dsvDescHeap = DX12::Renderer::GetDescriptorHeap(D3D12_DESCRIPTOR_HEAP_TYPE_DSV);
    auto& device = DX12::Renderer::GetDevice();

    cbData.Create(device);
    frameIndex = 0;
    elapsedTime = 0.0f;

    FLOAT clearColor[] = { 0.0f, 0.0f, 0.0f, 0.0f };
    hiZTexture.Create(
        L"Scene-HiZTexture",
        device,
        DXGI_FORMAT_R16G16_FLOAT,
        renderWidth,
        renderHeight,
        clearColor,
        CalculateMipCount(renderWidth, renderHeight)
    );
    resDescHeap.Allocate(hiZTexture);

    for (UINT i = 0; i < BackBufferCount; ++i)
    {
        commandAllocators[i].Create(String::Make(L"SceneCommandAllocator {}", i), device);
        commandLists[i].Create1(String::Make(L"SceneCommandList {}", i), device);
    }

	if (!albedoTarget.Create(L"AlbedoTarget", device, DXGI_FORMAT_R8G8B8A8_UNORM, renderWidth, renderHeight, clearColor)) return false;
	if (!resDescHeap.Allocate(albedoTarget)) return false;
	if (!rtvDescHeap.Allocate(albedoTarget)) return false;
	if (!normalTarget.Create(L"NormalTarget", device, DXGI_FORMAT_R8G8_SNORM, renderWidth, renderHeight, clearColor)) return false;
	if (!resDescHeap.Allocate(normalTarget)) return false;
	if (!rtvDescHeap.Allocate(normalTarget)) return false;
	if (!emissiveTarget.Create(L"EmissiveTarget", device, DXGI_FORMAT_R8G8B8A8_UNORM, renderWidth, renderHeight, clearColor)) return false;
	if (!resDescHeap.Allocate(emissiveTarget)) return false;
	if (!rtvDescHeap.Allocate(emissiveTarget)) return false;
	if (!motionVectorTarget.Create(L"MotionVectorTarget", device, DXGI_FORMAT_R16G16_FLOAT, renderWidth, renderHeight, clearColor)) return false;
	if (!resDescHeap.Allocate(motionVectorTarget)) return false;
	if (!rtvDescHeap.Allocate(motionVectorTarget)) return false;
	if (!depthTarget.Create(L"DepthTarget", device, DXGI_FORMAT_R32_FLOAT, renderWidth, renderHeight, clearColor)) return false;
	if (!resDescHeap.Allocate(depthTarget)) return false;
	if (!rtvDescHeap.Allocate(depthTarget)) return false;

    if (!depthStencil.Create(L"DepthStencil", device, renderWidth, renderHeight, 1u, 0.0f)) return false;
    if (!resDescHeap.Allocate(depthStencil)) return false;
    if (!dsvDescHeap.Allocate(depthStencil)) return false;

    pointLightBuffer.Create(MaxPointLightCount);
    spotLightBuffer.Create(MaxSpotLightCount);
    directionalLightBuffer.Create(device);
    ambientLightBuffer.Create(device);
    resDescHeap.Allocate(pointLightBuffer);
    resDescHeap.Allocate(spotLightBuffer);
    resDescHeap.Allocate(directionalLightBuffer);
    resDescHeap.Allocate(ambientLightBuffer);

    SetupDirectionalLightResources(directionalLight);

    {
        interiorBuffer.Create(InteriorTypeCount);
        resDescHeap.Allocate(interiorBuffer);
        std::vector<Interior> interiors;

        // Brick Red
        {
            Interior interior = {};
            interior.walls[0].textureBufferIndex = TextureManager::Load(AP_BrickWall_1);
            interior.walls[1].textureBufferIndex = TextureManager::Load(AP_BrickWall_2);
            interior.ceilings[0].textureBufferIndex = TextureManager::Load(AP_BrickCeiling);
            interior.floors[0].textureBufferIndex = TextureManager::Load(AP_BrickCeiling);
            interior.wallCount = 2;
            interior.ceilingCount = 1;
            interior.floorCount = 1;
            interiors.emplace_back(interior);
        }

        // Brick White
        {
            Interior interior = {};
            interior.walls[0].textureBufferIndex = TextureManager::Load(AP_BrickWall_3);
            interior.walls[1].textureBufferIndex = TextureManager::Load(AP_BrickWall_4);
            interior.ceilings[0].textureBufferIndex = TextureManager::Load(AP_BrickCeiling);
            interior.floors[0].textureBufferIndex = TextureManager::Load(AP_BrickCeiling);
            interior.wallCount = 2;
            interior.ceilingCount = 1;
            interior.floorCount = 1;
            interiors.emplace_back(interior);
        }

        interiorBuffer = interiors;
    }


    camera.Initialize();
    

    std::string lightsError;
    Serialization::LoadLights("JSON/lights.json", pointLights, spotLights, directionalLight, ambientLight, lightsError);

    std::string settingsError;
    Serialization::LoadSettings("JSON/settings.json", settingsError);

    return true;
}

void Scene::Update(UINT backBufferIndex)
{
    auto& ca = commandAllocators[backBufferIndex];
    auto& cl = commandLists[backBufferIndex];
    ca->Reset();
    cl->Reset(ca, nullptr);

    ++frameIndex;
    cbData->renderWidth = renderWidth;
    cbData->renderHeight = renderHeight;
    cbData->outputWidth = outputWidth;
    cbData->outputHeight = outputHeight;
    cbData->frameIndex = frameIndex;
    cbData->deltaTime = std::max(0.0f, Chrono::DeltaTimef());
    elapsedTime += cbData->deltaTime;
    cbData->elapsedTime = elapsedTime;
    cbData.Setup(backBufferIndex);

	FLOAT clearColor[4] = { 0.0f, 0.0f, 0.0f, 0.0f };
    DX12::ResourceBarriers bs;
    bs += DX12::ResourceBarriers::Transition(albedoTarget, D3D12_RESOURCE_STATE_RENDER_TARGET);
    bs += DX12::ResourceBarriers::Transition(normalTarget, D3D12_RESOURCE_STATE_RENDER_TARGET);
    bs += DX12::ResourceBarriers::Transition(emissiveTarget, D3D12_RESOURCE_STATE_RENDER_TARGET);
    bs += DX12::ResourceBarriers::Transition(motionVectorTarget, D3D12_RESOURCE_STATE_RENDER_TARGET);
    bs += DX12::ResourceBarriers::Transition(depthTarget, D3D12_RESOURCE_STATE_RENDER_TARGET);
    bs += DX12::ResourceBarriers::Transition(depthStencil, D3D12_RESOURCE_STATE_DEPTH_WRITE);
    if (!bs.empty()) cl->ResourceBarrier(static_cast<UINT>(bs.size()), bs);

	cl->ClearRenderTargetView(albedoTarget.GetRTVCPUHandle(), clearColor, 0, nullptr);
	cl->ClearRenderTargetView(normalTarget.GetRTVCPUHandle(), clearColor, 0, nullptr);
	cl->ClearRenderTargetView(emissiveTarget.GetRTVCPUHandle(), clearColor, 0, nullptr);
	cl->ClearRenderTargetView(motionVectorTarget.GetRTVCPUHandle(), clearColor, 0, nullptr);
	cl->ClearRenderTargetView(depthTarget.GetRTVCPUHandle(), clearColor, 0, nullptr);

    cl->ClearDepthStencilView(depthStencil.GetDSVCPUHandle(), D3D12_CLEAR_FLAG_DEPTH, 0.0f, 0, 0, nullptr);
    
    camera.Update(backBufferIndex);

#ifdef DEVELOPMENT
    ImGuiManager::NewFrame();

    ImGuiManager::LightsWindow(
        pointLights,
        spotLights,
        directionalLight,
        ambientLight,
        XMLoadFloat4x4(&camera.GetCBData()->viewMatrix),
        XMLoadFloat4x4(&camera.GetCBData()->projectionMatrix)
        );

    ImGuiManager::SceneWindow();
#endif

    pointLightBuffer = pointLights;
    pointLightBuffer.Setup(backBufferIndex);

    spotLightBuffer = spotLights;
    spotLightBuffer.Setup(backBufferIndex);

    directionalLight.Update(
        XMLoadFloat4x4(&camera.GetCBData()->viewMatrix),
        XMLoadFloat4x4(&camera.GetCBData()->projectionMatrix)
    );

    directionalLightBuffer = directionalLight.srData;
    directionalLightBuffer.Setup(backBufferIndex);

    ambientLightBuffer = ambientLight;
    ambientLightBuffer.Setup(backBufferIndex);

#ifdef DEVELOPMENT
    ImGuiManager::BeginSettingsWindow();
#endif

    MeshletRenderer::Render(backBufferIndex, cl);
	SkyBox::Render(backBufferIndex, cl);
    CSMRenderer::Render(backBufferIndex, directionalLight, cl);

    TileLightCuller::Cull(backBufferIndex, cl);
    auto& lightingTarget = DeferredLighter::Lighting(backBufferIndex, cl);
    auto& illuminateTarget = GlobalIlluminator::Illuminate(backBufferIndex, cl, lightingTarget);
    auto& reflectTarget = Reflector::Composite(backBufferIndex, cl, illuminateTarget);
    auto& dlssTarget = DLSS::Evaluate(backBufferIndex, cl, reflectTarget);
    auto& foggedTarget = VolumetricFogger::Render(backBufferIndex, cl, dlssTarget);
    Rain::Render(backBufferIndex, cl, foggedTarget);
    auto& bloomTarget = Bloomer::Bloom(backBufferIndex, cl, foggedTarget);
    auto& toneMappingTarget = ToneMapper::Map(backBufferIndex, cl, bloomTarget);

#ifdef DEVELOPMENT
    ImGuiManager::CaptureSceneIfRequested(toneMappingTarget);
    ImGuiManager::EndSettingsWindow();

    auto& copyTarget = ImGuiManager::Render(backBufferIndex, cl);
#else
	auto& copyTarget = toneMappingTarget;
#endif

	auto& backBuffer = DX12::Renderer::GetBackBuffer(backBufferIndex);

    {
        DX12::ResourceBarriers bs;
        bs += DX12::ResourceBarriers::Transition(backBuffer, D3D12_RESOURCE_STATE_COPY_DEST);
        bs += DX12::ResourceBarriers::Transition(copyTarget, D3D12_RESOURCE_STATE_COPY_SOURCE);
        if (!bs.empty()) cl->ResourceBarrier(static_cast<UINT>(bs.size()), bs);
    }

    // コピー（レンダリング結果 -> バックバッファ）
    cl->CopyResource(backBuffer, copyTarget);

    {
        DX12::ResourceBarriers bs;
        bs += DX12::ResourceBarriers::Transition(backBuffer, D3D12_RESOURCE_STATE_PRESENT);
        bs += DX12::ResourceBarriers::Transition(copyTarget, D3D12_RESOURCE_STATE_RENDER_TARGET);
        if (!bs.empty()) cl->ResourceBarrier(static_cast<UINT>(bs.size()), bs);
    }

    HiZBuilder::Build(backBufferIndex, depthStencil, hiZTexture, cl);
    HiZBuilder::Build(backBufferIndex, directionalLight.csm, directionalLight.hiZTexture, cl);

    cl->Close();
    DX12::Renderer::GetCommandQueue().Submit(backBufferIndex, cl);
}
