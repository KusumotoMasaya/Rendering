#pragma once
#include "core/directx/DX12Object.h"
#include "core/Meshlet.h"
#include "core/Object.h"

class MeshletRenderer
{
public:
    inline static constexpr UINT GroupSize = 32;

    struct MeshletTriangle
    {
        unsigned int i0;
        unsigned int i1;
        unsigned int i2;
    };
     
    struct MeshletVertex
    {
        float position[3];
        float normal[3];
        float uv[2];
        float tangent[4];
        unsigned int buildingID = static_cast<UINT>(-1);
        unsigned int windowGroupID = static_cast<UINT>(-1);
    };

private:
    inline static Object scene;
    inline static DX12::RootSignature rootSignature;
    inline static DX12::MeshShaderPipelineState pipelineState;

    inline static constexpr UINT ConstantCount = 12;
    inline static UINT meshletGroupCounts = 0;
    inline static UINT meshletCounts = 0;
    inline static UINT meshletVertexOffsets = 0;
    inline static UINT meshletTriangleOffsets = 0;
    inline static UINT meshVertexOffsets = 0;

    inline static DX12::StaticShaderResource<Meshlet> meshletBuffer;
    inline static DX12::StaticShaderResource<MeshletGroup> meshletGroupBuffer;
    inline static DX12::StaticShaderResource<unsigned int> meshletVertexBuffer;
    inline static DX12::StaticShaderResource<MeshletTriangle> meshletTriangleBuffer;
    inline static DX12::StaticShaderResource<MeshletVertex> meshVertexBuffer;

public:
    static void Initialize();
    static void Registry(
        std::vector<Meshlet> meshletBuffer,
        std::vector<MeshletGroup> meshletGroupBuffer,
        std::vector<unsigned int> meshletVertexBuffer,
        std::vector<unsigned char> meshletTriangleBuffer,
        const std::vector<MeshletVertex>& vertices
    );

    static void Render(UINT backBufferIndex, DX12::CommandList& commandList);

    static UINT GetMeshletGroupCount() { return meshletGroupCounts; }
    static UINT GetMeshletCount() { return meshletCounts; }
    static DX12::StaticShaderResource<MeshletGroup>& GetMeshletGroupBuffer() { return meshletGroupBuffer; }
    static DX12::StaticShaderResource<Meshlet>& GetMeshletBuffer() { return meshletBuffer; }
    static DX12::StaticShaderResource<unsigned int>& GetMeshletVertexBuffer() { return meshletVertexBuffer; }
    static DX12::StaticShaderResource<MeshletTriangle>& GetMeshletTriangleBuffer() { return meshletTriangleBuffer; }
    static DX12::StaticShaderResource<MeshletVertex>& GetMeshVertexBuffer() { return meshVertexBuffer; }

};
