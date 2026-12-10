#include "vulkan_renderer.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstddef>
#include <cstring>
#include <exception>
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

#include <android/log.h>
#define DV_LOGE(...) __android_log_print(ANDROID_LOG_ERROR, "DriveVerseVK", __VA_ARGS__)
#define DV_LOGI(...) __android_log_print(ANDROID_LOG_INFO, "DriveVerseVK", __VA_ARGS__)

namespace driveverse {

namespace {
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
    return normalize({
        static_cast<float>(c00 * value.x + c01 * value.y + c02 * value.z),
        static_cast<float>(c10 * value.x + c11 * value.y + c12 * value.z),
        static_cast<float>(c20 * value.x + c21 * value.y + c22 * value.z)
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

bool appendGltfMesh(const tinygltf::Model& model, int meshIndex, const GltfMatrix& transform,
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
        const size_t vertexCount = positions.size() / 3;
        primitive.vertices.resize(vertexCount);
        for (size_t i = 0; i < vertexCount; ++i) {
            const Vec3 position{positions[i * 3], positions[i * 3 + 1], positions[i * 3 + 2]};
            const Vec3 transformed = transformGltfPosition(transform, position);
            primitive.vertices[i].pos[0] = transformed.x;
            primitive.vertices[i].pos[1] = transformed.y;
            primitive.vertices[i].pos[2] = transformed.z;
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
    if (node.mesh >= 0 && !appendGltfMesh(model, node.mesh, transform, primitives, error)) return false;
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
            if (!appendGltfMesh(model, static_cast<int>(i), identityGltfMatrix(), primitives, error)) {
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

bool isVehicleVisible(const Mat4& viewProjection, const Vec3& position) {
    const float clipX = viewProjection.m[0] * position.x + viewProjection.m[4] * position.y +
                        viewProjection.m[8] * position.z + viewProjection.m[12];
    const float clipY = viewProjection.m[1] * position.x + viewProjection.m[5] * position.y +
                        viewProjection.m[9] * position.z + viewProjection.m[13];
    const float clipW = viewProjection.m[3] * position.x + viewProjection.m[7] * position.y +
                        viewProjection.m[11] * position.z + viewProjection.m[15];
    if (clipW <= 0.0f) return false;
    const float margin = clipW * 1.4f;
    return std::abs(clipX) <= margin && std::abs(clipY) <= margin;
}

uint8_t hudGlyphRow(char ch, int row) {
    static constexpr uint8_t kGlyphs[26][5] = {
        {2,5,7,5,5}, {6,5,6,5,6}, {3,4,4,4,3}, {6,5,5,5,6}, {7,4,6,4,7},
        {7,4,6,4,4}, {3,4,5,5,3}, {5,5,7,5,5}, {7,2,2,2,7}, {1,1,1,5,2},
        {5,5,6,5,5}, {4,4,4,4,7}, {5,7,7,5,5}, {5,7,7,7,5}, {2,5,5,5,2},
        {6,5,6,4,4}, {2,5,5,7,3}, {6,5,6,5,5}, {3,4,2,1,6}, {7,2,2,2,2},
        {5,5,5,5,7}, {5,5,5,5,2}, {5,5,7,7,5}, {5,5,2,5,5}, {5,5,2,2,2},
        {7,1,2,4,7}
    };
    static constexpr uint8_t kDigits[10][5] = {
        {7,5,5,5,7}, {2,6,2,2,7}, {6,1,7,4,7}, {6,1,3,1,6},
        {5,5,7,1,1}, {7,4,6,1,6}, {3,4,7,5,7}, {7,1,2,2,2},
        {7,5,7,5,7}, {7,5,7,1,6}
    };
    if (ch >= 'A' && ch <= 'Z') return kGlyphs[ch - 'A'][row];
    if (ch >= '0' && ch <= '9') return kDigits[ch - '0'][row];
    if (ch == '-') return row == 2 ? 7 : 0;
    if (ch == ':') return row == 1 || row == 3 ? 2 : 0;
    if (ch == '.') return row == 4 ? 2 : 0;
    if (ch == ',') return row == 3 ? 2 : (row == 4 ? 4 : 0);
    if (ch == '/') {
        static constexpr uint8_t slashRows[5] = {1, 1, 2, 4, 4};
        return slashRows[row];
    }
    return 0;
}

void appendHudTriangle(std::vector<Vertex3D>& vertices, float x0, float y0,
                       float x1, float y1, float x2, float y2) {
    vertices.push_back({{x0, y0, 0.0f}, {0.0f, 0.0f, 1.0f}});
    vertices.push_back({{x1, y1, 0.0f}, {0.0f, 0.0f, 1.0f}});
    vertices.push_back({{x2, y2, 0.0f}, {0.0f, 0.0f, 1.0f}});
}

void appendHudQuad(std::vector<Vertex3D>& vertices, float x0, float y0, float x1, float y1) {
    const Vertex3D topLeft{{x0, y0, 0.0f}, {0.0f, 0.0f, 1.0f}};
    const Vertex3D topRight{{x1, y0, 0.0f}, {0.0f, 0.0f, 1.0f}};
    const Vertex3D bottomRight{{x1, y1, 0.0f}, {0.0f, 0.0f, 1.0f}};
    const Vertex3D bottomLeft{{x0, y1, 0.0f}, {0.0f, 0.0f, 1.0f}};
    vertices.insert(vertices.end(), {topLeft, topRight, bottomRight,
                                     topLeft, bottomRight, bottomLeft});
}

void appendHudRectPixels(std::vector<Vertex3D>& vertices, VkExtent2D extent,
                        float centerX, float centerY, float width, float height) {
    const float halfWidth = width / static_cast<float>(extent.width);
    const float halfHeight = height / static_cast<float>(extent.height);
    appendHudQuad(vertices, (centerX - halfWidth) * 2.0f - 1.0f,
                  (centerY - halfHeight) * 2.0f - 1.0f,
                  (centerX + halfWidth) * 2.0f - 1.0f,
                  (centerY + halfHeight) * 2.0f - 1.0f);
}

void appendHudCircle(std::vector<Vertex3D>& vertices, VkExtent2D extent,
                     float centerX, float centerY, float radiusPixels, float thicknessPixels) {
    constexpr int kSegments = 48;
    const float radiusX = radiusPixels / static_cast<float>(extent.width);
    const float radiusY = radiusPixels / static_cast<float>(extent.height);
    const float innerX = (radiusPixels - thicknessPixels) / static_cast<float>(extent.width);
    const float innerY = (radiusPixels - thicknessPixels) / static_cast<float>(extent.height);
    for (int i = 0; i < kSegments; ++i) {
        const float a0 = static_cast<float>(i) * 6.28318530718f / kSegments;
        const float a1 = static_cast<float>(i + 1) * 6.28318530718f / kSegments;
        const float c0 = std::cos(a0);
        const float s0 = std::sin(a0);
        const float c1 = std::cos(a1);
        const float s1 = std::sin(a1);
        const float ox0 = (centerX + c0 * radiusX) * 2.0f - 1.0f;
        const float oy0 = (centerY + s0 * radiusY) * 2.0f - 1.0f;
        const float ox1 = (centerX + c1 * radiusX) * 2.0f - 1.0f;
        const float oy1 = (centerY + s1 * radiusY) * 2.0f - 1.0f;
        const float ix0 = (centerX + c0 * innerX) * 2.0f - 1.0f;
        const float iy0 = (centerY + s0 * innerY) * 2.0f - 1.0f;
        const float ix1 = (centerX + c1 * innerX) * 2.0f - 1.0f;
        const float iy1 = (centerY + s1 * innerY) * 2.0f - 1.0f;
        appendHudTriangle(vertices, ox0, oy0, ox1, oy1, ix1, iy1);
        appendHudTriangle(vertices, ox0, oy0, ix1, iy1, ix0, iy0);
    }
}

void appendHudFilledCircle(std::vector<Vertex3D>& vertices, VkExtent2D extent,
                           float centerX, float centerY, float radiusPixels) {
    constexpr int kSegments = 32;
    const float radiusX = radiusPixels / static_cast<float>(extent.width);
    const float radiusY = radiusPixels / static_cast<float>(extent.height);
    for (int i = 0; i < kSegments; ++i) {
        const float a0 = static_cast<float>(i) * 6.28318530718f / kSegments;
        const float a1 = static_cast<float>(i + 1) * 6.28318530718f / kSegments;
        appendHudTriangle(vertices, centerX * 2.0f - 1.0f, centerY * 2.0f - 1.0f,
                          (centerX + std::cos(a0) * radiusX) * 2.0f - 1.0f,
                          (centerY + std::sin(a0) * radiusY) * 2.0f - 1.0f,
                          (centerX + std::cos(a1) * radiusX) * 2.0f - 1.0f,
                          (centerY + std::sin(a1) * radiusY) * 2.0f - 1.0f);
    }
}

void appendHudRoundedRect(std::vector<Vertex3D>& vertices, VkExtent2D extent,
                          float centerX, float centerY, float width, float height, float radius) {
    const float middleHeight = std::max(0.0f, height - 2.0f * radius);
    const float middleWidth = std::max(0.0f, width - 2.0f * radius);
    appendHudRectPixels(vertices, extent, centerX, centerY, width - 2.0f * radius, height);
    appendHudRectPixels(vertices, extent, centerX, centerY, width, middleHeight);
    for (float x : {-1.0f, 1.0f}) {
        for (float y : {-1.0f, 1.0f}) {
            const float cornerX = centerX + x * (width * 0.5f - radius) / extent.width;
            const float cornerY = centerY + y * (height * 0.5f - radius) / extent.height;
            appendHudFilledCircle(vertices, extent, cornerX, cornerY, radius);
        }
    }
}

void appendHudText(std::vector<Vertex3D>& vertices, VkExtent2D extent,
                   const char* text, float centerX, float centerY, float cellPixels) {
    std::vector<const char*> lines{ text };
    for (const char* ch = text; *ch; ++ch) {
        if (*ch == '\n') {
            lines.clear();
            const char* lineStart = text;
            for (const char* p = text; ; ++p) {
                if (*p == '\n' || *p == '\0') {
                    lines.push_back(lineStart);
                    if (*p == '\0') break;
                    lineStart = p + 1;
                }
            }
            break;
        }
    }

    int totalHeight = static_cast<int>(lines.size()) * 6 - 1;
    float rowOffset = -0.5f * static_cast<float>(totalHeight - 1) * cellPixels;
    for (const char* line : lines) {
        const char* lineEnd = line;
        while (*lineEnd && *lineEnd != '\n') ++lineEnd;
        const int length = static_cast<int>(lineEnd - line);
        const float lineWidth = static_cast<float>(std::max(0, length * 4 - 1)) * cellPixels;
        float xOffset = -0.5f * lineWidth;
        for (const char* ch = line; ch != lineEnd; ++ch) {
            for (int row = 0; row < 5; ++row) {
                const uint8_t bits = hudGlyphRow(*ch, row);
                for (int column = 0; column < 3; ++column) {
                    if ((bits & (1u << (2 - column))) == 0) continue;
                    const float x = centerX + (xOffset + static_cast<float>(column) * cellPixels +
                                               cellPixels * 0.5f) / extent.width;
                    const float y = centerY + (rowOffset + static_cast<float>(row) * cellPixels +
                                               cellPixels * 0.5f) / extent.height;
                    appendHudRectPixels(vertices, extent, x, y, cellPixels * 0.38f, cellPixels * 0.38f);
                }
            }
            xOffset += cellPixels * 4.0f;
        }
        rowOffset += cellPixels * 6.0f;
    }
}

void appendHudOutline(std::vector<Vertex3D>& vertices, VkExtent2D extent,
                      float centerX, float centerY, float width, float height, float thickness) {
    appendHudRectPixels(vertices, extent, centerX, centerY - height * 0.5f + thickness * 0.5f,
                        width, thickness);
    appendHudRectPixels(vertices, extent, centerX, centerY + height * 0.5f - thickness * 0.5f,
                        width, thickness);
    appendHudRectPixels(vertices, extent, centerX - width * 0.5f + thickness * 0.5f, centerY,
                        thickness, height);
    appendHudRectPixels(vertices, extent, centerX + width * 0.5f - thickness * 0.5f, centerY,
                        thickness, height);
}

int hudTextLineLength(const char* text) {
    int longest = 0;
    int current = 0;
    for (const char* ch = text; ; ++ch) {
        if (*ch == '\n' || *ch == '\0') {
            longest = std::max(longest, current);
            current = 0;
            if (*ch == '\0') return longest;
        } else {
            ++current;
        }
    }
}

void buildHudGeometry(const DriveVerseGame& game, VkExtent2D extent,
                      std::vector<Vertex3D>& top, std::vector<Vertex3D>& controls,
                      std::vector<Vertex3D>& gas, std::vector<Vertex3D>& brake,
                      std::vector<Vertex3D>& accents, std::vector<Vertex3D>& labels,
                      const MobilePhoneUiState& phoneUi,
                      std::vector<Vertex3D>& phoneBackground,
                      std::vector<Vertex3D>& phoneButtons,
                      std::vector<Vertex3D>& phoneAccents,
                      std::vector<Vertex3D>& phoneLabels) {
    const float shortSide = static_cast<float>(std::min(extent.width, extent.height));
    const float line = std::max(2.0f, shortSide * 0.0035f);
    const float topWidth = static_cast<float>(extent.width) * 0.80f;
    const float topHeight = static_cast<float>(extent.height) * 0.125f;
    appendHudRoundedRect(top, extent, 0.50f, 0.075f, topWidth, topHeight, shortSide * 0.018f);

    const float joystickX = 0.15f;
    const float joystickY = 0.78f;
    const float joystickRadius = shortSide * 0.125f;
    appendHudFilledCircle(controls, extent, joystickX, joystickY, joystickRadius);
    appendHudCircle(accents, extent, joystickX, joystickY, joystickRadius, line);
    appendHudCircle(accents, extent, joystickX, joystickY, shortSide * 0.045f, line);
    appendHudFilledCircle(accents, extent, joystickX, joystickY, shortSide * 0.026f);
    appendHudText(labels, extent, "STEER", joystickX,
                  joystickY + joystickRadius * 1.30f / extent.height,
                  std::max(4.0f, shortSide * 0.009f));

    const float buttonX = 0.925f;
    const float buttonWidth = static_cast<float>(extent.width) * 0.135f;
    const float buttonHeight = static_cast<float>(extent.height) * 0.078f;
    const float actionYs[] = {0.1975f, 0.2825f, 0.3675f, 0.4525f,
                              0.5375f, 0.6225f, 0.7075f};
    const char* actionLabels[] = {
        "ENTER/EXIT", "HAND-IK\nDOOR", "CAM", "LIGHTS", "LIFT", "PHONE\nSTOCKS", "HORN"
    };
    for (size_t i = 0; i < 7; ++i) {
        appendHudRoundedRect(controls, extent, buttonX, actionYs[i], buttonWidth,
                             buttonHeight, shortSide * 0.014f);
        appendHudOutline(accents, extent, buttonX, actionYs[i], buttonWidth,
                         buttonHeight, line);
        const float cellPixels = std::min(shortSide * 0.010f,
            buttonWidth * 0.88f / static_cast<float>(
                std::max(1, hudTextLineLength(actionLabels[i]) * 4 - 1)));
        appendHudText(labels, extent, actionLabels[i], buttonX, actionYs[i], cellPixels);
    }

    const float pedalY = 0.855f;
    const float pedalWidth = static_cast<float>(extent.width) * 0.105f;
    const float pedalHeight = static_cast<float>(extent.height) * 0.12f;
    const float gasX = 0.70f;
    const float brakeX = 0.815f;
    appendHudRoundedRect(gas, extent, gasX, pedalY, pedalWidth, pedalHeight, shortSide * 0.018f);
    appendHudRoundedRect(brake, extent, brakeX, pedalY, pedalWidth, pedalHeight, shortSide * 0.018f);
    appendHudOutline(accents, extent, gasX, pedalY, pedalWidth, pedalHeight, line);
    appendHudOutline(accents, extent, brakeX, pedalY, pedalWidth, pedalHeight, line);
    appendHudText(labels, extent, "GAS", gasX, pedalY,
                  std::min(shortSide * 0.012f, pedalWidth * 0.75f / 11.0f));
    appendHudText(labels, extent, "BRAKE/REV", brakeX, pedalY,
                  std::min(shortSide * 0.012f, pedalWidth * 0.75f / 35.0f));

    int speed = 0;
    std::string gearLabel = "G1";
    std::string vehicleName = "ON FOOT";
    const int activeVehicle = game.player().activeVehicleIndex;
    if (activeVehicle >= 0 && static_cast<size_t>(activeVehicle) < game.vehicles().size()) {
        const VehicleInstance& vehicle = game.vehicles()[static_cast<size_t>(activeVehicle)];
        speed = static_cast<int>(std::lround(std::abs(vehicle.speedKmh)));
        gearLabel = vehicle.isReversing ? "R" : "G" + std::to_string(vehicle.currentGear);
        const size_t specIndex = static_cast<size_t>(vehicle.specIndex);
        if (specIndex < game.vehicleCatalog().size()) {
            vehicleName = game.vehicleCatalog()[specIndex].displayName;
        }
    }
    if (vehicleName.size() > 19) vehicleName.resize(19);
    std::transform(vehicleName.begin(), vehicleName.end(), vehicleName.begin(),
                   [](unsigned char ch) { return static_cast<char>(std::toupper(ch)); });
    const std::string topText = "SPEED " + std::to_string(speed) + " KM/H  GEAR " +
        gearLabel + "\nCASH INR " +
        std::to_string(static_cast<long long>(std::max(0.0, game.economy().cashInr))) +
        "  " + vehicleName;
    const float textCell = std::min(shortSide * 0.009f,
        topWidth * 0.92f / static_cast<float>(std::max(1, hudTextLineLength(
            topText.c_str()) * 4 - 1)));
    appendHudText(labels, extent, topText.c_str(), 0.50f, 0.075f, textCell);

    if (!phoneUi.open) return;

    const float phoneWidth = static_cast<float>(extent.width) * 0.76f;
    const float phoneHeight = static_cast<float>(extent.height) * 0.80f;
    const float phoneRadius = shortSide * 0.035f;
    appendHudQuad(phoneBackground, -1.0f, -1.0f, 1.0f, 1.0f);
    appendHudRoundedRect(phoneBackground, extent, 0.50f, 0.50f, phoneWidth,
                         phoneHeight, phoneRadius);
    appendHudOutline(phoneAccents, extent, 0.50f, 0.50f, phoneWidth,
                     phoneHeight, line * 1.4f);
    appendHudRoundedRect(phoneButtons, extent, 0.50f, 0.50f,
                         phoneWidth - shortSide * 0.045f,
                         phoneHeight - shortSide * 0.045f, phoneRadius * 0.70f);

    appendHudText(phoneLabels, extent, "DRIVEVERSE PHONE", 0.43f, 0.145f,
                  std::max(5.0f, shortSide * 0.012f));
    appendHudText(phoneLabels, extent, "X", 0.835f, 0.145f,
                  std::max(5.0f, shortSide * 0.015f));

    const float tabXs[] = {0.27f, 0.42f, 0.57f, 0.72f};
    const char* tabNames[] = {"STOCK", "BANK", "RTO", "GARAGE"};
    const uint32_t page = std::min(phoneUi.page, 3u);
    for (size_t i = 0; i < 4; ++i) {
        appendHudRoundedRect(phoneButtons, extent, tabXs[i], 0.265f,
                             phoneWidth * 0.135f, shortSide * 0.085f,
                             shortSide * 0.014f);
        if (i == page) {
            appendHudRoundedRect(phoneAccents, extent, tabXs[i], 0.265f,
                                 phoneWidth * 0.135f, shortSide * 0.085f,
                                 shortSide * 0.014f);
        }
        appendHudOutline(phoneAccents, extent, tabXs[i], 0.265f,
                         phoneWidth * 0.135f, shortSide * 0.085f, line);
        appendHudText(phoneLabels, extent, tabNames[i], tabXs[i], 0.265f,
                      std::max(4.0f, shortSide * 0.009f));
    }

    auto addPhoneButton = [&](float x, float y, const char* text, float width) {
        appendHudRoundedRect(phoneButtons, extent, x, y, phoneWidth * width,
                             shortSide * 0.095f, shortSide * 0.016f);
        appendHudOutline(phoneAccents, extent, x, y, phoneWidth * width,
                         shortSide * 0.095f, line);
        const float cell = std::min(shortSide * 0.0105f,
            phoneWidth * (width - 0.03f) / static_cast<float>(
                std::max(1, hudTextLineLength(text) * 4 - 1)));
        appendHudText(phoneLabels, extent, text, x, y, cell);
    };

    if (page == 0) {
        if (game.stockMarket().empty()) return;
        const size_t tickerIndex = phoneUi.selectedTicker % game.stockMarket().size();
        const StockTicker& ticker = game.stockMarket()[tickerIndex];
        const std::string tickerText = "TICKER " + ticker.symbol + "  " +
            std::to_string(tickerIndex + 1) + "/36";
        const std::string priceText = "PRICE INR " + std::to_string(ticker.currentPrice);
        const std::string sharesText = "SHARES OWNED " + std::to_string(ticker.sharesOwned);
        appendHudText(phoneLabels, extent, "10 YEAR STOCK MARKET", 0.50f, 0.355f,
                      shortSide * 0.009f);
        appendHudText(phoneLabels, extent, tickerText.c_str(), 0.50f, 0.405f, shortSide * 0.010f);
        appendHudText(phoneLabels, extent, priceText.c_str(), 0.50f, 0.475f, shortSide * 0.010f);
        appendHudText(phoneLabels, extent, sharesText.c_str(), 0.50f, 0.545f, shortSide * 0.010f);
        addPhoneButton(0.34f, 0.655f, "PREV TICKER", 0.28f);
        addPhoneButton(0.66f, 0.655f, "NEXT TICKER", 0.28f);
        addPhoneButton(0.34f, 0.765f, "BUY 10", 0.28f);
        addPhoneButton(0.66f, 0.765f, "SELL 10", 0.28f);
    } else if (page == 1) {
        const std::string cashText = "CASH INR " +
            std::to_string(static_cast<long long>(std::max(0.0, game.economy().cashInr)));
        const std::string loanText = "LOAN INR " +
            std::to_string(static_cast<long long>(game.economy().loanBalanceInr));
        appendHudText(phoneLabels, extent, "BANK AND LOANS", 0.50f, 0.37f,
                      shortSide * 0.010f);
        appendHudText(phoneLabels, extent, cashText.c_str(), 0.50f, 0.435f, shortSide * 0.010f);
        appendHudText(phoneLabels, extent, loanText.c_str(), 0.50f, 0.515f, shortSide * 0.010f);
        appendHudText(phoneLabels, extent, "INTEREST 9.5 PERCENT", 0.50f, 0.585f,
                      shortSide * 0.009f);
        addPhoneButton(0.50f, 0.735f, "TAKE INR 5,00,000 LOAN", 0.55f);
    } else if (page == 2) {
        const int vehicleIndex = phoneUi.selectedVehicleIndex >= 0 &&
            static_cast<size_t>(phoneUi.selectedVehicleIndex) < game.vehicles().size()
            ? phoneUi.selectedVehicleIndex : std::max(0, game.player().activeVehicleIndex);
        std::string plate = "NO VEHICLE";
        std::string status = "REGISTERED";
        if (vehicleIndex >= 0 && static_cast<size_t>(vehicleIndex) < game.vehicles().size()) {
            const VehicleInstance& vehicle = game.vehicles()[static_cast<size_t>(vehicleIndex)];
            plate = vehicle.plateNumber;
            status = vehicle.rtoRegistered ? "STATUS REGISTERED" : "STATUS UNREGISTERED";
        }
        appendHudText(phoneLabels, extent, "RTO REGISTRATION", 0.50f, 0.37f,
                      shortSide * 0.010f);
        const std::string plateText = "PLATE " + plate;
        appendHudText(phoneLabels, extent, plateText.c_str(), 0.50f, 0.45f,
                      shortSide * 0.010f);
        appendHudText(phoneLabels, extent, status.c_str(), 0.50f, 0.53f,
                      shortSide * 0.010f);
        appendHudText(phoneLabels, extent, "RTO FEE INR 18500", 0.50f, 0.60f,
                      shortSide * 0.009f);
        addPhoneButton(0.50f, 0.735f, "REGISTER VEHICLE", 0.48f);
    } else {
        if (game.vehicleCatalog().empty()) return;
        const size_t vehicleIndex = static_cast<size_t>(std::max(0, phoneUi.selectedVehicleIndex)) %
                                    game.vehicleCatalog().size();
        const VehicleSpec& spec = game.vehicleCatalog()[vehicleIndex];
        appendHudText(phoneLabels, extent, "GARAGE CARS", 0.50f, 0.37f,
                      shortSide * 0.010f);
        const std::string carText = "CAR " + std::to_string(vehicleIndex + 1) + "/33";
        std::string name = spec.displayName;
        std::transform(name.begin(), name.end(), name.begin(),
                       [](unsigned char ch) { return static_cast<char>(std::toupper(ch)); });
        if (name.size() > 25) name.resize(25);
        appendHudText(phoneLabels, extent, carText.c_str(), 0.50f, 0.43f,
                      shortSide * 0.010f);
        appendHudText(phoneLabels, extent, name.c_str(), 0.50f, 0.52f,
                      std::min(shortSide * 0.010f,
                          phoneWidth * 0.86f / static_cast<float>(std::max<size_t>(1, name.size() * 4))));
        addPhoneButton(0.34f, 0.655f, "PREV CAR", 0.28f);
        addPhoneButton(0.66f, 0.655f, "NEXT CAR", 0.28f);
        addPhoneButton(0.50f, 0.765f, "SELECT / DRIVE", 0.44f);
    }
    if (!phoneUi.status.empty()) {
        std::string status = phoneUi.status;
        std::transform(status.begin(), status.end(), status.begin(),
                       [](unsigned char ch) { return static_cast<char>(std::toupper(ch)); });
        if (status.size() > 36) status.resize(36);
        appendHudText(phoneLabels, extent, status.c_str(), 0.50f, 0.855f,
                      std::min(shortSide * 0.0085f,
                          phoneWidth * 0.92f / static_cast<float>(std::max<size_t>(1, status.size() * 4))));
    }
}
}  // namespace

uint32_t VulkanRenderer::findMemoryType(uint32_t typeFilter, VkMemoryPropertyFlags props) const {
    VkPhysicalDeviceMemoryProperties memProps{};
    vkGetPhysicalDeviceMemoryProperties(physicalDevice_, &memProps);
    for (uint32_t i = 0; i < memProps.memoryTypeCount; ++i) {
        if ((typeFilter & (1u << i)) && (memProps.memoryTypes[i].propertyFlags & props) == props) {
            return i;
        }
    }
    return std::numeric_limits<uint32_t>::max();
}

VkShaderModule VulkanRenderer::loadShaderAsset(AAssetManager* mgr, const char* path) const {
    AAsset* asset = AAssetManager_open(mgr, path, AASSET_MODE_BUFFER);
    if (!asset) {
        DV_LOGE("Failed to open shader asset: %s", path);
        return VK_NULL_HANDLE;
    }
    const off_t assetLength = AAsset_getLength(asset);
    if (assetLength <= 0 || assetLength % 4 != 0) {
        AAsset_close(asset);
        DV_LOGE("Invalid shader asset length: %s", path);
        return VK_NULL_HANDLE;
    }
    const size_t len = static_cast<size_t>(assetLength);
    std::vector<uint32_t> code;
    try {
        code.resize(len / sizeof(uint32_t));
    } catch (...) {
        AAsset_close(asset);
        throw;
    }
    size_t bytesRead = 0;
    while (bytesRead < len) {
        const int read = AAsset_read(asset, reinterpret_cast<uint8_t*>(code.data()) + bytesRead,
                                     len - bytesRead);
        if (read <= 0) {
            AAsset_close(asset);
            DV_LOGE("Failed to read shader asset: %s", path);
            return VK_NULL_HANDLE;
        }
        bytesRead += static_cast<size_t>(read);
    }
    AAsset_close(asset);

    VkShaderModuleCreateInfo ci{VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO};
    ci.codeSize = len;
    ci.pCode = code.data();
    VkShaderModule mod = VK_NULL_HANDLE;
    if (vkCreateShaderModule(device_, &ci, nullptr, &mod) != VK_SUCCESS) {
        return VK_NULL_HANDLE;
    }
    return mod;
}

bool VulkanRenderer::initialize(ANativeWindow* window, AAssetManager* assetManager) {
    try {
    if (window == nullptr || assetManager == nullptr) return false;
    if (initialized_ && window_ == window) return true;
    if (instance_ != VK_NULL_HANDLE || device_ != VK_NULL_HANDLE) shutdown();
    const auto fail = [this]() {
        shutdown();
        return false;
    };
    assetManager_ = assetManager;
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
    if (vkCreateInstance(&instCI, nullptr, &instance_) != VK_SUCCESS) return fail();

    VkAndroidSurfaceCreateInfoKHR surfCI{VK_STRUCTURE_TYPE_ANDROID_SURFACE_CREATE_INFO_KHR};
    surfCI.window = window;
    if (vkCreateAndroidSurfaceKHR(instance_, &surfCI, nullptr, &surface_) != VK_SUCCESS) return fail();
    window_ = window;

    uint32_t gpuCount = 0;
    if (vkEnumeratePhysicalDevices(instance_, &gpuCount, nullptr) != VK_SUCCESS ||
        gpuCount == 0) return fail();
    std::vector<VkPhysicalDevice> gpus(gpuCount);
    if (vkEnumeratePhysicalDevices(instance_, &gpuCount, gpus.data()) != VK_SUCCESS) return fail();
    physicalDevice_ = gpus[0];

    uint32_t qCount = 0;
    vkGetPhysicalDeviceQueueFamilyProperties(physicalDevice_, &qCount, nullptr);
    if (qCount == 0) return fail();
    std::vector<VkQueueFamilyProperties> qProps(qCount);
    vkGetPhysicalDeviceQueueFamilyProperties(physicalDevice_, &qCount, qProps.data());
    bool foundPresentQueue = false;
    for (uint32_t i = 0; i < qCount; ++i) {
        VkBool32 present = VK_FALSE;
        if (vkGetPhysicalDeviceSurfaceSupportKHR(physicalDevice_, i, surface_, &present) != VK_SUCCESS) {
            continue;
        }
        if ((qProps[i].queueFlags & VK_QUEUE_GRAPHICS_BIT) && present) {
            graphicsQueueFamily_ = i;
            foundPresentQueue = true;
            break;
        }
    }
    if (!foundPresentQueue) return fail();

    float priority = 1.0f;
    VkDeviceQueueCreateInfo qCI{VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO};
    qCI.queueFamilyIndex = graphicsQueueFamily_;
    qCI.queueCount = 1;
    qCI.pQueuePriorities = &priority;

    const char* devExts[] = {VK_KHR_SWAPCHAIN_EXTENSION_NAME};
    VkDeviceCreateInfo devCI{VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO};
    devCI.queueCreateInfoCount = 1;
    devCI.pQueueCreateInfos = &qCI;
    devCI.enabledExtensionCount = 1;
    devCI.ppEnabledExtensionNames = devExts;
    if (vkCreateDevice(physicalDevice_, &devCI, nullptr, &device_) != VK_SUCCESS) return fail();
    vkGetDeviceQueue(device_, graphicsQueueFamily_, 0, &graphicsQueue_);

    VkSurfaceCapabilitiesKHR caps{};
    if (vkGetPhysicalDeviceSurfaceCapabilitiesKHR(physicalDevice_, surface_, &caps) != VK_SUCCESS ||
        (caps.supportedUsageFlags & VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT) == 0) return fail();

    uint32_t formatCount = 0;
    if (vkGetPhysicalDeviceSurfaceFormatsKHR(physicalDevice_, surface_, &formatCount, nullptr) != VK_SUCCESS ||
        formatCount == 0) return fail();
    std::vector<VkSurfaceFormatKHR> surfaceFormats(formatCount);
    if (vkGetPhysicalDeviceSurfaceFormatsKHR(physicalDevice_, surface_, &formatCount,
                                             surfaceFormats.data()) != VK_SUCCESS) return fail();
    VkSurfaceFormatKHR selectedFormat = surfaceFormats[0];
    for (const VkSurfaceFormatKHR& format : surfaceFormats) {
        if (format.format == VK_FORMAT_R8G8B8A8_UNORM ||
            format.format == VK_FORMAT_B8G8R8A8_UNORM) {
            selectedFormat = format;
            break;
        }
    }
    if (selectedFormat.format == VK_FORMAT_UNDEFINED) {
        selectedFormat.format = VK_FORMAT_R8G8B8A8_UNORM;
    }
    swapchainFormat_ = selectedFormat.format;

    const VkFormat depthCandidates[] = {
        VK_FORMAT_D32_SFLOAT, VK_FORMAT_D24_UNORM_S8_UINT, VK_FORMAT_D16_UNORM
    };
    bool foundDepthFormat = false;
    for (VkFormat candidate : depthCandidates) {
        VkFormatProperties properties{};
        vkGetPhysicalDeviceFormatProperties(physicalDevice_, candidate, &properties);
        if ((properties.optimalTilingFeatures &
             VK_FORMAT_FEATURE_DEPTH_STENCIL_ATTACHMENT_BIT) != 0) {
            depthFormat_ = candidate;
            foundDepthFormat = true;
            break;
        }
    }
    if (!foundDepthFormat) return fail();

    if (caps.currentExtent.width != 0xFFFFFFFFu) {
        swapchainExtent_ = caps.currentExtent;
    } else {
        const uint32_t width = static_cast<uint32_t>(std::max(1, ANativeWindow_getWidth(window)));
        const uint32_t height = static_cast<uint32_t>(std::max(1, ANativeWindow_getHeight(window)));
        swapchainExtent_.width = std::clamp(width, caps.minImageExtent.width, caps.maxImageExtent.width);
        swapchainExtent_.height = std::clamp(height, caps.minImageExtent.height, caps.maxImageExtent.height);
    }
    if (swapchainExtent_.width == 0 || swapchainExtent_.height == 0) return fail();

    VkSwapchainCreateInfoKHR scCI{VK_STRUCTURE_TYPE_SWAPCHAIN_CREATE_INFO_KHR};
    scCI.surface = surface_;
    scCI.minImageCount = std::max(caps.minImageCount, 2u);
    if (caps.maxImageCount > 0) scCI.minImageCount = std::min(scCI.minImageCount, caps.maxImageCount);
    scCI.imageFormat = swapchainFormat_;
    scCI.imageColorSpace = selectedFormat.colorSpace;
    scCI.imageExtent = swapchainExtent_;
    scCI.imageArrayLayers = 1;
    scCI.imageUsage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT;
    scCI.preTransform = (caps.supportedTransforms & VK_SURFACE_TRANSFORM_IDENTITY_BIT_KHR)
                            ? VK_SURFACE_TRANSFORM_IDENTITY_BIT_KHR
                            : caps.currentTransform;
    const VkCompositeAlphaFlagBitsKHR alphaModes[] = {
        VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR, VK_COMPOSITE_ALPHA_PRE_MULTIPLIED_BIT_KHR,
        VK_COMPOSITE_ALPHA_POST_MULTIPLIED_BIT_KHR, VK_COMPOSITE_ALPHA_INHERIT_BIT_KHR
    };
    bool foundCompositeAlpha = false;
    for (VkCompositeAlphaFlagBitsKHR alphaMode : alphaModes) {
        if ((caps.supportedCompositeAlpha & alphaMode) != 0) {
            scCI.compositeAlpha = alphaMode;
            foundCompositeAlpha = true;
            break;
        }
    }
    if (!foundCompositeAlpha) return fail();
    scCI.presentMode = VK_PRESENT_MODE_FIFO_KHR;
    scCI.clipped = VK_TRUE;
    if (vkCreateSwapchainKHR(device_, &scCI, nullptr, &swapchain_) != VK_SUCCESS) return fail();

    uint32_t imgCount = 0;
    if (vkGetSwapchainImagesKHR(device_, swapchain_, &imgCount, nullptr) != VK_SUCCESS ||
        imgCount == 0) return fail();
    swapchainImages_.resize(imgCount);
    if (vkGetSwapchainImagesKHR(device_, swapchain_, &imgCount, swapchainImages_.data()) != VK_SUCCESS) {
        return fail();
    }
    swapchainImageViews_.resize(imgCount);
    for (uint32_t i = 0; i < imgCount; ++i) {
        VkImageViewCreateInfo iv{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
        iv.image = swapchainImages_[i];
        iv.viewType = VK_IMAGE_VIEW_TYPE_2D;
        iv.format = swapchainFormat_;
        iv.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
        if (vkCreateImageView(device_, &iv, nullptr, &swapchainImageViews_[i]) != VK_SUCCESS) {
            return fail();
        }
    }

    if (!createDepthResources()) return fail();

    // Render pass with Color + D32_SFLOAT Depth attachment
    VkAttachmentDescription attachments[2]{};
    attachments[0].format = swapchainFormat_;
    attachments[0].samples = VK_SAMPLE_COUNT_1_BIT;
    attachments[0].loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
    attachments[0].storeOp = VK_ATTACHMENT_STORE_OP_STORE;
    attachments[0].finalLayout = VK_IMAGE_LAYOUT_PRESENT_SRC_KHR;

    attachments[1].format = depthFormat_;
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
    if (vkCreateRenderPass(device_, &rpCI, nullptr, &renderPass_) != VK_SUCCESS) return fail();

    framebuffers_.resize(imgCount);
    for (uint32_t i = 0; i < imgCount; ++i) {
        VkImageView views[2] = {swapchainImageViews_[i], depthImageView_};
        VkFramebufferCreateInfo fb{VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO};
        fb.renderPass = renderPass_;
        fb.attachmentCount = 2;
        fb.pAttachments = views;
        fb.width = swapchainExtent_.width;
        fb.height = swapchainExtent_.height;
        fb.layers = 1;
        if (vkCreateFramebuffer(device_, &fb, nullptr, &framebuffers_[i]) != VK_SUCCESS) {
            return fail();
        }
    }

    if (!createCubeVertexBuffer() || !createGraphicsPipeline(assetManager)) return fail();

    VkCommandPoolCreateInfo cpCI{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO};
    cpCI.queueFamilyIndex = graphicsQueueFamily_;
    cpCI.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
    if (vkCreateCommandPool(device_, &cpCI, nullptr, &commandPool_) != VK_SUCCESS) return fail();
    if (!createTextureResources()) return fail();

    commandBuffers_.resize(imgCount);
    VkCommandBufferAllocateInfo cbAI{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
    cbAI.commandPool = commandPool_;
    cbAI.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
    cbAI.commandBufferCount = imgCount;
    if (vkAllocateCommandBuffers(device_, &cbAI, commandBuffers_.data()) != VK_SUCCESS) return fail();

    VkSemaphoreCreateInfo semCI{VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO};
    if (vkCreateSemaphore(device_, &semCI, nullptr, &imageAvailableSem_) != VK_SUCCESS ||
        vkCreateSemaphore(device_, &semCI, nullptr, &renderFinishedSem_) != VK_SUCCESS) return fail();
    VkFenceCreateInfo fenceCI{VK_STRUCTURE_TYPE_FENCE_CREATE_INFO};
    fenceCI.flags = VK_FENCE_CREATE_SIGNALED_BIT;
    if (vkCreateFence(device_, &fenceCI, nullptr, &inFlightFence_) != VK_SUCCESS) return fail();

    initialized_ = true;
    return true;
    } catch (const std::exception& error) {
        DV_LOGE("Vulkan initialization exception: %s", error.what());
        shutdown();
        return false;
    } catch (...) {
        DV_LOGE("Unknown Vulkan initialization exception");
        shutdown();
        return false;
    }
}

bool VulkanRenderer::createDepthResources() {
    VkImageCreateInfo imgCI{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
    imgCI.imageType = VK_IMAGE_TYPE_2D;
    imgCI.format = depthFormat_;
    imgCI.extent = {swapchainExtent_.width, swapchainExtent_.height, 1};
    imgCI.mipLevels = 1;
    imgCI.arrayLayers = 1;
    imgCI.samples = VK_SAMPLE_COUNT_1_BIT;
    imgCI.tiling = VK_IMAGE_TILING_OPTIMAL;
    imgCI.usage = VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT;
    if (vkCreateImage(device_, &imgCI, nullptr, &depthImage_) != VK_SUCCESS) return false;

    VkMemoryRequirements req{};
    vkGetImageMemoryRequirements(device_, depthImage_, &req);
    VkMemoryAllocateInfo alloc{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
    alloc.allocationSize = req.size;
    alloc.memoryTypeIndex = findMemoryType(req.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
    if (alloc.memoryTypeIndex == std::numeric_limits<uint32_t>::max()) return false;
    if (vkAllocateMemory(device_, &alloc, nullptr, &depthMemory_) != VK_SUCCESS) return false;
    if (vkBindImageMemory(device_, depthImage_, depthMemory_, 0) != VK_SUCCESS) return false;

    VkImageViewCreateInfo iv{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
    iv.image = depthImage_;
    iv.viewType = VK_IMAGE_VIEW_TYPE_2D;
    iv.format = depthFormat_;
    iv.subresourceRange = {VK_IMAGE_ASPECT_DEPTH_BIT, 0, 1, 0, 1};
    return vkCreateImageView(device_, &iv, nullptr, &depthImageView_) == VK_SUCCESS;
}

bool VulkanRenderer::createCubeVertexBuffer() {
    cubeVertexCount_ = 36;
    VkDeviceSize size = sizeof(kUnitCubeVertices);

    VkBufferCreateInfo bufCI{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
    bufCI.size = size;
    bufCI.usage = VK_BUFFER_USAGE_VERTEX_BUFFER_BIT;
    if (vkCreateBuffer(device_, &bufCI, nullptr, &cubeVertexBuffer_) != VK_SUCCESS) return false;

    VkMemoryRequirements req{};
    vkGetBufferMemoryRequirements(device_, cubeVertexBuffer_, &req);
    VkMemoryAllocateInfo alloc{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
    alloc.allocationSize = req.size;
    alloc.memoryTypeIndex = findMemoryType(
        req.memoryTypeBits,
        VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
    if (alloc.memoryTypeIndex == std::numeric_limits<uint32_t>::max() ||
        vkAllocateMemory(device_, &alloc, nullptr, &cubeVertexMemory_) != VK_SUCCESS ||
        vkBindBufferMemory(device_, cubeVertexBuffer_, cubeVertexMemory_, 0) != VK_SUCCESS) {
        return false;
    }

    void* dst = nullptr;
    if (vkMapMemory(device_, cubeVertexMemory_, 0, size, 0, &dst) != VK_SUCCESS) return false;
    std::memcpy(dst, kUnitCubeVertices, static_cast<size_t>(size));
    vkUnmapMemory(device_, cubeVertexMemory_);
    return true;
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
    if (alloc.memoryTypeIndex == std::numeric_limits<uint32_t>::max()) return false;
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
    rast.cullMode = VK_CULL_MODE_BACK_BIT;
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
    if (allocation.memoryTypeIndex == std::numeric_limits<uint32_t>::max()) {
        vkDestroyBuffer(device_, buffer, nullptr);
        buffer = VK_NULL_HANDLE;
        return false;
    }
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
    imageCI.mipLevels = 1;
    imageCI.arrayLayers = 1;
    imageCI.samples = VK_SAMPLE_COUNT_1_BIT;
    imageCI.tiling = VK_IMAGE_TILING_OPTIMAL;
    imageCI.usage = VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_SAMPLED_BIT;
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
    if (allocation.memoryTypeIndex == std::numeric_limits<uint32_t>::max()) {
        vkDestroyBuffer(device_, stagingBuffer, nullptr);
        vkFreeMemory(device_, stagingMemory, nullptr);
        vkDestroyImage(device_, texture.image, nullptr);
        texture.image = VK_NULL_HANDLE;
        return false;
    }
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
        toTransfer.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
        toTransfer.dstAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
        vkCmdPipelineBarrier(commandBuffer, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,
                             VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0, nullptr, 0, nullptr,
                             1, &toTransfer);

        VkBufferImageCopy copy{};
        copy.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
        copy.imageExtent = {width, height, 1};
        vkCmdCopyBufferToImage(commandBuffer, stagingBuffer, texture.image,
                               VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &copy);

        VkImageMemoryBarrier toShader{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
        toShader.oldLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
        toShader.newLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
        toShader.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        toShader.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        toShader.image = texture.image;
        toShader.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
        toShader.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
        toShader.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
        vkCmdPipelineBarrier(commandBuffer, VK_PIPELINE_STAGE_TRANSFER_BIT,
                             VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, 0, 0, nullptr, 0, nullptr,
                             1, &toShader);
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
    viewCI.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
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
    samplerCI.mipmapMode = VK_SAMPLER_MIPMAP_MODE_NEAREST;
    samplerCI.addressModeU = VK_SAMPLER_ADDRESS_MODE_REPEAT;
    samplerCI.addressModeV = VK_SAMPLER_ADDRESS_MODE_REPEAT;
    samplerCI.addressModeW = VK_SAMPLER_ADDRESS_MODE_REPEAT;
    samplerCI.maxLod = 0.0f;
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
    fallbackTextureSet_ = fallbackTexture_.descriptorSet;
    return true;
}

void VulkanRenderer::destroyGltfModel(GltfModelResource& model) {
    if (device_ == VK_NULL_HANDLE) {
        model.primitives.clear();
        model.textures.clear();
        return;
    }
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
        if (texture.descriptorSet != VK_NULL_HANDLE &&
            textureDescriptorPool_ != VK_NULL_HANDLE) {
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
    constexpr uint64_t kMaxMobileGlbBytes = 40ull * 1024ull * 1024ull;
    AAsset* asset = nullptr;
    try {
    asset = AAssetManager_open(assetManager_, assetFile.c_str(), AASSET_MODE_BUFFER);
    if (!asset) {
        DV_LOGE("GLB asset disappeared while loading: %s", assetFile.c_str());
        return false;
    }
    const off_t assetLength = AAsset_getLength(asset);
    if (assetLength <= 0 || static_cast<uint64_t>(assetLength) > kMaxMobileGlbBytes ||
        static_cast<uint64_t>(assetLength) > std::numeric_limits<unsigned int>::max()) {
        DV_LOGE("GLB asset is empty or exceeds the 40 MiB mobile limit: %s", assetFile.c_str());
        AAsset_close(asset);
        asset = nullptr;
        return false;
    }
    std::vector<unsigned char> bytes(static_cast<size_t>(assetLength));
    size_t bytesRead = 0;
    while (bytesRead < bytes.size()) {
        const int read = AAsset_read(asset, bytes.data() + bytesRead, bytes.size() - bytesRead);
        if (read <= 0) {
            DV_LOGE("Failed to read GLB asset: %s", assetFile.c_str());
            AAsset_close(asset);
            asset = nullptr;
            return false;
        }
        bytesRead += static_cast<size_t>(read);
    }
    AAsset_close(asset);
    asset = nullptr;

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
    std::vector<unsigned char>().swap(bytes);
    if (!warning.empty()) DV_LOGE("GLB warning %s: %s", assetFile.c_str(), warning.c_str());

    std::vector<RawGltfPrimitive> rawPrimitives;
    if (!collectGltfPrimitives(gltf, rawPrimitives, error) || rawPrimitives.empty()) {
        DV_LOGE("No supported triangle meshes in %s: %s", assetFile.c_str(),
                error.empty() ? "model has no triangle primitives" : error.c_str());
        return false;
    }
    for (tinygltf::Buffer& buffer : gltf.buffers) {
        std::vector<unsigned char>().swap(buffer.data);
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
    std::unordered_map<int, size_t> textureByImage;
    textureByImage.reserve(gltf.images.size());
    model.textures.reserve(gltf.images.size());
    model.primitives.reserve(rawPrimitives.size());
    constexpr uint32_t kMaxTextureDimension = 1024;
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
        const float resizeScale = std::min(1.0f, static_cast<float>(kMaxTextureDimension) /
            static_cast<float>(std::max(image.width, image.height)));
        const uint32_t outputWidth = std::max(1u, static_cast<uint32_t>(image.width * resizeScale));
        const uint32_t outputHeight = std::max(1u, static_cast<uint32_t>(image.height * resizeScale));
        std::vector<uint8_t> rgba(static_cast<size_t>(outputWidth) * outputHeight * 4u);
        for (uint32_t y = 0; y < outputHeight; ++y) {
            const uint32_t sourceY = static_cast<uint32_t>(
                static_cast<uint64_t>(y) * static_cast<uint32_t>(image.height) / outputHeight);
            for (uint32_t x = 0; x < outputWidth; ++x) {
                const uint32_t sourceX = static_cast<uint32_t>(
                    static_cast<uint64_t>(x) * static_cast<uint32_t>(image.width) / outputWidth);
                const size_t source = (static_cast<size_t>(sourceY) * image.width + sourceX) *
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
        std::vector<unsigned char>().swap(gltf.images[static_cast<size_t>(imageIndex)].image);
        const size_t textureIndex = model.textures.size();
        model.textures.push_back(texture);
        textureByImage.emplace(imageIndex, textureIndex);
        return texture.descriptorSet;
    };

    for (RawGltfPrimitive& raw : rawPrimitives) {
        for (Vertex3D& vertex : raw.vertices) {
            const float x = vertex.pos[0];
            const float y = vertex.pos[1];
            const float z = vertex.pos[2];
            vertex.pos[0] = ((x - minimum.x) / extent.x - 0.5f) * targetDimensions.x * 0.5f;
            vertex.pos[1] = ((y - minimum.y) / extent.y - 0.5f) * targetDimensions.y * 0.5f;
            vertex.pos[2] = ((z - minimum.z) / extent.z - 0.5f) * targetDimensions.z * 0.5f;
            Vec3 normal{vertex.normal[0] * extent.x / targetDimensions.x,
                        vertex.normal[1] * extent.y / targetDimensions.y,
                        vertex.normal[2] * extent.z / targetDimensions.z};
            normal = normalize(normal);
            vertex.normal[0] = normal.x;
            vertex.normal[1] = normal.y;
            vertex.normal[2] = normal.z;
        }

        GltfPrimitiveResource primitive;
        if (!createHostBuffer(raw.vertices.data(), raw.vertices.size() * sizeof(Vertex3D),
                              VK_BUFFER_USAGE_VERTEX_BUFFER_BIT,
                              primitive.vertexBuffer, primitive.vertexMemory) ||
            !createHostBuffer(raw.indices.data(), raw.indices.size() * sizeof(uint32_t),
                              VK_BUFFER_USAGE_INDEX_BUFFER_BIT,
                              primitive.indexBuffer, primitive.indexMemory)) {
            DV_LOGE("Failed to create GLB mesh buffers for %s", assetFile.c_str());
            model.primitives.push_back(primitive);
            destroyGltfModel(model);
            return false;
        }
        primitive.indexCount = static_cast<uint32_t>(raw.indices.size());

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
            const int textureIndex = pbr.baseColorTexture.index;
            if (textureIndex >= 0 && static_cast<size_t>(textureIndex) < gltf.textures.size()) {
                imageIndex = gltf.textures[static_cast<size_t>(textureIndex)].source;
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
    return true;
    } catch (const std::exception& error) {
        if (asset != nullptr) AAsset_close(asset);
        destroyGltfModel(model);
        DV_LOGE("GLB load exception for %s: %s", assetFile.c_str(), error.what());
        return false;
    } catch (...) {
        if (asset != nullptr) AAsset_close(asset);
        destroyGltfModel(model);
        DV_LOGE("Unknown GLB load exception for %s", assetFile.c_str());
        return false;
    }
}

void VulkanRenderer::renderFrame(const DriveVerseGame& game, float elapsedTime,
                                 const MobilePhoneUiState& phoneUi) {
    if (!initialized_) return;

    try {
    if (vkWaitForFences(device_, 1, &inFlightFence_, VK_TRUE, UINT64_MAX) != VK_SUCCESS) {
        shutdown();
        return;
    }
    ++frameNumber_;
    if (frameNumber_ % 60u == 0u) {
        for (auto model = gltfModels_.begin(); model != gltfModels_.end();) {
            if (frameNumber_ - model->second.lastUsedFrame > 180u) {
                destroyGltfModel(model->second);
                model = gltfModels_.erase(model);
            } else {
                ++model;
            }
        }
    }
    uint32_t imgIdx = 0;
    const VkResult acquireResult = vkAcquireNextImageKHR(
        device_, swapchain_, UINT64_MAX, imageAvailableSem_, VK_NULL_HANDLE, &imgIdx);
    if (acquireResult == VK_ERROR_OUT_OF_DATE_KHR) return;
    if (acquireResult != VK_SUCCESS && acquireResult != VK_SUBOPTIMAL_KHR) {
        shutdown();
        return;
    }
    if (imgIdx >= commandBuffers_.size() || imgIdx >= framebuffers_.size()) {
        shutdown();
        return;
    }

    VkCommandBuffer cmd = commandBuffers_[imgIdx];
    if (vkResetCommandBuffer(cmd, 0) != VK_SUCCESS) {
        shutdown();
        return;
    }
    VkCommandBufferBeginInfo bi{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
    if (vkBeginCommandBuffer(cmd, &bi) != VK_SUCCESS) {
        shutdown();
        return;
    }

    float dayFactor = clampf(std::sin((game.timeOfDayHours() - 6.0f) * (3.14159f / 12.0f)), 0.05f, 1.0f);
    VkClearValue clears[2]{};
    clears[0].color = {{0.10f * dayFactor, 0.32f * dayFactor, 0.62f * dayFactor, 1.0f}};
    clears[1].depthStencil = {1.0f, 0};

    VkRenderPassBeginInfo rpBI{VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO};
    rpBI.renderPass = renderPass_;
    rpBI.framebuffer = framebuffers_[imgIdx];
    rpBI.renderArea = {{0, 0}, swapchainExtent_};
    rpBI.clearValueCount = 2;
    rpBI.pClearValues = clears;

    vkCmdBeginRenderPass(cmd, &rpBI, VK_SUBPASS_CONTENTS_INLINE);
    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, graphicsPipeline_);
    VkDeviceSize offset = 0;
    vkCmdBindVertexBuffers(cmd, 0, 1, &cubeVertexBuffer_, &offset);

    float aspect = static_cast<float>(swapchainExtent_.width) /
                   std::max(1.0f, static_cast<float>(swapchainExtent_.height));
    Mat4 view, proj;
    Vec3 camPos;
    game.computeCameraMatrices(aspect, view, proj, camPos);
    Mat4 vp = proj * view;

    for (const VehicleSpec& spec : game.vehicleCatalog()) {
        if (glbAssetAvailable_.find(spec.assetFile) != glbAssetAvailable_.end()) continue;
        AAsset* asset = AAssetManager_open(assetManager_, spec.assetFile.c_str(), AASSET_MODE_UNKNOWN);
        glbAssetAvailable_.emplace(spec.assetFile, asset != nullptr);
        if (asset) DV_LOGI("GLB asset found: %s", spec.assetFile.c_str());
        else DV_LOGE("GLB asset missing: %s", spec.assetFile.c_str());
        if (asset) AAsset_close(asset);
    }

    game.buildRenderInstances(frameInstances_);
    static const char* const mainCharacterCandidates[] = {
        "citizen_npc_pack/freya.glb", "freya.glb",
        "citizen_npc_pack/girl.glb", "girl.glb",
        "citizen_npc_pack/female.glb", "female.glb"
    };
    for (RenderBoxInstance& box : frameInstances_) {
        if (!box.mainCharacter) continue;
        for (const char* candidate : mainCharacterCandidates) {
            AAsset* asset = AAssetManager_open(assetManager_, candidate, AASSET_MODE_UNKNOWN);
            if (asset == nullptr) continue;
            AAsset_close(asset);
            box.assetFile = candidate;
            glbAssetAvailable_[box.assetFile] = true;
            break;
        }
    }
    for (const RenderBoxInstance& box : frameInstances_) {
        if (box.assetFile.empty() || glbAssetAvailable_.find(box.assetFile) != glbAssetAvailable_.end()) continue;
        AAsset* asset = AAssetManager_open(assetManager_, box.assetFile.c_str(), AASSET_MODE_UNKNOWN);
        glbAssetAvailable_.emplace(box.assetFile, asset != nullptr);
        if (asset) DV_LOGI("GLB asset found: %s", box.assetFile.c_str());
        else DV_LOGE("GLB asset missing: %s", box.assetFile.c_str());
        if (asset) AAsset_close(asset);
    }

    std::vector<std::pair<const VehicleInstance*, GltfModelResource*>> visibleModels;
    for (const VehicleInstance& vehicle : game.vehicles()) {
        const VehicleSpec& spec = game.vehicleCatalog()[static_cast<size_t>(vehicle.specIndex)];
        const auto available = glbAssetAvailable_.find(spec.assetFile);
        if (available == glbAssetAvailable_.end() || !available->second) continue;
        const Vec3 modelCenter = vehicle.position + Vec3{0.0f, spec.dimensions.y * 0.5f, 0.0f};
        if (!isVehicleVisible(vp, modelCenter)) continue;
        if (failedGlbAssets_.find(spec.assetFile) != failedGlbAssets_.end()) continue;

        auto model = gltfModels_.find(spec.assetFile);
        if (model == gltfModels_.end()) {
            GltfModelResource loaded;
            if (!loadGltfModel(spec.assetFile, spec.dimensions, loaded)) {
                failedGlbAssets_.insert(spec.assetFile);
                continue;
            }
            model = gltfModels_.emplace(spec.assetFile, std::move(loaded)).first;
            DV_LOGI("GLB asset loaded successfully: %s", spec.assetFile.c_str());
        }
        model->second.lastUsedFrame = frameNumber_;
        visibleModels.emplace_back(&vehicle, &model->second);
    }

    for (const auto& box : frameInstances_) {
        if (!box.assetFile.empty()) {
            const auto available = glbAssetAvailable_.find(box.assetFile);
            const bool glbLoaded = available != glbAssetAvailable_.end() && available->second &&
                                   gltfModels_.find(box.assetFile) != gltfModels_.end();
            if (glbLoaded && !box.assetOverlay) continue;
            if (glbLoaded && box.assetOverlay) continue;
        }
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
        pc.camXZSunMat[2] = dayFactor * 2.2f;
        pc.camXZSunMat[3] = static_cast<float>(box.materialType) + box.clearcoat * 0.5f;

        vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pipelineLayout_,
                                0, 1, &fallbackTextureSet_, 0, nullptr);
        vkCmdPushConstants(cmd, pipelineLayout_,
                           VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT,
                           0, sizeof(PushConstants3D), &pc);
        vkCmdDraw(cmd, cubeVertexCount_, 1, 0, 0);
    }

    struct VisibleAssetInstance {
        const RenderBoxInstance* box;
        GltfModelResource* model;
    };
    std::vector<VisibleAssetInstance> visibleAssetInstances;
    for (const RenderBoxInstance& box : frameInstances_) {
        if (!box.assetModelInstance || box.assetFile.empty()) continue;
        const auto available = glbAssetAvailable_.find(box.assetFile);
        if (available == glbAssetAvailable_.end() || !available->second ||
            failedGlbAssets_.find(box.assetFile) != failedGlbAssets_.end()) continue;
        if (!isVehicleVisible(vp, box.position)) continue;
        auto model = gltfModels_.find(box.assetFile);
        if (model == gltfModels_.end()) {
            GltfModelResource loaded;
            if (!loadGltfModel(box.assetFile, box.scale, loaded)) {
                failedGlbAssets_.insert(box.assetFile);
                continue;
            }
            model = gltfModels_.emplace(box.assetFile, std::move(loaded)).first;
            DV_LOGI("GLB asset loaded successfully: %s", box.assetFile.c_str());
        }
        model->second.lastUsedFrame = frameNumber_;
        visibleAssetInstances.push_back({&box, &model->second});
    }

    for (const VisibleAssetInstance& visible : visibleAssetInstances) {
        const RenderBoxInstance& box = *visible.box;
        const Mat4 modelTransform = Mat4::translateRotateScale(box.position, box.yawRad,
                                                                {1.0f, 1.0f, 1.0f});
        for (const GltfPrimitiveResource& primitive : visible.model->primitives) {
            VkDeviceSize modelOffset = 0;
            vkCmdBindVertexBuffers(cmd, 0, 1, &primitive.vertexBuffer, &modelOffset);
            vkCmdBindIndexBuffer(cmd, primitive.indexBuffer, 0, VK_INDEX_TYPE_UINT32);
            vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pipelineLayout_,
                                    0, 1, &primitive.textureSet, 0, nullptr);
            PushConstants3D pc{};
            pc.mvp = vp * modelTransform;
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
            pc.metallicEmissiveWindTime[3] = elapsedTime;
            pc.camXZSunMat[0] = camPos.x;
            pc.camXZSunMat[1] = camPos.z;
            pc.camXZSunMat[2] = dayFactor * 2.2f;
            pc.camXZSunMat[3] = static_cast<float>(box.materialType);
            vkCmdPushConstants(cmd, pipelineLayout_,
                               VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT,
                               0, sizeof(PushConstants3D), &pc);
            vkCmdDrawIndexed(cmd, primitive.indexCount, 1, 0, 0, 0);
        }
    }

    for (const auto& visible : visibleModels) {
        const VehicleInstance& vehicle = *visible.first;
        const VehicleSpec& spec = game.vehicleCatalog()[static_cast<size_t>(vehicle.specIndex)];
        const Vec3 modelCenter = vehicle.position + Vec3{0.0f, spec.dimensions.y * 0.5f, 0.0f};
        const Mat4 modelTransform = Mat4::translateRotateScale(modelCenter, vehicle.yawRad,
                                                                {1.0f, 1.0f, 1.0f});
        for (const GltfPrimitiveResource& primitive : visible.second->primitives) {
            VkDeviceSize modelOffset = 0;
            vkCmdBindVertexBuffers(cmd, 0, 1, &primitive.vertexBuffer, &modelOffset);
            vkCmdBindIndexBuffer(cmd, primitive.indexBuffer, 0, VK_INDEX_TYPE_UINT32);
            vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pipelineLayout_,
                                    0, 1, &primitive.textureSet, 0, nullptr);

            PushConstants3D pc{};
            pc.mvp = vp * modelTransform;
            pc.worldPosYaw[0] = modelCenter.x;
            pc.worldPosYaw[1] = modelCenter.y;
            pc.worldPosYaw[2] = modelCenter.z;
            pc.worldPosYaw[3] = vehicle.yawRad;
            pc.albedoRoughness[0] = primitive.baseColor[0];
            pc.albedoRoughness[1] = primitive.baseColor[1];
            pc.albedoRoughness[2] = primitive.baseColor[2];
            pc.albedoRoughness[3] = primitive.roughness;
            pc.metallicEmissiveWindTime[0] = primitive.metallic;
            pc.metallicEmissiveWindTime[1] = primitive.emissive;
            pc.metallicEmissiveWindTime[3] = elapsedTime;
            pc.camXZSunMat[0] = camPos.x;
            pc.camXZSunMat[1] = camPos.z;
            pc.camXZSunMat[2] = dayFactor * 2.2f;
            pc.camXZSunMat[3] = static_cast<float>(MaterialType4K::CarClearcoat4K);
            vkCmdPushConstants(cmd, pipelineLayout_,
                               VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT,
                               0, sizeof(PushConstants3D), &pc);
            vkCmdDrawIndexed(cmd, primitive.indexCount, 1, 0, 0, 0);
        }
    }

    vkCmdEndRenderPass(cmd);
    if (vkEndCommandBuffer(cmd) != VK_SUCCESS ||
        vkResetFences(device_, 1, &inFlightFence_) != VK_SUCCESS) {
        shutdown();
        return;
    }

    VkPipelineStageFlags waitStage = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
    VkSubmitInfo sub{VK_STRUCTURE_TYPE_SUBMIT_INFO};
    sub.waitSemaphoreCount = 1;
    sub.pWaitSemaphores = &imageAvailableSem_;
    sub.pWaitDstStageMask = &waitStage;
    sub.commandBufferCount = 1;
    sub.pCommandBuffers = &cmd;
    sub.signalSemaphoreCount = 1;
    sub.pSignalSemaphores = &renderFinishedSem_;
    if (vkQueueSubmit(graphicsQueue_, 1, &sub, inFlightFence_) != VK_SUCCESS) {
        shutdown();
        return;
    }

    VkPresentInfoKHR pres{VK_STRUCTURE_TYPE_PRESENT_INFO_KHR};
    pres.waitSemaphoreCount = 1;
    pres.pWaitSemaphores = &renderFinishedSem_;
    pres.swapchainCount = 1;
    pres.pSwapchains = &swapchain_;
    pres.pImageIndices = &imgIdx;
    const VkResult presentResult = vkQueuePresentKHR(graphicsQueue_, &pres);
    if (presentResult != VK_SUCCESS && presentResult != VK_SUBOPTIMAL_KHR &&
        presentResult != VK_ERROR_OUT_OF_DATE_KHR) {
        shutdown();
    }
    } catch (const std::exception& error) {
        DV_LOGE("Vulkan frame exception: %s", error.what());
        shutdown();
    } catch (...) {
        DV_LOGE("Unknown Vulkan frame exception");
        shutdown();
    }
}

void VulkanRenderer::shutdown() {
    if (device_ != VK_NULL_HANDLE) vkDeviceWaitIdle(device_);
    if (device_ != VK_NULL_HANDLE) {
        for (auto& model : gltfModels_) destroyGltfModel(model.second);
    }
    gltfModels_.clear();
    if (device_ != VK_NULL_HANDLE) {
        if (inFlightFence_ != VK_NULL_HANDLE) vkDestroyFence(device_, inFlightFence_, nullptr);
        if (renderFinishedSem_ != VK_NULL_HANDLE) vkDestroySemaphore(device_, renderFinishedSem_, nullptr);
        if (imageAvailableSem_ != VK_NULL_HANDLE) vkDestroySemaphore(device_, imageAvailableSem_, nullptr);
        if (commandPool_ != VK_NULL_HANDLE) vkDestroyCommandPool(device_, commandPool_, nullptr);
        if (cubeVertexBuffer_ != VK_NULL_HANDLE) vkDestroyBuffer(device_, cubeVertexBuffer_, nullptr);
        if (cubeVertexMemory_ != VK_NULL_HANDLE) vkFreeMemory(device_, cubeVertexMemory_, nullptr);
        if (hudVertexBuffer_ != VK_NULL_HANDLE) vkDestroyBuffer(device_, hudVertexBuffer_, nullptr);
        if (hudVertexMemory_ != VK_NULL_HANDLE) vkFreeMemory(device_, hudVertexMemory_, nullptr);
        if (graphicsPipeline_ != VK_NULL_HANDLE) vkDestroyPipeline(device_, graphicsPipeline_, nullptr);
        if (hudPipeline_ != VK_NULL_HANDLE) vkDestroyPipeline(device_, hudPipeline_, nullptr);
        if (pipelineLayout_ != VK_NULL_HANDLE) vkDestroyPipelineLayout(device_, pipelineLayout_, nullptr);
        if (textureDescriptorPool_ != VK_NULL_HANDLE) {
            vkDestroyDescriptorPool(device_, textureDescriptorPool_, nullptr);
        }
        if (textureSampler_ != VK_NULL_HANDLE) vkDestroySampler(device_, textureSampler_, nullptr);
        if (fallbackTexture_.view != VK_NULL_HANDLE) {
            vkDestroyImageView(device_, fallbackTexture_.view, nullptr);
        }
        if (fallbackTexture_.image != VK_NULL_HANDLE) {
            vkDestroyImage(device_, fallbackTexture_.image, nullptr);
        }
        if (fallbackTexture_.memory != VK_NULL_HANDLE) {
            vkFreeMemory(device_, fallbackTexture_.memory, nullptr);
        }
        if (textureSetLayout_ != VK_NULL_HANDLE) {
            vkDestroyDescriptorSetLayout(device_, textureSetLayout_, nullptr);
        }
        for (VkFramebuffer framebuffer : framebuffers_) {
            if (framebuffer != VK_NULL_HANDLE) vkDestroyFramebuffer(device_, framebuffer, nullptr);
        }
        if (renderPass_ != VK_NULL_HANDLE) vkDestroyRenderPass(device_, renderPass_, nullptr);
        if (depthImageView_ != VK_NULL_HANDLE) vkDestroyImageView(device_, depthImageView_, nullptr);
        if (depthImage_ != VK_NULL_HANDLE) vkDestroyImage(device_, depthImage_, nullptr);
        if (depthMemory_ != VK_NULL_HANDLE) vkFreeMemory(device_, depthMemory_, nullptr);
        for (VkImageView imageView : swapchainImageViews_) {
            if (imageView != VK_NULL_HANDLE) vkDestroyImageView(device_, imageView, nullptr);
        }
        if (swapchain_ != VK_NULL_HANDLE) vkDestroySwapchainKHR(device_, swapchain_, nullptr);
        vkDestroyDevice(device_, nullptr);
    }
    if (instance_ != VK_NULL_HANDLE) {
        if (surface_ != VK_NULL_HANDLE) vkDestroySurfaceKHR(instance_, surface_, nullptr);
        vkDestroyInstance(instance_, nullptr);
    }
    instance_ = VK_NULL_HANDLE;
    surface_ = VK_NULL_HANDLE;
    window_ = nullptr;
    physicalDevice_ = VK_NULL_HANDLE;
    device_ = VK_NULL_HANDLE;
    graphicsQueue_ = VK_NULL_HANDLE;
    swapchain_ = VK_NULL_HANDLE;
    renderPass_ = VK_NULL_HANDLE;
    pipelineLayout_ = VK_NULL_HANDLE;
    graphicsPipeline_ = VK_NULL_HANDLE;
    hudPipeline_ = VK_NULL_HANDLE;
    textureSetLayout_ = VK_NULL_HANDLE;
    textureDescriptorPool_ = VK_NULL_HANDLE;
    textureSampler_ = VK_NULL_HANDLE;
    fallbackTextureSet_ = VK_NULL_HANDLE;
    fallbackTexture_ = {};
    commandPool_ = VK_NULL_HANDLE;
    imageAvailableSem_ = VK_NULL_HANDLE;
    renderFinishedSem_ = VK_NULL_HANDLE;
    inFlightFence_ = VK_NULL_HANDLE;
    cubeVertexBuffer_ = VK_NULL_HANDLE;
    cubeVertexMemory_ = VK_NULL_HANDLE;
    hudVertexBuffer_ = VK_NULL_HANDLE;
    hudVertexMemory_ = VK_NULL_HANDLE;
    depthImage_ = VK_NULL_HANDLE;
    depthMemory_ = VK_NULL_HANDLE;
    depthImageView_ = VK_NULL_HANDLE;
    swapchainImages_.clear();
    swapchainImageViews_.clear();
    framebuffers_.clear();
    commandBuffers_.clear();
    assetManager_ = nullptr;
    glbAssetAvailable_.clear();
    failedGlbAssets_.clear();
    initialized_ = false;
}

}  // namespace driveverse
#endif
