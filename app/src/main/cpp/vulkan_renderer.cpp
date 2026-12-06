#include "vulkan_renderer.h"

#include <algorithm>
#include <cmath>
#include <cstring>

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

uint8_t hudGlyphRow(char ch, int row) {
    static constexpr uint8_t kGlyphs[26][5] = {
        {2,5,7,5,5}, {6,5,6,5,6}, {3,4,4,4,3}, {6,5,5,5,6}, {7,4,6,4,7},
        {7,4,6,4,4}, {3,4,5,5,3}, {5,5,7,5,5}, {7,2,2,2,7}, {1,1,1,5,2},
        {5,5,6,5,5}, {4,4,4,4,7}, {5,7,7,5,5}, {5,7,7,7,5}, {2,5,5,5,2},
        {6,5,6,4,4}, {2,5,5,7,3}, {6,5,6,5,5}, {3,4,2,1,6}, {7,2,2,2,2},
        {5,5,5,5,7}, {5,5,5,5,2}, {5,5,7,7,5}, {5,5,2,5,5}, {5,5,2,2,2},
        {7,1,2,4,7}
    };
    if (ch >= 'A' && ch <= 'Z') return kGlyphs[ch - 'A'][row];
    if (ch == '-') return row == 2 ? 7 : 0;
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

void buildHudGeometry(VkExtent2D extent, std::vector<Vertex3D>& background,
                     std::vector<Vertex3D>& labels) {
    const float shortSide = static_cast<float>(std::min(extent.width, extent.height));
    const float line = std::max(2.0f, shortSide * 0.004f);
    const float joystickX = 0.18f;
    const float joystickY = 0.72f;
    const float joystickRadius = shortSide * 0.12f;
    appendHudCircle(background, extent, joystickX, joystickY, joystickRadius, line);
    appendHudCircle(background, extent, joystickX, joystickY, shortSide * 0.034f, line * 1.5f);
    appendHudRectPixels(background, extent, joystickX, joystickY, line, joystickRadius * 1.45f);
    appendHudRectPixels(background, extent, joystickX, joystickY, joystickRadius * 1.45f, line);
    appendHudText(labels, extent, "MOVE", joystickX, joystickY + joystickRadius * 1.65f / extent.height,
                  std::max(4.0f, shortSide * 0.009f));

    const float actionX = 0.90f;
    const float buttonWidth = static_cast<float>(extent.width) * 0.16f;
    const float buttonHeight = static_cast<float>(extent.height) * 0.12f;
    const float actionYs[] = {0.22f, 0.36f, 0.64f, 0.78f};
    const char* actionLabels[] = {"HAND-IK\nDOOR", "ENTER\nEXIT", "CAMERA", "LIGHTS"};
    for (size_t i = 0; i < 4; ++i) {
        appendHudOutline(background, extent, actionX, actionYs[i], buttonWidth, buttonHeight, line);
        const float textWidthLimit = buttonWidth * 0.82f /
            static_cast<float>(std::max(1, hudTextLineLength(actionLabels[i]) * 4 - 1));
        const float cellPixels = std::min(shortSide * 0.012f, textWidthLimit);
        appendHudText(labels, extent, actionLabels[i], actionX, actionYs[i], cellPixels);
    }

    const float pedalY = 0.91f;
    const float pedalWidth = static_cast<float>(extent.width) * 0.105f;
    const float pedalHeight = static_cast<float>(extent.height) * 0.12f;
    const float pedalXs[] = {0.66f, 0.78f};
    const char* pedalLabels[] = {"GAS", "BRAKE"};
    for (size_t i = 0; i < 2; ++i) {
        appendHudOutline(background, extent, pedalXs[i], pedalY, pedalWidth, pedalHeight, line);
        const float cellPixels = std::min(shortSide * 0.012f,
            pedalWidth * 0.82f / static_cast<float>(std::strlen(pedalLabels[i]) * 4 - 1));
        appendHudText(labels, extent, pedalLabels[i], pedalXs[i], pedalY, cellPixels);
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

bool VulkanRenderer::initialize(ANativeWindow* window, AAssetManager* assetManager) {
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
    scCI.minImageCount = std::max(caps.minImageCount, 2u);
    scCI.imageFormat = swapchainFormat_;
    scCI.imageColorSpace = VK_COLOR_SPACE_SRGB_NONLINEAR_KHR;
    scCI.imageExtent = swapchainExtent_;
    scCI.imageArrayLayers = 1;
    scCI.imageUsage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT;
    scCI.preTransform = (caps.supportedTransforms & VK_SURFACE_TRANSFORM_IDENTITY_BIT_KHR)
                            ? VK_SURFACE_TRANSFORM_IDENTITY_BIT_KHR
                            : caps.currentTransform;
    scCI.compositeAlpha = VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR;
    scCI.presentMode = VK_PRESENT_MODE_FIFO_KHR;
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

    if (!createDepthResources()) return false;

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
        VkImageView views[2] = {swapchainImageViews_[i], depthImageView_};
        VkFramebufferCreateInfo fb{VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO};
        fb.renderPass = renderPass_;
        fb.attachmentCount = 2;
        fb.pAttachments = views;
        fb.width = swapchainExtent_.width;
        fb.height = swapchainExtent_.height;
        fb.layers = 1;
        vkCreateFramebuffer(device_, &fb, nullptr, &framebuffers_[i]);
    }

    if (!createCubeVertexBuffer() || !createGraphicsPipeline(assetManager) || !createHudVertexBuffer()) return false;

    VkCommandPoolCreateInfo cpCI{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO};
    cpCI.queueFamilyIndex = graphicsQueueFamily_;
    cpCI.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
    vkCreateCommandPool(device_, &cpCI, nullptr, &commandPool_);

    commandBuffers_.resize(imgCount);
    VkCommandBufferAllocateInfo cbAI{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
    cbAI.commandPool = commandPool_;
    cbAI.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
    cbAI.commandBufferCount = imgCount;
    vkAllocateCommandBuffers(device_, &cbAI, commandBuffers_.data());

    VkSemaphoreCreateInfo semCI{VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO};
    vkCreateSemaphore(device_, &semCI, nullptr, &imageAvailableSem_);
    vkCreateSemaphore(device_, &semCI, nullptr, &renderFinishedSem_);
    VkFenceCreateInfo fenceCI{VK_STRUCTURE_TYPE_FENCE_CREATE_INFO};
    fenceCI.flags = VK_FENCE_CREATE_SIGNALED_BIT;
    vkCreateFence(device_, &fenceCI, nullptr, &inFlightFence_);

    initialized_ = true;
    return true;
}

bool VulkanRenderer::createDepthResources() {
    VkImageCreateInfo imgCI{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
    imgCI.imageType = VK_IMAGE_TYPE_2D;
    imgCI.format = VK_FORMAT_D32_SFLOAT;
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
    vkAllocateMemory(device_, &alloc, nullptr, &depthMemory_);
    vkBindImageMemory(device_, depthImage_, depthMemory_, 0);

    VkImageViewCreateInfo iv{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
    iv.image = depthImage_;
    iv.viewType = VK_IMAGE_VIEW_TYPE_2D;
    iv.format = VK_FORMAT_D32_SFLOAT;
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
    vkAllocateMemory(device_, &alloc, nullptr, &cubeVertexMemory_);
    vkBindBufferMemory(device_, cubeVertexBuffer_, cubeVertexMemory_, 0);

    void* dst = nullptr;
    vkMapMemory(device_, cubeVertexMemory_, 0, size, 0, &dst);
    std::memcpy(dst, kUnitCubeVertices, static_cast<size_t>(size));
    vkUnmapMemory(device_, cubeVertexMemory_);
    return true;
}

bool VulkanRenderer::createHudVertexBuffer() {
    std::vector<Vertex3D> background;
    std::vector<Vertex3D> labels;
    buildHudGeometry(swapchainExtent_, background, labels);
    hudBackgroundVertexCount_ = static_cast<uint32_t>(background.size());
    hudLabelVertexCount_ = static_cast<uint32_t>(labels.size());
    background.insert(background.end(), labels.begin(), labels.end());

    const VkDeviceSize size = background.size() * sizeof(Vertex3D);
    VkBufferCreateInfo bufCI{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
    bufCI.size = size;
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

    void* dst = nullptr;
    if (vkMapMemory(device_, hudVertexMemory_, 0, size, 0, &dst) != VK_SUCCESS) return false;
    std::memcpy(dst, background.data(), static_cast<size_t>(size));
    vkUnmapMemory(device_, hudVertexMemory_);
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
    VkPipelineVertexInputStateCreateInfo vi{VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO};
    vi.vertexBindingDescriptionCount = 1;
    vi.pVertexBindingDescriptions = &binding;
    vi.vertexAttributeDescriptionCount = 2;
    vi.pVertexAttributeDescriptions = attrs;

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
    VkPipelineLayoutCreateInfo plCI{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
    plCI.pushConstantRangeCount = 1;
    plCI.pPushConstantRanges = &pcRange;
    vkCreatePipelineLayout(device_, &plCI, nullptr, &pipelineLayout_);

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

    VkResult res = vkCreateGraphicsPipelines(device_, VK_NULL_HANDLE, 1, &gpCI, nullptr, &graphicsPipeline_);
    if (res == VK_SUCCESS) {
        ds.depthTestEnable = VK_FALSE;
        ds.depthWriteEnable = VK_FALSE;
        rast.cullMode = VK_CULL_MODE_NONE;
        res = vkCreateGraphicsPipelines(device_, VK_NULL_HANDLE, 1, &gpCI, nullptr, &hudPipeline_);
    }
    vkDestroyShaderModule(device_, vertMod, nullptr);
    vkDestroyShaderModule(device_, fragMod, nullptr);
    return res == VK_SUCCESS;
}

void VulkanRenderer::renderFrame(const DriveVerseGame& game, float elapsedTime) {
    if (!initialized_) return;

    vkWaitForFences(device_, 1, &inFlightFence_, VK_TRUE, UINT64_MAX);
    vkResetFences(device_, 1, &inFlightFence_);

    uint32_t imgIdx = 0;
    if (vkAcquireNextImageKHR(device_, swapchain_, UINT64_MAX, imageAvailableSem_, VK_NULL_HANDLE, &imgIdx) != VK_SUCCESS) {
        return;
    }

    VkCommandBuffer cmd = commandBuffers_[imgIdx];
    vkResetCommandBuffer(cmd, 0);
    VkCommandBufferBeginInfo bi{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
    vkBeginCommandBuffer(cmd, &bi);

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

    game.buildRenderInstances(frameInstances_);
    for (const auto& box : frameInstances_) {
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

        vkCmdPushConstants(cmd, pipelineLayout_,
                           VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT,
                           0, sizeof(PushConstants3D), &pc);
        vkCmdDraw(cmd, cubeVertexCount_, 1, 0, 0);
    }

    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, hudPipeline_);
    VkDeviceSize hudOffset = 0;
    vkCmdBindVertexBuffers(cmd, 0, 1, &hudVertexBuffer_, &hudOffset);
    PushConstants3D hudPc{};
    hudPc.mvp = Mat4::identity();
    hudPc.albedoRoughness[0] = 0.10f;
    hudPc.albedoRoughness[1] = 0.65f;
    hudPc.albedoRoughness[2] = 0.90f;
    hudPc.albedoRoughness[3] = 1.0f;
    hudPc.metallicEmissiveWindTime[1] = 1.0f;
    hudPc.camXZSunMat[2] = 1.0f;
    hudPc.camXZSunMat[3] = static_cast<float>(MaterialType4K::ChromeMetal4K);
    vkCmdPushConstants(cmd, pipelineLayout_,
                       VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT,
                       0, sizeof(PushConstants3D), &hudPc);
    vkCmdDraw(cmd, hudBackgroundVertexCount_, 1, 0, 0);

    hudPc.albedoRoughness[0] = 0.76f;
    hudPc.albedoRoughness[1] = 0.93f;
    hudPc.albedoRoughness[2] = 1.0f;
    hudPc.metallicEmissiveWindTime[1] = 2.0f;
    vkCmdPushConstants(cmd, pipelineLayout_,
                       VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT,
                       0, sizeof(PushConstants3D), &hudPc);
    vkCmdDraw(cmd, hudLabelVertexCount_, 1, hudBackgroundVertexCount_, 0);

    vkCmdEndRenderPass(cmd);
    vkEndCommandBuffer(cmd);

    VkPipelineStageFlags waitStage = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
    VkSubmitInfo sub{VK_STRUCTURE_TYPE_SUBMIT_INFO};
    sub.waitSemaphoreCount = 1;
    sub.pWaitSemaphores = &imageAvailableSem_;
    sub.pWaitDstStageMask = &waitStage;
    sub.commandBufferCount = 1;
    sub.pCommandBuffers = &cmd;
    sub.signalSemaphoreCount = 1;
    sub.pSignalSemaphores = &renderFinishedSem_;
    vkQueueSubmit(graphicsQueue_, 1, &sub, inFlightFence_);

    VkPresentInfoKHR pres{VK_STRUCTURE_TYPE_PRESENT_INFO_KHR};
    pres.waitSemaphoreCount = 1;
    pres.pWaitSemaphores = &renderFinishedSem_;
    pres.swapchainCount = 1;
    pres.pSwapchains = &swapchain_;
    pres.pImageIndices = &imgIdx;
    vkQueuePresentKHR(graphicsQueue_, &pres);
}

void VulkanRenderer::shutdown() {
    if (!initialized_) return;
    vkDeviceWaitIdle(device_);
    vkDestroyFence(device_, inFlightFence_, nullptr);
    vkDestroySemaphore(device_, renderFinishedSem_, nullptr);
    vkDestroySemaphore(device_, imageAvailableSem_, nullptr);
    vkDestroyCommandPool(device_, commandPool_, nullptr);
    vkDestroyBuffer(device_, cubeVertexBuffer_, nullptr);
    vkFreeMemory(device_, cubeVertexMemory_, nullptr);
    vkDestroyBuffer(device_, hudVertexBuffer_, nullptr);
    vkFreeMemory(device_, hudVertexMemory_, nullptr);
    vkDestroyPipeline(device_, graphicsPipeline_, nullptr);
    vkDestroyPipeline(device_, hudPipeline_, nullptr);
    vkDestroyPipelineLayout(device_, pipelineLayout_, nullptr);
    for (auto fb : framebuffers_) vkDestroyFramebuffer(device_, fb, nullptr);
    vkDestroyRenderPass(device_, renderPass_, nullptr);
    vkDestroyImageView(device_, depthImageView_, nullptr);
    vkDestroyImage(device_, depthImage_, nullptr);
    vkFreeMemory(device_, depthMemory_, nullptr);
    for (auto iv : swapchainImageViews_) vkDestroyImageView(device_, iv, nullptr);
    vkDestroySwapchainKHR(device_, swapchain_, nullptr);
    vkDestroyDevice(device_, nullptr);
    vkDestroySurfaceKHR(instance_, surface_, nullptr);
    vkDestroyInstance(instance_, nullptr);
    initialized_ = false;
}
#endif

}  // namespace driveverse
