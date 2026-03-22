#pragma once
#include <fastgltf/core.hpp>

struct GltfBuffer
{
	static constexpr size_t InvalidIndex = static_cast<size_t>(-1);
	
	std::vector<std::byte> bytes;
	size_t byteSize = 0;
};

struct GltfBufferView
{
	static constexpr size_t InvalidIndex = static_cast<size_t>(-1);

	size_t bufferIndex = GltfBuffer::InvalidIndex;
	size_t byteOffset = 0;
	size_t byteLength = 0;
};

struct GltfImage
{
	static constexpr size_t InvalidIndex = static_cast<size_t>(-1);

	std::pmr::string name;
	size_t bufferViewIndex = GltfBufferView::InvalidIndex;
};

struct GltfTexture
{
	static constexpr size_t InvalidIndex = static_cast<size_t>(-1);

	size_t imageIndex = GltfImage::InvalidIndex;
};

struct GltfMaterial
{
	static constexpr size_t InvalidIndex = static_cast<size_t>(-1);

	fastgltf::math::fvec4 baseColorFactor = fastgltf::math::fvec4(1.0f, 1.0f, 1.0f, 1.0f);
	fastgltf::math::fvec3 emissiveFactor = fastgltf::math::fvec3(1.0f, 1.0f, 1.0f);
	fastgltf::num emissiveStrength = 1.0f;
	fastgltf::num metallicFactor = 1.0f;
	fastgltf::num roughnessFactor = 1.0f;
	size_t baseColorTextureIndex = GltfTexture::InvalidIndex;
	size_t normalTextureIndex = GltfTexture::InvalidIndex;
	size_t emissiveTextureIndex = GltfTexture::InvalidIndex;
	size_t metallicRoughnessTextureIndex = GltfTexture::InvalidIndex;
};

struct GltfPrimitive
{
	std::vector<fastgltf::math::fvec3> positions;
	std::vector<fastgltf::math::fvec3> normals;
	std::vector<fastgltf::math::fvec2> uvs;
	std::vector<fastgltf::math::fvec4> tangents;
	std::vector<std::uint32_t> indices;
	size_t materialIndex = GltfMaterial::InvalidIndex;
};



struct GltfAsset
{
	std::filesystem::path path;
	std::vector<GltfPrimitive> primitives;
	std::vector<GltfMaterial> materials;
	std::vector<GltfTexture> textures;
	std::vector<GltfImage> images;
	std::vector<GltfBufferView> bufferViews;
	std::vector<GltfBuffer> buffers;
};