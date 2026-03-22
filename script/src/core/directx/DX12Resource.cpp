#include "core/directx/DX12Resource.h"

// ===== 標準ライブラリ =====
#include <algorithm>

bool DX12::RenderTarget::Create(LPCWSTR name, ID3D12Device* device, DXGI_FORMAT format, UINT64 width, UINT height, FLOAT clearColor[4], UINT16 mipLevels, UINT16 arraySize)
{
	CD3DX12_HEAP_PROPERTIES heapProp(D3D12_HEAP_TYPE_DEFAULT);
	CD3DX12_RESOURCE_DESC resDesc = CD3DX12_RESOURCE_DESC::Tex2D(
		format, width, height,
		arraySize, mipLevels,						// arraySize, mipLevels
		1U, 0U,										// sampleCount, sampleQuality
		D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET | D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS);	// flags
	D3D12_CLEAR_VALUE clearValue = CD3DX12_CLEAR_VALUE(resDesc.Format, clearColor);

	HRESULT hr = device->CreateCommittedResource(
		&heapProp,
		D3D12_HEAP_FLAG_NONE,
		&resDesc,
		D3D12_RESOURCE_STATE_RENDER_TARGET,
		&clearValue,
		IID_PPV_ARGS(ptr.ReleaseAndGetAddressOf())
	);

	if (FAILED(hr)) 
	{
		return false;
	}

	subresourceStates.resize(mipLevels, D3D12_RESOURCE_STATE_RENDER_TARGET);
	srvResourceDescriptorHeapIndices.resize(mipLevels);
	srvCPUHandles.resize(mipLevels);
	srvGPUHandles.resize(mipLevels);
	uavResourceDescriptorHeapIndices.resize(mipLevels);
	uavCPUHandles.resize(mipLevels);
	uavGPUHandles.resize(mipLevels);

	this->clearColor[0] = clearColor[0];
	this->clearColor[1] = clearColor[1];
	this->clearColor[2] = clearColor[2];
	this->clearColor[3] = clearColor[3];

	ptr->SetName(name);

	return true;
}
bool DX12::RenderTarget::Clone(RenderTarget& rt)
{
	D3D12_HEAP_PROPERTIES heapProp;
	rt->GetHeapProperties(&heapProp, nullptr);
	D3D12_RESOURCE_DESC resDesc = rt->GetDesc();
	resDesc.Flags |= D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET | D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS;
	
	ComPtr<ID3D12Device> device;
	rt->GetDevice(IID_PPV_ARGS(device.ReleaseAndGetAddressOf()));

	D3D12_CLEAR_VALUE clearValue = CD3DX12_CLEAR_VALUE(resDesc.Format, clearColor);
	HRESULT hr = device->CreateCommittedResource(
		&heapProp,
		D3D12_HEAP_FLAG_NONE,
		&resDesc,
		D3D12_RESOURCE_STATE_RENDER_TARGET,
		&clearValue,
		IID_PPV_ARGS(ptr.ReleaseAndGetAddressOf())
	);

	if (FAILED(hr)) {
		return false;
	}

	UINT16 mipLevels = resDesc.MipLevels;
	subresourceStates.resize(mipLevels, D3D12_RESOURCE_STATE_RENDER_TARGET);
	srvResourceDescriptorHeapIndices.resize(mipLevels);
	srvCPUHandles.resize(mipLevels);
	srvGPUHandles.resize(mipLevels);
	uavResourceDescriptorHeapIndices.resize(mipLevels);
	uavCPUHandles.resize(mipLevels);
	uavGPUHandles.resize(mipLevels);

	this->clearColor[0] = rt.clearColor[0];
	this->clearColor[1] = rt.clearColor[1];
	this->clearColor[2] = rt.clearColor[2];
	this->clearColor[3] = rt.clearColor[3];

	return true;
}

bool DX12::BackBuffer::Get(LPCWSTR name, IDXGISwapChain4* swapChain, UINT buffer)
{
	HRESULT hr = swapChain->GetBuffer(buffer, IID_PPV_ARGS(ptr.ReleaseAndGetAddressOf()));

	if (FAILED(hr)) {
		return false;
	}

	ptr->SetName(name);

	UINT16 mipLevels = ptr->GetDesc().MipLevels;
	subresourceStates.resize(mipLevels, D3D12_RESOURCE_STATE_COMMON);
	srvResourceDescriptorHeapIndices.resize(mipLevels);
	srvCPUHandles.resize(mipLevels);
	srvGPUHandles.resize(mipLevels);
	uavResourceDescriptorHeapIndices.resize(mipLevels);
	uavCPUHandles.resize(mipLevels);
	uavGPUHandles.resize(mipLevels);

	return true;
}

bool DX12::ConstantBufferBase::Initialize(ID3D12Device* device)
{
	CD3DX12_HEAP_PROPERTIES heapProperties(D3D12_HEAP_TYPE_UPLOAD);
	CD3DX12_RESOURCE_DESC resourceDesc = CD3DX12_RESOURCE_DESC::Buffer(BufferSize);

	for (UINT i = 0; i < BackBufferCount; ++i)
	{
		HRESULT hr = device->CreateCommittedResource(
			&heapProperties,
			D3D12_HEAP_FLAG_NONE,
			&resourceDesc,
			D3D12_RESOURCE_STATE_GENERIC_READ,
			nullptr,
			IID_PPV_ARGS(ptrs[i].ReleaseAndGetAddressOf())
		);

		if (FAILED(hr))
		{
			return false;
		}

		hr = ptrs[i]->Map(0, nullptr, reinterpret_cast<void**>(&mappeds[i]));

		if (FAILED(hr))
		{
			return false;
		}
	}

	return true;
}

bool DX12::DepthStencil::Create(LPCWSTR name, ID3D12Device* device, UINT64 width, UINT height, UINT16 arraySize, FLOAT clearColor)
{
	CD3DX12_HEAP_PROPERTIES heapProp(D3D12_HEAP_TYPE_DEFAULT);
	CD3DX12_RESOURCE_DESC resDesc = CD3DX12_RESOURCE_DESC::Tex2D(
		DXGI_FORMAT_R32_TYPELESS,						// typeless → DSV: D32_FLOAT / SRV: R32_FLOAT
		width,											// Width
		height,											// Height
		arraySize,										// arraySize
		1,												// mipLevels
		1,												// sampleCount
		0,												// sampleQuality
		D3D12_RESOURCE_FLAG_ALLOW_DEPTH_STENCIL			// flags
	);		
	CD3DX12_CLEAR_VALUE clearValue(DXGI_FORMAT_D32_FLOAT, clearColor, 0);
	HRESULT hr = device->CreateCommittedResource(
		&heapProp,
		D3D12_HEAP_FLAG_NONE,
		&resDesc,
		D3D12_RESOURCE_STATE_DEPTH_WRITE,
		&clearValue,
		IID_PPV_ARGS(ptr.ReleaseAndGetAddressOf())
	);

	if (FAILED(hr)) {
		return false;
	}

	subresourceStates.resize(arraySize, D3D12_RESOURCE_STATE_DEPTH_WRITE);

	ptr->SetName(name);

	return true;
}

bool DX12::DynamicShaderResourceBase::Initialize(ID3D12Device* device)
{
	CD3DX12_HEAP_PROPERTIES heapProp(D3D12_HEAP_TYPE_GPU_UPLOAD);
	CD3DX12_RESOURCE_DESC resDesc = CD3DX12_RESOURCE_DESC::Buffer(BufferSize);
	for (UINT i = 0; i < BackBufferCount; ++i)
	{
		HRESULT hr = device->CreateCommittedResource(
			&heapProp,
			D3D12_HEAP_FLAG_NONE,
			&resDesc,
			D3D12_RESOURCE_STATE_COMMON,
			nullptr,
			IID_PPV_ARGS(ptrs[i].GetAddressOf()));

		if (FAILED(hr))
		{
			return false;
		}

		hr = ptrs[i]->Map(0, nullptr, reinterpret_cast<void**>(&mappeds[i]));

		if (FAILED(hr))
		{
			return false;
		}
	}

	return true;
}

bool DX12::StaticShaderResourceBase::Initialize(ID3D12Device* device)
{
	CD3DX12_HEAP_PROPERTIES heapProp(D3D12_HEAP_TYPE_GPU_UPLOAD);
	CD3DX12_RESOURCE_DESC bufferDesc = CD3DX12_RESOURCE_DESC::Buffer(BufferSize);
	HRESULT hr = device->CreateCommittedResource(
		&heapProp,
		D3D12_HEAP_FLAG_NONE,
		&bufferDesc,
		D3D12_RESOURCE_STATE_COMMON,
		nullptr,
		IID_PPV_ARGS(ptr.ReleaseAndGetAddressOf())
	);

	if (FAILED(hr))
	{
		return false;
	}

	hr = ptr->Map(0, nullptr, reinterpret_cast<void**>(&mapped));

	if (FAILED(hr))
	{
		return false;
	}

	return true;
}

bool DX12::RWStructuredBufferBase::Initialize(ID3D12Device* device)
{
	auto heapDesc = CD3DX12_HEAP_DESC(BufferSize, D3D12_HEAP_TYPE_DEFAULT);

	HRESULT hr = device->CreateHeap(
		&heapDesc,
		IID_PPV_ARGS(heap.ReleaseAndGetAddressOf())
	);

	if (FAILED(hr))
	{
		return false;
	}

	return true;
}

bool DX12::VertexBufferBase::Initialize(ID3D12Device* device)
{
	CD3DX12_HEAP_PROPERTIES heapProp(D3D12_HEAP_TYPE_GPU_UPLOAD);
	CD3DX12_RESOURCE_DESC resDesc = CD3DX12_RESOURCE_DESC::Buffer(BufferSize);
	HRESULT hr = device->CreateCommittedResource(
		&heapProp,
		D3D12_HEAP_FLAG_NONE,
		&resDesc,
		D3D12_RESOURCE_STATE_COMMON,
		nullptr,
		IID_PPV_ARGS(ptr.ReleaseAndGetAddressOf())
	);

	if (FAILED(hr)) 
	{
		return false;
	}

	hr = ptr->Map(0, nullptr, reinterpret_cast<void**>(&mapped));

	if (FAILED(hr)) 
	{
		return false;
	}

	return true;
}

bool DX12::IndexBufferBase::Initialize(ID3D12Device* device)
{
	CD3DX12_HEAP_PROPERTIES heapProp(D3D12_HEAP_TYPE_GPU_UPLOAD);
	CD3DX12_RESOURCE_DESC resDesc = CD3DX12_RESOURCE_DESC::Buffer(BufferSize);
	HRESULT hr = device->CreateCommittedResource(
		&heapProp,
		D3D12_HEAP_FLAG_NONE,
		&resDesc,
		D3D12_RESOURCE_STATE_COMMON,
		nullptr,
		IID_PPV_ARGS(ptr.ReleaseAndGetAddressOf())
	);

	if (FAILED(hr)) 
	{
		return false;
	}

	hr = ptr->Map(0, nullptr, reinterpret_cast<void**>(&mapped));

	if (FAILED(hr)) 
	{
		return false;
	}

	return true;
}
