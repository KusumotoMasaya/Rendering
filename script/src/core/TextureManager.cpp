#include "core/TextureManager.h"

#include <algorithm>
#include <cwctype>
#include <vector>
#include <map>
#include <string_view>
#include <cstdint>
#include <fstream>     // ifstream
#include <filesystem>  // std::filesystem
#include <thread>

// ===== サードパーティ =====
#include <DirectXTex.h>

using namespace DirectX;

namespace
{
    namespace fs = std::filesystem;

    static std::wstring ToLowerW(std::wstring s)
    {
        std::transform(s.begin(), s.end(), s.begin(),
                       [](wchar_t c) { return (wchar_t)towlower(c); });
        return s;
    }

    static constexpr DirectX::WIC_FLAGS WicOr(DirectX::WIC_FLAGS a, DirectX::WIC_FLAGS b)
    {
        return static_cast<DirectX::WIC_FLAGS>(
            static_cast<uint32_t>(a) | static_cast<uint32_t>(b)
            );
    }

    struct UsageFlags
    {
        bool hdr = false;
        bool normal = false;
        bool rough = false;
        bool height = false;
        bool ao = false;
        bool metallic = false;
        bool maskLike = false;
        bool colorSRGB = false;
    };

    static UsageFlags DetectUsageFromPath(const fs::path& src)
    {
        UsageFlags u{};
        const std::wstring nameLower = ToLowerW(src.filename().wstring());
        const std::wstring extLower  = ToLowerW(src.extension().wstring());

        u.hdr = (extLower == L".hdr");

        u.normal =
            (nameLower.find(L"normal") != std::wstring::npos) ||
            (nameLower.find(L"_n") != std::wstring::npos);

        u.rough = (nameLower.find(L"rough") != std::wstring::npos);

        u.height = (nameLower.find(L"height") != std::wstring::npos);

        u.ao =
            (nameLower.find(L"_ao") != std::wstring::npos) ||
            (nameLower.find(L"ao") != std::wstring::npos) ||
            (nameLower.find(L"occlusion") != std::wstring::npos);

        u.metallic = (nameLower.find(L"metallic") != std::wstring::npos);

        u.maskLike = (u.normal || u.rough || u.height || u.ao || u.metallic);
        u.colorSRGB = (!u.maskLike && !u.hdr);

        return u;
    }

    static DXGI_FORMAT ChooseTargetFormatCPU(const UsageFlags& u)
    {
        if (u.hdr)     return DXGI_FORMAT_BC6H_UF16;
        if (u.normal)  return DXGI_FORMAT_BC5_UNORM;
        if (u.height)  return DXGI_FORMAT_R16_UNORM;
        if (u.rough || u.ao || u.metallic) return DXGI_FORMAT_BC4_UNORM;

        return DXGI_FORMAT_BC7_UNORM_SRGB;
    }

    static HRESULT LoadAnyFromMemory(const fs::path& srcPath,
                                     const uint8_t* data, size_t size,
                                     DirectX::WIC_FLAGS wicFlags,
                                     TexMetadata& meta, ScratchImage& img)
    {
        const std::wstring extLower = ToLowerW(srcPath.extension().wstring());

        if (extLower == L".hdr")
            return LoadFromHDRMemory(data, size, &meta, img);

        if (extLower == L".tga")
            return LoadFromTGAMemory(data, size, &meta, img);

        return LoadFromWICMemory(data, size, wicFlags, &meta, img);
    }

    static HRESULT EnsureDDSCache_CPU(const fs::path& srcPath,
                                      const uint8_t* data, size_t size,
                                      const fs::path& ddsPath,
                                      float cpuQuality,
                                      bool genMips,
                                      ScratchImage& outScratch,
                                      TexMetadata& outMeta)
    {
        UsageFlags usage = DetectUsageFromPath(srcPath);
        DXGI_FORMAT dstFmt = ChooseTargetFormatCPU(usage);

        DirectX::WIC_FLAGS wicFlags = DirectX::WIC_FLAGS_NONE;
        if (usage.maskLike)
            wicFlags = WicOr(wicFlags, DirectX::WIC_FLAGS_IGNORE_SRGB);

        TexMetadata meta{};
        ScratchImage loaded;
        HRESULT hr = LoadAnyFromMemory(srcPath, data, size, wicFlags, meta, loaded);
        if (FAILED(hr)) return hr;

        ScratchImage work = std::move(loaded);

        if (genMips && meta.mipLevels <= 1 && meta.width > 1 && meta.height > 1)
        {
            ScratchImage mipChain;
            TEX_FILTER_FLAGS filter = TEX_FILTER_DEFAULT;
            if (usage.colorSRGB) filter |= TEX_FILTER_SRGB;

            hr = GenerateMipMaps(
                work.GetImages(), work.GetImageCount(), work.GetMetadata(),
                filter, 0, mipChain);

            if (SUCCEEDED(hr))
                work = std::move(mipChain);
        }

        ScratchImage result;

        if (dstFmt == DXGI_FORMAT_R16_UNORM)
        {
            hr = Convert(
                work.GetImages(), work.GetImageCount(), work.GetMetadata(),
                DXGI_FORMAT_R16_UNORM, TEX_FILTER_DEFAULT, 0.0f, result);

            if (FAILED(hr))
            {
                ScratchImage one;
                HRESULT cr = Convert(
                    work.GetImages(), work.GetImageCount(), work.GetMetadata(),
                    DXGI_FORMAT_R8_UNORM, TEX_FILTER_DEFAULT, 0.0f, one);

                if (SUCCEEDED(cr))
                    work = std::move(one);

                dstFmt = DXGI_FORMAT_BC4_UNORM;
            }
        }

        if (dstFmt == DXGI_FORMAT_BC4_UNORM)
        {
            ScratchImage one;
            HRESULT cr = Convert(
                work.GetImages(), work.GetImageCount(), work.GetMetadata(),
                DXGI_FORMAT_R8_UNORM, TEX_FILTER_DEFAULT, 0.0f, one);

            if (SUCCEEDED(cr))
                work = std::move(one);
        }

        if (dstFmt == DXGI_FORMAT_BC1_UNORM || dstFmt == DXGI_FORMAT_BC4_UNORM ||
            dstFmt == DXGI_FORMAT_BC5_UNORM || dstFmt == DXGI_FORMAT_BC6H_UF16 ||
            dstFmt == DXGI_FORMAT_BC7_UNORM || dstFmt == DXGI_FORMAT_BC7_UNORM_SRGB)
        {
            TEX_COMPRESS_FLAGS cflags = TEX_COMPRESS_PARALLEL;
            if (dstFmt == DXGI_FORMAT_BC7_UNORM_SRGB) cflags |= TEX_COMPRESS_SRGB;

            hr = Compress(
                work.GetImages(), work.GetImageCount(), work.GetMetadata(),
                dstFmt, cflags, cpuQuality, result);

            if (FAILED(hr)) return hr;
        }
        else
        {
            if (result.GetImageCount() == 0)
                return E_FAIL;
        }

        fs::create_directories(ddsPath.parent_path());
        hr = SaveToDDSFile(
            result.GetImages(),
            result.GetImageCount(),
            result.GetMetadata(),
            DDS_FLAGS_NONE,
            ddsPath.c_str());

        if (FAILED(hr)) return hr;

        outMeta = result.GetMetadata();
        outScratch = std::move(result);
        return S_OK;
    }

    static bool BuildResourceDescFromMetadata(const TexMetadata& m, D3D12_RESOURCE_DESC& outDesc)
    {
        const UINT64 w = static_cast<UINT64>(std::max<size_t>(1, m.width));
        const UINT   h = static_cast<UINT>(std::max<size_t>(1, m.height));
        const UINT16 mip = static_cast<UINT16>(std::max<size_t>(1, m.mipLevels));

        switch (m.dimension)
        {
        case TEX_DIMENSION_TEXTURE1D:
        {
            const UINT16 arraySize = static_cast<UINT16>(std::max<size_t>(1, m.arraySize));
            outDesc = CD3DX12_RESOURCE_DESC::Tex1D(
                m.format,
                w,
                arraySize,
                mip,
                D3D12_RESOURCE_FLAG_NONE,
                D3D12_TEXTURE_LAYOUT_UNKNOWN,
                0);
            return true;
        }
        case TEX_DIMENSION_TEXTURE2D:
        {
            const UINT16 arraySize = static_cast<UINT16>(std::max<size_t>(1, m.arraySize));
            outDesc = CD3DX12_RESOURCE_DESC::Tex2D(
                m.format,
                w,
                h,
                arraySize,
                mip,
                1, 0,
                D3D12_RESOURCE_FLAG_NONE,
                D3D12_TEXTURE_LAYOUT_UNKNOWN,
                0);
            return true;
        }
        case TEX_DIMENSION_TEXTURE3D:
        {
            const UINT16 d = static_cast<UINT16>(std::max<size_t>(1, m.depth));
            outDesc = CD3DX12_RESOURCE_DESC::Tex3D(
                m.format,
                w,
                h,
                d,
                mip,
                D3D12_RESOURCE_FLAG_NONE,
                D3D12_TEXTURE_LAYOUT_UNKNOWN,
                0);
            return true;
        }
        default:
            return false;
        }
    }

    static UINT CalcSubresourceCountForUpload(const TexMetadata& m)
    {
        const UINT mip = static_cast<UINT>(std::max<size_t>(1, m.mipLevels));
        const UINT arr = static_cast<UINT>(std::max<size_t>(1, m.arraySize));

        if (m.dimension == TEX_DIMENSION_TEXTURE3D)
        {
            return mip;
        }
        return mip * arr;
    }
}

// ===== 標準ライブラリ =====
#include <array>

using namespace DirectX;

bool TextureManager::Initialize()
{
    DX12::Device& device = DX12::Renderer::GetDevice();

    if (!commandAllocator.Create(String::Make(L"TextureAllocator"), device)) return false;
    if (!commandList.Create(String::Make(L"TextureList"), device, commandAllocator)) return false;

    CD3DX12_HEAP_DESC heapDesc(
        TextureHeapSize,
        D3D12_HEAP_TYPE_DEFAULT,
        0,
        D3D12_HEAP_FLAG_DENY_BUFFERS | D3D12_HEAP_FLAG_DENY_RT_DS_TEXTURES);

    HRESULT hr = device->CreateHeap(&heapDesc, IID_PPV_ARGS(&heap));

    auto heapProp   = CD3DX12_HEAP_PROPERTIES(D3D12_HEAP_TYPE_UPLOAD);
    auto bufferDesc = CD3DX12_RESOURCE_DESC::Buffer(UploadHeapSize);
    hr = device->CreateCommittedResource(
        &heapProp,
        D3D12_HEAP_FLAG_NONE,
        &bufferDesc,
        D3D12_RESOURCE_STATE_GENERIC_READ,
        nullptr,
        IID_PPV_ARGS(&uploadBuffer));

    textureBuffer.Create(TextureCountMax);
    DX12::Renderer::GetDescriptorHeap().Allocate(textureBuffer);

    return true;
}

void TextureManager::DeleteUploadHeap()
{
    DX12::Renderer::GetCommandQueue().WaitForExecute();
    DX12::Renderer::GetCommandQueue().WaitForFrame(0);

    uploadBuffer.Reset();
}

void TextureManager::Setup()
{
    loadingSet.clear();
    uploadHeapOffset = 0;

    commandList->Close();
    DX12::Renderer::GetCommandQueue().Submit(0, commandList);

    std::thread thread(DeleteUploadHeap);
    thread.detach();
}

void TextureManager::Finalize()
{
    for (auto& [name, ptr] : textures)
    {
        if (ptr) delete ptr;
    }
}

UINT TextureManager::Load(const std::filesystem::path& path)
{
    std::filesystem::path ddsPath = path;
    ddsPath.replace_extension(L".dds");

    if (std::filesystem::exists(ddsPath))
    {
        return LoadFromMemory(ddsPath, nullptr, 0, nullptr);
    }

    const std::string name = path.u8string();

    std::ifstream ifs(path, std::ios::binary | std::ios::ate);
    if (!ifs)
    {
        std::string msg = "[Error] TextureManager::Load : ファイルを開けません : ";
        msg += name; msg += "\n";
        OutputDebugStringA(msg.c_str());
        return static_cast<UINT>(-1);
    }

    std::streamsize fileSize = ifs.tellg();
    if (fileSize <= 0)
    {
        std::string msg = "[Error] TextureManager::Load : ファイルサイズが 0 です : ";
        msg += name; msg += "\n";
        OutputDebugStringA(msg.c_str());
        return static_cast<UINT>(-1);
    }

    ifs.seekg(0, std::ios::beg);

    std::vector<uint8_t> buffer(static_cast<size_t>(fileSize));
    if (!ifs.read(reinterpret_cast<char*>(buffer.data()), fileSize))
    {
        std::string msg = "[Error] TextureManager::Load : ファイル読み込みに失敗しました : ";
        msg += name; msg += "\n";
        OutputDebugStringA(msg.c_str());
        return static_cast<UINT>(-1);
    }

    return LoadFromMemory(path, buffer.data(), buffer.size(), nullptr);
}

UINT TextureManager::LoadFromMemory(const std::filesystem::path& inPath, const uint8_t* data, size_t size, float factor[4])
{
    auto AlignUp = [](UINT64 v, UINT64 a) { return (v + (a - 1)) & ~(a - 1); };

    std::filesystem::path ddsPath = inPath;
    ddsPath.replace_extension(L".dds");
    const std::filesystem::path keyPath = ddsPath;

    {
        std::lock_guard lock(mutex);

        if (auto it = textures.find(keyPath); it != textures.end() && it->second)
            return it->second->GetTextureIndex();

        if (loadingSet.contains(keyPath))
        {
            return static_cast<UINT>(-1);
        }

        loadingSet.insert(keyPath);
    }

    TexMetadata metadata{};
    ScratchImage scratchImage;
    HRESULT hr = S_OK;

    if (std::filesystem::exists(ddsPath))
    {
        hr = LoadFromDDSFile(ddsPath.c_str(), DDS_FLAGS_NONE, &metadata, scratchImage);
    }
    else
    {
        if (!data || size == 0)
        {
            std::lock_guard lock(mutex);
            loadingSet.erase(keyPath);
            return static_cast<UINT>(-1);
        }

        const float cpuQuality = 1.0f;
        const bool  genMips    = true;

        hr = EnsureDDSCache_CPU(inPath, data, size, ddsPath, cpuQuality, genMips, scratchImage, metadata);
        if (FAILED(hr))
        {
            std::lock_guard lock(mutex);
            loadingSet.erase(keyPath);
            return static_cast<UINT>(-1);
        }
    }

    if (FAILED(hr))
    {
        std::lock_guard lock(mutex);
        loadingSet.erase(keyPath);
        return static_cast<UINT>(-1);
    }

    if (scratchImage.GetImageCount() == 0 || !scratchImage.GetImages() || !scratchImage.GetImages()->pixels)
    {
        OutputDebugStringA("[Error] image invalid\n");
        std::lock_guard lock(mutex);
        loadingSet.erase(keyPath);
        return static_cast<UINT>(-1);
    }

    DX12::Device& device = DX12::Renderer::GetDevice();

    D3D12_RESOURCE_DESC texDesc{};
    if (!BuildResourceDescFromMetadata(metadata, texDesc))
    {
        OutputDebugStringA("[Error] Unsupported texture dimension\n");
        std::lock_guard lock(mutex);
        loadingSet.erase(keyPath);
        return static_cast<UINT>(-1);
    }

    auto allocInfo = device->GetResourceAllocationInfo(0, 1, &texDesc);
    UINT64 placementAlign = (allocInfo.Alignment == 0 || allocInfo.Alignment == 1)
        ? D3D12_DEFAULT_RESOURCE_PLACEMENT_ALIGNMENT
        : allocInfo.Alignment;

    UINT64 alignedHeapOffset = AlignUp(heapOffset, placementAlign);
    if (alignedHeapOffset + allocInfo.SizeInBytes > TextureHeapSize)
    {
        OutputDebugStringA("[Error] TextureHeap overflow\n");
        std::lock_guard lock(mutex);
        loadingSet.erase(keyPath);
        return static_cast<UINT>(-1);
    }

    ComPtr<ID3D12Resource> tex;
    hr = device->CreatePlacedResource(
        heap.Get(),
        alignedHeapOffset,
        &texDesc,
        D3D12_RESOURCE_STATE_COPY_DEST,
        nullptr,
        IID_PPV_ARGS(tex.GetAddressOf()));

    if (FAILED(hr))
    {
        OutputDebugStringA("[Error] CreatePlacedResource failed\n");
        std::lock_guard lock(mutex);
        loadingSet.erase(keyPath);
        return static_cast<UINT>(-1);
    }

    const UINT subresCount = CalcSubresourceCountForUpload(metadata);

    UINT64 alignedUploadOffset = AlignUp(uploadHeapOffset, D3D12_TEXTURE_DATA_PLACEMENT_ALIGNMENT);

    std::vector<D3D12_PLACED_SUBRESOURCE_FOOTPRINT> layouts(subresCount);
    std::vector<UINT>   numRows(subresCount);
    std::vector<UINT64> rowSizes(subresCount);
    UINT64 totalBytes = 0;

    device->GetCopyableFootprints(
        &texDesc,
        0,
        subresCount,
        alignedUploadOffset,
        layouts.data(),
        numRows.data(),
        rowSizes.data(),
        &totalBytes);

    if (alignedUploadOffset + totalBytes > UploadHeapSize)
    {
        OutputDebugStringA("[Error] Upload heap overflow\n");
        std::lock_guard lock(mutex);
        loadingSet.erase(keyPath);
        return static_cast<UINT>(-1);
    }

    BYTE* up = nullptr;
    hr = uploadBuffer->Map(0, nullptr, reinterpret_cast<void**>(&up));
    if (FAILED(hr) || !up)
    {
        OutputDebugStringA("[Error] uploadBuffer Map failed\n");
        std::lock_guard lock(mutex);
        loadingSet.erase(keyPath);
        return static_cast<UINT>(-1);
    }

    if (metadata.dimension == TEX_DIMENSION_TEXTURE3D)
    {
        const UINT mipLevels = static_cast<UINT>(std::max<size_t>(1, metadata.mipLevels));

        for (UINT mip = 0; mip < mipLevels; ++mip)
        {
            const UINT sub = mip; // 3Dは subresource = mip

            const auto& layout = layouts[sub];
            const UINT  dstPitch = layout.Footprint.RowPitch;
            const UINT  rows     = numRows[sub];
            const UINT64 copyBytesPerRow = rowSizes[sub];

            // 1スライスあたりの転送先のスライスピッチ（D3D12の標準配置）
            const UINT64 dstSlicePitch = UINT64(dstPitch) * UINT64(rows);

            BYTE* dstBase = up + layout.Offset;

            const UINT depth = layout.Footprint.Depth;
            for (UINT z = 0; z < depth; ++z)
            {
                const Image* img = scratchImage.GetImage(mip, 0, z);
                if (!img || !img->pixels) continue;

                const BYTE* src = img->pixels;
                const UINT  srcPitch = static_cast<UINT>(img->rowPitch);

                BYTE* dstSlice = dstBase + dstSlicePitch * UINT64(z);

                for (UINT y = 0; y < rows; ++y)
                {
                    memcpy(dstSlice + SIZE_T(dstPitch) * y,
                           src      + SIZE_T(srcPitch) * y,
                           static_cast<SIZE_T>(copyBytesPerRow));
                }
            }
        }
    }
    else
    {
        // 2D/1D/配列：従来通り（slice=0）
        const UINT mipLevels = static_cast<UINT>(std::max<size_t>(1, metadata.mipLevels));
        const UINT arraySize = static_cast<UINT>(std::max<size_t>(1, metadata.arraySize));

        for (UINT item = 0; item < arraySize; ++item)
        {
            for (UINT mip = 0; mip < mipLevels; ++mip)
            {
                const UINT sub = mip + item * mipLevels;

                const Image* img = scratchImage.GetImage(mip, item, 0);
                if (!img || !img->pixels) continue;

                const auto& layout = layouts[sub];
                const UINT  dstPitch = layout.Footprint.RowPitch;
                BYTE* dstBase = up + layout.Offset;

                const BYTE* src = img->pixels;
                const UINT  srcPitch = static_cast<UINT>(img->rowPitch);

                const SIZE_T copyBytesPerRow = static_cast<SIZE_T>(rowSizes[sub]);
                for (UINT y = 0; y < numRows[sub]; ++y)
                {
                    memcpy(dstBase + SIZE_T(dstPitch) * y,
                           src      + SIZE_T(srcPitch) * y,
                           copyBytesPerRow);
                }
            }
        }
    }

    uploadBuffer->Unmap(0, nullptr);

    // 5) CopyTextureRegion（UPLOAD→DEFAULT）全subresource
    DX12::CommandList& cl = commandList;

    {
        auto t1 = CD3DX12_RESOURCE_BARRIER::Transition(
            uploadBuffer.Get(), D3D12_RESOURCE_STATE_GENERIC_READ, D3D12_RESOURCE_STATE_COPY_SOURCE);
        cl->ResourceBarrier(1, &t1);
    }

    for (UINT sub = 0; sub < subresCount; ++sub)
    {
        D3D12_TEXTURE_COPY_LOCATION dstLoc{};
        dstLoc.pResource = tex.Get();
        dstLoc.Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;
        dstLoc.SubresourceIndex = sub;

        D3D12_TEXTURE_COPY_LOCATION srcLoc{};
        srcLoc.pResource = uploadBuffer.Get();
        srcLoc.Type = D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT;
        srcLoc.PlacedFootprint = layouts[sub];

        cl->CopyTextureRegion(&dstLoc, 0, 0, 0, &srcLoc, nullptr);
    }

    {
        auto t2 = CD3DX12_RESOURCE_BARRIER::Transition(
            uploadBuffer.Get(), D3D12_RESOURCE_STATE_COPY_SOURCE, D3D12_RESOURCE_STATE_GENERIC_READ);
        cl->ResourceBarrier(1, &t2);
    }

    {
        auto barrier = CD3DX12_RESOURCE_BARRIER::Transition(
            tex.Get(), D3D12_RESOURCE_STATE_COPY_DEST, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
        cl->ResourceBarrier(1, &barrier);
    }

    auto texture = new DX12::Texture(keyPath.string(), tex, alignedHeapOffset);
    DX12::Renderer::GetDescriptorHeap().Allocate(*texture);

    heapOffset       = AlignUp(alignedHeapOffset + allocInfo.SizeInBytes, D3D12_DEFAULT_RESOURCE_PLACEMENT_ALIGNMENT);
    uploadHeapOffset = AlignUp(alignedUploadOffset + totalBytes, D3D12_TEXTURE_DATA_PLACEMENT_ALIGNMENT);

    {
        std::lock_guard lock(mutex);
        textures[keyPath] = texture;
        loadingSet.erase(keyPath);
    }

    TextureBuffer tb;
    tb.resourceDeacriptorHeapIndex = texture->ResourceDescriptorHeapIndex();
    if (factor)
    {
        tb.factor[0] = factor[0];
        tb.factor[1] = factor[1];
        tb.factor[2] = factor[2];
        tb.factor[3] = factor[3];
    }
    textureBuffer.Add(tb);

    static int num = 0;
    return num++;
}
