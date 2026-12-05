#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace driveverse {

struct GlbAssetSummary {
    std::string filename;
    bool validGlb = false;
    uint32_t gltfVersion = 0;
    uint32_t totalBytes = 0;
    uint32_t jsonChunkBytes = 0;
    uint32_t binChunkBytes = 0;
    bool has4KTexturesHint = false;
};

// Lightweight zero-dependency GLB 2.0 binary container parser for Android assets
class GlbAssetLoader {
public:
    static GlbAssetSummary inspectBuffer(const std::string& filename, const uint8_t* data, size_t size);
    static GlbAssetSummary inspectFile(const std::string& filepath);
};

}  // namespace driveverse
