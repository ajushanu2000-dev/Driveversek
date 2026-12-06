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

#include <vector>

namespace driveverse {

struct Vertex3D {
    float pos[3];
    float normal[3];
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
    bool initialize(ANativeWindow* window, AAssetManager* assetManager);
    void renderFrame(const DriveVerseGame& game, float elapsedTime);
    void shutdown();
#else
    bool initializeHeadless();
    void shutdown();
#endif

    bool isInitialized() const { return initialized_; }

private:
    bool initialized_ = false;
    std::vector<RenderBoxInstance> frameInstances_;

#ifdef __ANDROID__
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

    VkImage depthImage_ = VK_NULL_HANDLE;
    VkDeviceMemory depthMemory_ = VK_NULL_HANDLE;
    VkImageView depthImageView_ = VK_NULL_HANDLE;

    VkRenderPass renderPass_ = VK_NULL_HANDLE;
    VkPipelineLayout pipelineLayout_ = VK_NULL_HANDLE;
    VkPipeline graphicsPipeline_ = VK_NULL_HANDLE;
    VkPipeline hudPipeline_ = VK_NULL_HANDLE;

    VkCommandPool commandPool_ = VK_NULL_HANDLE;
    std::vector<VkCommandBuffer> commandBuffers_;
    VkSemaphore imageAvailableSem_ = VK_NULL_HANDLE;
    VkSemaphore renderFinishedSem_ = VK_NULL_HANDLE;
    VkFence inFlightFence_ = VK_NULL_HANDLE;

    VkBuffer cubeVertexBuffer_ = VK_NULL_HANDLE;
    VkDeviceMemory cubeVertexMemory_ = VK_NULL_HANDLE;
    uint32_t cubeVertexCount_ = 0;
    VkBuffer hudVertexBuffer_ = VK_NULL_HANDLE;
    VkDeviceMemory hudVertexMemory_ = VK_NULL_HANDLE;
    uint32_t hudBackgroundVertexCount_ = 0;
    uint32_t hudLabelVertexCount_ = 0;

    uint32_t findMemoryType(uint32_t typeFilter, VkMemoryPropertyFlags props) const;
    VkShaderModule loadShaderAsset(AAssetManager* mgr, const char* path) const;
    bool createDepthResources();
    bool createCubeVertexBuffer();
    bool createHudVertexBuffer();
    bool createGraphicsPipeline(AAssetManager* mgr);
#endif
};

}  // namespace driveverse
