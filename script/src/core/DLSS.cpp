#include "core/DLSS.h"
#include "core/directx/DX12Renderer.h"
#include "core/Window.h"
#include "core/Scene.h"

#include <Windows.h>
#include <d3d12.h>
#include <DirectXMath.h>
#include <algorithm>
#include <cmath>
#include <cstdint>

#include <sl_dlss.h>

using namespace DirectX;

namespace
{
    static void Transition(
        ID3D12GraphicsCommandList* cl,
        ID3D12Resource* res,
        D3D12_RESOURCE_STATES before,
        D3D12_RESOURCE_STATES after)
    {
        if (!res || before == after) return;

        D3D12_RESOURCE_BARRIER b{};
        b.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
        b.Flags = D3D12_RESOURCE_BARRIER_FLAG_NONE;
        b.Transition.pResource = res;
        b.Transition.StateBefore = before;
        b.Transition.StateAfter = after;
        b.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
        cl->ResourceBarrier(1, &b);
    }

    static bool IsDLSSLoaded()
    {
        bool loaded = false;
        sl::Result r = slIsFeatureLoaded(sl::kFeatureDLSS, loaded);
        return (r == sl::Result::eOk) && loaded;
    }

    static void ExtractCameraBasisFromInvView(const XMMATRIX& invV, sl::float3& pos, sl::float3& right, sl::float3& up, sl::float3& fwd)
    {
        XMFLOAT4X4 m{};
        XMStoreFloat4x4(&m, invV);

        pos   = { m._41, m._42, m._43 };
        right = { m._11, m._12, m._13 };
        up    = { m._21, m._22, m._23 };
        fwd   = { m._31, m._32, m._33 };
    }

    static void FillConstants_FromCameraCB(sl::Constants& c, const Camera::CBData& cb, UINT renderW, UINT renderH)
    {
        const XMMATRIX Vcur  = XMLoadFloat4x4(&cb.viewMatrix);
        const XMMATRIX Vprev = XMLoadFloat4x4(&cb.prevViewMatrix);

        const XMMATRIX invVcur = XMLoadFloat4x4(&cb.invViewMatrix);

        const XMMATRIX Pcur = XMLoadFloat4x4(&cb.noJitterProjectionMatrix);
        const XMMATRIX invPcur = XMMatrixInverse(nullptr, Pcur);

        static bool s_hasPrevNoJitterProj = false;
        static XMFLOAT4X4 s_prevNoJitterProj{};
        XMMATRIX Pprev = Pcur;

        bool resetHistory = false;

        if (s_hasPrevNoJitterProj)
        {
            Pprev = XMLoadFloat4x4(&s_prevNoJitterProj);
        }
        else
        {
            resetHistory = true;
        }

        const XMMATRIX viewToViewPrev = XMMatrixMultiply(Vprev, invVcur);

        const XMMATRIX clipToPrevClip = XMMatrixMultiply(XMMatrixMultiply(invPcur, viewToViewPrev), Pprev);
		XMFLOAT4X4 clipToPrevClipf; XMStoreFloat4x4(&clipToPrevClipf, clipToPrevClip);

        const XMMATRIX prevClipToClip = XMMatrixInverse(nullptr, clipToPrevClip);
		XMFLOAT4X4 prevClipToClipf; XMStoreFloat4x4(&prevClipToClipf, prevClipToClip);

        c.cameraViewToClip = std::bit_cast<sl::float4x4>(Pcur);
        c.clipToCameraView = std::bit_cast<sl::float4x4>(invPcur);
        c.clipToPrevClip   = std::bit_cast<sl::float4x4>(clipToPrevClipf);
        c.prevClipToClip   = std::bit_cast<sl::float4x4>(prevClipToClipf);

        c.jitterOffset =
        {
            cb.jitterNdc.x * 0.5f * (float)renderW,
            cb.jitterNdc.y * 0.5f * (float)renderH
        };

		c.mvecScale = { 1.0f / (float)renderW, 1.0f / (float)renderH };

        ExtractCameraBasisFromInvView(invVcur, c.cameraPos, c.cameraRight, c.cameraUp, c.cameraFwd);

        c.cameraPinholeOffset = { 0.0f, 0.0f };

        c.cameraNear = NearZ;
        c.cameraFar  = FarZ;
        c.cameraFOV = FOV;
        c.cameraAspectRatio = AspectRatio;

        c.depthInverted = sl::Boolean::eTrue;
        c.cameraMotionIncluded = sl::Boolean::eTrue;
        c.motionVectors3D = sl::Boolean::eFalse;
        c.motionVectorsJittered = sl::Boolean::eFalse;
        c.motionVectorsDilated = sl::Boolean::eFalse;
        c.orthographicProjection = sl::Boolean::eFalse;

        c.reset = resetHistory ? sl::Boolean::eTrue : sl::Boolean::eFalse;

        s_prevNoJitterProj = cb.noJitterProjectionMatrix;
        s_hasPrevNoJitterProj = true;
    }
} // namespace

bool DLSS::Initialize()
{
    if (!IsDLSSLoaded())
    {
        OutputDebugString(L"[DLSS] DLSS not loaded.\n");
        return false;
    }

    sl::DLSSOptimalSettings dlssSettings;
    sl::DLSSOptions dlssOptions;
    dlssOptions.mode = sl::DLSSMode::eMaxPerformance;
    dlssOptions.outputWidth = Scene::GetOutputWidth();
    dlssOptions.outputHeight = Scene::GetOutputHeight();
    if (SL_FAILED(result, slDLSSGetOptimalSettings(dlssOptions, dlssSettings))) return false;

    dlssOptions.sharpness = dlssSettings.optimalSharpness;

    if (SL_FAILED(result, slDLSSSetOptions(viewport, dlssOptions))) return false;

    FLOAT clearColor[4] = { 0, 0, 0, 0 };
    dlssTarget.Create(L"DLSSTarget", DX12::Renderer::GetDevice(), DXGI_FORMAT_R16G16B16A16_FLOAT, Scene::GetOutputWidth(), Scene::GetOutputHeight(), clearColor);
	DX12::Renderer::GetDescriptorHeap().Allocate(dlssTarget);

    return true;
}

DX12::RenderTarget& DLSS::Evaluate(UINT backBufferIndex, DX12::CommandList& commandList, DX12::RenderTarget& renderTarget)
{
	auto& cl = commandList;

	auto& depthStencil = Scene::GetDepthStencil();
	auto& motionVectorTarget = Scene::GetMotionVectorTarget();

    DX12::ResourceBarriers bs;
    bs += DX12::ResourceBarriers::Transition(renderTarget, D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE);
    bs += DX12::ResourceBarriers::Transition(dlssTarget, D3D12_RESOURCE_STATE_UNORDERED_ACCESS);
    bs += DX12::ResourceBarriers::Transition(motionVectorTarget, D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE);
    bs += DX12::ResourceBarriers::Transition(depthStencil, D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE);
    if (!bs.empty()) cl->ResourceBarrier(static_cast<UINT>(bs.size()), bs);

    sl::Resource colorIn = {sl::ResourceType::eTex2d, renderTarget, nullptr, nullptr, D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE };
    sl::Resource colorOut = {sl::ResourceType::eTex2d, dlssTarget, nullptr, nullptr, D3D12_RESOURCE_STATE_UNORDERED_ACCESS };
    sl::Resource mvec = {sl::ResourceType::eTex2d, motionVectorTarget, nullptr, nullptr, D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE};
    sl::Resource depth = { sl::ResourceType::eTex2d, depthStencil, nullptr, nullptr, D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE};

    sl::ResourceTag colorInTag = sl::ResourceTag {&colorIn, sl::kBufferTypeScalingInputColor, sl::ResourceLifecycle::eValidUntilPresent };
    sl::ResourceTag colorOutTag = sl::ResourceTag {&colorOut, sl::kBufferTypeScalingOutputColor, sl::ResourceLifecycle::eValidUntilPresent };
    sl::ResourceTag mvecTag = sl::ResourceTag {&mvec, sl::kBufferTypeMotionVectors, sl::ResourceLifecycle::eValidUntilPresent };
    sl::ResourceTag depthTag = sl::ResourceTag {&depth, sl::kBufferTypeDepth, sl::ResourceLifecycle::eValidUntilPresent };
    
    sl::FrameToken* currentFrame{};
    if(SL_FAILED(result, slGetNewFrameToken(currentFrame))) return renderTarget;

	sl::CommandBuffer* cmdList = reinterpret_cast<sl::CommandBuffer*>(static_cast<ID3D12GraphicsCommandList*>(cl));

    sl::ResourceTag inputs[] = { colorInTag, colorOutTag, mvecTag, depthTag };
	if (SL_FAILED(result, slSetTagForFrame(*currentFrame, viewport, inputs, _countof(inputs), cmdList))) return renderTarget;

    {
        sl::Constants c{};

        const UINT renderW = (UINT)renderTarget.GetWidth();
        const UINT renderH = (UINT)renderTarget.GetHeight();

        const auto& cb = Scene::GetCamera().GetCBData();

        FillConstants_FromCameraCB(c, cb, renderW, renderH);

        if (SL_FAILED(result, slSetConstants(c, *currentFrame, viewport))) return renderTarget;
    }

    const sl::BaseStructure* baseStructure[] = { &viewport };
    if (SL_FAILED(result, slEvaluateFeature(sl::kFeatureDLSS, *currentFrame, baseStructure, _countof(baseStructure), cmdList))) return renderTarget;

    return dlssTarget;
}
