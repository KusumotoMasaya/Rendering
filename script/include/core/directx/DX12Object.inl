#include "DX12Object.h"
template<typename T>
inline bool DX12::DescriptorHeap::Allocate(DynamicShaderResource<T>& dsr)
{
	if (offset + BackBufferCount >= descSize) return false;

	UINT size = dsr.stride == 0 ? sizeof(T) : dsr.stride;

	D3D12_SHADER_RESOURCE_VIEW_DESC srvDesc = {};
	srvDesc.Buffer.Flags = D3D12_BUFFER_SRV_FLAG_NONE;
	srvDesc.Format = DXGI_FORMAT_UNKNOWN;
	srvDesc.ViewDimension = D3D12_SRV_DIMENSION_BUFFER;
	srvDesc.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
	srvDesc.Buffer.StructureByteStride = size;
	srvDesc.Buffer.NumElements = dsr.numElements;
	srvDesc.Buffer.FirstElement = dsr.byteOffset / size;

	ComPtr<ID3D12Device> device;
	ptr->GetDevice(IID_PPV_ARGS(device.ReleaseAndGetAddressOf()));

	for (UINT i = 0; i < BackBufferCount; ++i)
	{
		device->CreateShaderResourceView(
			dsr.ptrs[i].Get(),
			&srvDesc,
			CD3DX12_CPU_DESCRIPTOR_HANDLE(startCPUHandle, offset, incSize));
		dsr.resourceDescriptorHeapIndices[i] = offset++;
	}

	return true;
}

template<typename T>
inline bool DX12::DescriptorHeap::Allocate(StaticShaderResource<T>& ssr)
{
	if (offset >= static_cast<INT>(descSize)) return false;

	D3D12_SHADER_RESOURCE_VIEW_DESC srvDesc = {};
	srvDesc.Buffer.Flags = D3D12_BUFFER_SRV_FLAG_NONE;
	srvDesc.Format = DXGI_FORMAT_UNKNOWN;
	srvDesc.ViewDimension = D3D12_SRV_DIMENSION_BUFFER;
	srvDesc.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
	srvDesc.Buffer.StructureByteStride = sizeof(T);
	srvDesc.Buffer.NumElements = ssr.numElements;
	srvDesc.Buffer.FirstElement = ssr.byteOffset / sizeof(T);

	ComPtr<ID3D12Device> device;
	ptr->GetDevice(IID_PPV_ARGS(device.ReleaseAndGetAddressOf()));

	device->CreateShaderResourceView(
		ssr.ptr.Get(),
		&srvDesc,
		CD3DX12_CPU_DESCRIPTOR_HANDLE(startCPUHandle, offset, incSize));

	ssr.resourceDescriptorHeapIndex = offset++;

	return true;
}

template<typename T>
inline bool DX12::DescriptorHeap::Allocate(AppendStructuredBuffer<T>& aur)
{
	const INT requiredDescriptors = aur.usesCounter ? 4 : 2;
	if (offset + requiredDescriptors > static_cast<INT>(descSize)) return false;

	D3D12_SHADER_RESOURCE_VIEW_DESC srvDesc = {};
	srvDesc.ViewDimension = D3D12_SRV_DIMENSION_BUFFER;
	srvDesc.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
	if (aur.isRaw)
	{
		srvDesc.Format = DXGI_FORMAT_R32_TYPELESS;
		srvDesc.Buffer.Flags = D3D12_BUFFER_SRV_FLAG_RAW;
		srvDesc.Buffer.StructureByteStride = 0;
		srvDesc.Buffer.NumElements = aur.numElements;
		srvDesc.Buffer.FirstElement = 0;
	}
	else
	{
		srvDesc.Format = DXGI_FORMAT_UNKNOWN;
		srvDesc.Buffer.Flags = D3D12_BUFFER_SRV_FLAG_NONE;
		srvDesc.Buffer.StructureByteStride = sizeof(T);
		srvDesc.Buffer.NumElements = aur.numElements;
		srvDesc.Buffer.FirstElement = 0;
	}

	D3D12_UNORDERED_ACCESS_VIEW_DESC uavDesc = {};
	uavDesc.ViewDimension = D3D12_UAV_DIMENSION_BUFFER;
	if (aur.isRaw)
	{
		uavDesc.Format = DXGI_FORMAT_R32_TYPELESS;
		uavDesc.Buffer.Flags = D3D12_BUFFER_UAV_FLAG_RAW;
		uavDesc.Buffer.StructureByteStride = 0;
		uavDesc.Buffer.NumElements = aur.numElements;
		uavDesc.Buffer.FirstElement = 0;
	}
	else
	{
		uavDesc.Format = DXGI_FORMAT_UNKNOWN;
		uavDesc.Buffer.Flags = D3D12_BUFFER_UAV_FLAG_NONE;
		uavDesc.Buffer.StructureByteStride = sizeof(T);
		uavDesc.Buffer.NumElements = aur.numElements;
		uavDesc.Buffer.FirstElement = 0;
	}

	ComPtr<ID3D12Device> device;
	ptr->GetDevice(IID_PPV_ARGS(device.ReleaseAndGetAddressOf()));

	aur.srvCPUHandle = CD3DX12_CPU_DESCRIPTOR_HANDLE(startCPUHandle, offset, incSize);
	aur.srvGPUHandle = CD3DX12_GPU_DESCRIPTOR_HANDLE(startGPUHandle, offset, incSize);
	aur.srvResourceDescriptorHeapIndex = offset++;
	device->CreateShaderResourceView(
		aur.buffer.Get(),
		&srvDesc,
		aur.srvCPUHandle);

	aur.uavCPUHandle = CD3DX12_CPU_DESCRIPTOR_HANDLE(startCPUHandle, offset, incSize);
	aur.uavGPUHandle = CD3DX12_GPU_DESCRIPTOR_HANDLE(startGPUHandle, offset, incSize);
	aur.uavResourceDescriptorHeapIndex = offset++;
	device->CreateUnorderedAccessView(
		aur.buffer.Get(),
		aur.usesCounter ? aur.counter.Get() : nullptr,
		&uavDesc,
		aur.uavCPUHandle);

	if (aur.usesCounter)
	{
		D3D12_SHADER_RESOURCE_VIEW_DESC counterSrvDesc = {};
		counterSrvDesc.Format = DXGI_FORMAT_R32_TYPELESS;
		counterSrvDesc.ViewDimension = D3D12_SRV_DIMENSION_BUFFER;
		counterSrvDesc.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
		counterSrvDesc.Buffer.Flags = D3D12_BUFFER_SRV_FLAG_RAW;
		counterSrvDesc.Buffer.StructureByteStride = 0;
		counterSrvDesc.Buffer.NumElements = 1;
		counterSrvDesc.Buffer.FirstElement = 0;

		D3D12_UNORDERED_ACCESS_VIEW_DESC counterUavDesc = {};
		counterUavDesc.Format = DXGI_FORMAT_R32_TYPELESS;
		counterUavDesc.ViewDimension = D3D12_UAV_DIMENSION_BUFFER;
		counterUavDesc.Buffer.FirstElement = 0;
		counterUavDesc.Buffer.NumElements = 1;
		counterUavDesc.Buffer.StructureByteStride = 0;
		counterUavDesc.Buffer.Flags = D3D12_BUFFER_UAV_FLAG_RAW;

		aur.counterSrvCPUHandle = CD3DX12_CPU_DESCRIPTOR_HANDLE(startCPUHandle, offset, incSize);
		aur.counterSrvGPUHandle = CD3DX12_GPU_DESCRIPTOR_HANDLE(startGPUHandle, offset, incSize);
		aur.counterSrvResourceDescriptorHeapIndex = offset++;
		device->CreateShaderResourceView(
			aur.counter.Get(),
			&counterSrvDesc,
			aur.counterSrvCPUHandle);

		aur.counterUavCPUHandle = CD3DX12_CPU_DESCRIPTOR_HANDLE(startCPUHandle, offset, incSize);
		aur.counterUavGPUHandle = CD3DX12_GPU_DESCRIPTOR_HANDLE(startGPUHandle, offset, incSize);
		aur.counterUavResourceDescriptorHeapIndex = offset++;
		device->CreateUnorderedAccessView(
			aur.counter.Get(),
			nullptr,
			&counterUavDesc,
			aur.counterUavCPUHandle);
	}

	return true;
}

template<typename T>
inline bool DX12::DescriptorHeap::Allocate(RWStructuredBuffer<T>& rwsr)
{
	// SRV 1個 + UAV 1個分確保できるか確認
	if (offset + 2 > static_cast<INT>(descSize)) return false;

	D3D12_SHADER_RESOURCE_VIEW_DESC srvDesc = {};
	srvDesc.Format = DXGI_FORMAT_UNKNOWN;
	srvDesc.ViewDimension = D3D12_SRV_DIMENSION_BUFFER;
	srvDesc.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
	srvDesc.Buffer.Flags = D3D12_BUFFER_SRV_FLAG_NONE;
	srvDesc.Buffer.StructureByteStride = sizeof(T);
	srvDesc.Buffer.NumElements = rwsr.numElements;
	srvDesc.Buffer.FirstElement = 0;

	D3D12_UNORDERED_ACCESS_VIEW_DESC uavDesc = {};
	uavDesc.Buffer.NumElements = rwsr.numElements;
	uavDesc.Buffer.StructureByteStride = sizeof(T);
	uavDesc.Buffer.FirstElement = 0;
	uavDesc.Buffer.Flags = D3D12_BUFFER_UAV_FLAG_NONE;
	uavDesc.Format = DXGI_FORMAT_UNKNOWN;
	uavDesc.ViewDimension = D3D12_UAV_DIMENSION_BUFFER;

	ComPtr<ID3D12Device> device;
	ptr->GetDevice(IID_PPV_ARGS(device.ReleaseAndGetAddressOf()));

	device->CreateShaderResourceView(
		rwsr.ptr.Get(),
		&srvDesc,
		CD3DX12_CPU_DESCRIPTOR_HANDLE(startCPUHandle, offset, incSize));
	rwsr.srvResourceDescriptorHeapIndex = offset++;

	device->CreateUnorderedAccessView(
		rwsr.ptr.Get(),
		nullptr,
		&uavDesc,
		CD3DX12_CPU_DESCRIPTOR_HANDLE(startCPUHandle, offset, incSize));
	rwsr.uavResourceDescriptorHeapIndex = offset++;

	return true;
}

template <typename T>
bool DX12::DescriptorHeap::Allocate(ConstantBuffer<T>& cb)
{
	if (offset + BackBufferCount > static_cast<INT>(descSize)) return false;

	D3D12_CONSTANT_BUFFER_VIEW_DESC cbvDesc = {};
	cbvDesc.SizeInBytes = cb.sizeInBytes;

	ComPtr<ID3D12Device> device;
	ptr->GetDevice(IID_PPV_ARGS(device.ReleaseAndGetAddressOf()));

	for (UINT i = 0; i < BackBufferCount; ++i)
	{
		cbvDesc.BufferLocation = cb.ptrs[i]->GetGPUVirtualAddress() + cb.byteOffset;

		device->CreateConstantBufferView(
			&cbvDesc,
			CD3DX12_CPU_DESCRIPTOR_HANDLE(startCPUHandle, offset, incSize)
		);

		cb.resourceDescriptorHeapIndices[i] = offset++;
	}

	return true;
}
