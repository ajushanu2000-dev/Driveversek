#pragma once

#include <cstddef>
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
    static GlbAssetSummary inspectBuffer(const std::string& filename, const uint8_t* data,
                                         size_t size) {
        GlbAssetSummary out;
        out.filename = filename;
        if (!data || size < 12) return out;

        const auto readU32LE = [](const uint8_t* bytes) {
            return static_cast<uint32_t>(bytes[0]) |
                   (static_cast<uint32_t>(bytes[1]) << 8) |
                   (static_cast<uint32_t>(bytes[2]) << 16) |
                   (static_cast<uint32_t>(bytes[3]) << 24);
        };
        constexpr uint32_t kGlbMagic = 0x46546C67u;
        constexpr uint32_t kChunkJson = 0x4E4F534Au;
        constexpr uint32_t kChunkBin = 0x004E4942u;
        const uint32_t magic = readU32LE(data);
        const uint32_t version = readU32LE(data + 4);
        const uint32_t totalLength = readU32LE(data + 8);
        if (magic != kGlbMagic || version != 2) return out;

        out.validGlb = true;
        out.gltfVersion = version;
        out.totalBytes = totalLength;
        size_t offset = 12;
        while (offset <= size && size - offset >= 8) {
            const uint32_t chunkLength = readU32LE(data + offset);
            const uint32_t chunkType = readU32LE(data + offset + 4);
            offset += 8;
            if (chunkLength > size - offset) break;
            if (chunkType == kChunkJson) {
                out.jsonChunkBytes = chunkLength;
                const std::string json(reinterpret_cast<const char*>(data + offset), chunkLength);
                if (json.find("image/png") != std::string::npos ||
                    json.find("image/jpeg") != std::string::npos ||
                    json.find("4096") != std::string::npos ||
                    json.find("4k") != std::string::npos) {
                    out.has4KTexturesHint = true;
                }
            } else if (chunkType == kChunkBin) {
                out.binChunkBytes = chunkLength;
            }
            offset += chunkLength;
        }
        return out;
    }

    static GlbAssetSummary inspectFile(const std::string& filepath);
};

}  // namespace driveverse
