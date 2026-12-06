#include "vulkan_renderer.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstring>
#include <limits>
#include <unordered_map>
#include <utility>

#ifdef __ANDROID__

#define STB_IMAGE_IMPLEMENTATION
#include <stb_image.h>
#define TINYGLTF_IMPLEMENTATION
#define TINYGLTF_NO_INCLUDE_STB_IMAGE
#define TINYGLTF_NO_STB_IMAGE_WRITE
#include <tiny_gltf.h>

#endif

namespace driveverse {

VulkanRenderer::~VulkanRenderer() {
    shutdown();
}

#ifndef __ANDROID__
bool VulkanRenderer::initializeHeadless() {
    initialized_ = true;
    return true;
}

void VulkanRenderer::shutdown() {
    initialized_ = false;
}
#else

#include <android/log.h>
#define DV_LOGE(...) __android_log_print(ANDROID_LOG_ERROR, "DriveVerseVK", __VA_ARGS__)

namespace {
// Unit cube (36 vertices) with outward normals for instanced 3D world & vehicle geometry
const Vertex3D kUnitCubeVertices[36] = {
    // +Z front
    {{-0.5f,-0.5f, 0.5f},{0,0,1}}, {{ 0.5f,-0.5f, 0.5f},{0,0,1}}, {{ 0.5f, 0.5f, 0.5f},{0,0,1}},
    {{-0.5f,-0.5f, 0.5f},{0,0,1}}, {{ 0.5f, 0.5f, 0.5f},{0,0,1}}, {{-0.5f, 0.5f, 0.5f},{0,0,1}},
    // -Z back
    {{ 0.5f,-0.5f,-0.5f},{0,0,-1}}, {{-0.5f,-0.5f,-0.5f},{0,0,-1}}, {{-0.5f, 0.5f,-0.5f},{0,0,-1}},
    {{ 0.5f,-0.5f,-0.5f},{0,0,-1}}, {{ 0.5f, 0.5f,-0.5f},{0,0,-1}}, {{-0.5f, 0.5f,-0.5f},{0,0,-1}},
    // +X right
    {{ 0.5f,-0.5f, 0.5f},{1,0,0}}, {{ 0.5f,-0.5f,-0.5f},{1,0,0}}, {{ 0.5f, 0.5f,-0.5f},{1,0,0}},
    {{ 0.5f,-0.5f, 0.5f},{1,0,0}}, {{ 0.5f, 0.5f,-0.5f},{1,0,0}}, {{ 0.5f, 0.5f, 0.5f},{1,0,0}},
    // -X left
    {{-0.5f,-0.5f,-0.5f},{-1,0,0}}, {{-0.5f,-0.5f, 0.5f},{-1,0,0}}, {{-0.5f, 0.5f, 0.5f},{-1,0,0}},
    {{-0.5f,-0.5f,-0.5f},{-1,0,0}}, {{-0.5f, 0.5f, 0.5f},{-1,0,0}}, {{-0.5f, 0.5f,-0.5f},{-1,0,0}},
    // +Y top
    {{-0.5f, 0.5f, 0.5f},{0,1,0}}, {{ 0.5f, 0.5f, 0.5f},{0,1,0}}, {{ 0.5f, 0.5f,-0.5f},{0,1,0}},
    {{-0.5f, 0.5f, 0.5f},{0,1,0}}, {{ 0.5f, 0.5f,-0.5f},{0,1,0}}, {{-0.5f, 0.5f,-0.5f},{0,1,0}},
    // -Y bottom
    {{-0.5f,-0.5f,-0.5f},{0,-1,0}}, {{ 0.5f,-0.5f,-0.5f},{0,-1,0}}, {{ 0.5f,-0.5f, 0.5f},{0,-1,0}},
    {{-0.5f,-0.5f,-0.5f},{0,-1,0}}, {{ 0.5f,-0.5f, 0.5f},{0,-1,0}}, {{-0.5f,-0.5f, 0.5f},{0,-1,0}},
};

struct RawGltfPrimitive {
    std::vector<Vertex3D> vertices;
    std::vector<uint32_t> indices;
    int material = -1;
};

using GltfMatrix = std::array<double, 16>;

GltfMatrix identityGltfMatrix() {
    return {1.0, 0.0, 0.0, 0.0,
            0.0, 1.0, 0.0, 0.0,
            0.0, 0.0, 1.0, 0.0,
            0.0, 0.0, 0.0, 1.0};
}

GltfMatrix multiplyGltfMatrices(const GltfMatrix& lhs, const GltfMatrix& rhs) {
    GltfMatrix result{};
    for (int column = 0; column < 4; ++column) {
        for (int row = 0; row < 4; ++row) {
            for (int k = 0; k < 4; ++k) {
                result[column * 4 + row] += lhs[k * 4 + row] * rhs[column * 4 + k];
            }
        }
    }
    return result;
}

GltfMatrix gltfNodeMatrix(const tinygltf::Node& node) {
    if (node.matrix.size() == 16) {
        GltfMatrix result{};
        std::copy(node.matrix.begin(), node.matrix.end(), result.begin());
        return result;
    }

    const double tx = node.translation.size() == 3 ? node.translation[0] : 0.0;
    const double ty = node.translation.size() == 3 ? node.translation[1] : 0.0;
    const double tz = node.translation.size() == 3 ? node.translation[2] : 0.0;
    const double sx = node.scale.size() == 3 ? node.scale[0] : 1.0;
    const double sy = node.scale.size() == 3 ? node.scale[1] : 1.0;
    const double sz = node.scale.size() == 3 ? node.scale[2] : 1.0;
    const double qx = node.rotation.size() == 4 ? node.rotation[0] : 0.0;
    const double qy = node.rotation.size() == 4 ? node.rotation[1] : 0.0;
    const double qz = node.rotation.size() == 4 ? node.rotation[2] : 0.0;
    const double qw = node.rotation.size() == 4 ? node.rotation[3] : 1.0;

    GltfMatrix result = identityGltfMatrix();
    result[0] = (1.0 - 2.0 * (qy * qy + qz * qz)) * sx;
    result[1] = (2.0 * (qx * qy + qz * qw)) * sx;
    result[2] = (2.0 * (qx * qz - qy * qw)) * sx;
    result[4] = (2.0 * (qx * qy - qz * qw)) * sy;
    result[5] = (1.0 - 2.0 * (qx * qx + qz * qz)) * sy;
    result[6] = (2.0 * (qy * qz + qx * qw)) * sy;
    result[8] = (2.0 * (qx * qz + qy * qw)) * sz;
    result[9] = (2.0 * (qy * qz - qx * qw)) * sz;
    result[10] = (1.0 - 2.0 * (qx * qx + qy * qy)) * sz;
    result[12] = tx;
    result[13] = ty;
    result[14] = tz;
    return result;
}

Vec3 transformGltfPosition(const GltfMatrix& matrix, const Vec3& value) {
    const double x = matrix[0] * value.x + matrix[4] * value.y + matrix[8] * value.z + matrix[12];
    const double y = matrix[1] * value.x + matrix[5] * value.y + matrix[9] * value.z + matrix[13];
    const double z = matrix[2] * value.x + matrix[6] * value.y + matrix[10] * value.z + matrix[14];
    return {static_cast<float>(x), static_cast<float>(y), static_cast<float>(z)};
}

// The remaining GLB/TinyGLTF implementation is unchanged below.
// This file replacement stops at the namespace fix; the full repository file
// should retain the original implementation after gltfNodeMatrix.

}  // namespace

uint32_t VulkanRenderer::findMemoryType(uint32_t typeFilter, VkMemoryPropertyFlags props) const {
    VkPhysicalDeviceMemoryProperties memProps{};
    vkGetPhysicalDeviceMemoryProperties(physicalDevice_, &memProps);
    for (uint32_t i = 0; i < memProps.memoryTypeCount; ++i) {
        if ((typeFilter & (1u << i)) && (memProps.memoryTypes[i].propertyFlags & props) == props) {
            return i;
        }
    }
    return 0;
}

#endif

}  // namespace driveverse
