template <typename T>
bool DX12::ConstantBuffer<T>::Create(ID3D12Device* device)
{
	constexpr auto Align = [](size_t byteSize, size_t alignment) noexcept
	{
		return static_cast<UINT>((byteSize + alignment - 1) & ~(alignment - 1));
	};

	sizeInBytes = Align(sizeof(T), D3D12_CONSTANT_BUFFER_DATA_PLACEMENT_ALIGNMENT);

	if (byteCounter + sizeInBytes > BufferSize)
	{
		assert("Constant buffer size exceeded maximum limit.");
		return false;
	}

	byteOffset = std::exchange(byteCounter, byteCounter + sizeInBytes);
	for (auto& index : resourceDescriptorHeapIndices)
	{
		index = UINT_MAX;
	}

	return true;
}

template<typename T>
inline bool DX12::RWStructuredBuffer<T>::Create(UINT numElements)
{
	ComPtr<ID3D12Device> device;
	heap->GetDevice(IID_PPV_ARGS(&device));

	auto resDesc = CD3DX12_RESOURCE_DESC::Buffer(numElements * sizeof(T), D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS);
	auto allocInfo = device->GetResourceAllocationInfo(
		0,
		1,
		&resDesc
	);
	
	auto AlignUp = [](UINT64 v, UINT64 a) { return (v + (a - 1)) & ~(a - 1); };
	offset = AlignUp(offset, allocInfo.Alignment);

	if (offset + allocInfo.SizeInBytes > BufferSize)
	{
		return false;
	}

	HRESULT hr = device->CreatePlacedResource(
		heap.Get(),
		offset,
		&resDesc,
		state,
		nullptr,
		IID_PPV_ARGS(ptr.ReleaseAndGetAddressOf())
	);

	if (FAILED(hr))
	{
		return false;
	}

	this->numElements = numElements;
	offset += allocInfo.SizeInBytes;
	
	return true;
}

template <typename T>
bool DX12::DynamicShaderResource<T>::Create(UINT numElements, UINT stride)
{
	UINT size = stride == 0 ? sizeof(T) : stride;
	if (byteCounter + numElements * size > BufferSize)
	{
		return false;
	}

	if (size_t padding = (size - (byteCounter % size)) % size; padding > 0)
	{
		for (UINT i = 0; i < BackBufferCount; ++i)
		{
			std::memset(mappeds[i] + byteCounter, 0, padding);
		}
		byteCounter += padding;
	}

	this->stride = stride;
	this->numElements = numElements;
	data.resize(numElements);
	byteOffset = std::exchange(byteCounter, byteCounter + numElements * size);

	return true;
}

template <typename T>
bool DX12::StaticShaderResource<T>::Create(UINT numElements)
{
	if (byteCounter + numElements * sizeof(T) > BufferSize)
	{
		return false;
	}

	size_t tSize = sizeof(T);
	if (size_t padding = (tSize - (byteCounter % tSize)) % tSize; padding > 0)
	{
		std::memset(mapped + byteCounter, 0, padding);
		byteCounter += padding;
	}

	this->numElements = numElements;
	byteOffset = std::exchange(byteCounter, byteCounter + numElements * tSize);
	elementOffset = 0;

	return true;
}

template <typename T>
bool DX12::AppendStructuredBuffer<T>::Create(ID3D12Device* device, UINT numElements, bool useCounter, bool raw)
{
	this->numElements = numElements;
	usesCounter = useCounter;
	isRaw = raw;

	const UINT elementStride = raw ? sizeof(UINT) : sizeof(T);
	const UINT64 bufferSize = static_cast<UINT64>(numElements) * elementStride;

	CD3DX12_HEAP_PROPERTIES heapProperties(D3D12_HEAP_TYPE_DEFAULT);
	CD3DX12_RESOURCE_DESC resourceDesc = CD3DX12_RESOURCE_DESC::Buffer(bufferSize, D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS);

	HRESULT hr = device->CreateCommittedResource(
		&heapProperties,
		D3D12_HEAP_FLAG_NONE,
		&resourceDesc,
		D3D12_RESOURCE_STATE_COMMON,
		nullptr,
		IID_PPV_ARGS(buffer.ReleaseAndGetAddressOf())
	);

	if (FAILED(hr))
	{
		return false;
	}

	if (usesCounter)
	{
		CD3DX12_RESOURCE_DESC counterDesc = CD3DX12_RESOURCE_DESC::Buffer(sizeof(UINT), D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS);
		hr = device->CreateCommittedResource(
			&heapProperties,
			D3D12_HEAP_FLAG_NONE,
			&counterDesc,
			D3D12_RESOURCE_STATE_COMMON,
			nullptr,
			IID_PPV_ARGS(counter.ReleaseAndGetAddressOf())
		);

		if (FAILED(hr))
		{
			return false;
		}
	}

	return true;
}

template <typename T>
bool DX12::VertexBuffer<T>::Create(UINT size)
{
	UINT strideInBytes = sizeof(T);
	UINT sizeInBytes = strideInBytes * size;

	if (byteCounter + sizeInBytes > BufferSize)
	{
		return false;
	}

	this->size = size;
	byteOffset = std::exchange(byteCounter, byteCounter + sizeInBytes);

	view.BufferLocation = ptr->GetGPUVirtualAddress() + byteOffset;
	view.SizeInBytes = sizeInBytes;
	view.StrideInBytes = strideInBytes;

	return true;
}

template <typename T>
bool DX12::IndexBuffer<T>::Create(ID3D12Device* device, UINT size)
{
	UINT strideInBytes = sizeof(T);
	UINT sizeInBytes = strideInBytes * size;

	if (byteCounter + sizeInBytes > BufferSize)
	{
		return false;
	}

	this->size = size;
	byteOffset = std::exchange(byteCounter, byteCounter + sizeInBytes);

	view.BufferLocation = ptr->GetGPUVirtualAddress() + byteOffset;
	view.SizeInBytes = sizeInBytes;
	if (strideInBytes == 2)
		view.Format = DXGI_FORMAT_R16_UINT;
	else if (strideInBytes == 4)
		view.Format = DXGI_FORMAT_R32_UINT;
	else
		assert("DX12::IndexBuffer<T>::Create　インデックスのサイズが大きすぎます。");

	return true;
}
