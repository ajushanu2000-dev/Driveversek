#include "vulkan_renderer.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstddef>
#include <cstring>
#include <limits>
#include <unordered_map>
#include <utility>

namespace driveverse {

VulkanRenderer::~VulkanRenderer() {
    shutdown();
}
}

#ifndef __ANDROID__
namespace driveverse {

bool VulkanRenderer::initializeHeadless() {
    initialized_ = true;
    return true;
}

void VulkanRenderer::shutdown() {
    initialized_ = false;
}

}  // namespace driveverse
#else

#define STB_IMAGE_IMPLEMENTATION
#include <stb_image.h>
#define TINYGLTF_IMPLEMENTATION
#define TINYGLTF_NO_INCLUDE_STB_IMAGE
#define TINYGLTF_NO_STB_IMAGE_WRITE
#include <tiny_gltf.h>

#include <android/api-level.h>
#include <android/log.h>
#define DV_LOGE(...) __android_log_print(ANDROID_LOG_ERROR, "DriveVerseVK", __VA_ARGS__)
#define DV_LOGI(...) __android_log_print(ANDROID_LOG_INFO, "DriveVerseVK", __VA_ARGS__)

namespace driveverse {

namespace {
constexpr uint64_t kMaxMobileGlbBytes = 150ull * 1024ull * 1024ull;

// Unit cube (36 vertices) with outward normals for instanced 3D world & vehicle geometry
const Vertex3D kUnitCubeVertices[36] = {
    // +Z front
    {{-0.5f,-0.5f, 0.5f},{0,0,1}}, {{ 0.5f,-0.5f, 0.5f},{0,0,1}}, {{ 0.5f, 0.5f, 0.5f},{0,0,1}},
    {{-0.5f,-0.5f, 0.5f},{0,0,1}}, {{ 0.5f, 0.5f, 0.5f},{0,0,1}}, {{-0.5f, 0.5f, 0.5f},{0,0,1}},
    // -Z back
    {{ 0.5f,-0.5f,-0.5f},{0,0,-1}}, {{-0.5f,-0.5f,-0.5f},{0,0,-1}}, {{-0.5f, 0.5f,-0.5f},{0,0,-1}},
    {{ 0.5f,-0.5f,-0.5f},{0,0,-1}}, {{-0.5f, 0.5f,-0.5f},{0,0,-1}}, {{ 0.5f, 0.5f,-0.5f},{0,0,-1}},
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

const Vertex3D kUnitGableVertices[24] = {
    // East gable triangle (+X)
    {{ 0.5f, -0.5f, -0.5f}, { 1.0f, 0.0f, 0.0f}, {0.0f, 0.0f}},
    {{ 0.5f, -0.5f,  0.5f}, { 1.0f, 0.0f, 0.0f}, {1.0f, 0.0f}},
    {{ 0.5f,  0.5f,  0.0f}, { 1.0f, 0.0f, 0.0f}, {0.5f, 1.0f}},
    // West gable triangle (-X)
    {{-0.5f, -0.5f,  0.5f}, {-1.0f, 0.0f, 0.0f}, {0.0f, 0.0f}},
    {{-0.5f, -0.5f, -0.5f}, {-1.0f, 0.0f, 0.0f}, {1.0f, 0.0f}},
    {{-0.5f,  0.5f,  0.0f}, {-1.0f, 0.0f, 0.0f}, {0.5f, 1.0f}},
    // South roof slope (+Z)
    {{-0.5f, -0.5f,  0.5f}, { 0.0f, 0.4472f,  0.8944f}, {0.0f, 0.0f}},
    {{ 0.5f, -0.5f,  0.5f}, { 0.0f, 0.4472f,  0.8944f}, {1.0f, 0.0f}},
    {{ 0.5f,  0.5f,  0.0f}, { 0.0f, 0.4472f,  0.8944f}, {1.0f, 1.0f}},
    {{-0.5f, -0.5f,  0.5f}, { 0.0f, 0.4472f,  0.8944f}, {0.0f, 0.0f}},
    {{ 0.5f,  0.5f,  0.0f}, { 0.0f, 0.4472f,  0.8944f}, {1.0f, 1.0f}},
    {{-0.5f,  0.5f,  0.0f}, { 0.0f, 0.4472f,  0.8944f}, {0.0f, 1.0f}},
    // North roof slope (-Z)
    {{ 0.5f, -0.5f, -0.5f}, { 0.0f, 0.4472f, -0.8944f}, {0.0f, 0.0f}},
    {{-0.5f, -0.5f, -0.5f}, { 0.0f, 0.4472f, -0.8944f}, {1.0f, 0.0f}},
    {{-0.5f,  0.5f,  0.0f}, { 0.0f, 0.4472f, -0.8944f}, {1.0f, 1.0f}},
    {{ 0.5f, -0.5f, -0.5f}, { 0.0f, 0.4472f, -0.8944f}, {0.0f, 0.0f}},
    {{-0.5f,  0.5f,  0.0f}, { 0.0f, 0.4472f, -0.8944f}, {1.0f, 1.0f}},
    {{ 0.5f,  0.5f,  0.0f}, { 0.0f, 0.4472f, -0.8944f}, {0.0f, 1.0f}},
    // Bottom cap (-Y)
    {{-0.5f, -0.5f, -0.5f}, { 0.0f, -1.0f, 0.0f}, {0.0f, 0.0f}},
    {{ 0.5f, -0.5f, -0.5f}, { 0.0f, -1.0f, 0.0f}, {1.0f, 0.0f}},
    {{ 0.5f, -0.5f,  0.5f}, { 0.0f, -1.0f, 0.0f}, {1.0f, 1.0f}},
    {{-0.5f, -0.5f, -0.5f}, { 0.0f, -1.0f, 0.0f}, {0.0f, 0.0f}},
    {{ 0.5f, -0.5f,  0.5f}, { 0.0f, -1.0f, 0.0f}, {1.0f, 1.0f}},
    {{-0.5f, -0.5f,  0.5f}, { 0.0f, -1.0f, 0.0f}, {0.0f, 1.0f}},
};

struct RawGltfPrimitive {
    std::vector<Vertex3D> vertices;
    std::vector<uint32_t> indices;
    int material = -1;
    std::string nodeName;
    std::string meshName;
    Vec3 wheelPivot;
    bool isWheel = false;
    bool isFrontWheel = false;
};

using GltfMatrix = std::array<double, 16>;

bool isWheelName(const std::string& name) {
    std::string lowerName = name;
    std::transform(lowerName.begin(), lowerName.end(), lowerName.begin(),
                   [](unsigned char ch) { return static_cast<char>(std::tolower(ch)); });
    if (lowerName.find("steer") != std::string::npos || lowerName.find("cabin") != std::string::npos || lowerName.find("interior") != std::string::npos || lowerName.find("cockpit") != std::string::npos) return false;
    for (const char* token : {"wheel", "tyre", "tire", "rim", "hub"}) {
        if (lowerName.find(token) != std::string::npos) return true;
    }
    return false;
}

Mat4 rotationXMatrix(float angle) {
    Mat4 matrix = Mat4::identity();
    const float cosine = std::cos(angle);
    const float sine = std::sin(angle);
    matrix.m[5] = cosine;
    matrix.m[6] = sine;
    matrix.m[9] = -sine;
    matrix.m[10] = cosine;
    return matrix;
}

Mat4 rotationAroundWheelPivot(const Vec3& pivot, float spin, float steer) {
    const Mat4 toPivot = Mat4::translateRotateScale(pivot, 0.0f, {1.0f, 1.0f, 1.0f});
    const Mat4 steerRotation = Mat4::translateRotateScale({}, steer, {1.0f, 1.0f, 1.0f});
    const Mat4 spinRotation = rotationXMatrix(spin);
    const Mat4 fromPivot = Mat4::translateRotateScale(
        {-pivot.x, -pivot.y, -pivot.z}, 0.0f, {1.0f, 1.0f, 1.0f});
    return toPivot * steerRotation * spinRotation * fromPivot;
}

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

Vec3 transformGltfNormal(const GltfMatrix& matrix, const Vec3& value) {
    const double a00 = matrix[0], a01 = matrix[4], a02 = matrix[8];
    const double a10 = matrix[1], a11 = matrix[5], a12 = matrix[9];
    const double a20 = matrix[2], a21 = matrix[6], a22 = matrix[10];
    const double c00 = a11 * a22 - a12 * a21;
    const double c01 = a12 * a20 - a10 * a22;
    const double c02 = a10 * a21 - a11 * a20;
    const double c10 = a02 * a21 - a01 * a22;
    const double c11 = a00 * a22 - a02 * a20;
    const double c12 = a01 * a20 - a00 * a21;
    const double c20 = a01 * a12 - a02 * a11;
    const double c21 = a02 * a10 - a00 * a12;
    const double c22 = a00 * a11 - a01 * a10;
    const double determinant = a00 * c00 + a01 * c01 + a02 * c02;
    if (std::abs(determinant) < 1.0e-12) return normalize(value);
    const double orientation = determinant < 0.0 ? -1.0 : 1.0;
    return normalize({
        static_cast<float>(orientation * (c00 * value.x + c01 * value.y + c02 * value.z)),
        static_cast<float>(orientation * (c10 * value.x + c11 * value.y + c12 * value.z)),
        static_cast<float>(orientation * (c20 * value.x + c21 * value.y + c22 * value.z))
    });
}

float gltfComponentValue(const unsigned char* data, int componentType, bool normalized) {
    switch (componentType) {
        case TINYGLTF_COMPONENT_TYPE_FLOAT: {
            float value = 0.0f;
            std::memcpy(&value, data, sizeof(value));
            return value;
        }
        case TINYGLTF_COMPONENT_TYPE_DOUBLE: {
            double value = 0.0;
            std::memcpy(&value, data, sizeof(value));
            return static_cast<float>(value);
        }
        case TINYGLTF_COMPONENT_TYPE_BYTE: {
            int8_t value = 0;
            std::memcpy(&value, data, sizeof(value));
            return normalized ? std::max(-1.0f, static_cast<float>(value) / 127.0f)
                              : static_cast<float>(value);
        }
        case TINYGLTF_COMPONENT_TYPE_UNSIGNED_BYTE:
            return normalized ? static_cast<float>(*data) / 255.0f : static_cast<float>(*data);
        case TINYGLTF_COMPONENT_TYPE_SHORT: {
            int16_t value = 0;
            std::memcpy(&value, data, sizeof(value));
            return normalized ? std::max(-1.0f, static_cast<float>(value) / 32767.0f)
                              : static_cast<float>(value);
        }
        case TINYGLTF_COMPONENT_TYPE_UNSIGNED_SHORT: {
            uint16_t value = 0;
            std::memcpy(&value, data, sizeof(value));
            return normalized ? static_cast<float>(value) / 65535.0f
                              : static_cast<float>(value);
        }
        case TINYGLTF_COMPONENT_TYPE_INT: {
            int32_t value = 0;
            std::memcpy(&value, data, sizeof(value));
            return normalized ? std::max(-1.0f, static_cast<float>(
                static_cast<double>(value) / 2147483647.0)) : static_cast<float>(value);
        }
        case TINYGLTF_COMPONENT_TYPE_UNSIGNED_INT: {
            uint32_t value = 0;
            std::memcpy(&value, data, sizeof(value));
            return normalized ? static_cast<float>(
                static_cast<double>(value) / 4294967295.0) : static_cast<float>(value);
        }
        default:
            return 0.0f;
    }
}
bool readGltfAttribute(const tinygltf::Model& model, int accessorIndex,
                       int expectedComponents, std::vector<float>& values) {
    if (accessorIndex < 0 || static_cast<size_t>(accessorIndex) >= model.accessors.size()) return false;
    const tinygltf::Accessor& accessor = model.accessors[static_cast<size_t>(accessorIndex)];
    if (accessor.sparse.isSparse || accessor.bufferView < 0 ||
        static_cast<size_t>(accessor.bufferView) >= model.bufferViews.size() ||
        tinygltf::GetNumComponentsInType(static_cast<uint32_t>(accessor.type)) != expectedComponents) {
        return false;
    }
    const tinygltf::BufferView& view = model.bufferViews[static_cast<size_t>(accessor.bufferView)];
    if (view.buffer < 0 || static_cast<size_t>(view.buffer) >= model.buffers.size()) return false;
    const tinygltf::Buffer& buffer = model.buffers[static_cast<size_t>(view.buffer)];
    const int componentBytes = tinygltf::GetComponentSizeInBytes(
        static_cast<uint32_t>(accessor.componentType));
    const int stride = accessor.ByteStride(view);
    if (componentBytes <= 0 || stride <= 0 || stride < componentBytes * expectedComponents) return false;
    const size_t start = view.byteOffset + accessor.byteOffset;
    const size_t lastElement = accessor.count == 0 ? start
        : start + (accessor.count - 1) * static_cast<size_t>(stride) +
          static_cast<size_t>(componentBytes * expectedComponents);
    if (lastElement > buffer.data.size()) return false;

    values.resize(accessor.count * static_cast<size_t>(expectedComponents));
    for (size_t i = 0; i < accessor.count; ++i) {
        const unsigned char* element = buffer.data.data() + start + i * static_cast<size_t>(stride);
        for (int component = 0; component < expectedComponents; ++component) {
            values[i * static_cast<size_t>(expectedComponents) + static_cast<size_t>(component)] =
                gltfComponentValue(element + component * componentBytes, accessor.componentType,
                                   accessor.normalized);
        }
    }
    return true;
}

bool readGltfIndices(const tinygltf::Model& model, int accessorIndex,
                     std::vector<uint32_t>& indices) {
    if (accessorIndex < 0 || static_cast<size_t>(accessorIndex) >= model.accessors.size()) return false;
    const tinygltf::Accessor& accessor = model.accessors[static_cast<size_t>(accessorIndex)];
    if (accessor.sparse.isSparse || accessor.bufferView < 0 ||
        static_cast<size_t>(accessor.bufferView) >= model.bufferViews.size() ||
        accessor.type != TINYGLTF_TYPE_SCALAR || accessor.normalized) {
        return false;
    }
    const tinygltf::BufferView& view = model.bufferViews[static_cast<size_t>(accessor.bufferView)];
    if (view.buffer < 0 || static_cast<size_t>(view.buffer) >= model.buffers.size()) return false;
    const tinygltf::Buffer& buffer = model.buffers[static_cast<size_t>(view.buffer)];
    const int componentBytes = tinygltf::GetComponentSizeInBytes(
        static_cast<uint32_t>(accessor.componentType));
    const int stride = accessor.ByteStride(view);
    if (componentBytes <= 0 || stride < componentBytes) return false;
    const size_t start = view.byteOffset + accessor.byteOffset;
    const size_t lastElement = accessor.count == 0 ? start
        : start + (accessor.count - 1) * static_cast<size_t>(stride) +
          static_cast<size_t>(componentBytes);
    if (lastElement > buffer.data.size()) return false;

    indices.resize(accessor.count);
    for (size_t i = 0; i < accessor.count; ++i) {
        const unsigned char* element = buffer.data.data() + start + i * static_cast<size_t>(stride);
        switch (accessor.componentType) {
            case TINYGLTF_COMPONENT_TYPE_UNSIGNED_BYTE:
                indices[i] = *element;
                break;
            case TINYGLTF_COMPONENT_TYPE_UNSIGNED_SHORT: {
                uint16_t value = 0;
                std::memcpy(&value, element, sizeof(value));
                indices[i] = value;
                break;
            }
            case TINYGLTF_COMPONENT_TYPE_UNSIGNED_INT:
                std::memcpy(&indices[i], element, sizeof(uint32_t));
                break;
            default:
                return false;
        }
    }
    return true;
}

bool appendGltfMesh(const tinygltf::Model& model, int meshIndex, const std::string& nodeName,
                    const GltfMatrix& transform,
                    std::vector<RawGltfPrimitive>& primitives, std::string& error) {
    if (meshIndex < 0 || static_cast<size_t>(meshIndex) >= model.meshes.size()) {
        error = "node references an invalid mesh";
        return false;
    }
    const tinygltf::Mesh& mesh = model.meshes[static_cast<size_t>(meshIndex)];
    for (const tinygltf::Primitive& source : mesh.primitives) {
        if (source.mode != TINYGLTF_MODE_TRIANGLES && source.mode != TINYGLTF_MODE_TRIANGLE_STRIP &&
            source.mode != TINYGLTF_MODE_TRIANGLE_FAN) {
            continue;
        }
        const auto positionAttribute = source.attributes.find("POSITION");
        if (positionAttribute == source.attributes.end()) continue;
        std::vector<float> positions;
        if (!readGltfAttribute(model, positionAttribute->second, 3, positions)) {
            error = "invalid or unsupported POSITION accessor";
            return false;
        }

        RawGltfPrimitive primitive;
        primitive.material = source.material;
        primitive.nodeName = nodeName;
        primitive.meshName = mesh.name;
        primitive.isWheel = isWheelName(nodeName) || isWheelName(mesh.name);
        const size_t vertexCount = positions.size() / 3;
        primitive.vertices.resize(vertexCount);
        for (size_t i = 0; i < vertexCount; ++i) {
            const Vec3 position{positions[i * 3], positions[i * 3 + 1], positions[i * 3 + 2]};
            const Vec3 transformed = transformGltfPosition(transform, position);
            primitive.vertices[i].pos[0] = transformed.x;
            primitive.vertices[i].pos[1] = transformed.y;
            primitive.vertices[i].pos[2] = transformed.z;
        }
        if (primitive.isWheel) {
            Vec3 minimum{std::numeric_limits<float>::max(), std::numeric_limits<float>::max(),
                         std::numeric_limits<float>::max()};
            Vec3 maximum{std::numeric_limits<float>::lowest(), std::numeric_limits<float>::lowest(),
                         std::numeric_limits<float>::lowest()};
            for (const Vertex3D& vertex : primitive.vertices) {
                minimum.x = std::min(minimum.x, vertex.pos[0]);
                minimum.y = std::min(minimum.y, vertex.pos[1]);
                minimum.z = std::min(minimum.z, vertex.pos[2]);
                maximum.x = std::max(maximum.x, vertex.pos[0]);
                maximum.y = std::max(maximum.y, vertex.pos[1]);
                maximum.z = std::max(maximum.z, vertex.pos[2]);
            }
            primitive.wheelPivot = {
                (minimum.x + maximum.x) * 0.5f,
                (minimum.y + maximum.y) * 0.5f,
                (minimum.z + maximum.z) * 0.5f
            };
        }

        const auto normalAttribute = source.attributes.find("NORMAL");
        if (normalAttribute != source.attributes.end()) {
            std::vector<float> normals;
            if (!readGltfAttribute(model, normalAttribute->second, 3, normals) ||
                normals.size() != vertexCount * 3) {
                error = "invalid or unsupported NORMAL accessor";
                return false;
            }
            for (size_t i = 0; i < vertexCount; ++i) {
                Vec3 normal = transformGltfNormal(transform, {
                    normals[i * 3], normals[i * 3 + 1], normals[i * 3 + 2]});
                primitive.vertices[i].normal[0] = normal.x;
                primitive.vertices[i].normal[1] = normal.y;
                primitive.vertices[i].normal[2] = normal.z;
            }
        }

        const auto uvAttribute = source.attributes.find("TEXCOORD_0");
        if (uvAttribute != source.attributes.end()) {
            std::vector<float> uv;
            if (!readGltfAttribute(model, uvAttribute->second, 2, uv) || uv.size() != vertexCount * 2) {
                error = "invalid or unsupported TEXCOORD_0 accessor";
                return false;
            }
            for (size_t i = 0; i < vertexCount; ++i) {
                primitive.vertices[i].uv[0] = uv[i * 2];
                primitive.vertices[i].uv[1] = uv[i * 2 + 1];
            }
        }

        std::vector<uint32_t> sourceIndices;
        if (source.indices >= 0) {
            if (!readGltfIndices(model, source.indices, sourceIndices)) {
                error = "invalid or unsupported index accessor";
                return false;
            }
        } else {
            sourceIndices.resize(vertexCount);
            for (size_t i = 0; i < vertexCount; ++i) sourceIndices[i] = static_cast<uint32_t>(i);
        }
        if (source.mode == TINYGLTF_MODE_TRIANGLES) {
            primitive.indices = std::move(sourceIndices);
            primitive.indices.resize((primitive.indices.size() / 3) * 3);
        } else if (source.mode == TINYGLTF_MODE_TRIANGLE_STRIP) {
            for (size_t i = 2; i < sourceIndices.size(); ++i) {
                if ((i & 1u) == 0) {
                    primitive.indices.insert(primitive.indices.end(),
                        {sourceIndices[i - 2], sourceIndices[i - 1], sourceIndices[i]});
                } else {
                    primitive.indices.insert(primitive.indices.end(),
                        {sourceIndices[i - 1], sourceIndices[i - 2], sourceIndices[i]});
                }
            }
        } else {
            for (size_t i = 2; i < sourceIndices.size(); ++i) {
                primitive.indices.insert(primitive.indices.end(),
                    {sourceIndices[0], sourceIndices[i - 1], sourceIndices[i]});
            }
        }
        if (primitive.indices.empty()) continue;
        for (uint32_t index : primitive.indices) {
            if (index >= vertexCount) {
                error = "primitive index exceeds vertex count";
                return false;
            }
        }

        if (normalAttribute == source.attributes.end()) {
            for (size_t i = 0; i + 2 < primitive.indices.size(); i += 3) {
                Vertex3D& a = primitive.vertices[primitive.indices[i]];
                Vertex3D& b = primitive.vertices[primitive.indices[i + 1]];
                Vertex3D& c = primitive.vertices[primitive.indices[i + 2]];
                const Vec3 pa{a.pos[0], a.pos[1], a.pos[2]};
                const Vec3 pb{b.pos[0], b.pos[1], b.pos[2]};
                const Vec3 pc{c.pos[0], c.pos[1], c.pos[2]};
                const Vec3 n = cross(pb - pa, pc - pa);
                for (Vertex3D* vertex : {&a, &b, &c}) {
                    vertex->normal[0] += n.x;
                    vertex->normal[1] += n.y;
                    vertex->normal[2] += n.z;
                }
            }
            for (Vertex3D& vertex : primitive.vertices) {
                const Vec3 n = normalize({vertex.normal[0], vertex.normal[1], vertex.normal[2]});
                vertex.normal[0] = n.x;
                vertex.normal[1] = n.y;
                vertex.normal[2] = n.z;
            }
        }
        primitives.push_back(std::move(primitive));
    }
    return true;
}

bool collectGltfNode(const tinygltf::Model& model, int nodeIndex, const GltfMatrix& parent,
                     std::vector<RawGltfPrimitive>& primitives, std::vector<bool>& activeNodes,
                     std::string& error) {
    if (nodeIndex < 0 || static_cast<size_t>(nodeIndex) >= model.nodes.size()) {
        error = "scene references an invalid node";
        return false;
    }
    if (activeNodes[static_cast<size_t>(nodeIndex)]) {
        error = "node hierarchy contains a cycle";
        return false;
    }
    activeNodes[static_cast<size_t>(nodeIndex)] = true;
    const tinygltf::Node& node = model.nodes[static_cast<size_t>(nodeIndex)];
    const GltfMatrix transform = multiplyGltfMatrices(parent, gltfNodeMatrix(node));
    if (node.mesh >= 0 &&
        !appendGltfMesh(model, node.mesh, node.name, transform, primitives, error)) return false;
    for (int child : node.children) {
        if (!collectGltfNode(model, child, transform, primitives, activeNodes, error)) return false;
    }
    activeNodes[static_cast<size_t>(nodeIndex)] = false;
    return true;
}

bool collectGltfPrimitives(const tinygltf::Model& model,
                           std::vector<RawGltfPrimitive>& primitives, std::string& error) {
    if (model.scenes.empty()) {
        for (size_t i = 0; i < model.meshes.size(); ++i) {
            if (!appendGltfMesh(model, static_cast<int>(i), model.meshes[i].name,
                                identityGltfMatrix(), primitives, error)) {
                return false;
            }
        }
        return true;
    }
    const int sceneIndex = model.defaultScene >= 0 ? model.defaultScene : 0;
    if (static_cast<size_t>(sceneIndex) >= model.scenes.size()) {
        error = "default scene index is out of range";
        return false;
    }
    std::vector<bool> activeNodes(model.nodes.size(), false);
    for (int node : model.scenes[static_cast<size_t>(sceneIndex)].nodes) {
        if (!collectGltfNode(model, node, identityGltfMatrix(), primitives, activeNodes, error)) return false;
    }
    return true;
}

struct FrustumPlane {
    float x;
    float y;
    float z;
    float distance;
};

struct CameraFrustum {
    std::array<FrustumPlane, 6> planes;
};

CameraFrustum extractCameraFrustum(const Mat4& viewProjection) {
    const std::array<std::array<float, 4>, 4> rows{{
        {{viewProjection.m[0], viewProjection.m[4], viewProjection.m[8], viewProjection.m[12]}},
        {{viewProjection.m[1], viewProjection.m[5], viewProjection.m[9], viewProjection.m[13]}},
        {{viewProjection.m[2], viewProjection.m[6], viewProjection.m[10], viewProjection.m[14]}},
        {{viewProjection.m[3], viewProjection.m[7], viewProjection.m[11], viewProjection.m[15]}}
    }};
    const std::array<std::array<float, 4>, 6> equations{{
        {{rows[3][0] + rows[0][0], rows[3][1] + rows[0][1],
          rows[3][2] + rows[0][2], rows[3][3] + rows[0][3]}},
        {{rows[3][0] - rows[0][0], rows[3][1] - rows[0][1],
          rows[3][2] - rows[0][2], rows[3][3] - rows[0][3]}},
        {{rows[3][0] + rows[1][0], rows[3][1] + rows[1][1],
          rows[3][2] + rows[1][2], rows[3][3] + rows[1][3]}},
        {{rows[3][0] - rows[1][0], rows[3][1] - rows[1][1],
          rows[3][2] - rows[1][2], rows[3][3] - rows[1][3]}},
        {{rows[2][0], rows[2][1], rows[2][2], rows[2][3]}},
        {{rows[3][0] - rows[2][0], rows[3][1] - rows[2][1],
          rows[3][2] - rows[2][2], rows[3][3] - rows[2][3]}}
    }};

    CameraFrustum frustum{};
    for (size_t i = 0; i < equations.size(); ++i) {
        const auto& equation = equations[i];
        const float normalLength = std::sqrt(
            equation[0] * equation[0] + equation[1] * equation[1] +
            equation[2] * equation[2]);
        const float inverseLength = normalLength > 1.0e-6f ? 1.0f / normalLength : 0.0f;
        frustum.planes[i] = {equation[0] * inverseLength,
                             equation[1] * inverseLength,
                             equation[2] * inverseLength,
                             equation[3] * inverseLength};
    }
    return frustum;
}

bool isSphereVisible(const CameraFrustum& frustum, const Vec3& position,
                     const Vec3& cameraPosition, float boundsRadius) {
    const float radius = std::max(0.0f, boundsRadius);
         if (length(position - cameraPosition) > 240.0f + radius) return false;
    for (const FrustumPlane& plane : frustum.planes) {
        const float signedDistance = plane.x * position.x + plane.y * position.y +
                                     plane.z * position.z + plane.distance;
        if (signedDistance < -radius) return false;
    }
    return true;
}
bool isBoxVisible(const CameraFrustum& frustum, const Vec3& position, const Vec3& scale, float yawRad, const Vec3& cameraPosition, float maxDrawDist, float vertexPad) { const float hx = std::fabs(scale.x) * 0.5f + vertexPad; const float hy = std::fabs(scale.y) * 0.5f + vertexPad; const float hz = std::fabs(scale.z) * 0.5f + vertexPad; const float c = std::cos(yawRad); const float s = std::sin(yawRad); const float dx = cameraPosition.x - position.x; const float dy = cameraPosition.y - position.y; const float dz = cameraPosition.z - position.z; const float lx = dx * c - dz * s; const float lz = dx * s + dz * c; const float ex = std::max(0.0f, std::fabs(lx) - hx); const float ey = std::max(0.0f, std::fabs(dy) - hy); const float ez = std::max(0.0f, std::fabs(lz) - hz); if (ex * ex + ey * ey + ez * ez > maxDrawDist * maxDrawDist) return false; for (const FrustumPlane& plane : frustum.planes) { const float signedDist = plane.x * position.x + plane.y * position.y + plane.z * position.z + plane.distance; const float r = std::fabs(plane.x * c + plane.z * s) * hx + std::fabs(plane.y) * hy + std::fabs(-plane.x * s + plane.z * c) * hz; if (signedDist < -r) return false; } return true; }

}  // namespace

namespace {
struct OccluderRect2D {
    float minX, maxX, minZ, maxZ;
    int cellX, cellZ;
};

bool segmentIntersectsRect2D(float x0, float z0, float x1, float z1, const OccluderRect2D& r) {
    float tmin = 0.0f;
    float tmax = 1.0f;
    const float dx = x1 - x0;
    const float dz = z1 - z0;
    if (std::fabs(dx) < 1e-6f) {
        if (x0 < r.minX || x0 > r.maxX) return false;
    } else {
        float t1 = (r.minX - x0) / dx;
        float t2 = (r.maxX - x0) / dx;
        if (t1 > t2) std::swap(t1, t2);
        tmin = std::max(tmin, t1);
        tmax = std::min(tmax, t2);
        if (tmin > tmax) return false;
    }
    if (std::fabs(dz) < 1e-6f) {
        if (z0 < r.minZ || z0 > r.maxZ) return false;
    } else {
        float t1 = (r.minZ - z0) / dz;
        float t2 = (r.maxZ - z0) / dz;
        if (t1 > t2) std::swap(t1, t2);
        tmin = std::max(tmin, t1);
        tmax = std::min(tmax, t2);
        if (tmin > tmax) return false;
    }
    return tmax >= tmin && tmax >= 0.0f && tmin <= 1.0f;
}
} // namespace

void VulkanRenderer::buildCityOcclusionPvs(const DriveVerseGame& game) {
    for (auto& row : pvsVisibility_) row.fill(0ULL);
    std::vector<OccluderRect2D> occluders;
    occluders.reserve(256);
    for (const StaticMesh& m : game.staticMeshes()) {
        const bool isSolidBuilding =
            (m.kind == MeshKind::Building || m.kind == MeshKind::Landmark ||
             m.kind == MeshKind::StadiumWall || m.kind == MeshKind::Cathedral);
        if (!isSolidBuilding) continue;
        if (m.scale.y < 6.0f || m.scale.x < 4.0f || m.scale.z < 4.0f) continue;
        const float hx = std::max(1.0f, m.scale.x * 0.5f - 0.75f);
        const float hz = std::max(1.0f, m.scale.z * 0.5f - 0.75f);
        const int cx = static_cast<int>(std::floor((m.position.x - kPvsOrigin) / kPvsCellSize));
        const int cz = static_cast<int>(std::floor((m.position.z - kPvsOrigin) / kPvsCellSize));
        occluders.push_back({m.position.x - hx, m.position.x + hx,
                             m.position.z - hz, m.position.z + hz, cx, cz});
    }
    constexpr float kOffsets[3] = {0.15f, 0.50f, 0.85f};
    for (int sz = 0; sz < kPvsGridDim; ++sz) {
        for (int sx = 0; sx < kPvsGridDim; ++sx) {
            const int sIdx = sz * kPvsGridDim + sx;
            for (int tz = 0; tz < kPvsGridDim; ++tz) {
                for (int tx = 0; tx < kPvsGridDim; ++tx) {
                    const int tIdx = tz * kPvsGridDim + tx;
                    bool visible = (std::abs(tx - sx) <= 1 && std::abs(tz - sz) <= 1);
                    if (!visible) {
                        for (int si = 0; si < 9 && !visible; ++si) {
                            const float x0 = kPvsOrigin + (static_cast<float>(sx) + kOffsets[si % 3]) * kPvsCellSize;
                            const float z0 = kPvsOrigin + (static_cast<float>(sz) + kOffsets[si / 3]) * kPvsCellSize;
                            for (int ti = 0; ti < 9 && !visible; ++ti) {
                                const float x1 = kPvsOrigin + (static_cast<float>(tx) + kOffsets[ti % 3]) * kPvsCellSize;
                                const float z1 = kPvsOrigin + (static_cast<float>(tz) + kOffsets[ti / 3]) * kPvsCellSize;
                                bool blocked = false;
                                for (const OccluderRect2D& occ : occluders) {
                                    if ((occ.cellX == sx && occ.cellZ == sz) ||
                                        (occ.cellX == tx && occ.cellZ == tz)) continue;
                                    if (segmentIntersectsRect2D(x0, z0, x1, z1, occ)) {
                                        blocked = true;
                                        break;
                                    }
                                }
                                if (!blocked) visible = true;
                            }
                        }
                    }
                    if (visible) {
                        pvsVisibility_[sIdx][tIdx >> 6] |= (1ULL << (tIdx & 63));
                    }
                }
            }
        }
    }
    pvsBuilt_ = true;
}

bool VulkanRenderer::isPositionOccluded(const Vec3& camPos, const Vec3& targetPos) const {
    if (!occlusionCullingEnabled_ || !pvsBuilt_) return false;
    const int sx = static_cast<int>(std::floor((camPos.x - kPvsOrigin) / kPvsCellSize));
    const int sz = static_cast<int>(std::floor((camPos.z - kPvsOrigin) / kPvsCellSize));
    const int tx = static_cast<int>(std::floor((targetPos.x - kPvsOrigin) / kPvsCellSize));
    const int tz = static_cast<int>(std::floor((targetPos.z - kPvsOrigin) / kPvsCellSize));
    if (sx < 0 || sx >= kPvsGridDim || sz < 0 || sz >= kPvsGridDim ||
        tx < 0 || tx >= kPvsGridDim || tz < 0 || tz >= kPvsGridDim) {
        return false;
    }
    if (std::abs(tx - sx) <= 1 && std::abs(tz - sz) <= 1) return false;
    const int sIdx = sz * kPvsGridDim + sx;
    const int tIdx = tz * kPvsGridDim + tx;
    return ((pvsVisibility_[sIdx][tIdx >> 6] >> (tIdx & 63)) & 1ULL) == 0ULL;
}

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

VkShaderModule VulkanRenderer::loadShaderAsset(AAssetManager* mgr, const char* path) const {
    AAsset* asset = AAssetManager_open(mgr, path, AASSET_MODE_BUFFER);
    if (!asset) {
        DV_LOGE("Failed to open shader asset: %s", path);
        return VK_NULL_HANDLE;
    }
    size_t len = static_cast<size_t>(AAsset_getLength(asset));
    std::vector<uint32_t> code((len + 3) / 4);
    AAsset_read(asset, code.data(), len);
    AAsset_close(asset);

    VkShaderModuleCreateInfo ci{VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO};
    ci.codeSize = len;
    ci.pCode = code.data();
    VkShaderModule mod = VK_NULL_HANDLE;
    vkCreateShaderModule(device_, &ci, nullptr, &mod);
    return mod;
}

bool VulkanRenderer::initialize(ANativeWindow* window, AAssetManager* assetManager,
                                const DriveVerseGame& game) {
    assetManager_ = assetManager;
    glbAssetAvailable_.reserve(game.vehicleCatalog().size() + game.staticMeshes().size() + 2);
    auto cacheAssetAvailability = [&](const std::string& path) {
        if (path.empty() || glbAssetAvailable_.find(path) != glbAssetAvailable_.end()) return;
        AAsset* asset = AAssetManager_open(assetManager_, path.c_str(), AASSET_MODE_UNKNOWN);
        const bool available = asset != nullptr;
        glbAssetAvailable_.emplace(path, available);
        if (asset) {
            DV_LOGI("GLB asset found: %s", path.c_str());
            AAsset_close(asset);
        } else {
            DV_LOGE("GLB asset missing: %s", path.c_str());
        }
    };
    for (const VehicleSpec& spec : game.vehicleCatalog()) cacheAssetAvailability(spec.assetFile);
    for (const StaticMesh& mesh : game.staticMeshes()) cacheAssetAvailability(mesh.assetFile);
    cacheAssetAvailability("lucia.glb");
    cacheAssetAvailability("football_player.glb");
    mainCharacterAsset_ = glbAssetAvailable_["lucia.glb"] ? "lucia.glb" :
        (glbAssetAvailable_["football_player.glb"] ? "football_player.glb" : "");

    frameInstances_.reserve(game.staticMeshes().size() + game.vehicles().size() * 11 +
                            game.npcs().size() + 64);
    gltfModels_.reserve(64);
    failedGlbAssets_.reserve(64);

 

    VkApplicationInfo appInfo{VK_STRUCTURE_TYPE_APPLICATION_INFO};
    appInfo.pApplicationName = "DriveVerse 3D";
    appInfo.applicationVersion = VK_MAKE_VERSION(1, 0, 0);
    appInfo.pEngineName = "DriveVerseVulkan";
    appInfo.engineVersion = VK_MAKE_VERSION(1, 1, 0);
    appInfo.apiVersion = VK_API_VERSION_1_1;

    const char* instExts[] = {VK_KHR_SURFACE_EXTENSION_NAME, VK_KHR_ANDROID_SURFACE_EXTENSION_NAME};
    VkInstanceCreateInfo instCI{VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO};
    instCI.pApplicationInfo = &appInfo;
    instCI.enabledExtensionCount = 2;
    instCI.ppEnabledExtensionNames = instExts;
    if (vkCreateInstance(&instCI, nullptr, &instance_) != VK_SUCCESS) return false;

    VkAndroidSurfaceCreateInfoKHR surfCI{VK_STRUCTURE_TYPE_ANDROID_SURFACE_CREATE_INFO_KHR};
    surfCI.window = window;
    if (vkCreateAndroidSurfaceKHR(instance_, &surfCI, nullptr, &surface_) != VK_SUCCESS) return false;

    uint32_t gpuCount = 0;
    vkEnumeratePhysicalDevices(instance_, &gpuCount, nullptr);
    if (gpuCount == 0) return false;
    std::vector<VkPhysicalDevice> gpus(gpuCount);
    vkEnumeratePhysicalDevices(instance_, &gpuCount, gpus.data());
    physicalDevice_ = gpus[0];
    VkPhysicalDeviceFeatures supportedFeatures{};
    vkGetPhysicalDeviceFeatures(physicalDevice_, &supportedFeatures);
    samplerAnisotropySupported_ = supportedFeatures.samplerAnisotropy == VK_TRUE;
    VkPhysicalDeviceProperties physicalDeviceProperties{};
    vkGetPhysicalDeviceProperties(physicalDevice_, &physicalDeviceProperties);
    samplerAnisotropyLimit_ = physicalDeviceProperties.limits.maxSamplerAnisotropy;

    uint32_t qCount = 0;
    vkGetPhysicalDeviceQueueFamilyProperties(physicalDevice_, &qCount, nullptr);
    std::vector<VkQueueFamilyProperties> qProps(qCount);
    vkGetPhysicalDeviceQueueFamilyProperties(physicalDevice_, &qCount, qProps.data());
    for (uint32_t i = 0; i < qCount; ++i) {
        VkBool32 present = VK_FALSE;
        vkGetPhysicalDeviceSurfaceSupportKHR(physicalDevice_, i, surface_, &present);
        if ((qProps[i].queueFlags & VK_QUEUE_GRAPHICS_BIT) && present) {
            graphicsQueueFamily_ = i;
            break;
        }
    }

    float priority = 1.0f;
    VkDeviceQueueCreateInfo qCI{VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO};
    qCI.queueFamilyIndex = graphicsQueueFamily_;
    qCI.queueCount = 1;
    qCI.pQueuePriorities = &priority;

    const char* devExts[] = {VK_KHR_SWAPCHAIN_EXTENSION_NAME};
    VkDeviceCreateInfo devCI{VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO};
    devCI.queueCreateInfoCount = 1;
    devCI.pQueueCreateInfos = &qCI;
    VkPhysicalDeviceFeatures enabledFeatures{};
    enabledFeatures.samplerAnisotropy = samplerAnisotropySupported_ ? VK_TRUE : VK_FALSE;
    devCI.pEnabledFeatures = &enabledFeatures;
    devCI.enabledExtensionCount = 1;
    devCI.ppEnabledExtensionNames = devExts;
    if (vkCreateDevice(physicalDevice_, &devCI, nullptr, &device_) != VK_SUCCESS) return false;
    vkGetDeviceQueue(device_, graphicsQueueFamily_, 0, &graphicsQueue_);

    VkSurfaceCapabilitiesKHR caps{};
    vkGetPhysicalDeviceSurfaceCapabilitiesKHR(physicalDevice_, surface_, &caps);
    if (caps.currentExtent.width != 0xFFFFFFFFu) {
        swapchainExtent_ = caps.currentExtent;
    } else {
        swapchainExtent_ = {1280, 720};
    }

    VkSwapchainCreateInfoKHR scCI{VK_STRUCTURE_TYPE_SWAPCHAIN_CREATE_INFO_KHR};
    scCI.surface = surface_;
    scCI.minImageCount = std::max(caps.minImageCount, 3u);
    if (caps.maxImageCount > 0) scCI.minImageCount = std::min(scCI.minImageCount, caps.maxImageCount);
    scCI.imageFormat = swapchainFormat_;
    scCI.imageColorSpace = VK_COLOR_SPACE_SRGB_NONLINEAR_KHR;
    scCI.imageExtent = swapchainExtent_;
    scCI.imageArrayLayers = 1;
    scCI.imageUsage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT;
    scCI.preTransform = (caps.supportedTransforms & VK_SURFACE_TRANSFORM_IDENTITY_BIT_KHR)
                            ? VK_SURFACE_TRANSFORM_IDENTITY_BIT_KHR
                            : caps.currentTransform;
    scCI.compositeAlpha = VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR;
    uint32_t presentModeCount = 0;
    vkGetPhysicalDeviceSurfacePresentModesKHR(physicalDevice_, surface_, &presentModeCount, nullptr);
    std::vector<VkPresentModeKHR> presentModes(presentModeCount);
    vkGetPhysicalDeviceSurfacePresentModesKHR(
        physicalDevice_, surface_, &presentModeCount, presentModes.data());
    scCI.presentMode = VK_PRESENT_MODE_FIFO_KHR; for (VkPresentModeKHR mode : presentModes) { if (mode == VK_PRESENT_MODE_MAILBOX_KHR) { scCI.presentMode = VK_PRESENT_MODE_MAILBOX_KHR; break; } }
    scCI.clipped = VK_TRUE;
    if (vkCreateSwapchainKHR(device_, &scCI, nullptr, &swapchain_) != VK_SUCCESS) return false;

    uint32_t imgCount = 0;
    vkGetSwapchainImagesKHR(device_, swapchain_, &imgCount, nullptr);
    swapchainImages_.resize(imgCount);
    vkGetSwapchainImagesKHR(device_, swapchain_, &imgCount, swapchainImages_.data());
    swapchainImageViews_.resize(imgCount);
    for (uint32_t i = 0; i < imgCount; ++i) {
        VkImageViewCreateInfo iv{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
        iv.image = swapchainImages_[i];
        iv.viewType = VK_IMAGE_VIEW_TYPE_2D;
        iv.format = swapchainFormat_;
        iv.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
        vkCreateImageView(device_, &iv, nullptr, &swapchainImageViews_[i]);
    }

    depthImages_.resize(imgCount, VK_NULL_HANDLE);
    depthMemories_.resize(imgCount, VK_NULL_HANDLE);
    depthImageViews_.resize(imgCount, VK_NULL_HANDLE);
    for (size_t i = 0; i < imgCount; ++i) {
        if (!createDepthResources(i)) return false;
    }

    // Render pass with Color + D32_SFLOAT Depth attachment
    VkAttachmentDescription attachments[2]{};
    attachments[0].format = swapchainFormat_;
    attachments[0].samples = VK_SAMPLE_COUNT_1_BIT;
    attachments[0].loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
    attachments[0].storeOp = VK_ATTACHMENT_STORE_OP_STORE;
    attachments[0].finalLayout = VK_IMAGE_LAYOUT_PRESENT_SRC_KHR;

    attachments[1].format = VK_FORMAT_D32_SFLOAT;
    attachments[1].samples = VK_SAMPLE_COUNT_1_BIT;
    attachments[1].loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
    attachments[1].storeOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
    attachments[1].finalLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;

    VkAttachmentReference colorRef{0, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL};
    VkAttachmentReference depthRef{1, VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL};
    VkSubpassDescription subpass{};
    subpass.pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS;
    subpass.colorAttachmentCount = 1;
    subpass.pColorAttachments = &colorRef;
    subpass.pDepthStencilAttachment = &depthRef;

    VkRenderPassCreateInfo rpCI{VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO};
    rpCI.attachmentCount = 2;
    rpCI.pAttachments = attachments;
    VkSubpassDependency dep{};
    dep.srcSubpass = VK_SUBPASS_EXTERNAL;
    dep.dstSubpass = 0;
    dep.srcStageMask = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT | VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT;
    dep.dstStageMask = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT | VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT;
    dep.dstAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT | VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;

    rpCI.subpassCount = 1;
    rpCI.pSubpasses = &subpass;
    rpCI.dependencyCount = 1;
    rpCI.pDependencies = &dep;
    if (vkCreateRenderPass(device_, &rpCI, nullptr, &renderPass_) != VK_SUCCESS) return false;

    framebuffers_.resize(imgCount);
    for (uint32_t i = 0; i < imgCount; ++i) {
        VkImageView views[2] = {swapchainImageViews_[i], depthImageViews_[i]};
        VkFramebufferCreateInfo fb{VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO};
        fb.renderPass = renderPass_;
        fb.attachmentCount = 2;
        fb.pAttachments = views;
        fb.width = swapchainExtent_.width;
        fb.height = swapchainExtent_.height;
        fb.layers = 1;
        vkCreateFramebuffer(device_, &fb, nullptr, &framebuffers_[i]);
    }

    if (!createGraphicsPipeline(assetManager)) return false;

    VkCommandPoolCreateInfo cpCI{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO};
    cpCI.queueFamilyIndex = graphicsQueueFamily_;
    cpCI.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
    if (vkCreateCommandPool(device_, &cpCI, nullptr, &commandPool_) != VK_SUCCESS) return false;
    if (!createCubeVertexBuffer() || !createTextureResources()) return false;

    commandBuffers_.resize(imgCount);
    VkCommandBufferAllocateInfo cbAI{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
    cbAI.commandPool = commandPool_;
    cbAI.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
    cbAI.commandBufferCount = imgCount;
    vkAllocateCommandBuffers(device_, &cbAI, commandBuffers_.data());

    VkSemaphoreCreateInfo semCI{VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO};
    VkFenceCreateInfo fenceCI{VK_STRUCTURE_TYPE_FENCE_CREATE_INFO};
    fenceCI.flags = VK_FENCE_CREATE_SIGNALED_BIT;
    for (uint32_t i = 0; i < MAX_FRAMES_IN_FLIGHT; ++i) {
        if (vkCreateSemaphore(device_, &semCI, nullptr, &imageAvailableSems_[i]) != VK_SUCCESS ||
            vkCreateSemaphore(device_, &semCI, nullptr, &renderFinishedSems_[i]) != VK_SUCCESS ||
            vkCreateFence(device_, &fenceCI, nullptr, &inFlightFences_[i]) != VK_SUCCESS) {
            return false;
        }
    }
    imagesInFlight_.resize(imgCount, VK_NULL_HANDLE);

    initialized_ = true;
    return true;
}

bool VulkanRenderer::createDepthResources(size_t imageIndex) {
    VkImageCreateInfo imgCI{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
    imgCI.imageType = VK_IMAGE_TYPE_2D;
    imgCI.format = VK_FORMAT_D32_SFLOAT;
    imgCI.extent = {swapchainExtent_.width, swapchainExtent_.height, 1};
    imgCI.mipLevels = 1;
    imgCI.arrayLayers = 1;
    imgCI.samples = VK_SAMPLE_COUNT_1_BIT;
    imgCI.tiling = VK_IMAGE_TILING_OPTIMAL;
    imgCI.usage = VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT;
    if (vkCreateImage(device_, &imgCI, nullptr, &depthImages_[imageIndex]) != VK_SUCCESS) return false;

    VkMemoryRequirements req{};
    vkGetImageMemoryRequirements(device_, depthImages_[imageIndex], &req);
    VkMemoryAllocateInfo alloc{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
    alloc.allocationSize = req.size;
    alloc.memoryTypeIndex = findMemoryType(req.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
    if (vkAllocateMemory(device_, &alloc, nullptr, &depthMemories_[imageIndex]) != VK_SUCCESS) return false;
    if (vkBindImageMemory(device_, depthImages_[imageIndex], depthMemories_[imageIndex], 0) != VK_SUCCESS) {
        return false;
    }

    VkImageViewCreateInfo iv{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
    iv.image = depthImages_[imageIndex];
    iv.viewType = VK_IMAGE_VIEW_TYPE_2D;
    iv.format = VK_FORMAT_D32_SFLOAT;
    iv.subresourceRange = {VK_IMAGE_ASPECT_DEPTH_BIT, 0, 1, 0, 1};
    return vkCreateImageView(device_, &iv, nullptr, &depthImageViews_[imageIndex]) == VK_SUCCESS;
}

bool VulkanRenderer::createCubeVertexBuffer() {
    cubeVertexCount_ = 36;
    VkDeviceSize size = sizeof(kUnitCubeVertices);
    const bool ok = createDeviceBuffer(kUnitCubeVertices, size, VK_BUFFER_USAGE_VERTEX_BUFFER_BIT,
                              cubeVertexBuffer_, cubeVertexMemory_);
    if (!ok) return false;
    gableVertexCount_ = 24;
    VkDeviceSize gableSize = sizeof(kUnitGableVertices);
    return createDeviceBuffer(kUnitGableVertices, gableSize, VK_BUFFER_USAGE_VERTEX_BUFFER_BIT,
                              gableVertexBuffer_, gableVertexMemory_);
}

bool VulkanRenderer::createHudVertexBuffer() {
    hudVertexBufferSize_ = sizeof(Vertex3D) * 65536u;
    VkBufferCreateInfo bufCI{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
    bufCI.size = hudVertexBufferSize_;
    bufCI.usage = VK_BUFFER_USAGE_VERTEX_BUFFER_BIT;
    if (vkCreateBuffer(device_, &bufCI, nullptr, &hudVertexBuffer_) != VK_SUCCESS) return false;

    VkMemoryRequirements req{};
    vkGetBufferMemoryRequirements(device_, hudVertexBuffer_, &req);
    VkMemoryAllocateInfo alloc{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
    alloc.allocationSize = req.size;
    alloc.memoryTypeIndex = findMemoryType(req.memoryTypeBits,
        VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
    if (vkAllocateMemory(device_, &alloc, nullptr, &hudVertexMemory_) != VK_SUCCESS) return false;
    if (vkBindBufferMemory(device_, hudVertexBuffer_, hudVertexMemory_, 0) != VK_SUCCESS) return false;
    return true;
}

bool VulkanRenderer::updateHudVertexBuffer(const DriveVerseGame& game,
                                           const MobilePhoneUiState& phoneUi) {
    (void)game;
    (void)phoneUi;
    hudTopVertexCount_ = 0;
    hudControlVertexCount_ = 0;
    hudGasVertexCount_ = 0;
    hudBrakeVertexCount_ = 0;
    hudAccentVertexCount_ = 0;
    hudLabelVertexCount_ = 0;
    hudPhoneBackgroundVertexCount_ = 0;
    hudPhoneButtonVertexCount_ = 0;
    hudPhoneAccentVertexCount_ = 0;
    hudPhoneLabelVertexCount_ = 0;
    return true;
}

bool VulkanRenderer::createGraphicsPipeline(AAssetManager* mgr) {
    VkShaderModule vertMod = loadShaderAsset(mgr, "shaders/pbr_aces.vert.spv");
    VkShaderModule fragMod = loadShaderAsset(mgr, "shaders/pbr_aces.frag.spv");
    if (!vertMod || !fragMod) return false;

    VkPipelineShaderStageCreateInfo stages[2]{};
    stages[0].sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    stages[0].stage = VK_SHADER_STAGE_VERTEX_BIT;
    stages[0].module = vertMod;
    stages[0].pName = "main";
    stages[1].sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    stages[1].stage = VK_SHADER_STAGE_FRAGMENT_BIT;
    stages[1].module = fragMod;
    stages[1].pName = "main";

    VkVertexInputBindingDescription binding{0, sizeof(Vertex3D), VK_VERTEX_INPUT_RATE_VERTEX};
    VkVertexInputAttributeDescription attrs[2]{
        {0, 0, VK_FORMAT_R32G32B32_SFLOAT, 0},
        {1, 0, VK_FORMAT_R32G32B32_SFLOAT, 3 * sizeof(float)}
    };
    VkVertexInputAttributeDescription texturedAttr{
        2, 0, VK_FORMAT_R32G32_SFLOAT, offsetof(Vertex3D, uv)};
    VkPipelineVertexInputStateCreateInfo vi{VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO};
    vi.vertexBindingDescriptionCount = 1;
    vi.pVertexBindingDescriptions = &binding;
    vi.vertexAttributeDescriptionCount = 3;
    VkVertexInputAttributeDescription allAttrs[3] = {attrs[0], attrs[1], texturedAttr};
    vi.pVertexAttributeDescriptions = allAttrs;

    VkPipelineInputAssemblyStateCreateInfo ia{VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO};
    ia.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;

    VkViewport vp{0.0f, 0.0f, static_cast<float>(swapchainExtent_.width),
                  static_cast<float>(swapchainExtent_.height), 0.0f, 1.0f};
    VkRect2D scissor{{0, 0}, swapchainExtent_};
    VkPipelineViewportStateCreateInfo vpState{VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO};
    vpState.viewportCount = 1;
    vpState.pViewports = &vp;
    vpState.scissorCount = 1;
    vpState.pScissors = &scissor;

    VkPipelineRasterizationStateCreateInfo rast{VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO};
    rast.polygonMode = VK_POLYGON_MODE_FILL;
    rast.cullMode = VK_CULL_MODE_NONE;
    rast.frontFace = VK_FRONT_FACE_COUNTER_CLOCKWISE;
    rast.lineWidth = 1.0f;

    VkPipelineMultisampleStateCreateInfo ms{VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO};
    ms.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;

    VkPipelineDepthStencilStateCreateInfo ds{VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO};
    ds.depthTestEnable = VK_TRUE;
    ds.depthWriteEnable = VK_TRUE;
    ds.depthCompareOp = VK_COMPARE_OP_LESS;

    VkPipelineColorBlendAttachmentState cbAtt{};
    cbAtt.colorWriteMask = 0xF;
    VkPipelineColorBlendStateCreateInfo cb{VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO};
    cb.attachmentCount = 1;
    cb.pAttachments = &cbAtt;

    VkPushConstantRange pcRange{VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT,
                                0, sizeof(PushConstants3D)};
    VkDescriptorSetLayoutBinding textureBinding{};
    textureBinding.binding = 0;
    textureBinding.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    textureBinding.descriptorCount = 1;
    textureBinding.stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;
    VkDescriptorSetLayoutCreateInfo setLayoutCI{
        VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
    setLayoutCI.bindingCount = 1;
    setLayoutCI.pBindings = &textureBinding;
    if (vkCreateDescriptorSetLayout(device_, &setLayoutCI, nullptr, &textureSetLayout_) != VK_SUCCESS) {
        vkDestroyShaderModule(device_, vertMod, nullptr);
        vkDestroyShaderModule(device_, fragMod, nullptr);
        return false;
    }
    VkPipelineLayoutCreateInfo plCI{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
    plCI.pushConstantRangeCount = 1;
    plCI.pPushConstantRanges = &pcRange;
    plCI.setLayoutCount = 1;
    plCI.pSetLayouts = &textureSetLayout_;
    if (vkCreatePipelineLayout(device_, &plCI, nullptr, &pipelineLayout_) != VK_SUCCESS) {
        vkDestroyShaderModule(device_, vertMod, nullptr);
        vkDestroyShaderModule(device_, fragMod, nullptr);
        return false;
    }

    VkGraphicsPipelineCreateInfo gpCI{VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO};
    gpCI.stageCount = 2;
    gpCI.pStages = stages;
    gpCI.pVertexInputState = &vi;
    gpCI.pInputAssemblyState = &ia;
    gpCI.pViewportState = &vpState;
    gpCI.pRasterizationState = &rast;
    gpCI.pMultisampleState = &ms;
    gpCI.pDepthStencilState = &ds;
    gpCI.pColorBlendState = &cb;
    gpCI.layout = pipelineLayout_;
    gpCI.renderPass = renderPass_;

    const VkResult res = vkCreateGraphicsPipelines(device_, VK_NULL_HANDLE, 1, &gpCI, nullptr, &graphicsPipeline_);
    vkDestroyShaderModule(device_, vertMod, nullptr);
    vkDestroyShaderModule(device_, fragMod, nullptr);
    return res == VK_SUCCESS;
}

bool VulkanRenderer::createHostBuffer(const void* data, VkDeviceSize size, VkBufferUsageFlags usage,
                                      VkBuffer& buffer, VkDeviceMemory& memory) {
    VkBufferCreateInfo bufferCI{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
    bufferCI.size = size;
    bufferCI.usage = usage;
    if (vkCreateBuffer(device_, &bufferCI, nullptr, &buffer) != VK_SUCCESS) return false;

    VkMemoryRequirements requirements{};
    vkGetBufferMemoryRequirements(device_, buffer, &requirements);
    VkMemoryAllocateInfo allocation{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
    allocation.allocationSize = requirements.size;
    allocation.memoryTypeIndex = findMemoryType(requirements.memoryTypeBits,
        VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
    if (vkAllocateMemory(device_, &allocation, nullptr, &memory) != VK_SUCCESS) {
        vkDestroyBuffer(device_, buffer, nullptr);
        buffer = VK_NULL_HANDLE;
        memory = VK_NULL_HANDLE;
        return false;
    }
    if (vkBindBufferMemory(device_, buffer, memory, 0) != VK_SUCCESS) {
        vkDestroyBuffer(device_, buffer, nullptr);
        vkFreeMemory(device_, memory, nullptr);
        buffer = VK_NULL_HANDLE;
        memory = VK_NULL_HANDLE;
        return false;
    }

    void* mapped = nullptr;
    if (vkMapMemory(device_, memory, 0, size, 0, &mapped) != VK_SUCCESS) {
        vkDestroyBuffer(device_, buffer, nullptr);
        vkFreeMemory(device_, memory, nullptr);
        buffer = VK_NULL_HANDLE;
        memory = VK_NULL_HANDLE;
        return false;
    }
    std::memcpy(mapped, data, static_cast<size_t>(size));
    vkUnmapMemory(device_, memory);
    return true;
}

bool VulkanRenderer::createDeviceBuffer(const void* data, VkDeviceSize size,
                                        VkBufferUsageFlags usage, VkBuffer& buffer,
                                        VkDeviceMemory& memory) {
    VkBuffer stagingBuffer = VK_NULL_HANDLE;
    VkDeviceMemory stagingMemory = VK_NULL_HANDLE;
    if (!createHostBuffer(data, size, VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
                          stagingBuffer, stagingMemory)) {
        return false;
    }

    VkBufferCreateInfo bufferCI{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
    bufferCI.size = size;
    bufferCI.usage = usage | VK_BUFFER_USAGE_TRANSFER_DST_BIT;
    if (vkCreateBuffer(device_, &bufferCI, nullptr, &buffer) != VK_SUCCESS) {
        vkDestroyBuffer(device_, stagingBuffer, nullptr);
        vkFreeMemory(device_, stagingMemory, nullptr);
        return false;
    }
    VkMemoryRequirements requirements{};
    vkGetBufferMemoryRequirements(device_, buffer, &requirements);
    VkMemoryAllocateInfo allocation{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
    allocation.allocationSize = requirements.size;
    allocation.memoryTypeIndex = findMemoryType(requirements.memoryTypeBits,
                                                 VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
    if (vkAllocateMemory(device_, &allocation, nullptr, &memory) != VK_SUCCESS ||
        vkBindBufferMemory(device_, buffer, memory, 0) != VK_SUCCESS) {
        if (memory != VK_NULL_HANDLE) vkFreeMemory(device_, memory, nullptr);
        vkDestroyBuffer(device_, buffer, nullptr);
        vkDestroyBuffer(device_, stagingBuffer, nullptr);
        vkFreeMemory(device_, stagingMemory, nullptr);
        buffer = VK_NULL_HANDLE;
        memory = VK_NULL_HANDLE;
        return false;
    }

    VkCommandBufferAllocateInfo commandAllocation{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
    commandAllocation.commandPool = commandPool_;
    commandAllocation.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
    commandAllocation.commandBufferCount = 1;
    VkCommandBuffer commandBuffer = VK_NULL_HANDLE;
    bool copied = vkAllocateCommandBuffers(device_, &commandAllocation, &commandBuffer) == VK_SUCCESS;
    if (copied) {
        VkCommandBufferBeginInfo begin{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
        begin.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
        copied = vkBeginCommandBuffer(commandBuffer, &begin) == VK_SUCCESS;
    }
    if (copied) {
        VkBufferCopy region{};
        region.size = size;
        vkCmdCopyBuffer(commandBuffer, stagingBuffer, buffer, 1, &region);
        VkBufferMemoryBarrier readyForVertexInput{VK_STRUCTURE_TYPE_BUFFER_MEMORY_BARRIER};
        readyForVertexInput.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
        readyForVertexInput.dstAccessMask =
            VK_ACCESS_VERTEX_ATTRIBUTE_READ_BIT | VK_ACCESS_INDEX_READ_BIT;
        readyForVertexInput.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        readyForVertexInput.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        readyForVertexInput.buffer = buffer;
        readyForVertexInput.offset = 0;
        readyForVertexInput.size = size;
        vkCmdPipelineBarrier(commandBuffer, VK_PIPELINE_STAGE_TRANSFER_BIT,
                             VK_PIPELINE_STAGE_VERTEX_INPUT_BIT, 0,
                             0, nullptr, 1, &readyForVertexInput, 0, nullptr);
        copied = vkEndCommandBuffer(commandBuffer) == VK_SUCCESS;
    }
    if (copied) {
        VkSubmitInfo submit{VK_STRUCTURE_TYPE_SUBMIT_INFO};
        submit.commandBufferCount = 1;
        submit.pCommandBuffers = &commandBuffer;
        copied = vkQueueSubmit(graphicsQueue_, 1, &submit, VK_NULL_HANDLE) == VK_SUCCESS &&
                 vkQueueWaitIdle(graphicsQueue_) == VK_SUCCESS;
    }
    if (commandBuffer != VK_NULL_HANDLE) {
        vkFreeCommandBuffers(device_, commandPool_, 1, &commandBuffer);
    }
    vkDestroyBuffer(device_, stagingBuffer, nullptr);
    vkFreeMemory(device_, stagingMemory, nullptr);
    if (!copied) {
        vkDestroyBuffer(device_, buffer, nullptr);
        vkFreeMemory(device_, memory, nullptr);
        buffer = VK_NULL_HANDLE;
        memory = VK_NULL_HANDLE;
        return false;
    }
    return true;
}

VkDescriptorSet VulkanRenderer::createTextureDescriptor(VkImageView view) {
    VkDescriptorSetAllocateInfo allocation{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
    allocation.descriptorPool = textureDescriptorPool_;
    allocation.descriptorSetCount = 1;
    allocation.pSetLayouts = &textureSetLayout_;
    VkDescriptorSet descriptorSet = VK_NULL_HANDLE;
    if (vkAllocateDescriptorSets(device_, &allocation, &descriptorSet) != VK_SUCCESS) {
        return VK_NULL_HANDLE;
    }

    VkDescriptorImageInfo imageInfo{};
    imageInfo.sampler = textureSampler_;
    imageInfo.imageView = view;
    imageInfo.imageLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    VkWriteDescriptorSet write{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
    write.dstSet = descriptorSet;
    write.dstBinding = 0;
    write.descriptorCount = 1;
    write.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    write.pImageInfo = &imageInfo;
    vkUpdateDescriptorSets(device_, 1, &write, 0, nullptr);
    return descriptorSet;
}

bool VulkanRenderer::createTexture(const std::vector<uint8_t>& rgba, uint32_t width, uint32_t height,
                                   GltfTextureResource& texture) {
    const uint64_t expectedBytes = static_cast<uint64_t>(width) * height * 4u;
    if (width == 0 || height == 0 || expectedBytes != rgba.size()) return false;
    uint32_t mipLevels = 1;
    for (uint32_t dimension = std::max(width, height); dimension > 1; dimension >>= 1u) {
        ++mipLevels;
    }

    VkFormatProperties formatProperties{};
    vkGetPhysicalDeviceFormatProperties(physicalDevice_, VK_FORMAT_R8G8B8A8_SRGB,
                                        &formatProperties);
    const VkFormatFeatureFlags blitFeatures = VK_FORMAT_FEATURE_BLIT_SRC_BIT |
        VK_FORMAT_FEATURE_BLIT_DST_BIT | VK_FORMAT_FEATURE_SAMPLED_IMAGE_FILTER_LINEAR_BIT;
    if ((formatProperties.optimalTilingFeatures & blitFeatures) != blitFeatures) {
        DV_LOGE("GPU does not support linear mipmap blits for RGBA8 sRGB textures");
        return false;
    }

    VkBuffer stagingBuffer = VK_NULL_HANDLE;
    VkDeviceMemory stagingMemory = VK_NULL_HANDLE;
    if (!createHostBuffer(rgba.data(), expectedBytes, VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
                          stagingBuffer, stagingMemory)) {
        return false;
    }

    VkImageCreateInfo imageCI{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
    imageCI.imageType = VK_IMAGE_TYPE_2D;
    imageCI.format = VK_FORMAT_R8G8B8A8_SRGB;
    imageCI.extent = {width, height, 1};
    imageCI.mipLevels = mipLevels;
    imageCI.arrayLayers = 1;
    imageCI.samples = VK_SAMPLE_COUNT_1_BIT;
    imageCI.tiling = VK_IMAGE_TILING_OPTIMAL;
    imageCI.usage = VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT |
                    VK_IMAGE_USAGE_SAMPLED_BIT;
    imageCI.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
    if (vkCreateImage(device_, &imageCI, nullptr, &texture.image) != VK_SUCCESS) {
        vkDestroyBuffer(device_, stagingBuffer, nullptr);
        vkFreeMemory(device_, stagingMemory, nullptr);
        return false;
    }

    VkMemoryRequirements requirements{};
    vkGetImageMemoryRequirements(device_, texture.image, &requirements);
    VkMemoryAllocateInfo allocation{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
    allocation.allocationSize = requirements.size;
    allocation.memoryTypeIndex = findMemoryType(requirements.memoryTypeBits,
                                                 VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
    if (vkAllocateMemory(device_, &allocation, nullptr, &texture.memory) != VK_SUCCESS) {
        vkDestroyBuffer(device_, stagingBuffer, nullptr);
        vkFreeMemory(device_, stagingMemory, nullptr);
        vkDestroyImage(device_, texture.image, nullptr);
        texture.image = VK_NULL_HANDLE;
        texture.memory = VK_NULL_HANDLE;
        return false;
    }
    if (vkBindImageMemory(device_, texture.image, texture.memory, 0) != VK_SUCCESS) {
        vkDestroyBuffer(device_, stagingBuffer, nullptr);
        vkFreeMemory(device_, stagingMemory, nullptr);
        vkDestroyImage(device_, texture.image, nullptr);
        vkFreeMemory(device_, texture.memory, nullptr);
        texture.image = VK_NULL_HANDLE;
        texture.memory = VK_NULL_HANDLE;
        return false;
    }

    VkCommandBufferAllocateInfo commandAllocation{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
    commandAllocation.commandPool = commandPool_;
    commandAllocation.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
    commandAllocation.commandBufferCount = 1;
    VkCommandBuffer commandBuffer = VK_NULL_HANDLE;
    if (vkAllocateCommandBuffers(device_, &commandAllocation, &commandBuffer) != VK_SUCCESS) {
        vkDestroyBuffer(device_, stagingBuffer, nullptr);
        vkFreeMemory(device_, stagingMemory, nullptr);
        vkDestroyImage(device_, texture.image, nullptr);
        vkFreeMemory(device_, texture.memory, nullptr);
        texture.image = VK_NULL_HANDLE;
        texture.memory = VK_NULL_HANDLE;
        return false;
    }

    VkCommandBufferBeginInfo begin{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
    begin.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
    bool uploaded = vkBeginCommandBuffer(commandBuffer, &begin) == VK_SUCCESS;
    if (uploaded) {
        VkImageMemoryBarrier toTransfer{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
        toTransfer.oldLayout = VK_IMAGE_LAYOUT_UNDEFINED;
        toTransfer.newLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
        toTransfer.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        toTransfer.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        toTransfer.image = texture.image;
        toTransfer.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, mipLevels, 0, 1};
        toTransfer.dstAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
        vkCmdPipelineBarrier(commandBuffer, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,
                             VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0, nullptr, 0, nullptr,
                             1, &toTransfer);

        VkBufferImageCopy copy{};
        copy.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
        copy.imageExtent = {width, height, 1};
        vkCmdCopyBufferToImage(commandBuffer, stagingBuffer, texture.image,
                               VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &copy);

        int32_t mipWidth = static_cast<int32_t>(width);
        int32_t mipHeight = static_cast<int32_t>(height);
        for (uint32_t level = 1; level < mipLevels; ++level) {
            VkImageMemoryBarrier toSource{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
            toSource.oldLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
            toSource.newLayout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
            toSource.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
            toSource.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
            toSource.image = texture.image;
            toSource.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, level - 1, 1, 0, 1};
            toSource.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
            toSource.dstAccessMask = VK_ACCESS_TRANSFER_READ_BIT;
            vkCmdPipelineBarrier(commandBuffer, VK_PIPELINE_STAGE_TRANSFER_BIT,
                                 VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0, nullptr, 0, nullptr,
                                 1, &toSource);

            const int32_t nextWidth = std::max(1, mipWidth / 2);
            const int32_t nextHeight = std::max(1, mipHeight / 2);
            VkImageBlit blit{};
            blit.srcSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, level - 1, 0, 1};
            blit.srcOffsets[1] = {mipWidth, mipHeight, 1};
            blit.dstSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, level, 0, 1};
            blit.dstOffsets[1] = {nextWidth, nextHeight, 1};
            vkCmdBlitImage(commandBuffer, texture.image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                           texture.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &blit,
                           VK_FILTER_LINEAR);

            VkImageMemoryBarrier toShader{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
            toShader.oldLayout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
            toShader.newLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
            toShader.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
            toShader.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
            toShader.image = texture.image;
            toShader.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, level - 1, 1, 0, 1};
            toShader.srcAccessMask = VK_ACCESS_TRANSFER_READ_BIT;
            toShader.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
            vkCmdPipelineBarrier(commandBuffer, VK_PIPELINE_STAGE_TRANSFER_BIT,
                                 VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, 0, 0, nullptr, 0, nullptr,
                                 1, &toShader);
            mipWidth = nextWidth;
            mipHeight = nextHeight;
        }

        VkImageMemoryBarrier lastMipToShader{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
        lastMipToShader.oldLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
        lastMipToShader.newLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
        lastMipToShader.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        lastMipToShader.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        lastMipToShader.image = texture.image;
        lastMipToShader.subresourceRange = {
            VK_IMAGE_ASPECT_COLOR_BIT, mipLevels - 1, 1, 0, 1};
        lastMipToShader.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
        lastMipToShader.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
        vkCmdPipelineBarrier(commandBuffer, VK_PIPELINE_STAGE_TRANSFER_BIT,
                             VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, 0, 0, nullptr, 0, nullptr,
                             1, &lastMipToShader);
        uploaded = vkEndCommandBuffer(commandBuffer) == VK_SUCCESS;
    }

    if (uploaded) {
        VkSubmitInfo submit{VK_STRUCTURE_TYPE_SUBMIT_INFO};
        submit.commandBufferCount = 1;
        submit.pCommandBuffers = &commandBuffer;
        uploaded = vkQueueSubmit(graphicsQueue_, 1, &submit, VK_NULL_HANDLE) == VK_SUCCESS &&
                   vkQueueWaitIdle(graphicsQueue_) == VK_SUCCESS;
    }
    vkFreeCommandBuffers(device_, commandPool_, 1, &commandBuffer);
    vkDestroyBuffer(device_, stagingBuffer, nullptr);
    vkFreeMemory(device_, stagingMemory, nullptr);
    if (!uploaded) {
        vkDestroyImage(device_, texture.image, nullptr);
        vkFreeMemory(device_, texture.memory, nullptr);
        texture.image = VK_NULL_HANDLE;
        texture.memory = VK_NULL_HANDLE;
        return false;
    }

    VkImageViewCreateInfo viewCI{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
    viewCI.image = texture.image;
    viewCI.viewType = VK_IMAGE_VIEW_TYPE_2D;
    viewCI.format = VK_FORMAT_R8G8B8A8_SRGB;
    viewCI.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, mipLevels, 0, 1};
    if (vkCreateImageView(device_, &viewCI, nullptr, &texture.view) != VK_SUCCESS) {
        vkDestroyImage(device_, texture.image, nullptr);
        vkFreeMemory(device_, texture.memory, nullptr);
        texture.image = VK_NULL_HANDLE;
        texture.memory = VK_NULL_HANDLE;
        return false;
    }
    texture.descriptorSet = createTextureDescriptor(texture.view);
    if (texture.descriptorSet == VK_NULL_HANDLE) {
        vkDestroyImageView(device_, texture.view, nullptr);
        vkDestroyImage(device_, texture.image, nullptr);
        vkFreeMemory(device_, texture.memory, nullptr);
        texture.image = VK_NULL_HANDLE;
        texture.memory = VK_NULL_HANDLE;
        texture.view = VK_NULL_HANDLE;
        return false;
    }
    return true;
}

bool VulkanRenderer::createTextureResources() {
    VkSamplerCreateInfo samplerCI{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
    samplerCI.magFilter = VK_FILTER_LINEAR;
    samplerCI.minFilter = VK_FILTER_LINEAR;
    samplerCI.mipmapMode = VK_SAMPLER_MIPMAP_MODE_LINEAR;
    samplerCI.addressModeU = VK_SAMPLER_ADDRESS_MODE_REPEAT;
    samplerCI.addressModeV = VK_SAMPLER_ADDRESS_MODE_REPEAT;
    samplerCI.addressModeW = VK_SAMPLER_ADDRESS_MODE_REPEAT;
    samplerCI.mipLodBias = 0.0f;
    samplerCI.maxLod = VK_LOD_CLAMP_NONE;
    samplerCI.anisotropyEnable = samplerAnisotropySupported_ ? VK_TRUE : VK_FALSE;
    samplerCI.maxAnisotropy = samplerAnisotropySupported_
        ? std::min(16.0f, samplerAnisotropyLimit_) : 1.0f;
    if (vkCreateSampler(device_, &samplerCI, nullptr, &textureSampler_) != VK_SUCCESS) return false;

    VkDescriptorPoolSize poolSize{VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 4096};
    VkDescriptorPoolCreateInfo poolCI{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
    poolCI.flags = VK_DESCRIPTOR_POOL_CREATE_FREE_DESCRIPTOR_SET_BIT;
    poolCI.maxSets = 4096;
    poolCI.poolSizeCount = 1;
    poolCI.pPoolSizes = &poolSize;
    if (vkCreateDescriptorPool(device_, &poolCI, nullptr, &textureDescriptorPool_) != VK_SUCCESS) {
        return false;
    }

    const std::vector<uint8_t> whitePixel{255, 255, 255, 255};
    if (!createTexture(whitePixel, 1, 1, fallbackTexture_)) return false;
    fallbackTextureSet_ = fallbackTexture_.descriptorSet; { constexpr uint32_t kDetailSize = 512u; std::vector<uint8_t> detailPixels(static_cast<size_t>(kDetailSize) * kDetailSize * 4u); for (uint32_t y = 0; y < kDetailSize; ++y) { for (uint32_t x = 0; x < kDetailSize; ++x) { uint32_t h1 = (x * 374761393u + y * 668265263u) ^ 0x9e3779b9u; h1 = (h1 ^ (h1 >> 13u)) * 1274126177u; uint32_t cx = x >> 2u; uint32_t cy = y >> 2u; uint32_t h2 = (cx * 2246822519u + cy * 3266489917u) ^ 0x85ebca6bu; h2 = (h2 ^ (h2 >> 15u)) * 2246822519u; uint32_t hash = (h1 ^ (h2 >> 3u)); uint8_t val = static_cast<uint8_t>(224u + (hash % 31u)); uint8_t rVar = static_cast<uint8_t>((hash >> 8u) % 5u); uint8_t gVar = static_cast<uint8_t>((hash >> 12u) % 4u); uint8_t bVar = static_cast<uint8_t>((hash >> 16u) % 6u); size_t idx = (static_cast<size_t>(y) * kDetailSize + x) * 4u; detailPixels[idx + 0] = static_cast<uint8_t>(std::min<uint32_t>(255u, val + rVar)); detailPixels[idx + 1] = static_cast<uint8_t>(std::min<uint32_t>(255u, val + gVar)); detailPixels[idx + 2] = static_cast<uint8_t>(std::min<uint32_t>(255u, val + bVar)); detailPixels[idx + 3] = 255u; } } decltype(fallbackTexture_) detailTex{}; if (createTexture(detailPixels, kDetailSize, kDetailSize, detailTex)) { worldDetailImage_ = detailTex.image; worldDetailMemory_ = detailTex.memory; worldDetailView_ = detailTex.view; worldDetailTextureSet_ = detailTex.descriptorSet; } else { worldDetailTextureSet_ = fallbackTextureSet_; } }
    return true;
}

void VulkanRenderer::destroyGltfModel(GltfModelResource& model) {
    for (GltfPrimitiveResource& primitive : model.primitives) {
        if (primitive.vertexBuffer != VK_NULL_HANDLE) {
            vkDestroyBuffer(device_, primitive.vertexBuffer, nullptr);
            vkFreeMemory(device_, primitive.vertexMemory, nullptr);
        }
        if (primitive.indexBuffer != VK_NULL_HANDLE) {
            vkDestroyBuffer(device_, primitive.indexBuffer, nullptr);
            vkFreeMemory(device_, primitive.indexMemory, nullptr);
        }
    }
    for (GltfTextureResource& texture : model.textures) {
        if (texture.descriptorSet != VK_NULL_HANDLE) {
            vkFreeDescriptorSets(device_, textureDescriptorPool_, 1, &texture.descriptorSet);
        }
        if (texture.view != VK_NULL_HANDLE) vkDestroyImageView(device_, texture.view, nullptr);
        if (texture.image != VK_NULL_HANDLE) vkDestroyImage(device_, texture.image, nullptr);
        if (texture.memory != VK_NULL_HANDLE) vkFreeMemory(device_, texture.memory, nullptr);
    }
    model.primitives.clear();
    model.textures.clear();
}

bool VulkanRenderer::loadGltfModel(const std::string& assetFile, const Vec3& dimensions,
                                   GltfModelResource& model) {
    AAsset* asset = AAssetManager_open(assetManager_, assetFile.c_str(), AASSET_MODE_BUFFER);
    if (!asset) {
        const char* fallbackFile = nullptr;
        if (assetFile == "bmw_x7_2019.glb") fallbackFile = "range_rover_sport.glb";
        else if (assetFile == "lb_ferrari_f40.glb") fallbackFile = "lamborghini_aventador.glb";
        else if (assetFile == "audi_s5_cabriolet_2020.glb") fallbackFile = "nissan_r34_ff.glb";
        else if (assetFile == "dodge_challenger_lb.glb") fallbackFile = "nissan_r34_ff.glb";
        else if (assetFile == "suzuki_ertiga_2022.glb") fallbackFile = "toyota_innova_zenix_2023.glb";
        else if (assetFile == "autorikshaw_indian_tuktuk.glb") fallbackFile = "nissan_march_12sr.glb";
        else if (assetFile == "kawasaki_ninja_3d.glb") fallbackFile = "nissan_march_12sr.glb";
        else if (assetFile == "lexus_lfa_2012_patrol.glb") fallbackFile = "nissan_gtr_patrol_2013.glb";
        else if (assetFile == "ford_shelby_gt500_patrol.glb") fallbackFile = "nissan_gtr_patrol_2013.glb";
        else if (assetFile == "ambulance_shvan92.glb") fallbackFile = "toyota_alphard_2025.glb";
        if (fallbackFile) {
            asset = AAssetManager_open(assetManager_, fallbackFile, AASSET_MODE_BUFFER);
            if (asset) {
                DV_LOGE("GLB %s missing; using real-3D fallback: %s", assetFile.c_str(), fallbackFile);
            }
        }
    }
    if (!asset) {
        DV_LOGE("GLB asset disappeared while loading: %s", assetFile.c_str());
        return false;
    }
    const off_t assetLength = AAsset_getLength(asset);
    if (assetLength <= 0 || static_cast<uint64_t>(assetLength) > kMaxMobileGlbBytes ||
        static_cast<uint64_t>(assetLength) > std::numeric_limits<unsigned int>::max()) {
        DV_LOGE("GLB asset size is invalid or exceeds 150 MiB: %s", assetFile.c_str());
        AAsset_close(asset);
        return false;
    }
    std::vector<unsigned char> bytes(static_cast<size_t>(assetLength));
    size_t bytesRead = 0;
    while (bytesRead < bytes.size()) {
        const int read = AAsset_read(asset, bytes.data() + bytesRead, bytes.size() - bytesRead);
        if (read <= 0) {
            DV_LOGE("Failed to read GLB asset: %s", assetFile.c_str());
            AAsset_close(asset);
            return false;
        }
        bytesRead += static_cast<size_t>(read);
    }
    AAsset_close(asset);

    tinygltf::TinyGLTF loader;
    tinygltf::Model gltf;
    std::string error;
    std::string warning;
    if (!loader.LoadBinaryFromMemory(&gltf, &error, &warning, bytes.data(),
                                     static_cast<unsigned int>(bytes.size()))) {
        DV_LOGE("Failed to parse %s: %s", assetFile.c_str(),
                error.empty() ? warning.c_str() : error.c_str());
        return false;
    }
    if (!warning.empty()) DV_LOGE("GLB warning %s: %s", assetFile.c_str(), warning.c_str());

    std::vector<RawGltfPrimitive> rawPrimitives;
    if (!collectGltfPrimitives(gltf, rawPrimitives, error) || rawPrimitives.empty()) {
        DV_LOGE("No supported triangle meshes in %s: %s", assetFile.c_str(),
                error.empty() ? "model has no triangle primitives" : error.c_str());
        return false;
    }

    Vec3 minimum{std::numeric_limits<float>::max(), std::numeric_limits<float>::max(),
                 std::numeric_limits<float>::max()};
    Vec3 maximum{std::numeric_limits<float>::lowest(), std::numeric_limits<float>::lowest(),
                 std::numeric_limits<float>::lowest()};
    for (const RawGltfPrimitive& primitive : rawPrimitives) {
        for (const Vertex3D& vertex : primitive.vertices) {
            minimum.x = std::min(minimum.x, vertex.pos[0]);
            minimum.y = std::min(minimum.y, vertex.pos[1]);
            minimum.z = std::min(minimum.z, vertex.pos[2]);
            maximum.x = std::max(maximum.x, vertex.pos[0]);
            maximum.y = std::max(maximum.y, vertex.pos[1]);
            maximum.z = std::max(maximum.z, vertex.pos[2]);
        }
    }
    const bool isVehicleAsset = (dimensions.z > dimensions.x * 1.25f) && (assetFile != "lucia.glb") && (assetFile != "football_player.glb");
    const bool swapXZ = isVehicleAsset && ((maximum.x - minimum.x) > (maximum.z - minimum.z) * 1.15f);
    if (swapXZ) {
        for (RawGltfPrimitive& raw : rawPrimitives) {
            if (raw.isWheel) {
                raw.wheelPivot = {-raw.wheelPivot.z, raw.wheelPivot.y, raw.wheelPivot.x};
            }
            for (Vertex3D& v : raw.vertices) {
                const float ox = v.pos[0];
                const float oz = v.pos[2];
                v.pos[0] = -oz;
                v.pos[2] = ox;
                const float nx = v.normal[0];
                const float nz = v.normal[2];
                v.normal[0] = -nz;
                v.normal[2] = nx;
            }
        }
        minimum = {std::numeric_limits<float>::max(), std::numeric_limits<float>::max(), std::numeric_limits<float>::max()};
        maximum = {std::numeric_limits<float>::lowest(), std::numeric_limits<float>::lowest(), std::numeric_limits<float>::lowest()};
        for (const RawGltfPrimitive& primitive : rawPrimitives) {
            for (const Vertex3D& vertex : primitive.vertices) {
                minimum.x = std::min(minimum.x, vertex.pos[0]);
                minimum.y = std::min(minimum.y, vertex.pos[1]);
                minimum.z = std::min(minimum.z, vertex.pos[2]);
                maximum.x = std::max(maximum.x, vertex.pos[0]);
                maximum.y = std::max(maximum.y, vertex.pos[1]);
                maximum.z = std::max(maximum.z, vertex.pos[2]);
            }
        }
    }
    const bool isPickupTruck = (assetFile == "toyota_hilux_2022.glb" || assetFile == "toyota_tacoma_2024.glb");
    bool flipForward180 = (assetFile == "lucia.glb" || assetFile == "toyota_hilux_2022.glb");
    if (isVehicleAsset && !isPickupTruck) {
        const float midZ = 0.5f * (minimum.z + maximum.z);
        const float halfZ = std::max(0.5f * (maximum.z - minimum.z), 1.0e-5f);
        double frontSumY = 0.0, rearSumY = 0.0;
        size_t frontCount = 0, rearCount = 0;
        for (const RawGltfPrimitive& primitive : rawPrimitives) {
            for (const Vertex3D& v : primitive.vertices) {
                if (v.pos[2] > midZ + halfZ * 0.35f) {
                    frontSumY += v.pos[1];
                    ++frontCount;
                } else if (v.pos[2] < midZ - halfZ * 0.35f) {
                    rearSumY += v.pos[1];
                    ++rearCount;
                }
            }
        }
        if (frontCount > 0 && rearCount > 0) {
            const double frontAvgY = frontSumY / static_cast<double>(frontCount);
            const double rearAvgY = rearSumY / static_cast<double>(rearCount);
            if (frontAvgY > rearAvgY + static_cast<double>(maximum.y - minimum.y) * 0.03) {
                flipForward180 = true;
            }
        }
    }
    if (flipForward180) {
        for (RawGltfPrimitive& raw : rawPrimitives) {
            if (raw.isWheel) {
                raw.wheelPivot = {-raw.wheelPivot.x, raw.wheelPivot.y, -raw.wheelPivot.z};
            }
            for (Vertex3D& v : raw.vertices) {
                v.pos[0] = -v.pos[0];
                v.pos[2] = -v.pos[2];
                v.normal[0] = -v.normal[0];
                v.normal[2] = -v.normal[2];
            }
        }
        minimum = {std::numeric_limits<float>::max(), std::numeric_limits<float>::max(), std::numeric_limits<float>::max()};
        maximum = {std::numeric_limits<float>::lowest(), std::numeric_limits<float>::lowest(), std::numeric_limits<float>::lowest()};
        for (const RawGltfPrimitive& primitive : rawPrimitives) {
            for (const Vertex3D& vertex : primitive.vertices) {
                minimum.x = std::min(minimum.x, vertex.pos[0]);
                minimum.y = std::min(minimum.y, vertex.pos[1]);
                minimum.z = std::min(minimum.z, vertex.pos[2]);
                maximum.x = std::max(maximum.x, vertex.pos[0]);
                maximum.y = std::max(maximum.y, vertex.pos[1]);
                maximum.z = std::max(maximum.z, vertex.pos[2]);
            }
        }
    }
    const Vec3 extent{
        std::max(maximum.x - minimum.x, 1.0e-5f),
        std::max(maximum.y - minimum.y, 1.0e-5f),
        std::max(maximum.z - minimum.z, 1.0e-5f)
    };
    const Vec3 targetDimensions{
        std::max(dimensions.x, 1.0e-3f),
        std::max(dimensions.y, 1.0e-3f),
        std::max(dimensions.z, 1.0e-3f)
    };
    model.targetDimensions = targetDimensions;
    std::unordered_map<int, size_t> textureByImage;
    auto addTextureForImage = [&](int imageIndex) -> VkDescriptorSet {
        const auto found = textureByImage.find(imageIndex);
        if (found != textureByImage.end()) return model.textures[found->second].descriptorSet;
        if (imageIndex < 0 || static_cast<size_t>(imageIndex) >= gltf.images.size()) return VK_NULL_HANDLE;
        const tinygltf::Image& image = gltf.images[static_cast<size_t>(imageIndex)];
        if (image.width <= 0 || image.height <= 0 || image.bits != 8 ||
            image.pixel_type != TINYGLTF_COMPONENT_TYPE_UNSIGNED_BYTE ||
            image.component < 1 || image.component > 4) {
            return VK_NULL_HANDLE;
        }
        const uint64_t sourceBytes = static_cast<uint64_t>(image.width) *
                                     static_cast<uint64_t>(image.height) *
                                     static_cast<uint64_t>(image.component);
        if (sourceBytes != image.image.size()) return VK_NULL_HANDLE;
        const uint32_t outputWidth = static_cast<uint32_t>(image.width);
        const uint32_t outputHeight = static_cast<uint32_t>(image.height);
        std::vector<uint8_t> rgba(static_cast<size_t>(outputWidth) * outputHeight * 4u);
        for (uint32_t y = 0; y < outputHeight; ++y) {
            for (uint32_t x = 0; x < outputWidth; ++x) {
                const size_t source = (static_cast<size_t>(y) * image.width + x) *
                                      static_cast<size_t>(image.component);
                const size_t target = (static_cast<size_t>(y) * outputWidth + x) * 4u;
                if (image.component == 1 || image.component == 2) {
                    rgba[target] = image.image[source];
                    rgba[target + 1] = image.image[source];
                    rgba[target + 2] = image.image[source];
                    rgba[target + 3] = image.component == 2 ? image.image[source + 1] : 255;
                } else {
                    rgba[target] = image.image[source];
                    rgba[target + 1] = image.image[source + 1];
                    rgba[target + 2] = image.image[source + 2];
                    rgba[target + 3] = image.component == 4 ? image.image[source + 3] : 255;
                }
            }
        }
        GltfTextureResource texture;
        if (!createTexture(rgba, outputWidth, outputHeight, texture)) return VK_NULL_HANDLE;
        const size_t textureIndex = model.textures.size();
        model.textures.push_back(texture);
        textureByImage.emplace(imageIndex, textureIndex);
        return texture.descriptorSet;
    };

    const bool uniformCharScale = (assetFile == "lucia.glb");
    const float charScale = targetDimensions.y / extent.y;
    const float vehicleScale = targetDimensions.z / extent.z;
    const Vec3 mid{0.5f * (minimum.x + maximum.x), 0.5f * (minimum.y + maximum.y), 0.5f * (minimum.z + maximum.z)};
    int validWheelCount = 0;
    int wheelArchVerts = 0;
    for (RawGltfPrimitive& raw : rawPrimitives) {
        Vec3 pMin{std::numeric_limits<float>::max(), std::numeric_limits<float>::max(), std::numeric_limits<float>::max()};
        Vec3 pMax{std::numeric_limits<float>::lowest(), std::numeric_limits<float>::lowest(), std::numeric_limits<float>::lowest()};
        for (Vertex3D& vertex : raw.vertices) {
            const float x = vertex.pos[0];
            const float y = vertex.pos[1];
            const float z = vertex.pos[2];
            if (uniformCharScale) {
                vertex.pos[0] = (x - mid.x) * charScale;
                vertex.pos[1] = (y - mid.y) * charScale;
                vertex.pos[2] = (z - mid.z) * charScale;
            } else if (isVehicleAsset) {
                vertex.pos[0] = (x - mid.x) * vehicleScale;
                vertex.pos[1] = (y - minimum.y) * vehicleScale - targetDimensions.y * 0.5f;
                vertex.pos[2] = (z - mid.z) * vehicleScale;
            } else {
                vertex.pos[0] = ((x - minimum.x) / extent.x - 0.5f) * targetDimensions.x;
                vertex.pos[1] = ((y - minimum.y) / extent.y - 0.5f) * targetDimensions.y;
                vertex.pos[2] = ((z - minimum.z) / extent.z - 0.5f) * targetDimensions.z;
                Vec3 normal{vertex.normal[0] * extent.x / targetDimensions.x,
                            vertex.normal[1] * extent.y / targetDimensions.y,
                            vertex.normal[2] * extent.z / targetDimensions.z};
                normal = normalize(normal);
                vertex.normal[0] = normal.x;
                vertex.normal[1] = normal.y;
                vertex.normal[2] = normal.z;
            }
            pMin.x = std::min(pMin.x, vertex.pos[0]);
            pMin.y = std::min(pMin.y, vertex.pos[1]);
            pMin.z = std::min(pMin.z, vertex.pos[2]);
            pMax.x = std::max(pMax.x, vertex.pos[0]);
            pMax.y = std::max(pMax.y, vertex.pos[1]);
            pMax.z = std::max(pMax.z, vertex.pos[2]);
            if (isVehicleAsset &&
                vertex.pos[1] < -targetDimensions.y * 0.22f &&
                std::abs(vertex.pos[0]) > targetDimensions.x * 0.30f &&
                std::abs(vertex.pos[2]) > targetDimensions.z * 0.20f) {
                ++wheelArchVerts;
            }
        }
        if (raw.isWheel) {
            const float px = pMax.x - pMin.x;
            const float py = pMax.y - pMin.y;
            const float pz = pMax.z - pMin.z;
            const Vec3 pCenter{0.5f * (pMin.x + pMax.x), 0.5f * (pMin.y + pMax.y), 0.5f * (pMin.z + pMax.z)};
            const bool validSingleWheel = isVehicleAsset &&
                px > 0.05f && px < targetDimensions.x * 0.42f &&
                py > 0.20f && py < targetDimensions.y * 0.68f &&
                pz > 0.20f && pz < targetDimensions.z * 0.32f &&
                pCenter.y < targetDimensions.y * 0.08f &&
                std::abs(pCenter.x) > targetDimensions.x * 0.16f;
            if (validSingleWheel) {
                raw.wheelPivot = pCenter;
                raw.isFrontWheel = (pCenter.z > 0.0f);
                ++validWheelCount;
            } else {
                raw.isWheel = false;
                raw.isFrontWheel = false;
            }
        }

        GltfPrimitiveResource primitive;
        if (!createDeviceBuffer(raw.vertices.data(), raw.vertices.size() * sizeof(Vertex3D),
                                VK_BUFFER_USAGE_VERTEX_BUFFER_BIT,
                                primitive.vertexBuffer, primitive.vertexMemory) ||
            !createDeviceBuffer(raw.indices.data(), raw.indices.size() * sizeof(uint32_t),
                                VK_BUFFER_USAGE_INDEX_BUFFER_BIT,
                                primitive.indexBuffer, primitive.indexMemory)) {
            DV_LOGE("Failed to create GLB mesh buffers for %s", assetFile.c_str());
            model.primitives.push_back(primitive);
            destroyGltfModel(model);
            return false;
        }
        primitive.indexCount = static_cast<uint32_t>(raw.indices.size());
        primitive.nodeName = std::move(raw.nodeName);
        primitive.meshName = std::move(raw.meshName);
        primitive.wheelPivot = raw.wheelPivot;
        primitive.isWheel = raw.isWheel;
        primitive.isFrontWheel = raw.isFrontWheel;

        int imageIndex = -1;
        if (raw.material >= 0 && static_cast<size_t>(raw.material) < gltf.materials.size()) {
            const tinygltf::Material& material = gltf.materials[static_cast<size_t>(raw.material)];
            const tinygltf::PbrMetallicRoughness& pbr = material.pbrMetallicRoughness;
            for (size_t component = 0; component < primitive.baseColor.size(); ++component) {
                primitive.baseColor[component] = static_cast<float>(pbr.baseColorFactor[component]);
            }
            primitive.metallic = static_cast<float>(pbr.metallicFactor);
            primitive.roughness = static_cast<float>(pbr.roughnessFactor);
            primitive.emissive = static_cast<float>(std::max({
                material.emissiveFactor[0], material.emissiveFactor[1], material.emissiveFactor[2]}));
            {
                std::string matName = material.name;
                std::transform(matName.begin(), matName.end(), matName.begin(),
                               [](unsigned char ch) { return static_cast<char>(std::tolower(ch)); });
                const bool nameIsGlass =
                    matName.find("glass") != std::string::npos ||
                    matName.find("window") != std::string::npos ||
                    matName.find("windshield") != std::string::npos ||
                    matName.find("windscreen") != std::string::npos ||
                    matName.find("vitre") != std::string::npos ||
                    matName.find("glazing") != std::string::npos ||
                    matName.find("mirror") != std::string::npos;
                const float maxBaseColor = std::max({
                    primitive.baseColor[0], primitive.baseColor[1], primitive.baseColor[2]});
                if (nameIsGlass ||
                    material.alphaMode == "BLEND" ||
                    (primitive.metallic < 0.25f && primitive.roughness < 0.22f && maxBaseColor < 0.28f)) {
                    primitive.isGlass = true;
                }
            }
            const int textureIndex = pbr.baseColorTexture.index;
            if (textureIndex >= 0 && static_cast<size_t>(textureIndex) < gltf.textures.size()) {
                imageIndex = gltf.textures[static_cast<size_t>(textureIndex)].source;
            }
            const auto specGlossIt = material.extensions.find("KHR_materials_pbrSpecularGlossiness");
            if (specGlossIt != material.extensions.end() && specGlossIt->second.IsObject()) {
                const tinygltf::Value& sg = specGlossIt->second;
                if (sg.Has("diffuseFactor") && sg.Get("diffuseFactor").IsArray()) {
                    const tinygltf::Value& df = sg.Get("diffuseFactor");
                    for (size_t c = 0; c < std::min<size_t>(4, df.ArrayLen()); ++c) {
                        primitive.baseColor[c] = static_cast<float>(df.Get(static_cast<int>(c)).GetNumberAsDouble());
                    }
                }
                if (imageIndex < 0 && sg.Has("diffuseTexture") && sg.Get("diffuseTexture").IsObject()) {
                    const tinygltf::Value& dt = sg.Get("diffuseTexture");
                    if (dt.Has("index")) {
                        const int sgTexIdx = dt.Get("index").GetNumberAsInt();
                        if (sgTexIdx >= 0 && static_cast<size_t>(sgTexIdx) < gltf.textures.size()) {
                            imageIndex = gltf.textures[static_cast<size_t>(sgTexIdx)].source;
                        }
                    }
                }
            }
        }
        primitive.textureSet = imageIndex >= 0 ? addTextureForImage(imageIndex) : fallbackTextureSet_;
        if (primitive.textureSet == VK_NULL_HANDLE) {
            DV_LOGE("Failed to load embedded base-color texture in %s", assetFile.c_str());
            model.primitives.push_back(primitive);
            destroyGltfModel(model);
            return false;
        }
        model.primitives.push_back(primitive);
    }
    if (isVehicleAsset && (assetFile == "lamborghini_aventador.glb" || (validWheelCount == 0 && wheelArchVerts < 24))) {
        const float halfW = std::max(0.5f * extent.x * vehicleScale, targetDimensions.x * 0.46f);
        const float wheelR = std::clamp(targetDimensions.y * 0.30f, 0.30f, 0.42f);
        const float wheelW = std::clamp(targetDimensions.x * 0.145f, 0.22f, 0.34f);
        const float axleX = std::max(halfW - wheelW * 0.52f, targetDimensions.x * 0.36f);
        const float wheelY = -targetDimensions.y * 0.5f + wheelR;
        const float frontZ = targetDimensions.z * 0.30f;
        const float rearZ = -targetDimensions.z * 0.29f;
        const std::array<Vec3, 4> wheelCenters{{
            {-axleX, wheelY, frontZ}, {axleX, wheelY, frontZ},
            {-axleX, wheelY, rearZ},  {axleX, wheelY, rearZ}
        }};
        auto appendWheelCylinder = [&](const Vec3& center, float radius, float width,
                                       const std::array<float, 4>& color, float metallic, float roughness) {
            constexpr int kSegs = 20;
            std::vector<Vertex3D> verts;
            std::vector<uint32_t> inds;
            verts.reserve(static_cast<size_t>(kSegs) * 4u + 2u);
            inds.reserve(static_cast<size_t>(kSegs) * 12u);
            const float x0 = center.x - width * 0.5f;
            const float x1 = center.x + width * 0.5f;
            for (int i = 0; i < kSegs; ++i) {
                const float a0 = static_cast<float>(i) * (6.2831853f / static_cast<float>(kSegs));
                const float a1 = static_cast<float>(i + 1) * (6.2831853f / static_cast<float>(kSegs));
                const float c0 = std::cos(a0), s0 = std::sin(a0);
                const float c1 = std::cos(a1), s1 = std::sin(a1);
                const uint32_t base = static_cast<uint32_t>(verts.size());
                verts.push_back({{x0, center.y + radius * s0, center.z + radius * c0}, {0.0f, s0, c0}, {0.0f, 0.0f}});
                verts.push_back({{x1, center.y + radius * s0, center.z + radius * c0}, {0.0f, s0, c0}, {1.0f, 0.0f}});
                verts.push_back({{x1, center.y + radius * s1, center.z + radius * c1}, {0.0f, s1, c1}, {1.0f, 1.0f}});
                verts.push_back({{x0, center.y + radius * s1, center.z + radius * c1}, {0.0f, s1, c1}, {0.0f, 1.0f}});
                inds.insert(inds.end(), {base, base + 1, base + 2, base, base + 2, base + 3});
            }
            const uint32_t leftCenter = static_cast<uint32_t>(verts.size());
            verts.push_back({{x0, center.y, center.z}, {-1.0f, 0.0f, 0.0f}, {0.5f, 0.5f}});
            const uint32_t rightCenter = static_cast<uint32_t>(verts.size());
            verts.push_back({{x1, center.y, center.z}, {1.0f, 0.0f, 0.0f}, {0.5f, 0.5f}});
            for (int i = 0; i < kSegs; ++i) {
                const float a0 = static_cast<float>(i) * (6.2831853f / static_cast<float>(kSegs));
                const float a1 = static_cast<float>(i + 1) * (6.2831853f / static_cast<float>(kSegs));
                const float c0 = std::cos(a0), s0 = std::sin(a0);
                const float c1 = std::cos(a1), s1 = std::sin(a1);
                const uint32_t lBase = static_cast<uint32_t>(verts.size());
                verts.push_back({{x0, center.y + radius * s0, center.z + radius * c0}, {-1.0f, 0.0f, 0.0f}, {0.5f, 0.5f}});
                verts.push_back({{x0, center.y + radius * s1, center.z + radius * c1}, {-1.0f, 0.0f, 0.0f}, {0.5f, 0.5f}});
                inds.insert(inds.end(), {leftCenter, lBase + 1, lBase});
                const uint32_t rBase = static_cast<uint32_t>(verts.size());
                verts.push_back({{x1, center.y + radius * s0, center.z + radius * c0}, {1.0f, 0.0f, 0.0f}, {0.5f, 0.5f}});
                verts.push_back({{x1, center.y + radius * s1, center.z + radius * c1}, {1.0f, 0.0f, 0.0f}, {0.5f, 0.5f}});
                inds.insert(inds.end(), {rightCenter, rBase, rBase + 1});
            }
            GltfPrimitiveResource wp;
            if (createDeviceBuffer(verts.data(), verts.size() * sizeof(Vertex3D),
                                   VK_BUFFER_USAGE_VERTEX_BUFFER_BIT, wp.vertexBuffer, wp.vertexMemory) &&
                createDeviceBuffer(inds.data(), inds.size() * sizeof(uint32_t),
                                   VK_BUFFER_USAGE_INDEX_BUFFER_BIT, wp.indexBuffer, wp.indexMemory)) {
                wp.indexCount = static_cast<uint32_t>(inds.size());
                wp.textureSet = fallbackTextureSet_;
                wp.baseColor = color;
                wp.metallic = metallic;
                wp.roughness = roughness;
                wp.wheelPivot = center;
                wp.isWheel = true;
                wp.isFrontWheel = (center.z > 0.0f);
                model.primitives.push_back(std::move(wp));
            }
        };
        for (const Vec3& wc : wheelCenters) {
            appendWheelCylinder(wc, wheelR, wheelW, {0.07f, 0.07f, 0.08f, 1.0f}, 0.05f, 0.88f);
            appendWheelCylinder(wc, wheelR * 0.65f, wheelW * 1.04f, {0.78f, 0.80f, 0.84f, 1.0f}, 0.90f, 0.22f);
        }
    }
    return true;
}

void VulkanRenderer::prepareFrameAssets(const DriveVerseGame& game) {
    if (!initialized_) return;
 
    const float aspect = static_cast<float>(swapchainExtent_.width) /
                         std::max(1.0f, static_cast<float>(swapchainExtent_.height));
    Mat4 view, projection;
    Vec3 cameraPosition;
    game.computeCameraMatrices(aspect, view, projection, cameraPosition);
    const Mat4 viewProjection = projection * view;
    const CameraFrustum frustum = extractCameraFrustum(viewProjection);
   game.buildRenderInstances(frameInstances_, cameraPosition, viewProjection);
    for (RenderBoxInstance& box : frameInstances_) {
        if (box.mainCharacter) box.assetFile = mainCharacterAsset_;
    }

        int loadedThisFrame = 0;
    for (const VehicleInstance& vehicle : game.vehicles()) {
        if (vehicle.specIndex < 0 ||
            static_cast<size_t>(vehicle.specIndex) >= game.vehicleCatalog().size()) continue;
        const VehicleSpec& spec = game.vehicleCatalog()[static_cast<size_t>(vehicle.specIndex)];
        const auto available = glbAssetAvailable_.find(spec.assetFile);
        const Vec3 center = vehicle.position + Vec3{0.0f, spec.dimensions.y * 0.5f, 0.0f};
        if (available == glbAssetAvailable_.end() || !available->second ||
            !isSphereVisible(frustum, center, cameraPosition,
                             length(spec.dimensions) * 0.5f) ||
            failedGlbAssets_.find(spec.assetFile) != failedGlbAssets_.end()) continue;
        auto model = gltfModels_.find(spec.assetFile);
        if (model != gltfModels_.end()) {
            model->second.lastUsedFrame = frameNumber_;
            continue;
        }
        if (loadedThisFrame >= 4) continue;
        GltfModelResource loaded;
        if (loadGltfModel(spec.assetFile, spec.dimensions, loaded)) {
            loaded.lastUsedFrame = frameNumber_;
            gltfModels_.emplace(spec.assetFile, std::move(loaded));
            ++loadedThisFrame;
        } else {
            failedGlbAssets_.insert(spec.assetFile);
        }
    }

    for (const RenderBoxInstance& box : frameInstances_) {
        if (!box.assetModelInstance || box.assetFile.empty()) continue;
        const auto available = glbAssetAvailable_.find(box.assetFile);
        if (available == glbAssetAvailable_.end() || !available->second ||
            !isSphereVisible(frustum, box.position, cameraPosition,
                             length(box.scale) * 0.5f) ||
            failedGlbAssets_.find(box.assetFile) != failedGlbAssets_.end()) continue;
        const bool isBuildingPack = box.assetFile.rfind("building_pack_", 0) == 0 ||
                                    box.assetFile == "gas_station_4k.glb" ||
                                    box.assetFile == "forest_waterfall_house (1).glb";
        const float maxDist = box.assetFile == "forest_waterfall_house (1).glb"
                                  ? 270.0f
                                  : (isBuildingPack ? 165.0f : 125.0f);
        if (!box.mainCharacter && length(box.position - cameraPosition) > maxDist) continue;
        auto model = gltfModels_.find(box.assetFile);
        if (model != gltfModels_.end()) {
            model->second.lastUsedFrame = frameNumber_;
            continue;
        }
        if (loadedThisFrame >= 1) continue;
        GltfModelResource loaded;
        if (loadGltfModel(box.assetFile, box.scale, loaded)) {
            loaded.lastUsedFrame = frameNumber_;
            gltfModels_.emplace(box.assetFile, std::move(loaded));
            ++loadedThisFrame;
        } else {
            failedGlbAssets_.insert(box.assetFile);
        }
}

    if (frameNumber_ > 0 && frameNumber_ % 600u == 0u && gltfModels_.size() > 64u) {
        bool hasExpiredModels = false;
        for (const auto& model : gltfModels_) {
            if (frameNumber_ - model.second.lastUsedFrame > 1800u) {
                hasExpiredModels = true;
                break;
            }
        }
        if (hasExpiredModels) {
            vkDeviceWaitIdle(device_);
            for (auto model = gltfModels_.begin(); model != gltfModels_.end();) {
                if (frameNumber_ - model->second.lastUsedFrame > 1800u) {
                    destroyGltfModel(model->second);
                    model = gltfModels_.erase(model);
                } else {
                    ++model;
                }
            }
        }
    }
}

void VulkanRenderer::renderFrame(const DriveVerseGame& game, float elapsedTime,
                                 const MobilePhoneUiState& phoneUi) {
    if (!initialized_) return;
    if (swapchainExtent_.width == 0 || swapchainExtent_.height == 0) return;

    VkFence frameFence = inFlightFences_[currentFrame_];
    vkWaitForFences(device_, 1, &frameFence, VK_TRUE, UINT64_MAX);
    ++frameNumber_;

    uint32_t imgIdx = 0;
    const VkResult acquireResult = vkAcquireNextImageKHR(
        device_, swapchain_, UINT64_MAX, imageAvailableSems_[currentFrame_],
        VK_NULL_HANDLE, &imgIdx);
    if (acquireResult != VK_SUCCESS && acquireResult != VK_SUBOPTIMAL_KHR) {
        return;
    }
    if (imagesInFlight_[imgIdx] != VK_NULL_HANDLE) {
        vkWaitForFences(device_, 1, &imagesInFlight_[imgIdx], VK_TRUE, UINT64_MAX);
    }
    imagesInFlight_[imgIdx] = frameFence;

    VkCommandBuffer cmd = commandBuffers_[imgIdx];
    vkResetCommandBuffer(cmd, 0);
    VkCommandBufferBeginInfo bi{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
    vkBeginCommandBuffer(cmd, &bi);

    float dayFactor = clampf(std::sin((game.timeOfDayHours() - 6.0f) * (3.14159f / 12.0f)), 0.05f, 1.0f); float speedMotionBlur = 0.0f; if (game.player().activeVehicleIndex >= 0 && static_cast<size_t>(game.player().activeVehicleIndex) < game.vehicles().size()) { const float spd = std::fabs(game.vehicles()[static_cast<size_t>(game.player().activeVehicleIndex)].speedKmh); speedMotionBlur = clampf((spd - 45.0f) / 235.0f, 0.0f, 1.0f); } const float baseSun = std::clamp(dayFactor * 2.15f, 0.14f, 2.25f); const float packedSunMotion = std::floor(speedMotionBlur * 100.0f) * 10.0f + baseSun;
    VkClearValue clears[2]{};
        float sunY = std::sin((game.timeOfDayHours() - 6.0f) * (6.2831853f / 24.0f)); float dayAmt = clampf((sunY + 0.12f) / 0.40f, 0.0f, 1.0f); float setAmt = clampf(1.0f - std::fabs(sunY) * 4.0f, 0.0f, 1.0f) * clampf((sunY + 0.22f) / 0.26f, 0.0f, 1.0f); float ngtAmt = 1.0f - clampf((sunY + 0.18f) / 0.32f, 0.0f, 1.0f); float wSum = std::max(dayAmt + setAmt + ngtAmt, 0.0001f); clears[0].color = {{(0.38f * dayAmt + 0.92f * setAmt + 0.04f * ngtAmt) / wSum, (0.68f * dayAmt + 0.48f * setAmt + 0.06f * ngtAmt) / wSum, (0.95f * dayAmt + 0.28f * setAmt + 0.14f * ngtAmt) / wSum, 1.0f}};
    clears[1].depthStencil = {1.0f, 0};

    VkRenderPassBeginInfo rpBI{VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO};
    rpBI.renderPass = renderPass_;
    rpBI.framebuffer = framebuffers_[imgIdx];
    rpBI.renderArea = {{0, 0}, swapchainExtent_};
    rpBI.clearValueCount = 2;
    rpBI.pClearValues = clears;

    vkCmdBeginRenderPass(cmd, &rpBI, VK_SUBPASS_CONTENTS_INLINE); uint32_t frameDrawCalls = 0; uint32_t frameTriangles = 0;
    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, graphicsPipeline_);
    VkDeviceSize offset = 0;
    vkCmdBindVertexBuffers(cmd, 0, 1, &cubeVertexBuffer_, &offset);

    float aspect = static_cast<float>(swapchainExtent_.width) /
                   std::max(1.0f, static_cast<float>(swapchainExtent_.height));
    Mat4 view, proj;
    Vec3 camPos;
    game.computeCameraMatrices(aspect, view, proj, camPos);
    Mat4 vp = proj * view;
    const CameraFrustum frustum = extractCameraFrustum(vp);
    if (!pvsBuilt_) buildCityOcclusionPvs(game);
    uint32_t frameOccludedCount = 0;
    VkDescriptorSet lastBoundSet = VK_NULL_HANDLE; (void)lastBoundSet;
        vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pipelineLayout_,
                            0, 1, &fallbackTextureSet_, 0, nullptr);
    bool usingGableVb = false;
    { VkDescriptorSet targetSet = worldDetailTextureSet_ != VK_NULL_HANDLE ? worldDetailTextureSet_ : fallbackTextureSet_; if (targetSet != lastBoundSet) { vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pipelineLayout_, 0, 1, &targetSet, 0, nullptr); lastBoundSet = targetSet; } } for (const auto& box : frameInstances_) {
        if (box.vehicleProxy) continue;
        if (!box.assetFile.empty()) {
            const auto available = glbAssetAvailable_.find(box.assetFile);
            const bool glbReady = available != glbAssetAvailable_.end() && available->second &&
                                  failedGlbAssets_.find(box.assetFile) == failedGlbAssets_.end();
            if (glbReady) continue;
        }
        const float boxRadius = length(box.scale) * 0.5f;
        if (boxRadius < 4.5f && length(box.position - camPos) > 65.0f) continue;
        if (!isBoxVisible(frustum, box.position, box.scale, box.yawRad, camPos, 320.0f, box.windStrength > 0.0f ? 1.8f : 0.75f)) continue;
        if (!box.mainCharacter && box.scale.x < 60.0f && box.scale.z < 60.0f && length(box.position - camPos) > 55.0f && isPositionOccluded(camPos, box.position)) { ++frameOccludedCount; continue; }
        PushConstants3D pc{};
        Mat4 model = Mat4::translateRotateScale(box.position, box.yawRad, box.scale);
        pc.mvp = vp * model;
        pc.worldPosYaw[0] = box.position.x;
        pc.worldPosYaw[1] = box.position.y;
        pc.worldPosYaw[2] = box.position.z;
        pc.worldPosYaw[3] = box.yawRad;
        pc.albedoRoughness[0] = box.albedo.x;
        pc.albedoRoughness[1] = box.albedo.y;
        pc.albedoRoughness[2] = box.albedo.z;
        pc.albedoRoughness[3] = box.roughness;
        pc.metallicEmissiveWindTime[0] = box.metallic;
        pc.metallicEmissiveWindTime[1] = box.emissive;
        pc.metallicEmissiveWindTime[2] = box.windStrength;
        pc.metallicEmissiveWindTime[3] = elapsedTime;
        pc.camXZSunMat[0] = camPos.x;
        pc.camXZSunMat[1] = camPos.z;
        pc.camXZSunMat[2] = packedSunMotion;
        pc.camXZSunMat[3] = static_cast<float>(box.materialType) + box.clearcoat * 0.5f;

        vkCmdPushConstants(cmd, pipelineLayout_,
                           VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT,
                           0, sizeof(PushConstants3D), &pc);
        if (box.isGablePrism && gableVertexBuffer_ != VK_NULL_HANDLE) { if (!usingGableVb) { VkDeviceSize gableOff = 0; vkCmdBindVertexBuffers(cmd, 0, 1, &gableVertexBuffer_, &gableOff); usingGableVb = true; } vkCmdDraw(cmd, gableVertexCount_, 1, 0, 0); ++frameDrawCalls; frameTriangles += gableVertexCount_ / 3u; } else { if (usingGableVb) { VkDeviceSize cubeOff = 0; vkCmdBindVertexBuffers(cmd, 0, 1, &cubeVertexBuffer_, &cubeOff); usingGableVb = false; } vkCmdDraw(cmd, cubeVertexCount_, 1, 0, 0); ++frameDrawCalls; frameTriangles += cubeVertexCount_ / 3u; }
    }
    if (usingGableVb) {
        VkDeviceSize cubeOff = 0;
        vkCmdBindVertexBuffers(cmd, 0, 1, &cubeVertexBuffer_, &cubeOff);
    }
    // Lightweight 3D falling rain streak pass (96 camera-centered parallax streaks)
for (int ri = 0; ri < 0; ++ri) {
        float hx = std::fmod(std::sin(static_cast<float>(ri) * 12.9898f + 1.3f) * 43758.5453f, 1.0f); if (hx < 0.0f) hx += 1.0f;
        float hz = std::fmod(std::sin(static_cast<float>(ri) * 78.233f + 4.7f) * 24634.6345f, 1.0f); if (hz < 0.0f) hz += 1.0f;
        float hy = std::fmod(std::sin(static_cast<float>(ri) * 39.425f + 7.1f) * 19531.3125f, 1.0f); if (hy < 0.0f) hy += 1.0f;
        float rx = camPos.x + (hx - 0.5f) * 52.0f; float rz = camPos.z + (hz - 0.5f) * 52.0f; float ry = 24.0f - std::fmod(hy * 24.0f + elapsedTime * 24.0f, 24.0f); if (ry < 0.0f) ry += 24.0f;
    {        PushConstants3D rpc{}; Vec3 rpos{rx, ry, rz}; rpc.mvp = vp * Mat4::translateRotateScale(rpos, 0.0f, {0.022f, 1.45f, 0.022f}); rpc.worldPosYaw[0] = rpos.x; rpc.worldPosYaw[1] = rpos.y; rpc.worldPosYaw[2] = rpos.z; rpc.albedoRoughness[0] = 0.76f; rpc.albedoRoughness[1] = 0.86f; rpc.albedoRoughness[2] = 0.96f; rpc.albedoRoughness[3] = 0.15f; rpc.metallicEmissiveWindTime[1] = 0.65f; rpc.metallicEmissiveWindTime[3] = elapsedTime; rpc.camXZSunMat[0] = camPos.x; rpc.camXZSunMat[1] = camPos.z; rpc.camXZSunMat[2] = packedSunMotion; vkCmdPushConstants(cmd, pipelineLayout_, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(PushConstants3D), &rpc); vkCmdDraw(cmd, cubeVertexCount_, 1, 0, 0); ++frameDrawCalls; frameTriangles += cubeVertexCount_ / 3u; }
}
        // Grounded 3D Contact Shadow Pads under Lucia & nearby vehicles
auto drawShadowPad = [&](const Vec3& pos, float yaw, const Vec3& size) {
            PushConstants3D spc{};
            spc.mvp = vp * Mat4::translateRotateScale({pos.x, 0.03f, pos.z}, yaw, size);
            spc.worldPosYaw[0] = pos.x;
            spc.worldPosYaw[1] = 0.03f;
            spc.worldPosYaw[2] = pos.z;
            spc.worldPosYaw[3] = yaw;
            spc.metallicEmissiveWindTime[1] = -1.0f;
            spc.camXZSunMat[0] = camPos.x;
            spc.camXZSunMat[1] = camPos.z;
            spc.camXZSunMat[3] = 0.0f;
            vkCmdPushConstants(cmd, pipelineLayout_,
                               VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT,
                               0, sizeof(PushConstants3D), &spc);
            vkCmdDraw(cmd, cubeVertexCount_, 1, 0, 0); ++frameDrawCalls; frameTriangles += cubeVertexCount_ / 3u;
        };
        if (game.player().activeVehicleIndex < 0) {
            drawShadowPad(game.player().position, game.player().yawRad, {0.72f, 0.02f, 0.72f});
        }
        for (const VehicleInstance& vehicle : game.vehicles()) {
            if (vehicle.specIndex < 0 || static_cast<size_t>(vehicle.specIndex) >= game.vehicleCatalog().size()) continue;
            if (!vehicle.isPlayerControlled && length(vehicle.position - camPos) > 75.0f) continue;
            const VehicleSpec& spec = game.vehicleCatalog()[static_cast<size_t>(vehicle.specIndex)];
            if (!isSphereVisible(frustum, vehicle.position, camPos, length(spec.dimensions) * 0.5f)) continue;
            if (!vehicle.isPlayerControlled && length(vehicle.position - camPos) > 55.0f && isPositionOccluded(camPos, vehicle.position)) { ++frameOccludedCount; continue; }
            drawShadowPad(vehicle.position, vehicle.yawRad, {spec.dimensions.x * 0.92f, 0.02f, spec.dimensions.z * 0.92f});
        }
    VkBuffer lastVb = VK_NULL_HANDLE;
    VkBuffer lastIb = VK_NULL_HANDLE;
    VkDescriptorSet lastDs = VK_NULL_HANDLE;
    int nyBlvdDrawn = 0; std::vector<std::pair<float, size_t>> forestTreeCandidates;

    std::vector<size_t> visibleGlbIndices; visibleGlbIndices.reserve(256); for (size_t idx = 0; idx < frameInstances_.size(); ++idx) { const RenderBoxInstance& box = frameInstances_[idx];
        if (!box.assetModelInstance || box.assetFile.empty()) continue;
        const auto available = glbAssetAvailable_.find(box.assetFile);
        if (available == glbAssetAvailable_.end() || !available->second ||
            failedGlbAssets_.find(box.assetFile) != failedGlbAssets_.end()) continue;
        auto model = gltfModels_.find(box.assetFile);
        if (model == gltfModels_.end() ||
            box.assetFile == "road_hd.glb" && !isSphereVisible(frustum, box.position, camPos, length(box.scale) * 0.5f)) continue;
        const bool isBuildingPack = box.assetFile.rfind("building_pack_", 0) == 0 ||
                                    box.assetFile == "gas_station_4k.glb" ||
                                    box.assetFile == "forest_waterfall_house (1).glb";
        const float maxDist = box.assetFile == "road_hd.glb" ? 9000.0f : box.assetFile == "forest_waterfall_house (1).glb"
                                  ? 260.0f
                                  : (isBuildingPack ? 155.0f : 115.0f);
        if (box.assetFile != "road_hd.glb" && !isBoxVisible(frustum, box.position, box.scale, box.yawRad, camPos, box.mainCharacter ? 9000.0f : maxDist, (box.windStrength > 0.0f || box.mainCharacter) ? 2.0f : 1.0f)) continue;
        if (box.assetFile != "road_hd.glb" && !box.mainCharacter && length(box.position - camPos) > 55.0f && isPositionOccluded(camPos, box.position)) { ++frameOccludedCount; continue; }
        if (box.assetFile == "ny_blvd_city.glb") {
            if (nyBlvdDrawn >= 2) continue;
            ++nyBlvdDrawn;
        }
        if (box.assetFile == "forest_trees_scene.glb") { const float treeDist = length(box.position - camPos); if (treeDist <= 125.0f) forestTreeCandidates.push_back({treeDist, idx}); } else { visibleGlbIndices.push_back(idx); } } if (!forestTreeCandidates.empty()) { std::sort(forestTreeCandidates.begin(), forestTreeCandidates.end(), [](const auto& a, const auto& b) { return a.first < b.first; }); const size_t maxTrees = std::min<size_t>(8u, forestTreeCandidates.size()); for (size_t ti = 0; ti < maxTrees; ++ti) visibleGlbIndices.push_back(forestTreeCandidates[ti].second); } std::sort(visibleGlbIndices.begin(), visibleGlbIndices.end(), [&](size_t a, size_t b) { return frameInstances_[a].assetFile < frameInstances_[b].assetFile; }); for (size_t idx : visibleGlbIndices) { const RenderBoxInstance& box = frameInstances_[idx]; auto model = gltfModels_.find(box.assetFile); if (model == gltfModels_.end()) continue; 
        if (box.assetFile == "road_hd.glb") {
            const bool alongX = (box.scale.x >= box.scale.z);
            const float roadLen = alongX ? box.scale.x : box.scale.z;
            const float roadWid = alongX ? box.scale.z : box.scale.x;
            const float tileLen = 32.0f;
            const float roadYaw = alongX ? (box.yawRad + 1.5707963f) : box.yawRad;
            const float camCoord = alongX ? camPos.x : camPos.z;
            const float centerCoord = alongX ? box.position.x : box.position.z;
            const float minOffset = std::max(-roadLen * 0.5f, camCoord - centerCoord - 220.0f);
            const float maxOffset = std::min(roadLen * 0.5f, camCoord - centerCoord + 220.0f);
            const Vec3 tileScale{
                roadWid / std::max(0.001f, model->second.targetDimensions.x),
                std::max(0.18f, box.scale.y) / std::max(0.001f, model->second.targetDimensions.y),
                tileLen / std::max(0.001f, model->second.targetDimensions.z)
            };
            const float dirX = alongX ? 1.0f : 0.0f;
            const float dirZ = alongX ? 0.0f : 1.0f;
            for (float offset = minOffset; offset <= maxOffset; offset += tileLen) {
                const float clampedLen = std::min(tileLen, maxOffset - offset + 0.01f);
                if (clampedLen < 0.5f) continue;
                const float centerOffset = offset + tileLen * 0.5f;
                const Vec3 tilePos{
                    box.position.x + dirX * centerOffset,
                    box.position.y,
                    box.position.z + dirZ * centerOffset
                };
                if (length(tilePos - camPos) > 240.0f) continue; if (!isBoxVisible(frustum, tilePos, {roadWid, std::max(0.5f, box.scale.y), tileLen}, roadYaw, camPos, 240.0f, 1.5f)) continue;
                if (length(tilePos - camPos) > 55.0f && isPositionOccluded(camPos, tilePos)) { ++frameOccludedCount; continue; }
                const Mat4 tileTransform = Mat4::translateRotateScale(tilePos, roadYaw, tileScale);
                for (const GltfPrimitiveResource& primitive : model->second.primitives) {
                    VkDeviceSize modelOffset = 0;
                    if (primitive.vertexBuffer != lastVb) {
                        vkCmdBindVertexBuffers(cmd, 0, 1, &primitive.vertexBuffer, &modelOffset);
                        lastVb = primitive.vertexBuffer;
                    }
                    if (primitive.indexBuffer != lastIb) {
                        vkCmdBindIndexBuffer(cmd, primitive.indexBuffer, 0, VK_INDEX_TYPE_UINT32);
                        lastIb = primitive.indexBuffer;
                    }
                    if (primitive.textureSet != lastDs) {
                        vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pipelineLayout_,
                                                0, 1, &primitive.textureSet, 0, nullptr);
                        lastDs = primitive.textureSet;
                    }
                    PushConstants3D pc{};
                    pc.mvp = vp * tileTransform;
                    pc.worldPosYaw[0] = tilePos.x;
                    pc.worldPosYaw[1] = tilePos.y;
                    pc.worldPosYaw[2] = tilePos.z;
                    pc.worldPosYaw[3] = roadYaw;
                    pc.albedoRoughness[0] = primitive.baseColor[0];
                    pc.albedoRoughness[1] = primitive.baseColor[1];
                    pc.albedoRoughness[2] = primitive.baseColor[2];
                    pc.albedoRoughness[3] = primitive.roughness;
                    pc.metallicEmissiveWindTime[0] = primitive.metallic;
                    pc.metallicEmissiveWindTime[1] = primitive.emissive;
                    pc.metallicEmissiveWindTime[2] = box.windStrength;
                    pc.metallicEmissiveWindTime[3] = elapsedTime;
                    pc.camXZSunMat[0] = camPos.x;
                    pc.camXZSunMat[1] = camPos.z;
                    pc.camXZSunMat[2] = packedSunMotion;
                    pc.camXZSunMat[3] = static_cast<float>(box.materialType);
                    vkCmdPushConstants(cmd, pipelineLayout_,
                                       VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT,
                                       0, sizeof(PushConstants3D), &pc);
                    vkCmdDrawIndexed(cmd, primitive.indexCount, 1, 0, 0, 0); ++frameDrawCalls; frameTriangles += primitive.indexCount / 3u;
                }
            }
            continue;
        }
        const Vec3 modelScale{
            box.scale.x / std::max(0.001f, model->second.targetDimensions.x),
            box.scale.y / std::max(0.001f, model->second.targetDimensions.y),
            box.scale.z / std::max(0.001f, model->second.targetDimensions.z)
        };
        const Mat4 modelTransform = Mat4::translateRotateScale(box.position, box.yawRad,
                                                                modelScale);
        for (const GltfPrimitiveResource& primitive : model->second.primitives) {
            VkDeviceSize modelOffset = 0;
            if (primitive.vertexBuffer != lastVb) {
                vkCmdBindVertexBuffers(cmd, 0, 1, &primitive.vertexBuffer, &modelOffset);
                lastVb = primitive.vertexBuffer;
            }
            if (primitive.indexBuffer != lastIb) {
                vkCmdBindIndexBuffer(cmd, primitive.indexBuffer, 0, VK_INDEX_TYPE_UINT32);
                lastIb = primitive.indexBuffer;
            }
            if (primitive.textureSet != lastDs) {
                vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pipelineLayout_,
                                        0, 1, &primitive.textureSet, 0, nullptr);
                lastDs = primitive.textureSet;
            }
            PushConstants3D pc{};
            const Mat4 primitiveTransform = primitive.isWheel
                ? modelTransform * rotationAroundWheelPivot(
                    primitive.wheelPivot, 0.0f, 0.0f)
                : modelTransform;
            pc.mvp = vp * primitiveTransform;
            pc.worldPosYaw[0] = box.position.x;
            pc.worldPosYaw[1] = box.position.y;
            pc.worldPosYaw[2] = box.position.z;
            pc.worldPosYaw[3] = box.yawRad;
            pc.albedoRoughness[0] = primitive.baseColor[0];
            pc.albedoRoughness[1] = primitive.baseColor[1];
            pc.albedoRoughness[2] = primitive.baseColor[2];
            pc.albedoRoughness[3] = primitive.roughness;
            pc.metallicEmissiveWindTime[0] = primitive.metallic;
            pc.metallicEmissiveWindTime[1] = primitive.emissive;
            pc.metallicEmissiveWindTime[2] = box.windStrength;
            pc.metallicEmissiveWindTime[3] = elapsedTime;
            pc.camXZSunMat[0] = camPos.x;
            pc.camXZSunMat[1] = camPos.z;
            pc.camXZSunMat[2] = packedSunMotion;
            pc.camXZSunMat[3] = static_cast<float>(box.materialType);
            vkCmdPushConstants(cmd, pipelineLayout_,
                               VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT,
                               0, sizeof(PushConstants3D), &pc);
            vkCmdDrawIndexed(cmd, primitive.indexCount, 1, 0, 0, 0); ++frameDrawCalls; frameTriangles += primitive.indexCount / 3u;
        }
    }
    int trafficVehiclesDrawn = 0;

    for (const VehicleInstance& vehicle : game.vehicles()) {
        if (vehicle.specIndex < 0 ||
            static_cast<size_t>(vehicle.specIndex) >= game.vehicleCatalog().size()) continue;
        const VehicleSpec& spec = game.vehicleCatalog()[static_cast<size_t>(vehicle.specIndex)];
        const auto model = gltfModels_.find(spec.assetFile);
        if (model == gltfModels_.end()) continue;
        const bool useTraffic = vehicle.isTrafficAI && !vehicle.isPlayerControlled && vehicle.hasTrafficIdentity;
        const Vec3 vDims = useTraffic ? vehicle.trafficDimensions : spec.dimensions;
        const Vec3 modelCenter = vehicle.position + Vec3{0.0f, vDims.y * 0.5f, 0.0f};
        if (!vehicle.isPlayerControlled && (trafficVehiclesDrawn >= 12 || length(modelCenter - camPos) > 135.0f)) continue;
        if (!isSphereVisible(frustum, modelCenter, camPos,
                             length(vDims) * 0.5f + 1.5f)) continue;
        if (!vehicle.isPlayerControlled && length(modelCenter - camPos) > 55.0f && isPositionOccluded(camPos, modelCenter)) { ++frameOccludedCount; continue; }
        if (!vehicle.isPlayerControlled) ++trafficVehiclesDrawn;
        const float uniScale = vDims.z / std::max(0.1f, model->second.targetDimensions.z);
        const Vec3 modelScale{uniScale, uniScale, uniScale};
        const Mat4 modelTransform = Mat4::translateRotateScale(modelCenter, vehicle.yawRad,
                                                                modelScale);
        for (const GltfPrimitiveResource& primitive : model->second.primitives) {
            VkDeviceSize modelOffset = 0;
            if (primitive.vertexBuffer != lastVb) {
                vkCmdBindVertexBuffers(cmd, 0, 1, &primitive.vertexBuffer, &modelOffset);
                lastVb = primitive.vertexBuffer;
            }
            if (primitive.indexBuffer != lastIb) {
                vkCmdBindIndexBuffer(cmd, primitive.indexBuffer, 0, VK_INDEX_TYPE_UINT32);
                lastIb = primitive.indexBuffer;
            }
            if (primitive.textureSet != lastDs) {
                vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pipelineLayout_,
                                        0, 1, &primitive.textureSet, 0, nullptr);
                lastDs = primitive.textureSet;
            }

            PushConstants3D pc{};
            const float wheelSteer = primitive.isFrontWheel ? vehicle.steerAngleRad : 0.0f;
            const Mat4 primitiveTransform = primitive.isWheel
                ? modelTransform * rotationAroundWheelPivot(
                    primitive.wheelPivot, vehicle.wheelSpinRad, wheelSteer)
                : modelTransform;
            pc.mvp = vp * primitiveTransform;
            pc.worldPosYaw[0] = modelCenter.x;
            pc.worldPosYaw[1] = modelCenter.y;
            pc.worldPosYaw[2] = modelCenter.z;
            pc.worldPosYaw[3] = vehicle.yawRad;
            float cr = primitive.baseColor[0];
            float cg = primitive.baseColor[1];
            float cb = primitive.baseColor[2];
            float cRoughness = primitive.roughness;
            float cMetallic = primitive.metallic;
            MaterialType4K matType = MaterialType4K::CarClearcoat4K;
            if (primitive.isGlass) {
                cr = 0.08f;
                cg = 0.11f;
                cb = 0.15f;
                cRoughness = 0.05f;
                cMetallic = 0.15f;
                matType = MaterialType4K::GlassSkyscraper4K;
            } else if (primitive.isWheel) {
                matType = MaterialType4K::RubberTire4K;
            } else {
                matType = MaterialType4K::CarClearcoat4K;
                const float maxC = std::max({cr, cg, cb});
                const float minC = std::min({cr, cg, cb});
                const bool paintable = (primitive.metallic < 0.80f) &&
                                       (maxC > 0.18f) &&
                                       (primitive.emissive < 0.1f) &&
                                       (primitive.textureSet == fallbackTextureSet_ || (maxC - minC) < 0.22f);
                if (paintable) {
                    const Vec3& bodyColor = useTraffic ? vehicle.trafficPaintColor : spec.color;
                    cr = bodyColor.x;
                    cg = bodyColor.y;
                    cb = bodyColor.z;
                    if (useTraffic) {
                        cRoughness = vehicle.trafficPaintRoughness;
                        cMetallic = vehicle.trafficPaintMetallic;
                    }
                }
            }
            pc.albedoRoughness[0] = cr;
            pc.albedoRoughness[1] = cg;
            pc.albedoRoughness[2] = cb;
            pc.albedoRoughness[3] = cRoughness;
            pc.metallicEmissiveWindTime[0] = cMetallic;
            pc.metallicEmissiveWindTime[1] = primitive.emissive;
                if (primitive.isWheel) { const int corner = (primitive.wheelPivot.z >= 0.0f ? 0 : 2) + (primitive.wheelPivot.x >= 0.0f ? 1 : 0); pc.metallicEmissiveWindTime[2] = clampf(vehicle.wheelDamage[static_cast<size_t>(corner)], 0.0f, 1.0f); } else if (primitive.isGlass) { pc.metallicEmissiveWindTime[2] = clampf(vehicle.windshieldCrack, 0.0f, 1.0f); } else { const uint32_t qF = static_cast<uint32_t>(std::round(clampf(vehicle.dentFront, 0.0f, 1.0f) * 15.0f)); const uint32_t qR = static_cast<uint32_t>(std::round(clampf(vehicle.dentRear, 0.0f, 1.0f) * 15.0f)); const uint32_t qL = static_cast<uint32_t>(std::round(clampf(vehicle.dentLeft, 0.0f, 1.0f) * 15.0f)); const uint32_t qRt = static_cast<uint32_t>(std::round(clampf(vehicle.dentRight, 0.0f, 1.0f) * 15.0f)); const uint32_t packedZones = qF | (qR << 4u) | (qL << 8u) | (qRt << 12u); pc.metallicEmissiveWindTime[2] = static_cast<float>(packedZones); }
            pc.metallicEmissiveWindTime[3] = elapsedTime;
            pc.camXZSunMat[0] = camPos.x;
            pc.camXZSunMat[1] = camPos.z;
            pc.camXZSunMat[2] = (vehicle.isPlayerControlled ? baseSun : packedSunMotion);
            pc.camXZSunMat[3] = static_cast<float>(matType) + (primitive.isGlass ? 0.95f * 0.5f : 0.0f);
            vkCmdPushConstants(cmd, pipelineLayout_,
                               VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT,
                               0, sizeof(PushConstants3D), &pc);
            vkCmdDrawIndexed(cmd, primitive.indexCount, 1, 0, 0, 0); ++frameDrawCalls; frameTriangles += primitive.indexCount / 3u;
        }
    }

    // Draw GTA 6 Sky Dome LAST so Early-Z skips all buildings/roads/cars
    {
        VkDeviceSize skyOffset = 0;
        vkCmdBindVertexBuffers(cmd, 0, 1, &cubeVertexBuffer_, &skyOffset);
        PushConstants3D skyPc{};
        Mat4 skyModel = Mat4::translateRotateScale(camPos, 0.0f, {1050.0f, 1050.0f, 1050.0f});
        skyPc.mvp = vp * skyModel;
        skyPc.worldPosYaw[0] = camPos.x;
        skyPc.worldPosYaw[1] = camPos.y;
        skyPc.worldPosYaw[2] = camPos.z;
        skyPc.worldPosYaw[3] = game.timeOfDayHours();
        skyPc.albedoRoughness[0] = 1.0f;
        skyPc.albedoRoughness[1] = 1.0f;
        skyPc.albedoRoughness[2] = 1.0f;
        skyPc.albedoRoughness[3] = 1.0f;
        skyPc.metallicEmissiveWindTime[0] = 0.0f;
        skyPc.metallicEmissiveWindTime[1] = 1.0f;
        skyPc.metallicEmissiveWindTime[2] = 0.0f;
        skyPc.metallicEmissiveWindTime[3] = elapsedTime;
        skyPc.camXZSunMat[0] = camPos.x;
        skyPc.camXZSunMat[1] = camPos.z;
        skyPc.camXZSunMat[2] = packedSunMotion;
        skyPc.camXZSunMat[3] = 12.0f;
        vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pipelineLayout_,
                                0, 1, &fallbackTextureSet_, 0, nullptr);
        vkCmdPushConstants(cmd, pipelineLayout_,
                           VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT,
                           0, sizeof(PushConstants3D), &skyPc);
        vkCmdDraw(cmd, cubeVertexCount_, 1, 0, 0); ++frameDrawCalls; frameTriangles += cubeVertexCount_ / 3u;
    }
    vkCmdEndRenderPass(cmd); lastFrameDrawCalls_ = frameDrawCalls; lastFrameTriangles_ = frameTriangles; lastFrameOccludedCount_ = frameOccludedCount;
    if (vkEndCommandBuffer(cmd) != VK_SUCCESS ||
        vkResetFences(device_, 1, &frameFence) != VK_SUCCESS) {
        DV_LOGE("Failed to finish Vulkan frame command buffer");
        return;
    }

    VkPipelineStageFlags waitStage = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
    VkSubmitInfo sub{VK_STRUCTURE_TYPE_SUBMIT_INFO};
    sub.waitSemaphoreCount = 1;
    sub.pWaitSemaphores = &imageAvailableSems_[currentFrame_];
    sub.pWaitDstStageMask = &waitStage;
    sub.commandBufferCount = 1;
    sub.pCommandBuffers = &cmd;
    sub.signalSemaphoreCount = 1;
    sub.pSignalSemaphores = &renderFinishedSems_[currentFrame_];
    if (vkQueueSubmit(graphicsQueue_, 1, &sub, frameFence) != VK_SUCCESS) {
        DV_LOGE("Failed to submit Vulkan frame");
        return;
    }

    VkPresentInfoKHR pres{VK_STRUCTURE_TYPE_PRESENT_INFO_KHR};
    pres.waitSemaphoreCount = 1;
    pres.pWaitSemaphores = &renderFinishedSems_[currentFrame_];
    pres.swapchainCount = 1;
    pres.pSwapchains = &swapchain_;
    pres.pImageIndices = &imgIdx;
    vkQueuePresentKHR(graphicsQueue_, &pres);
    currentFrame_ = (currentFrame_ + 1u) % MAX_FRAMES_IN_FLIGHT;
}

void VulkanRenderer::shutdown() {
    if (!initialized_) return;
    vkDeviceWaitIdle(device_);
    for (auto& model : gltfModels_) destroyGltfModel(model.second);
    gltfModels_.clear();
    for (uint32_t i = 0; i < MAX_FRAMES_IN_FLIGHT; ++i) {
        if (inFlightFences_[i] != VK_NULL_HANDLE) vkDestroyFence(device_, inFlightFences_[i], nullptr);
        if (renderFinishedSems_[i] != VK_NULL_HANDLE) {
            vkDestroySemaphore(device_, renderFinishedSems_[i], nullptr);
        }
        if (imageAvailableSems_[i] != VK_NULL_HANDLE) {
            vkDestroySemaphore(device_, imageAvailableSems_[i], nullptr);
        }
    }
    vkDestroyCommandPool(device_, commandPool_, nullptr);
    vkDestroyBuffer(device_, cubeVertexBuffer_, nullptr);
    vkFreeMemory(device_, cubeVertexMemory_, nullptr);
    if (gableVertexBuffer_ != VK_NULL_HANDLE) {
        vkDestroyBuffer(device_, gableVertexBuffer_, nullptr);
        gableVertexBuffer_ = VK_NULL_HANDLE;
    }
    if (gableVertexMemory_ != VK_NULL_HANDLE) {
        vkFreeMemory(device_, gableVertexMemory_, nullptr);
        gableVertexMemory_ = VK_NULL_HANDLE;
    }
    vkDestroyBuffer(device_, hudVertexBuffer_, nullptr);
    vkFreeMemory(device_, hudVertexMemory_, nullptr);
    vkDestroyPipeline(device_, graphicsPipeline_, nullptr);
    vkDestroyPipeline(device_, hudPipeline_, nullptr);
    vkDestroyPipelineLayout(device_, pipelineLayout_, nullptr);
    vkDestroyDescriptorPool(device_, textureDescriptorPool_, nullptr);
    vkDestroySampler(device_, textureSampler_, nullptr);
    if (fallbackTexture_.view != VK_NULL_HANDLE) {
        vkDestroyImageView(device_, fallbackTexture_.view, nullptr);
    }
    if (fallbackTexture_.image != VK_NULL_HANDLE) {
        vkDestroyImage(device_, fallbackTexture_.image, nullptr);
    }
    if (fallbackTexture_.memory != VK_NULL_HANDLE) {
        vkFreeMemory(device_, fallbackTexture_.memory, nullptr);
    }
    if (worldDetailView_ != VK_NULL_HANDLE) { vkDestroyImageView(device_, worldDetailView_, nullptr); worldDetailView_ = VK_NULL_HANDLE; } if (worldDetailImage_ != VK_NULL_HANDLE) { vkDestroyImage(device_, worldDetailImage_, nullptr); worldDetailImage_ = VK_NULL_HANDLE; } if (worldDetailMemory_ != VK_NULL_HANDLE) { vkFreeMemory(device_, worldDetailMemory_, nullptr); worldDetailMemory_ = VK_NULL_HANDLE; } worldDetailTextureSet_ = VK_NULL_HANDLE; vkDestroyDescriptorSetLayout(device_, textureSetLayout_, nullptr);
    for (auto fb : framebuffers_) vkDestroyFramebuffer(device_, fb, nullptr);
    vkDestroyRenderPass(device_, renderPass_, nullptr);
    for (size_t i = 0; i < depthImageViews_.size(); ++i) {
        if (depthImageViews_[i] != VK_NULL_HANDLE) vkDestroyImageView(device_, depthImageViews_[i], nullptr);
        if (depthImages_[i] != VK_NULL_HANDLE) vkDestroyImage(device_, depthImages_[i], nullptr);
        if (depthMemories_[i] != VK_NULL_HANDLE) vkFreeMemory(device_, depthMemories_[i], nullptr);
    }
    for (auto iv : swapchainImageViews_) vkDestroyImageView(device_, iv, nullptr);
    vkDestroySwapchainKHR(device_, swapchain_, nullptr);
    vkDestroyDevice(device_, nullptr);
    vkDestroySurfaceKHR(instance_, surface_, nullptr);
    vkDestroyInstance(instance_, nullptr);
    assetManager_ = nullptr;
    glbAssetAvailable_.clear();
    failedGlbAssets_.clear();
    gltfModels_.clear();
    frameInstances_.clear();
    mainCharacterAsset_.clear();
    imagesInFlight_.clear();
    depthImages_.clear();
    depthMemories_.clear();
    depthImageViews_.clear();
    currentFrame_ = 0;
    initialized_ = false;
}

}  // namespace driveverse
#endif
