#include "glb_asset_loader.h"

#include <cstring>
#include <fstream>

namespace driveverse {

namespace {
constexpr uint32_t kGlbMagic = 0x46546C67u;       // "glTF"
constexpr uint32_t kChunkJson = 0x4E4F534Au;      // "JSON"
constexpr uint32_t kChunkBin = 0x004E4942u;       // "BIN\0"

uint32_t readU32LE(const uint8_t* p) {
    return static_cast<uint32_t>(p[0]) |
           (static_cast<uint32_t>(p[1]) << 8) |
           (static_cast<uint32_t>(p[2]) << 16) |
           (static_cast<uint32_t>(p[3]) << 24);
}
}  // namespace

GlbAssetSummary GlbAssetLoader::inspectBuffer(const std::string& filename, const uint8_t* data, size_t size) {
    GlbAssetSummary out;
    out.filename = filename;
    if (!data || size < 12) return out;

    uint32_t magic = readU32LE(data);
    uint32_t version = readU32LE(data + 4);
    uint32_t totalLen = readU32LE(data + 8);
    if (magic != kGlbMagic || version != 2) return out;

    out.validGlb = true;
    out.gltfVersion = version;
    out.totalBytes = totalLen;

    size_t offset = 12;
    while (offset + 8 <= size) {
        uint32_t chunkLen = readU32LE(data + offset);
        uint32_t chunkType = readU32LE(data + offset + 4);
        offset += 8;
        if (offset + chunkLen > size) break;
        if (chunkType == kChunkJson) {
            out.jsonChunkBytes = chunkLen;
            std::string json(reinterpret_cast<const char*>(data + offset), chunkLen);
            if (json.find("image/png") != std::string::npos ||
                json.find("image/jpeg") != std::string::npos ||
                json.find("4096") != std::string::npos ||
                json.find("4k") != std::string::npos) {
                out.has4KTexturesHint = true;
            }
        } else if (chunkType == kChunkBin) {
            out.binChunkBytes = chunkLen;
        }
        offset += chunkLen;
    }
    return out;
}

GlbAssetSummary GlbAssetLoader::inspectFile(const std::string& filepath) {
    std::ifstream ifs(filepath, std::ios::binary | std::ios::ate);
    if (!ifs.is_open()) {
        GlbAssetSummary missing;
        missing.filename = filepath;
        return missing;
    }
    std::streamsize sz = ifs.tellg();
    if (sz <= 0) {
        GlbAssetSummary empty;
        empty.filename = filepath;
        return empty;
    }
    ifs.seekg(0, std::ios::beg);
    std::vector<uint8_t> buf(static_cast<size_t>(sz));
    if (!ifs.read(reinterpret_cast<char*>(buf.data()), sz)) {
        GlbAssetSummary err;
        err.filename = filepath;
        return err;
    }
    return inspectBuffer(filepath, buf.data(), buf.size());
}

}  // namespace driveverse
