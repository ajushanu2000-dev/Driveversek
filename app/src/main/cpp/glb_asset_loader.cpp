#include "glb_asset_loader.h"

#include <fstream>

namespace driveverse {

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
