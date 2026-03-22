#include "core/gltf/GltfLoader.h"

#include <fastgltf/tools.hpp>

GltfAsset* GltfLoader::Load(const std::filesystem::path& path)
{
    auto dataResult = fastgltf::GltfDataBuffer::FromPath(path);
    if (!dataResult) return nullptr;

    fastgltf::Parser parser;
    auto assetResult = parser.loadGltf(
        dataResult.get(),
        path.parent_path()              // glTF ファイルのディレクトリ
    );
    if (!assetResult) return nullptr;

    fastgltf::Asset& asset = assetResult.get();

	GltfAsset* gltfAsset = new GltfAsset();
    gltfAsset->path = path;
    for (auto& buffer : asset.buffers)
    {
        GltfBuffer b;
        // buffer.data から実際のポインタを取得
        std::visit(fastgltf::visitor{
            [&](fastgltf::sources::Array& source)
        {
            if constexpr (requires { source.bytes.data(); source.bytes.size(); })
            {
                auto span = std::span<const std::byte>(source.bytes.data(), source.bytes.size());
                b.bytes.assign(span.begin(), span.end());
            }
            b.byteSize = source.bytes.size();
        },
                   [&](auto&) {}
                   }, buffer.data);
		gltfAsset->buffers.push_back(std::move(b));
    }

    for (auto& bufferView : asset.bufferViews)
    {
        GltfBufferView bv;
		bv.bufferIndex = bufferView.bufferIndex;
		bv.byteOffset = bufferView.byteOffset;
		bv.byteLength = bufferView.byteLength;
		gltfAsset->bufferViews.push_back(std::move(bv));
    }

    for (auto& image : asset.images)
    {
        GltfImage i;
        std::visit(fastgltf::visitor{
            [](auto&) {},
            [&](fastgltf::sources::BufferView& view)
        {
            i.bufferViewIndex = view.bufferViewIndex;
        },
                   }, image.data);
        i.name = image.name;
        gltfAsset->images.push_back(std::move(i));
    }

	for (auto& texture : asset.textures)
    {
        if (texture.imageIndex.has_value())
        {
            GltfTexture t;
			t.imageIndex = *texture.imageIndex;
			gltfAsset->textures.push_back(std::move(t));
        }
    }

    for (auto& material : asset.materials)
    {
        GltfMaterial m;

        m.baseColorFactor = material.pbrData.baseColorFactor;
        if (material.pbrData.baseColorTexture.has_value())
        {
            m.baseColorTextureIndex = material.pbrData.baseColorTexture->textureIndex;
        }

        if (material.normalTexture.has_value())
        {
            m.normalTextureIndex = material.normalTexture->textureIndex;
        }

        m.emissiveFactor = material.emissiveFactor;
		m.emissiveStrength = material.emissiveStrength;
        if (material.emissiveTexture.has_value())
        {
			m.emissiveTextureIndex = material.emissiveTexture->textureIndex;
        }

        m.metallicFactor = material.pbrData.metallicFactor;
        m.roughnessFactor = material.pbrData.roughnessFactor;
        if (material.pbrData.metallicRoughnessTexture.has_value())
        {
            m.metallicRoughnessTextureIndex = material.pbrData.metallicRoughnessTexture->textureIndex;
        }

        gltfAsset->materials.push_back(std::move(m));
    }

    for (auto& mesh : asset.meshes)
    {
        for (auto& primitive : mesh.primitives)
        {
			GltfPrimitive p;

            if (auto posAttrIt = primitive.findAttribute("POSITION"); posAttrIt != primitive.attributes.end())
            {
                std::size_t posAccessorIndex = posAttrIt->accessorIndex;
                fastgltf::Accessor& posAccessor = asset.accessors[posAccessorIndex];
                std::vector<fastgltf::math::fvec3> positions;
                positions.resize(posAccessor.count);
                fastgltf::iterateAccessorWithIndex<fastgltf::math::fvec3>(
                    asset, posAccessor,
                    [&](const fastgltf::math::fvec3& p, std::size_t index)
                {
					fastgltf::math::fvec3 pos = p;
					pos[0] = -pos[0]; // X軸反転 
                    positions[index] = pos;
                }
                );
                p.positions = std::move(positions);
            }

			if (auto normalAttrIt = primitive.findAttribute("NORMAL"); normalAttrIt != primitive.attributes.end())
            {
                std::size_t normalAccessorIndex = normalAttrIt->accessorIndex;
                fastgltf::Accessor& normalAccessor = asset.accessors[normalAccessorIndex];
                std::vector<fastgltf::math::fvec3> normals;
                normals.resize(normalAccessor.count);
                fastgltf::iterateAccessorWithIndex<fastgltf::math::fvec3>(
                    asset, normalAccessor,
                    [&](const fastgltf::math::fvec3& n, std::size_t index)
                {
					fastgltf::math::fvec3 nrm = n;
                    nrm[0] = -nrm[0]; // X軸反転
					normals[index] = nrm;
                }
                );
                p.normals = std::move(normals);
            }

			if (auto uvAttrIt = primitive.findAttribute("TEXCOORD_0"); uvAttrIt != primitive.attributes.end())
            {
                std::size_t uvAccessorIndex = uvAttrIt->accessorIndex;
                fastgltf::Accessor& uvAccessor = asset.accessors[uvAccessorIndex];
                std::vector<fastgltf::math::fvec2> uvs;
                uvs.resize(uvAccessor.count);
                fastgltf::iterateAccessorWithIndex<fastgltf::math::fvec2>(
                    asset, uvAccessor,
                    [&](const fastgltf::math::fvec2& uv, std::size_t index)
                {
                    uvs[index] = uv;
                }
                );
                p.uvs = std::move(uvs);
            }

            if (auto tangentAttrIt = primitive.findAttribute("TANGENT"); tangentAttrIt != primitive.attributes.end())
            {
                std::size_t tangentAccessorIndex = tangentAttrIt->accessorIndex;
                fastgltf::Accessor& tangentAccessor = asset.accessors[tangentAccessorIndex];
                std::vector<fastgltf::math::fvec4> tangents;
                tangents.resize(tangentAccessor.count);
                fastgltf::iterateAccessorWithIndex<fastgltf::math::fvec4>(
                    asset, tangentAccessor,
                    [&](const fastgltf::math::fvec4& t, std::size_t index)
                {
                    tangents[index] = t;
                }
                );
                p.tangents = std::move(tangents);
			}

            if (primitive.indicesAccessor.has_value()) {
                auto indexAccessorIndex = *primitive.indicesAccessor;
                fastgltf::Accessor& indexAccessor = asset.accessors[indexAccessorIndex];

                std::vector<std::uint32_t> indices;
                indices.reserve(indexAccessor.count);

                fastgltf::iterateAccessor<std::uint32_t>(
                    asset, indexAccessor,
                    [&](std::uint32_t idx)
                {
                    indices.push_back(idx);
                }
                );

                p.indices = std::move(indices);
            }

            if (primitive.materialIndex.has_value())
            {
				p.materialIndex = *primitive.materialIndex;
            }

			gltfAsset->primitives.push_back(std::move(p));
        }
    }

    

    return gltfAsset;
}