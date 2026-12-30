#pragma once

#include "driveverse_game.h"
#include "glb_asset_loader.h"

#ifdef __ANDROID__
#ifndef VK_USE_PLATFORM_ANDROID_KHR
#define VK_USE_PLATFORM_ANDROID_KHR
#endif
#include <android/asset_manager.h>
#include <android/native_window.h>
#include <vulkan/vulkan.h>
#endif

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace driveverse {

struct Vertex3D {
    float pos[3];
    float normal[3];
    float uv[2] = {0.0f, 0.0f};
};

struct MobilePhoneUiState {
    bool open = false;
    uint32_t page = 0;
    size_t selectedTicker = 0;
    int selectedVehicleIndex = 0;
    std::string status;
};

// Strictly 128 bytes to guarantee compatibility with all Android Vulkan 1.1 GPUs
struct PushConstants3D {
    Mat4 mvp;                           // 64 bytes
    float worldPosYaw[4];               // 16 bytes: pos.x, pos.y, pos.z, yawRad
    float albedoRoughness[4];           // 16 bytes: r, g, b, roughness
    float metallicEmissiveWindTime[4];  // 16 bytes: metallic, emissive, windStrength, elapsedTime
    float camXZSunMat[4];               // 16 bytes: camX, camZ, sunIntensity, packed(matType + clearcoat*0.5)
};
static_assert(sizeof(PushConstants3D) == 128, "PushConstants3D must fit within Vulkan 1.1 128-byte limit");

class VulkanRenderer {
public:
    VulkanRenderer() = default;
    ~VulkanRenderer();

#ifdef __ANDROID__
    bool initialize(ANativeWindow* window, AAssetManager* assetManager,
                    const DriveVerseGame& game);
    void prepareFrameAssets(const DriveVerseGame& game);
    void renderFrame(const DriveVerseGame& game, float elapsedTime,
                     const MobilePhoneUiState& phoneUi);
    void shutdown();
#else
    bool initializeHeadless();
    void shutdown();
#endif

    bool isInitialized() const { return initialized_; }
    uint32_t lastFrameDrawCalls() const { return lastFrameDrawCalls_; }
    uint32_t lastFrameTriangles() const { return lastFrameTriangles_; }
    void setOcclusionCullingEnabled(bool enabled) { occlusionCullingEnabled_ = enabled; }
    void toggleOcclusionCulling() { occlusionCullingEnabled_ = !occlusionCullingEnabled_; }
    bool isOcclusionCullingEnabled() const { return occlusionCullingEnabled_; }
    uint32_t lastFrameOccludedCount() const { return lastFrameOccludedCount_; }

private:
    bool initialized_ = false;
    std::vector<RenderBoxInstance> frameInstances_;
    uint32_t lastFrameDrawCalls_ = 0;
    uint32_t lastFrameTriangles_ = 0;
    static constexpr int kPvsGridDim = 15;
    static constexpr int kPvsCellCount = kPvsGridDim * kPvsGridDim;
    static constexpr float kPvsCellSize = 80.0f;
    static constexpr float kPvsOrigin = -600.0f;
    bool occlusionCullingEnabled_ = true;
    bool pvsBuilt_ = false;
    uint32_t lastFrameOccludedCount_ = 0;
    std::array<std::array<uint64_t, 4>, kPvsCellCount> pvsVisibility_{};
    void buildCityOcclusionPvs(const DriveVerseGame& game);
    bool isPositionOccluded(const Vec3& camPos, const Vec3& targetPos) const;

#ifdef __ANDROID__
    struct GltfTextureResource {
        VkImage image = VK_NULL_HANDLE;
        VkDeviceMemory memory = VK_NULL_HANDLE;
        VkImageView view = VK_NULL_HANDLE;
        VkDescriptorSet descriptorSet = VK_NULL_HANDLE;
    };

    struct GltfPrimitiveResource {
        VkBuffer vertexBuffer = VK_NULL_HANDLE;
        VkDeviceMemory vertexMemory = VK_NULL_HANDLE;
        VkBuffer indexBuffer = VK_NULL_HANDLE;
        VkDeviceMemory indexMemory = VK_NULL_HANDLE;
        uint32_t indexCount = 0;
        VkDescriptorSet textureSet = VK_NULL_HANDLE;
        std::array<float, 4> baseColor{1.0f, 1.0f, 1.0f, 1.0f};
        std::string nodeName;
        std::string meshName;
        Vec3 wheelPivot;
        bool isWheel = false;
        bool isFrontWheel = false;
        bool isGlass = false;
        float metallic = 1.0f;
        float roughness = 1.0f;
        float emissive = 0.0f;
    };

    struct GltfModelResource {
        std::vector<GltfTextureResource> textures;
        std::vector<GltfPrimitiveResource> primitives;
        Vec3 targetDimensions{1.0f, 1.0f, 1.0f};
        uint64_t lastUsedFrame = 0;
    };

    VkInstance instance_ = VK_NULL_HANDLE;
    VkSurfaceKHR surface_ = VK_NULL_HANDLE;
    VkPhysicalDevice physicalDevice_ = VK_NULL_HANDLE;
    VkDevice device_ = VK_NULL_HANDLE;
    VkQueue graphicsQueue_ = VK_NULL_HANDLE;
    uint32_t graphicsQueueFamily_ = 0;

    VkSwapchainKHR swapchain_ = VK_NULL_HANDLE;
    VkFormat swapchainFormat_ = VK_FORMAT_R8G8B8A8_UNORM;
    VkExtent2D swapchainExtent_{1280, 720};
    std::vector<VkImage> swapchainImages_;
    std::vector<VkImageView> swapchainImageViews_;
    std::vector<VkFramebuffer> framebuffers_;

    std::vector<VkImage> depthImages_;
    std::vector<VkDeviceMemory> depthMemories_;
    std::vector<VkImageView> depthImageViews_;

    VkRenderPass renderPass_ = VK_NULL_HANDLE;
    VkPipelineLayout pipelineLayout_ = VK_NULL_HANDLE;
    VkPipeline graphicsPipeline_ = VK_NULL_HANDLE;
    VkPipeline hudPipeline_ = VK_NULL_HANDLE;
    VkDescriptorSetLayout textureSetLayout_ = VK_NULL_HANDLE;
    VkDescriptorPool textureDescriptorPool_ = VK_NULL_HANDLE;
    VkSampler textureSampler_ = VK_NULL_HANDLE;
    VkDescriptorSet fallbackTextureSet_ = VK_NULL_HANDLE; VkImage worldDetailImage_ = VK_NULL_HANDLE; VkDeviceMemory worldDetailMemory_ = VK_NULL_HANDLE; VkImageView worldDetailView_ = VK_NULL_HANDLE; VkDescriptorSet worldDetailTextureSet_ = VK_NULL_HANDLE;
    GltfTextureResource fallbackTexture_;

    VkCommandPool commandPool_ = VK_NULL_HANDLE;
    std::vector<VkCommandBuffer> commandBuffers_;
    static constexpr uint32_t MAX_FRAMES_IN_FLIGHT = 2;
    std::array<VkSemaphore, MAX_FRAMES_IN_FLIGHT> imageAvailableSems_{};
    std::array<VkSemaphore, MAX_FRAMES_IN_FLIGHT> renderFinishedSems_{};
    std::array<VkFence, MAX_FRAMES_IN_FLIGHT> inFlightFences_{};
    std::vector<VkFence> imagesInFlight_;
    uint32_t currentFrame_ = 0;
    bool samplerAnisotropySupported_ = false;
    float samplerAnisotropyLimit_ = 1.0f;

    VkBuffer cubeVertexBuffer_ = VK_NULL_HANDLE;
    VkDeviceMemory cubeVertexMemory_ = VK_NULL_HANDLE;
    uint32_t cubeVertexCount_ = 0;
    VkBuffer gableVertexBuffer_ = VK_NULL_HANDLE;
    VkDeviceMemory gableVertexMemory_ = VK_NULL_HANDLE;
    uint32_t gableVertexCount_ = 0;
    VkBuffer hudVertexBuffer_ = VK_NULL_HANDLE;
    VkDeviceMemory hudVertexMemory_ = VK_NULL_HANDLE;
    VkDeviceSize hudVertexBufferSize_ = 0;
    uint32_t hudTopVertexCount_ = 0;
    uint32_t hudControlVertexCount_ = 0;
    uint32_t hudGasVertexCount_ = 0;
    uint32_t hudBrakeVertexCount_ = 0;
    uint32_t hudAccentVertexCount_ = 0;
    uint32_t hudLabelVertexCount_ = 0;
    uint32_t hudPhoneBackgroundVertexCount_ = 0;
    uint32_t hudPhoneButtonVertexCount_ = 0;
    uint32_t hudPhoneAccentVertexCount_ = 0;
    uint32_t hudPhoneLabelVertexCount_ = 0;
    AAssetManager* assetManager_ = nullptr;
    std::string mainCharacterAsset_;
    uint64_t frameNumber_ = 0;
    std::unordered_map<std::string, bool> glbAssetAvailable_;
    std::unordered_set<std::string> failedGlbAssets_;
    std::unordered_map<std::string, GltfModelResource> gltfModels_;

    uint32_t findMemoryType(uint32_t typeFilter, VkMemoryPropertyFlags props) const;
    VkShaderModule loadShaderAsset(AAssetManager* mgr, const char* path) const;
    bool createDepthResources(size_t imageIndex);
    bool createCubeVertexBuffer();
    bool createHudVertexBuffer();
    bool updateHudVertexBuffer(const DriveVerseGame& game, const MobilePhoneUiState& phoneUi);
    bool createGraphicsPipeline(AAssetManager* mgr);
    bool createTextureResources();
    bool createHostBuffer(const void* data, VkDeviceSize size, VkBufferUsageFlags usage,
                          VkBuffer& buffer, VkDeviceMemory& memory);
    bool createDeviceBuffer(const void* data, VkDeviceSize size, VkBufferUsageFlags usage,
                            VkBuffer& buffer, VkDeviceMemory& memory);
    bool createTexture(const std::vector<uint8_t>& rgba, uint32_t width, uint32_t height,
                       GltfTextureResource& texture);
    VkDescriptorSet createTextureDescriptor(VkImageView view);
    bool loadGltfModel(const std::string& assetFile, const Vec3& dimensions,
                       GltfModelResource& model);
    void destroyGltfModel(GltfModelResource& model);
#endif
};

}  // namespace driveverse
