#pragma once

// ===== サードパーティ =====
#include <d3dx12.h>

namespace DX12
{
	class RenderTarget;
	class DepthStencil;

	template <typename T>
	class RWStructuredBuffer;

	template <typename T>
	class DX12Struct
	{
	protected:
		std::vector<T> structs;

	public:
		size_t size() const { return structs.size(); }
		bool empty() const { return structs.empty(); }
		decltype(auto) begin() const { return structs.begin(); }
		decltype(auto) end() const { return structs.end(); }
		std::vector<T> operator->() { return structs; }
		operator T* () { return structs.data(); }
		operator const T* () const { return structs.data(); }
		void operator+=(const DX12Struct<T>& other)
		{
			structs.insert(structs.end(), other.begin(), other.end());
		}
	};

	class ResourceBarriers : public DX12Struct<D3D12_RESOURCE_BARRIER>
	{
	public:
		static ResourceBarriers Transition(RenderTarget& resource, D3D12_RESOURCE_STATES stateAfter, UINT subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES);
		static ResourceBarriers Transition(DepthStencil& resource, D3D12_RESOURCE_STATES stateAfter, UINT subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES);

		template <typename T>
		static ResourceBarriers Transition(RWStructuredBuffer<T>& resouce, D3D12_RESOURCE_STATES stateAfter);
	};

	//構造体
	class DescriptorRanges : public DX12Struct<D3D12_DESCRIPTOR_RANGE>
	{
	public:
		void AddOneDescriptor(D3D12_DESCRIPTOR_RANGE_TYPE rangeType, UINT baseShaderRegister);
	};

	class RootParameters : public DX12Struct<D3D12_ROOT_PARAMETER>
	{
	public:
		void CreateAsDescriptorTableHasOneRange(DescriptorRanges& descriptorRanges);

		void CreateAsConstants(UINT shaderRegister, UINT num32BitValues)
		{
			CD3DX12_ROOT_PARAMETER param;
			param.InitAsConstants(num32BitValues, shaderRegister);
			structs.emplace_back(param);
		}

		void CreateAsRootCBV(UINT shaderRegister, D3D12_SHADER_VISIBILITY visibility = D3D12_SHADER_VISIBILITY_ALL)
		{
			CD3DX12_ROOT_PARAMETER param;
			param.InitAsConstantBufferView(shaderRegister, 0, visibility);
			structs.emplace_back(param);
		}

		void CreateAsRootSRV(UINT shaderRegister, D3D12_SHADER_VISIBILITY visibility = D3D12_SHADER_VISIBILITY_ALL)
		{
			CD3DX12_ROOT_PARAMETER param;
			param.InitAsShaderResourceView(shaderRegister, 0, visibility);
			structs.emplace_back(param);
		}

		void CreateAsRootUAV(UINT shaderRegister, D3D12_SHADER_VISIBILITY visibility = D3D12_SHADER_VISIBILITY_ALL)
		{
			CD3DX12_ROOT_PARAMETER param;
			param.InitAsUnorderedAccessView(shaderRegister, 0, visibility);
			structs.emplace_back(param);
		}
	};


	class InputElements : public DX12Struct<D3D12_INPUT_ELEMENT_DESC>
	{
	public:
		void Add(LPCSTR semanticName, UINT semanticIndex, DXGI_FORMAT format, UINT inputSlot = 0, UINT instanceDataStepRate = 0);
	};

	class Viewports : public DX12Struct<D3D12_VIEWPORT>
	{
	public:
		void Add(FLOAT width, FLOAT height, FLOAT TopLeftX = 0, FLOAT TopLeftY = 0);
	};

	class ScissorRects : public DX12Struct<D3D12_RECT>
	{
	public:
		void Add(LONG right, LONG bottom, LONG left = 0, LONG top = 0);
	};

	class StaticSamplers : public DX12Struct<D3D12_STATIC_SAMPLER_DESC>
	{
	public:
		static StaticSamplers null() { return StaticSamplers{}; }
		void Add(
			D3D12_FILTER filter,
			D3D12_TEXTURE_ADDRESS_MODE addressU,
			D3D12_TEXTURE_ADDRESS_MODE addressV,
			D3D12_TEXTURE_ADDRESS_MODE addressW,
			UINT shaderRegister,
			D3D12_SHADER_VISIBILITY visibility = D3D12_SHADER_VISIBILITY_ALL,
			D3D12_COMPARISON_FUNC comparisonFunc = D3D12_COMPARISON_FUNC_LESS_EQUAL
		);
	};

}

#include "core/directx/DX12Struct.inl"