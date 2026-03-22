#pragma once
#include "core/gltf/GltfAsset.h"

class GltfLoader
{
public:
	static GltfAsset* Load(const std::filesystem::path& path);
};