#include "core/directx/DX12Struct.h"
#include "core/directx/DX12Resource.h"

void DX12::DescriptorRanges::AddOneDescriptor(D3D12_DESCRIPTOR_RANGE_TYPE rangeType, UINT baseShaderRegister)
{
	CD3DX12_DESCRIPTOR_RANGE range;
	range.Init(rangeType, 1, baseShaderRegister);
	structs.emplace_back(range);
}

void DX12::RootParameters::CreateAsDescriptorTableHasOneRange(DescriptorRanges& descriptorRanges)
{
	for (int i = 0; i < descriptorRanges.size(); ++i)
	{
		CD3DX12_ROOT_PARAMETER param;
		param.InitAsDescriptorTable(1, &descriptorRanges[i]);
		structs.emplace_back(param);
	}
}

void DX12::InputElements::Add(LPCSTR semanticName, UINT semanticIndex, DXGI_FORMAT format, UINT inputSlot, UINT instanceDataStepRate)
{
	D3D12_INPUT_CLASSIFICATION inputSlotClass;
	if (instanceDataStepRate == 0)
		inputSlotClass = D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA;
	else
		inputSlotClass = D3D12_INPUT_CLASSIFICATION_PER_INSTANCE_DATA;

	D3D12_INPUT_ELEMENT_DESC desc = {};
	desc.AlignedByteOffset = D3D12_APPEND_ALIGNED_ELEMENT;
	desc.Format = format;
	desc.InputSlot = inputSlot;
	desc.InputSlotClass = inputSlotClass;
	desc.InstanceDataStepRate = instanceDataStepRate;
	desc.SemanticIndex = semanticIndex;
	desc.SemanticName = semanticName;
	structs.emplace_back(desc);
}

void DX12::Viewports::Add(FLOAT width, FLOAT height, FLOAT TopLeftX, FLOAT TopLeftY)
{
	D3D12_VIEWPORT viewport;
	viewport.TopLeftX = TopLeftX;
	viewport.TopLeftY = TopLeftY;
	viewport.Width = width;
	viewport.Height = height;
	viewport.MinDepth = 0.0f;
	viewport.MaxDepth = 1.0f;
	structs.emplace_back(viewport);
}

void DX12::ScissorRects::Add(LONG right, LONG bottom, LONG left, LONG top)
{
	D3D12_RECT scissorRect;
	scissorRect.left = left;
	scissorRect.top = top;
	scissorRect.right = right;
	scissorRect.bottom = bottom;
	structs.emplace_back(scissorRect);
}

void DX12::StaticSamplers::Add(D3D12_FILTER filter, D3D12_TEXTURE_ADDRESS_MODE addressU, D3D12_TEXTURE_ADDRESS_MODE addressV, D3D12_TEXTURE_ADDRESS_MODE addressW, UINT shaderRegister, D3D12_SHADER_VISIBILITY visibility, D3D12_COMPARISON_FUNC comparisonFunc)
{
	D3D12_STATIC_SAMPLER_DESC samplerDesc = {};
	samplerDesc.AddressU = addressU;
	samplerDesc.AddressV = addressV;
	samplerDesc.AddressW = addressW;
	samplerDesc.BorderColor = D3D12_STATIC_BORDER_COLOR_OPAQUE_BLACK;
	samplerDesc.ComparisonFunc = comparisonFunc;
	samplerDesc.Filter = filter;
	samplerDesc.MaxAnisotropy = 16;
	samplerDesc.MaxLOD = D3D12_FLOAT32_MAX;
	samplerDesc.MinLOD = 0.0f;
	samplerDesc.MipLODBias = 0.0f;
	samplerDesc.ShaderRegister = shaderRegister;
	samplerDesc.RegisterSpace = 0;
	samplerDesc.ShaderVisibility = visibility;
	structs.emplace_back(samplerDesc);
}

DX12::ResourceBarriers DX12::ResourceBarriers::Transition(RenderTarget& resource, D3D12_RESOURCE_STATES stateAfter, UINT subresource)
{
	ResourceBarriers bs;
	if (subresource == D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES)
	{
		auto states = resource.GetStates();
		size_t size = states.size();

		if (size > 1)
		{
			bool b = std::all_of(states.begin() + 1, states.end(), [&](auto x) { return x == states.front(); });

			if (b)
			{
				auto stateBefore = states.front();
				if (stateBefore == stateAfter) return ResourceBarriers{};
				bs.structs.push_back(CD3DX12_RESOURCE_BARRIER::Transition(resource, stateBefore, stateAfter));
			}
			else
			{
				for (UINT i = 0; i < static_cast<UINT>(size); ++i)
				{
					auto stateBefore = states[i];
					if (stateBefore == stateAfter) continue;
					bs.structs.push_back(CD3DX12_RESOURCE_BARRIER::Transition(resource, stateBefore, stateAfter, i));
				}
			}
		}
		else
		{
			auto stateBefore = states.front();
			if (stateBefore == stateAfter) return ResourceBarriers{};
			bs.structs.push_back(CD3DX12_RESOURCE_BARRIER::Transition(resource, stateBefore, stateAfter));
		}
	}
	else
	{
		auto stateBefore = resource.GetState(subresource);
		if (stateBefore == stateAfter) return ResourceBarriers{};
		bs.structs.push_back(CD3DX12_RESOURCE_BARRIER::Transition(resource, stateBefore, stateAfter, subresource));
	}

	resource.SetStates(stateAfter, subresource);

	return bs;
}

DX12::ResourceBarriers DX12::ResourceBarriers::Transition(DepthStencil& resource, D3D12_RESOURCE_STATES stateAfter, UINT subresource)
{
	ResourceBarriers bs;
	if (subresource == D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES)
	{
		auto states = resource.GetStates();
		size_t size = states.size();

		if (size > 1)
		{
			bool b = std::all_of(states.begin() + 1, states.end(), [&](auto x) { return x == states.front(); });

			if (b)
			{
				auto stateBefore = states.front();
				if (stateBefore == stateAfter) return ResourceBarriers{};
				bs.structs.push_back(CD3DX12_RESOURCE_BARRIER::Transition(resource, stateBefore, stateAfter));
			}
			else
			{
				for (UINT i = 0; i < static_cast<UINT>(size); ++i)
				{
					auto stateBefore = states[i];
					if (stateBefore == stateAfter) continue;
					bs.structs.push_back(CD3DX12_RESOURCE_BARRIER::Transition(resource, stateBefore, stateAfter, i));
				}
			}
		}
		else
		{
			auto stateBefore = states.front();
			if (stateBefore == stateAfter) return ResourceBarriers{};
			bs.structs.push_back(CD3DX12_RESOURCE_BARRIER::Transition(resource, stateBefore, stateAfter));
		}
	}
	else
	{
		auto stateBefore = resource.GetState(subresource);
		if (stateBefore == stateAfter) return ResourceBarriers{};
		bs.structs.push_back(CD3DX12_RESOURCE_BARRIER::Transition(resource, stateBefore, stateAfter, subresource));
	}

	resource.SetStates(stateAfter, subresource);

	return bs;
}
