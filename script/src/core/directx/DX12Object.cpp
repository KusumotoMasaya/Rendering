#include "core/directx/DX12Object.h"

// ===== 標準ライブラリ =====
#include <mutex>

bool DX12::Device::Create()
{
	HRESULT hr = D3D12CreateDevice(
		nullptr,
		D3D_FEATURE_LEVEL_12_1,
		IID_PPV_ARGS(ptr.ReleaseAndGetAddressOf())
	);

	if (FAILED(hr)) {
		return false;
	}

	return true;
}

bool DX12::InfoQueue::Create(ID3D12Device* device)
{
	HRESULT hr = device->QueryInterface(
		IID_PPV_ARGS(ptr.ReleaseAndGetAddressOf())
	);

	if (FAILED(hr)) {
		return false;
	}

	return true;
}

bool DX12::InfoQueue::Register(D3D12MessageFunc callBackFunc)
{
	DWORD callbackCookie = 0;
	HRESULT hr = ptr->RegisterMessageCallback(
		callBackFunc,
		D3D12_MESSAGE_CALLBACK_FLAG_NONE,
		nullptr,
		&callbackCookie
	);

	if (FAILED(hr)) {
		return false;
	}

	return true;
}

bool DX12::CommandAllocator::Create(LPCWSTR name, ID3D12Device* device, D3D12_COMMAND_LIST_TYPE type)
{
	HRESULT hr = device->CreateCommandAllocator(
		type,
		IID_PPV_ARGS(ptr.ReleaseAndGetAddressOf())
	);

	if (FAILED(hr)) {
		return false;
	}

	ptr->SetName(name);

	return true;
}

bool DX12::CommandList::Create(LPCWSTR name, ID3D12Device* device, ID3D12CommandAllocator* commandAllocator, D3D12_COMMAND_LIST_TYPE type)
{
	HRESULT hr = device->CreateCommandList(
		0,
		type,
		commandAllocator,
		nullptr,
		IID_PPV_ARGS(ptr.ReleaseAndGetAddressOf())
	);

	if (FAILED(hr)) {
		return false;
	}

	ptr->SetName(name);

	return true;
}

bool DX12::CommandList::Create1(LPCWSTR name, ID3D12Device4* device, D3D12_COMMAND_LIST_TYPE type)
{
	HRESULT hr = device->CreateCommandList1(
		0,
		type,
		D3D12_COMMAND_LIST_FLAG_NONE,
		IID_PPV_ARGS(ptr.ReleaseAndGetAddressOf())
	);

	if (FAILED(hr)) {
		return false;
	}

	ptr->SetName(name);

	return true;
}

bool DX12::DebugLayer::Create()
{
	HRESULT hr = D3D12GetDebugInterface(
		IID_PPV_ARGS(ptr.ReleaseAndGetAddressOf())
	);

	if (FAILED(hr)) {
		return false;
	}

	return true;
}

bool DX12::DebugLayer::Enable()
{
	if (!ptr)
		return false;

	ptr->EnableDebugLayer();
	ptr->SetEnableAutoName(TRUE);
	ptr->SetEnableGPUBasedValidation(FALSE);
	ptr->SetEnableSynchronizedCommandQueueValidation(TRUE);

	return true;
}

bool DX12::Factory::Create()
{
	HRESULT hr = CreateDXGIFactory2(
		DXGI_CREATE_FACTORY_DEBUG,
		IID_PPV_ARGS(ptr.ReleaseAndGetAddressOf())
	);

	if (FAILED(hr)) {
		return false;
	}

	return true;
}

bool DX12::CommandQueue::Create(LPCWSTR name, ID3D12Device* device, D3D12_COMMAND_LIST_TYPE type)
{
	//コマンドキュー構造体
	D3D12_COMMAND_QUEUE_DESC desc = {};
	desc.Flags = D3D12_COMMAND_QUEUE_FLAG_NONE;
	desc.NodeMask = 0;
	desc.Priority = D3D12_COMMAND_QUEUE_PRIORITY_NORMAL;
	desc.Type = type;

	HRESULT hr = device->CreateCommandQueue(
		&desc,
		IID_PPV_ARGS(ptr.ReleaseAndGetAddressOf())
	);

	if (FAILED(hr)) {
		return false;
	}

	// フェンスの作成
	if (!fence.Create(device)) return false;

	for (UINT i = 0; i < BackBufferCount; ++i) {
		fenceValues[i] = 0;
	}

	// イベントの作成
	if (event = CreateEventEx(nullptr, nullptr, 0, EVENT_ALL_ACCESS); !event) return false;

	ptr->SetName(name);

	return true;
}

void DX12::CommandQueue::Submit(UINT backBufferIndex, CommandList& commandList)
{
	std::lock_guard<std::mutex> lock(mtx);  // ロックの取得
	commandLists[backBufferIndex].emplace_back(commandList.Get());
}

bool DX12::CommandQueue::Execute(UINT backBufferIndex)
{
	std::lock_guard<std::mutex> lock(mtx);  // ロックの取得
	if (commandLists[backBufferIndex].empty()) 
		return true;

	std::vector<ID3D12CommandList*> commandListPtrs;
	for (const auto& cmdList : commandLists[backBufferIndex]) {
		commandListPtrs.emplace_back(cmdList.Get());
	}

	//コマンドキューにコマンドリストを追加
	ptr->ExecuteCommandLists(
		static_cast<UINT>(commandListPtrs.size()),
		commandListPtrs.data()
	);

	UINT64 value = ++nextFenceValue;
	HRESULT hr = ptr->Signal(fence, value);
	if (FAILED(hr)) {
		return false;
	}

	fenceValues[backBufferIndex] = value;

	commandLists[backBufferIndex].clear();

	return true;
}

bool DX12::CommandQueue::WaitForFrame(UINT backBufferIndex)
{
	UINT64 currentValue = fenceValues[backBufferIndex];
	if (fence->GetCompletedValue() < currentValue)
	{
		if (FAILED(fence->SetEventOnCompletion(currentValue, event))) return false;

		// イベントを待機
		WaitForSingleObject(event, INFINITE);
	}

	return true;
}

bool DX12::CommandQueue::Flash()
{
	std::lock_guard<std::mutex> lock(mtx);  // ロックの取得
	flashValue = ++nextFenceValue;
	HRESULT hr = ptr->Signal(fence, flashValue);
	if (FAILED(hr)) {
		return false;
	}
	return true;
}

bool DX12::CommandQueue::WaitForFlash()
{
	if (fence->GetCompletedValue() < flashValue) {
		if (FAILED(fence->SetEventOnCompletion(flashValue, event))) 
			return false;
		WaitForSingleObject(event, INFINITE);
	}
	return true;
}

bool DX12::CommandQueue::WaitForExecute()
{
	// 現在のフェンス値を取得
	UINT64 targetValue = nextFenceValue + 1;

	// すでに完了済みなら何もしない
	if (fence->GetCompletedValue() >= targetValue)
		return true;

	// 完了時にイベントを発火させる
	if (FAILED(fence->SetEventOnCompletion(targetValue, event)))
		return false;

	// イベントが来るまで待つ
	WaitForSingleObject(event, INFINITE);

	return true;
}


bool DX12::DescriptorHeap::Create(ID3D12Device* device, D3D12_DESCRIPTOR_HEAP_TYPE Type, UINT NumDescriptors, D3D12_DESCRIPTOR_HEAP_FLAGS Flags)
{
	D3D12_DESCRIPTOR_HEAP_DESC descHeapDesc = {};
	descHeapDesc.Flags = Flags;
	descHeapDesc.NodeMask = 0;
	descHeapDesc.NumDescriptors = NumDescriptors;
	descHeapDesc.Type = Type;

	HRESULT hr = device->CreateDescriptorHeap(
		&descHeapDesc,
		IID_PPV_ARGS(ptr.ReleaseAndGetAddressOf())
	);

	if (FAILED(hr)) {
		return false;
	}

	type = Type;
	descSize = NumDescriptors;
	incSize = device->GetDescriptorHandleIncrementSize(Type);
	startCPUHandle = ptr->GetCPUDescriptorHandleForHeapStart();
	if (Flags == D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE)
		startGPUHandle = ptr->GetGPUDescriptorHandleForHeapStart();

	return true;
}

bool DX12::DescriptorHeap::Allocate(Texture& at)
{
	// descSize は「ディスクリプタ数」である前提
	if (offset >= static_cast<INT>(descSize) || at.gpuHandle.ptr != 0) return false;

	ID3D12Resource* tex = at;
	if (!tex) return false;

	const D3D12_RESOURCE_DESC rd = tex->GetDesc();

	D3D12_SHADER_RESOURCE_VIEW_DESC srvDesc = {};
	srvDesc.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
	srvDesc.Format = rd.Format;

	const UINT mipLevels = static_cast<UINT>(rd.MipLevels);
	const UINT16 doa = rd.DepthOrArraySize; // 2D/1D: arraySize, 3D: depth
	const bool isMSAA = (rd.SampleDesc.Count > 1);

	auto SetCommonMip = [&](auto& view)
	{
		view.MostDetailedMip = 0;
		view.MipLevels = mipLevels;
		view.ResourceMinLODClamp = 0.0f;
	};

	switch (rd.Dimension)
	{
	case D3D12_RESOURCE_DIMENSION_TEXTURE1D:
	{
		const UINT arraySize = static_cast<UINT>(doa);

		if (arraySize > 1)
		{
			srvDesc.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE1DARRAY;
			srvDesc.Texture1DArray.MostDetailedMip = 0;
			srvDesc.Texture1DArray.MipLevels = mipLevels;
			srvDesc.Texture1DArray.FirstArraySlice = 0;
			srvDesc.Texture1DArray.ArraySize = arraySize;
			srvDesc.Texture1DArray.ResourceMinLODClamp = 0.0f;
		}
		else
		{
			srvDesc.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE1D;
			srvDesc.Texture1D.MostDetailedMip = 0;
			srvDesc.Texture1D.MipLevels = mipLevels;
			srvDesc.Texture1D.ResourceMinLODClamp = 0.0f;
		}
		break;
	}

	case D3D12_RESOURCE_DIMENSION_TEXTURE2D:
	{
		const UINT arraySize = static_cast<UINT>(doa);

		if (isMSAA)
		{
			if (arraySize > 1)
			{
				srvDesc.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2DMSARRAY;
				srvDesc.Texture2DMSArray.FirstArraySlice = 0;
				srvDesc.Texture2DMSArray.ArraySize = arraySize;
			}
			else
			{
				srvDesc.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2DMS;
			}
			break;
		}

		const bool looksCube =
			(arraySize == 6) &&
			(rd.Width == rd.Height);


		if (looksCube)
		{
			srvDesc.ViewDimension = D3D12_SRV_DIMENSION_TEXTURECUBE;
			srvDesc.TextureCube.MostDetailedMip = 0;
			srvDesc.TextureCube.MipLevels = mipLevels;
			srvDesc.TextureCube.ResourceMinLODClamp = 0.0f;
		}
		else if (arraySize > 1)
		{
			srvDesc.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2DARRAY;
			srvDesc.Texture2DArray.MostDetailedMip = 0;
			srvDesc.Texture2DArray.MipLevels = mipLevels;
			srvDesc.Texture2DArray.FirstArraySlice = 0;
			srvDesc.Texture2DArray.ArraySize = arraySize;
			srvDesc.Texture2DArray.PlaneSlice = 0;
			srvDesc.Texture2DArray.ResourceMinLODClamp = 0.0f;
		}
		else
		{
			srvDesc.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2D;
			srvDesc.Texture2D.MostDetailedMip = 0;
			srvDesc.Texture2D.MipLevels = mipLevels;
			srvDesc.Texture2D.PlaneSlice = 0;
			srvDesc.Texture2D.ResourceMinLODClamp = 0.0f;
		}
		break;
	}

	case D3D12_RESOURCE_DIMENSION_TEXTURE3D:
	{
		srvDesc.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE3D;
		srvDesc.Texture3D.MostDetailedMip = 0;
		srvDesc.Texture3D.MipLevels = mipLevels;
		srvDesc.Texture3D.ResourceMinLODClamp = 0.0f;
		break;
	}

	default:
		return false;
	}

	const int index = offset++;
	at.resourceDescriptorHeapIndex = index;
	at.gpuHandle = CD3DX12_GPU_DESCRIPTOR_HANDLE(startGPUHandle, index, incSize);

	ComPtr<ID3D12Device> device;
	ptr->GetDevice(IID_PPV_ARGS(device.ReleaseAndGetAddressOf()));

	device->CreateShaderResourceView(
		tex,
		&srvDesc,
		CD3DX12_CPU_DESCRIPTOR_HANDLE(startCPUHandle, index, incSize)
	);

	return true;
}

bool DX12::DescriptorHeap::Allocate(DepthStencil& ds)
{
	ComPtr<ID3D12Device> device;
	ptr->GetDevice(IID_PPV_ARGS(device.ReleaseAndGetAddressOf()));

	const UINT16 arraySize = ds.ptr->GetDesc().DepthOrArraySize;

	if (type == D3D12_DESCRIPTOR_HEAP_TYPE_DSV)
	{
		if (arraySize <= 1)
		{
			D3D12_DEPTH_STENCIL_VIEW_DESC dsvDesc = {};
			dsvDesc.Format = DXGI_FORMAT_D32_FLOAT;
			dsvDesc.ViewDimension = D3D12_DSV_DIMENSION_TEXTURE2D;
			dsvDesc.Flags = D3D12_DSV_FLAG_NONE;

			ds.dsvCPUHandles.resize(1);
			ds.dsvResourceDescriptorHeapIndices.resize(1);

			ds.dsvCPUHandles[0] = CD3DX12_CPU_DESCRIPTOR_HANDLE(startCPUHandle, offset, incSize);
			ds.dsvResourceDescriptorHeapIndices[0] = offset++;

			device->CreateDepthStencilView(ds.ptr.Get(), &dsvDesc, ds.dsvCPUHandles[0]);
		}
		else
		{
			D3D12_DEPTH_STENCIL_VIEW_DESC dsvDesc = {};
			dsvDesc.Format = DXGI_FORMAT_D32_FLOAT;
			dsvDesc.ViewDimension = D3D12_DSV_DIMENSION_TEXTURE2DARRAY;
			dsvDesc.Flags = D3D12_DSV_FLAG_NONE;
			dsvDesc.Texture2DArray.MipSlice = 0;
			dsvDesc.Texture2DArray.ArraySize = 1;

			ds.dsvCPUHandles.resize(arraySize);
			ds.dsvResourceDescriptorHeapIndices.resize(arraySize);

			for (UINT i = 0; i < arraySize; ++i)
			{
				dsvDesc.Texture2DArray.FirstArraySlice = i;

				ds.dsvCPUHandles[i] = CD3DX12_CPU_DESCRIPTOR_HANDLE(startCPUHandle, offset, incSize);
				ds.dsvResourceDescriptorHeapIndices[i] = offset++;

				device->CreateDepthStencilView(ds.ptr.Get(), &dsvDesc, ds.dsvCPUHandles[i]);
			}
		}

		return true;
	}

	if (type == D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV)
	{
		ds.srvCPUHandles.resize(1);
		ds.srvResourceDescriptorHeapIndices.resize(1);

		D3D12_SHADER_RESOURCE_VIEW_DESC srvDesc = {};
		srvDesc.Format = DXGI_FORMAT_R32_FLOAT;
		srvDesc.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
		srvDesc.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2DARRAY;
		srvDesc.Texture2DArray.MostDetailedMip = 0;
		srvDesc.Texture2DArray.MipLevels = 1;
		srvDesc.Texture2DArray.PlaneSlice = 0;
		srvDesc.Texture2DArray.ResourceMinLODClamp = 0.0f;
		srvDesc.Texture2DArray.FirstArraySlice = 0;
		srvDesc.Texture2DArray.ArraySize = arraySize;

		ds.srvCPUHandles[0] = CD3DX12_CPU_DESCRIPTOR_HANDLE(startCPUHandle, offset, incSize);
		ds.srvResourceDescriptorHeapIndices[0] = offset++;

		device->CreateShaderResourceView(ds.ptr.Get(), &srvDesc, ds.srvCPUHandles[0]);
	}

	return true;
}


bool DX12::DescriptorHeap::Allocate(RenderTarget& rt)
{
	ComPtr<ID3D12Device> device;
	ptr->GetDevice(IID_PPV_ARGS(device.ReleaseAndGetAddressOf()));

	const auto desc = rt->GetDesc();
	const UINT arraySize = desc.DepthOrArraySize;
	const UINT mipLevels = desc.MipLevels;

	if (type == D3D12_DESCRIPTOR_HEAP_TYPE_RTV)
	{
		if (offset + 1 > (INT)descSize) return false;

		if (rt.rtvCPUHandle.ptr != 0) return false;

		D3D12_RENDER_TARGET_VIEW_DESC rtvDesc = {};
		rtvDesc.Format = desc.Format;

		if (arraySize == 1)
		{
			rtvDesc.ViewDimension = D3D12_RTV_DIMENSION_TEXTURE2D;
			rtvDesc.Texture2D.MipSlice = 0;
			rtvDesc.Texture2D.PlaneSlice = 0;
		}
		else
		{
			rtvDesc.ViewDimension = D3D12_RTV_DIMENSION_TEXTURE2DARRAY;
			rtvDesc.Texture2DArray.FirstArraySlice = 0;
			rtvDesc.Texture2DArray.ArraySize = arraySize;
			rtvDesc.Texture2DArray.MipSlice = 0;
			rtvDesc.Texture2DArray.PlaneSlice = 0;
		}

		rt.rtvCPUHandle = CD3DX12_CPU_DESCRIPTOR_HANDLE(startCPUHandle, offset, incSize);
		rt.rtvGPUHandle = CD3DX12_GPU_DESCRIPTOR_HANDLE(startGPUHandle, offset, incSize);
		rt.rtvResourceDescriptorHeapIndex = offset;

		device->CreateRenderTargetView(rt, &rtvDesc, rt.rtvCPUHandle);

		++offset;
		return true;
	}

	if (type == D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV)
	{
		if (offset + 1 + mipLevels > descSize) return false;

		{
			D3D12_SHADER_RESOURCE_VIEW_DESC srv = {};
			srv.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
			srv.Format = desc.Format;

			for (UINT m = 0; m < mipLevels; ++m)
			{
				if (arraySize == 1)
				{
					srv.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2D;
					srv.Texture2D.MostDetailedMip = m;
					srv.Texture2D.MipLevels = 1;
					srv.Texture2D.PlaneSlice = 0;
					srv.Texture2D.ResourceMinLODClamp = 0.0f;
				}
				else if (arraySize == 6)
				{
					srv.ViewDimension = D3D12_SRV_DIMENSION_TEXTURECUBE;
					srv.TextureCube.MostDetailedMip = m;
					srv.TextureCube.MipLevels = 1;
					srv.TextureCube.ResourceMinLODClamp = 0.0f;
				}
				else
				{
					srv.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2DARRAY;
					srv.Texture2DArray.MostDetailedMip = m;
					srv.Texture2DArray.MipLevels = 1;
					srv.Texture2DArray.FirstArraySlice = 0;
					srv.Texture2DArray.ArraySize = arraySize;
					srv.Texture2DArray.PlaneSlice = 0;
					srv.Texture2DArray.ResourceMinLODClamp = 0.0f;
				}

				rt.srvCPUHandles[m] = CD3DX12_CPU_DESCRIPTOR_HANDLE(startCPUHandle, offset, incSize);
				rt.srvGPUHandles[m] = CD3DX12_GPU_DESCRIPTOR_HANDLE(startGPUHandle, offset, incSize);
				rt.srvResourceDescriptorHeapIndices[m] = offset;

				device->CreateShaderResourceView(rt, &srv, rt.srvCPUHandles[m]);
				++offset;
			}
		}

		{
			if ((desc.Flags & D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS) == 0)
			{
				return true;
			}

			for (UINT m = 0; m < mipLevels; ++m)
			{
				D3D12_UNORDERED_ACCESS_VIEW_DESC uav = {};
				uav.Format = desc.Format;

				if (arraySize == 1)
				{
					uav.ViewDimension = D3D12_UAV_DIMENSION_TEXTURE2D;
					uav.Texture2D.MipSlice = m;
					uav.Texture2D.PlaneSlice = 0;
				}
				else
				{
					uav.ViewDimension = D3D12_UAV_DIMENSION_TEXTURE2DARRAY;
					uav.Texture2DArray.MipSlice = m;
					uav.Texture2DArray.PlaneSlice = 0;
					uav.Texture2DArray.FirstArraySlice = 0;
					uav.Texture2DArray.ArraySize = arraySize;
				}

				rt.uavCPUHandles[m] = CD3DX12_CPU_DESCRIPTOR_HANDLE(startCPUHandle, offset, incSize);
				rt.uavGPUHandles[m] = CD3DX12_GPU_DESCRIPTOR_HANDLE(startGPUHandle, offset, incSize);
				rt.uavResourceDescriptorHeapIndices[m] = offset;

				device->CreateUnorderedAccessView(rt, nullptr, &uav, rt.uavCPUHandles[m]);
				++offset;
			}
		}

		return true;
	}

	return false;
}

bool DX12::SwapChain::Create(IDXGIFactory6* factory, ID3D12CommandQueue* commandQueue, HWND hwnd, DXGI_FORMAT format, UINT width, UINT height)
{
	//スワップチェーン構造体
	DXGI_SWAP_CHAIN_DESC1 desc = {};
	desc.Width = width;
	desc.Height = height;
	desc.Format = format;
	desc.Stereo = false;
	desc.SampleDesc.Count = 1;
	desc.SampleDesc.Quality = 0;
	desc.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
	desc.BufferCount = BackBufferCount;
	desc.Scaling = DXGI_SCALING_STRETCH;
	desc.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD;
	desc.AlphaMode = DXGI_ALPHA_MODE_UNSPECIFIED;
	desc.Flags = DXGI_SWAP_CHAIN_FLAG_ALLOW_TEARING;

	//スワップチェーン作成
	HRESULT hr = factory->CreateSwapChainForHwnd(
		commandQueue,
		hwnd,
		&desc,
		nullptr,
		nullptr,
		reinterpret_cast<IDXGISwapChain1**>(ptr.ReleaseAndGetAddressOf())
	);

	if (FAILED(hr)) 
	{
		return false;
	}

	UINT support = 0;
	hr = ptr->CheckColorSpaceSupport(
		DXGI_COLOR_SPACE_RGB_FULL_G22_NONE_P709,
		&support
	);

	if (FAILED(hr))
	{
		return false;
	}

	if (support & DXGI_SWAP_CHAIN_COLOR_SPACE_SUPPORT_FLAG_PRESENT)
	{
		hr = ptr->SetColorSpace1(DXGI_COLOR_SPACE_RGB_FULL_G22_NONE_P709);

		if (FAILED(hr))
		{
			return false;
		}
	}
	
	return true;
}

bool DX12::SwapChain::SetHDR()
{
	UINT support = 0;
	HRESULT hr = ptr->CheckColorSpaceSupport(
		DXGI_COLOR_SPACE_RGB_FULL_G2084_NONE_P2020,
		&support
	);

	if (FAILED(hr))
	{
		return false;
	}

	if (support & DXGI_SWAP_CHAIN_COLOR_SPACE_SUPPORT_FLAG_PRESENT)
	{
		hr = ptr->SetColorSpace1(DXGI_COLOR_SPACE_RGB_FULL_G2084_NONE_P2020);

		if (FAILED(hr))
		{
			return false;
		}

		return true;
	}

	return false;
}

bool DX12::Fence::Create(ID3D12Device* device, UINT64 initialValue)
{
	HRESULT hr = device->CreateFence(
		initialValue,
		D3D12_FENCE_FLAG_NONE,
		IID_PPV_ARGS(ptr.ReleaseAndGetAddressOf())
	);

	if (FAILED(hr)) {
		return false;
	}

	return true;
}

bool DX12::RootSignature::Serialize(RootParameters rootParameters, StaticSamplers staticSamplers)
{
	//ルートシグネチャ構造体
	D3D12_ROOT_SIGNATURE_DESC desc = {};
	desc.Flags = 
		D3D12_ROOT_SIGNATURE_FLAG_ALLOW_INPUT_ASSEMBLER_INPUT_LAYOUT |
		D3D12_ROOT_SIGNATURE_FLAG_CBV_SRV_UAV_HEAP_DIRECTLY_INDEXED;
	desc.NumParameters = static_cast<UINT>(rootParameters.size());
	desc.pParameters = rootParameters;

	D3D12_STATIC_SAMPLER_DESC staticSamplerDesc = CD3DX12_STATIC_SAMPLER_DESC(0);
	if (staticSamplers == StaticSamplers::null())
	{
		desc.NumStaticSamplers = 1;
		desc.pStaticSamplers = &staticSamplerDesc;
	}
	else
	{
		desc.NumStaticSamplers = static_cast<UINT>(staticSamplers.size());
		desc.pStaticSamplers = staticSamplers;
	}


	ID3DBlob* error = nullptr;
	HRESULT hr = D3D12SerializeRootSignature(
		&desc,
		D3D_ROOT_SIGNATURE_VERSION_1,
		blob.ReleaseAndGetAddressOf(),
		&error
	);

	if (FAILED(hr)) {
		OutputDebugString((LPCWSTR)error->GetBufferPointer());
		return false;
	}

	return true;
}

bool DX12::RootSignature::Create(ID3D12Device* device)
{
	HRESULT hr = device->CreateRootSignature(
		0,
		blob->GetBufferPointer(),
		blob->GetBufferSize(),
		IID_PPV_ARGS(ptr.ReleaseAndGetAddressOf())
	);

	if (FAILED(hr)) {
		return false;
	}

	return true;
}

bool DX12::Shader::Compile(LPCWSTR fileName, LPCWSTR entryPoint, LPCWSTR target, LPCWSTR macros)
{
	std::filesystem::path path = std::filesystem::current_path() / "shader" / fileName;

	ComPtr<IDxcUtils>      dxcUtils;
	ComPtr<IDxcCompiler3>  dxcCompiler;
	if (FAILED(DxcCreateInstance(CLSID_DxcUtils, IID_PPV_ARGS(&dxcUtils))) ||
		FAILED(DxcCreateInstance(CLSID_DxcCompiler, IID_PPV_ARGS(&dxcCompiler)))) {
		return false;
	}

	ComPtr<IDxcBlobEncoding> sourceBlob;
	if (FAILED(dxcUtils->LoadFile(path.wstring().c_str(), nullptr, &sourceBlob))) {
		Debug::Error(String::Make(L"Failed to load {}.", fileName));
		return false;
	}

	ComPtr<IDxcIncludeHandler> includeHandler;
	dxcUtils->CreateDefaultIncludeHandler(&includeHandler);

	std::vector<std::wstring> macroStrings;
	if (macros && macros[0] != L'\0') {
		std::wstring all(macros);
		std::wstring cur;
		for (wchar_t ch : all) {
			if (ch == L';' || ch == L',' || ch == L' ' || ch == L'\t') {
				if (!cur.empty()) {
					macroStrings.push_back(cur);
					cur.clear();
				}
			}
			else {
				cur.push_back(ch);
			}
		}
		if (!cur.empty()) {
			macroStrings.push_back(cur);
		}
	}

	std::wstring includeDir = std::filesystem::current_path().wstring() + L"\\shader";

#ifdef _DEBUG
	std::vector<LPCWSTR> arguments = 
	{
		L"-E", entryPoint,
		L"-T", target,
		L"-I", includeDir.c_str(),
		L"-O0",
		L"-Zi",
		L"-Qembed_debug",
		L"-enable-16bit-types"
	};
#else
	std::vector<LPCWSTR> arguments = {
		L"-E", entryPoint,
		L"-T", target,
		L"-I", includeDir.c_str(),
		L"-O3",
		L"-enable-16bit-types"
	};
#endif

	for (const auto& m : macroStrings) {
		std::wstring def = L"-D" + m;
		arguments.push_back(_wcsdup(def.c_str()));
	}

	DxcBuffer dxcBuffer;
	dxcBuffer.Ptr = sourceBlob->GetBufferPointer();
	dxcBuffer.Size = sourceBlob->GetBufferSize();
	dxcBuffer.Encoding = DXC_CP_UTF8;

	ComPtr<IDxcResult> compileResult;
	HRESULT hr = dxcCompiler->Compile(
		&dxcBuffer,
		arguments.data(), (UINT)arguments.size(),
		includeHandler.Get(),
		IID_PPV_ARGS(&compileResult)
	);

	ComPtr<IDxcBlobUtf8> errors;
	compileResult->GetOutput(DXC_OUT_ERRORS, IID_PPV_ARGS(&errors), nullptr);
	if (errors && errors->GetStringLength() > 0) {
		OutputDebugStringA(errors->GetStringPointer());
	}

	HRESULT hrStatus = S_OK;
	compileResult->GetStatus(&hrStatus);
	if (FAILED(hrStatus)) {
		return false;
	}

	compileResult->GetOutput(DXC_OUT_OBJECT, IID_PPV_ARGS(&ptr), nullptr);

	return true;
}


bool DX12::GraphicsPipelineState::Create(
	ID3D12Device* device,
	IDxcBlob* vs,
	IDxcBlob* ps,
	InputElements inputElements,
	ID3D12RootSignature* rootSignature,
	const DXGI_FORMAT* rtvFormats,
	UINT numRenderTargets,
	D3D12_PRIMITIVE_TOPOLOGY_TYPE primitiveTopologyType,
	const D3D12_RASTERIZER_DESC* rasterizerDesc,
	const D3D12_BLEND_DESC* blendDesc,
	const D3D12_DEPTH_STENCIL_DESC* depthStencilDesc
)
{
	D3D12_RENDER_TARGET_BLEND_DESC defaultRenderTargetBlendDesc = {
				TRUE, FALSE,
				D3D12_BLEND_SRC_ALPHA, D3D12_BLEND_INV_SRC_ALPHA, D3D12_BLEND_OP_ADD,
				D3D12_BLEND_ONE, D3D12_BLEND_INV_SRC_ALPHA, D3D12_BLEND_OP_ADD,
				D3D12_LOGIC_OP_CLEAR,
				D3D12_COLOR_WRITE_ENABLE_ALL,
	};

	//ブレンド構造体
	D3D12_BLEND_DESC defaultBlendDesc = {};
	defaultBlendDesc.AlphaToCoverageEnable = FALSE;
	defaultBlendDesc.IndependentBlendEnable = FALSE;
	defaultBlendDesc.RenderTarget[0] = defaultRenderTargetBlendDesc;

	//デプスステンシル構造体
	D3D12_DEPTH_STENCIL_DESC defaultDepthStencilDesc = {};
	defaultDepthStencilDesc.DepthEnable = TRUE;
	defaultDepthStencilDesc.DepthWriteMask = D3D12_DEPTH_WRITE_MASK_ALL;
	defaultDepthStencilDesc.DepthFunc = D3D12_COMPARISON_FUNC_GREATER_EQUAL;
	defaultDepthStencilDesc.StencilEnable = FALSE;
	defaultDepthStencilDesc.StencilReadMask = D3D12_DEFAULT_STENCIL_READ_MASK;
	defaultDepthStencilDesc.StencilWriteMask = D3D12_DEFAULT_STENCIL_WRITE_MASK;
	defaultDepthStencilDesc.FrontFace.StencilFailOp = D3D12_STENCIL_OP_KEEP;
	defaultDepthStencilDesc.FrontFace.StencilDepthFailOp = D3D12_STENCIL_OP_KEEP;
	defaultDepthStencilDesc.FrontFace.StencilPassOp = D3D12_STENCIL_OP_KEEP;
	defaultDepthStencilDesc.FrontFace.StencilFunc = D3D12_COMPARISON_FUNC_ALWAYS;
	defaultDepthStencilDesc.BackFace = defaultDepthStencilDesc.FrontFace;

	//ラスタライザ構造体
	D3D12_RASTERIZER_DESC defaultRasterizerDesc = {};
	if (!rasterizerDesc)
	{
		defaultRasterizerDesc.FillMode = D3D12_FILL_MODE_SOLID;
		//rasterizerDesc.FillMode = D3D12_FILL_MODE_WIREFRAME;
		defaultRasterizerDesc.CullMode = D3D12_CULL_MODE_NONE;
		defaultRasterizerDesc.FrontCounterClockwise = FALSE;	//TRUEが反時計回り
		defaultRasterizerDesc.DepthBias = D3D12_DEFAULT_DEPTH_BIAS;
		defaultRasterizerDesc.DepthBiasClamp = D3D12_DEFAULT_DEPTH_BIAS_CLAMP;
		defaultRasterizerDesc.SlopeScaledDepthBias = D3D12_DEFAULT_SLOPE_SCALED_DEPTH_BIAS;
		defaultRasterizerDesc.DepthClipEnable = TRUE;
		defaultRasterizerDesc.MultisampleEnable = FALSE;
		defaultRasterizerDesc.AntialiasedLineEnable = TRUE;
		defaultRasterizerDesc.ForcedSampleCount = 0;
		defaultRasterizerDesc.ConservativeRaster = D3D12_CONSERVATIVE_RASTERIZATION_MODE_OFF;

		rasterizerDesc = &defaultRasterizerDesc;
	}
	

	//グラフィックスパイプライン構造体
	D3D12_GRAPHICS_PIPELINE_STATE_DESC graphicsPipelineStateDesc = {};
	graphicsPipelineStateDesc.NodeMask = 0;
	graphicsPipelineStateDesc.InputLayout.NumElements = static_cast<UINT>(inputElements.size());
	graphicsPipelineStateDesc.InputLayout.pInputElementDescs = inputElements;
	graphicsPipelineStateDesc.VS.pShaderBytecode = vs->GetBufferPointer();
	graphicsPipelineStateDesc.VS.BytecodeLength = vs->GetBufferSize();
	graphicsPipelineStateDesc.Flags = D3D12_PIPELINE_STATE_FLAG_NONE;
	graphicsPipelineStateDesc.pRootSignature = rootSignature;
	graphicsPipelineStateDesc.BlendState = blendDesc ? *blendDesc : defaultBlendDesc;
	graphicsPipelineStateDesc.DepthStencilState = depthStencilDesc ? *depthStencilDesc : defaultDepthStencilDesc;
	graphicsPipelineStateDesc.DSVFormat = DXGI_FORMAT_D32_FLOAT;
	graphicsPipelineStateDesc.IBStripCutValue = D3D12_INDEX_BUFFER_STRIP_CUT_VALUE_DISABLED;
	graphicsPipelineStateDesc.PrimitiveTopologyType = primitiveTopologyType;
	graphicsPipelineStateDesc.PS.pShaderBytecode = ps->GetBufferPointer();
	graphicsPipelineStateDesc.PS.BytecodeLength = ps->GetBufferSize();
	graphicsPipelineStateDesc.SampleDesc.Count = 1;
	graphicsPipelineStateDesc.SampleDesc.Quality = 0;
	graphicsPipelineStateDesc.SampleMask = UINT_MAX;
	graphicsPipelineStateDesc.RasterizerState = *rasterizerDesc;
	if (rtvFormats && numRenderTargets > 0)
	{
		graphicsPipelineStateDesc.NumRenderTargets = numRenderTargets;
		for (UINT i = 0; i < numRenderTargets; ++i)
		{
			graphicsPipelineStateDesc.RTVFormats[i] = rtvFormats[i];
		}
	}
	else
	{
		graphicsPipelineStateDesc.NumRenderTargets = 1;
		graphicsPipelineStateDesc.RTVFormats[0] = DXGI_FORMAT_R8G8B8A8_UNORM;
	}

	HRESULT hr = device->CreateGraphicsPipelineState(
		&graphicsPipelineStateDesc,
		IID_PPV_ARGS(ptr.ReleaseAndGetAddressOf())
	);

	if (FAILED(hr)) {
		return false;
	}

	return true;
}

bool DX12::DebugDevice::Create(ID3D12Device* device)
{
	HRESULT hr = device->QueryInterface(
		IID_PPV_ARGS(ptr.ReleaseAndGetAddressOf())
	);

	if (FAILED(hr)) {
		return false;
	}

	return true;
}

bool DX12::DebugDevice::Report()
{
	if (!ptr)
		return false;

	HRESULT hr = ptr->ReportLiveDeviceObjects(
		D3D12_RLDO_SUMMARY |
		D3D12_RLDO_IGNORE_INTERNAL
	);

	if (FAILED(hr)) {
		return false;
	}

	return true;
}

bool DX12::ComputePipelineState::Create(
	ID3D12Device* device,
	IDxcBlob* cs,
	ID3D12RootSignature* rootSignature) 
{
	//コンピュートパイプライン構造体
	D3D12_COMPUTE_PIPELINE_STATE_DESC computePipelineStateDesc = {};
	computePipelineStateDesc.NodeMask = 0;
	computePipelineStateDesc.CS.pShaderBytecode = cs->GetBufferPointer();
	computePipelineStateDesc.CS.BytecodeLength = cs->GetBufferSize();
	computePipelineStateDesc.Flags = D3D12_PIPELINE_STATE_FLAG_NONE;
	computePipelineStateDesc.pRootSignature = rootSignature;

	HRESULT hr = device->CreateComputePipelineState(
		&computePipelineStateDesc,
		IID_PPV_ARGS(ptr.ReleaseAndGetAddressOf())
	);

	if (FAILED(hr)) {
		return false;
	}

	return true;
}

bool DX12::MeshShaderPipelineState::Create(
	ID3D12Device2* device,
	IDxcBlob* as,
	IDxcBlob* ms,
	IDxcBlob* ps,
	ID3D12RootSignature* rootSignature,
	DXGI_FORMAT* rtvFormats,
	UINT numRenderTargets
)
{
	//ラスタライザ構造体
	D3D12_RASTERIZER_DESC defaultRasterizerDesc = {};
	defaultRasterizerDesc.FillMode = D3D12_FILL_MODE_SOLID;
	//rasterizerDesc.FillMode = D3D12_FILL_MODE_WIREFRAME;
	defaultRasterizerDesc.CullMode = D3D12_CULL_MODE_NONE;
	defaultRasterizerDesc.FrontCounterClockwise = TRUE;	//TRUEが反時計回り
	defaultRasterizerDesc.DepthBias = D3D12_DEFAULT_DEPTH_BIAS;
	defaultRasterizerDesc.DepthBiasClamp = D3D12_DEFAULT_DEPTH_BIAS_CLAMP;
	defaultRasterizerDesc.SlopeScaledDepthBias = D3D12_DEFAULT_SLOPE_SCALED_DEPTH_BIAS;
	defaultRasterizerDesc.DepthClipEnable = TRUE;
	defaultRasterizerDesc.MultisampleEnable = FALSE;
	defaultRasterizerDesc.AntialiasedLineEnable = TRUE;
	defaultRasterizerDesc.ForcedSampleCount = 0;
	defaultRasterizerDesc.ConservativeRaster = D3D12_CONSERVATIVE_RASTERIZATION_MODE_OFF;

	D3D12_RENDER_TARGET_BLEND_DESC defaultRenderTargetBlendDesc = {
		TRUE, FALSE,
		D3D12_BLEND_ONE, D3D12_BLEND_ZERO, D3D12_BLEND_OP_ADD,
		D3D12_BLEND_ONE, D3D12_BLEND_ZERO, D3D12_BLEND_OP_ADD,
		D3D12_LOGIC_OP_NOOP,
		D3D12_COLOR_WRITE_ENABLE_ALL,
	};

	// ブレンド構造体
	D3D12_BLEND_DESC blendDesc = {};
	blendDesc.AlphaToCoverageEnable = false;
	blendDesc.IndependentBlendEnable = false;
	blendDesc.RenderTarget[0] = defaultRenderTargetBlendDesc;

	auto depthStencilState = CD3DX12_DEPTH_STENCIL_DESC(D3D12_DEFAULT);
	depthStencilState.DepthFunc = D3D12_COMPARISON_FUNC_GREATER_EQUAL;

	// PSO記述子
	D3DX12_MESH_SHADER_PIPELINE_STATE_DESC meshShaderPipelineStateDesc = {};
	meshShaderPipelineStateDesc.pRootSignature = rootSignature;
	meshShaderPipelineStateDesc.AS.pShaderBytecode = as->GetBufferPointer();
	meshShaderPipelineStateDesc.AS.BytecodeLength = as->GetBufferSize();
	meshShaderPipelineStateDesc.MS.pShaderBytecode = ms->GetBufferPointer();
	meshShaderPipelineStateDesc.MS.BytecodeLength = ms->GetBufferSize();
	meshShaderPipelineStateDesc.PS.pShaderBytecode = ps->GetBufferPointer();
	meshShaderPipelineStateDesc.PS.BytecodeLength = ps->GetBufferSize();
	meshShaderPipelineStateDesc.RasterizerState = defaultRasterizerDesc;
	meshShaderPipelineStateDesc.BlendState = blendDesc;
	meshShaderPipelineStateDesc.DepthStencilState = depthStencilState;
	meshShaderPipelineStateDesc.DSVFormat = DXGI_FORMAT_D32_FLOAT;

	if (rtvFormats && numRenderTargets > 0)
	{
		meshShaderPipelineStateDesc.NumRenderTargets = numRenderTargets;
		for (UINT i = 0; i < numRenderTargets; ++i)
		{
			meshShaderPipelineStateDesc.RTVFormats[i] = rtvFormats[i];
		}
	}

	meshShaderPipelineStateDesc.SampleDesc.Count = 1;
	meshShaderPipelineStateDesc.SampleMask = UINT_MAX;
	meshShaderPipelineStateDesc.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;

	CD3DX12_PIPELINE_MESH_STATE_STREAM psoStream
		= CD3DX12_PIPELINE_MESH_STATE_STREAM(meshShaderPipelineStateDesc);

	D3D12_PIPELINE_STATE_STREAM_DESC steamDesc = {};
	steamDesc.SizeInBytes                      = sizeof(psoStream);
	steamDesc.pPipelineStateSubobjectStream    = &psoStream;

	HRESULT hr = device->CreatePipelineState(
		&steamDesc,
		IID_PPV_ARGS(&ptr)
	);

	if (FAILED(hr))
	{
		return false;
	}

	return true;
}

bool DX12::DepthOnlyPipelineState::Create(
	ID3D12Device2* device,
	IDxcBlob* as,
	IDxcBlob* ms,
	ID3D12RootSignature* rootSignature
)
{
	// ラスタライザ構造体
	D3D12_RASTERIZER_DESC rasterizerDesc = {};
	rasterizerDesc.FillMode = D3D12_FILL_MODE_SOLID;
	rasterizerDesc.CullMode = D3D12_CULL_MODE_BACK;
	rasterizerDesc.FrontCounterClockwise = TRUE;
	rasterizerDesc.DepthClipEnable = TRUE;
	rasterizerDesc.DepthBias = -1;
	rasterizerDesc.SlopeScaledDepthBias = -1.0f;
	rasterizerDesc.DepthBiasClamp = 0.0f;

	// デプスステンシル構造体
	D3D12_DEPTH_STENCIL_DESC depthStencilDesc = {};
	depthStencilDesc.DepthEnable = TRUE;
	depthStencilDesc.DepthWriteMask = D3D12_DEPTH_WRITE_MASK_ALL;
	depthStencilDesc.DepthFunc = D3D12_COMPARISON_FUNC_GREATER_EQUAL;

	// PSO記述子
	D3DX12_MESH_SHADER_PIPELINE_STATE_DESC meshShaderPipelineStateDesc = {};
	meshShaderPipelineStateDesc.pRootSignature = rootSignature;
	meshShaderPipelineStateDesc.AS.pShaderBytecode = as->GetBufferPointer();
	meshShaderPipelineStateDesc.AS.BytecodeLength = as->GetBufferSize();
	meshShaderPipelineStateDesc.MS.pShaderBytecode = ms->GetBufferPointer();
	meshShaderPipelineStateDesc.MS.BytecodeLength = ms->GetBufferSize();
	meshShaderPipelineStateDesc.PS.pShaderBytecode = nullptr;
	meshShaderPipelineStateDesc.PS.BytecodeLength = 0;
	meshShaderPipelineStateDesc.RasterizerState = rasterizerDesc;
	meshShaderPipelineStateDesc.DepthStencilState = depthStencilDesc;
	meshShaderPipelineStateDesc.DSVFormat = DXGI_FORMAT_D32_FLOAT;
	meshShaderPipelineStateDesc.NumRenderTargets = 0;
	meshShaderPipelineStateDesc.SampleDesc.Count = 1;
	meshShaderPipelineStateDesc.SampleMask = UINT_MAX;
	meshShaderPipelineStateDesc.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;

	CD3DX12_PIPELINE_MESH_STATE_STREAM psoStream
		= CD3DX12_PIPELINE_MESH_STATE_STREAM(meshShaderPipelineStateDesc);

	D3D12_PIPELINE_STATE_STREAM_DESC steamDesc = {};
	steamDesc.SizeInBytes = sizeof(psoStream);
	steamDesc.pPipelineStateSubobjectStream = &psoStream;

	HRESULT hr = device->CreatePipelineState(
		&steamDesc,
		IID_PPV_ARGS(&ptr)
	);

	if (FAILED(hr))
	{
		return false;
	}

	return true;
}

bool DX12::CommandSignature::Create(ID3D12Device* device, ID3D12RootSignature* rootSignature, D3D12_INDIRECT_ARGUMENT_DESC* args, UINT argCount, UINT byteStride)
{
	D3D12_COMMAND_SIGNATURE_DESC desc = {};
	desc.ByteStride = byteStride;
	desc.NumArgumentDescs = argCount;
	desc.pArgumentDescs = args;
	desc.NodeMask = 0;

	HRESULT hr = device->CreateCommandSignature(
		&desc,
		rootSignature,
		IID_PPV_ARGS(ptr.ReleaseAndGetAddressOf())
	);

	if (FAILED(hr)) {
		return false;
	}

	return true;
}