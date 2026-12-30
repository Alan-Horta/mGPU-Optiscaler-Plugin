// Lo mínimo de Vulkan para las pruebas: un dispositivo en la NVIDIA, imágenes y rectángulos de color, sin shaders.
// Las funciones se piden con vkGetDeviceProcAddr, como la mayoría de los juegos: ahí se engancha OptiScaler.
#pragma once

#include "adapters/vulkan/vulkan_device.h"

#include <cstdio>
#include <cstring>
#include <vector>

#define PRUEBA_INSTANCIA(X) \
    X(vkEnumeratePhysicalDevices) X(vkGetPhysicalDeviceProperties) X(vkGetPhysicalDeviceQueueFamilyProperties) X(vkGetPhysicalDeviceMemoryProperties) \
    X(vkCreateDevice) X(vkGetDeviceProcAddr) X(vkCreateWin32SurfaceKHR) X(vkGetPhysicalDeviceSurfaceCapabilitiesKHR) X(vkGetPhysicalDeviceSurfaceSupportKHR) \
    X(vkGetPhysicalDeviceSurfaceFormatsKHR)
#define PRUEBA_DISPOSITIVO(X) \
    X(vkGetDeviceQueue) X(vkDeviceWaitIdle) X(vkCreateSwapchainKHR) X(vkDestroySwapchainKHR) X(vkGetSwapchainImagesKHR) X(vkAcquireNextImageKHR) \
    X(vkQueuePresentKHR) X(vkSetHdrMetadataEXT) X(vkCreateCommandPool) X(vkAllocateCommandBuffers) X(vkBeginCommandBuffer) X(vkEndCommandBuffer) \
    X(vkResetCommandBuffer) X(vkQueueSubmit) X(vkCreateFence) X(vkWaitForFences) X(vkResetFences) X(vkCreateSemaphore) X(vkDestroySemaphore) \
    X(vkCreateImage) X(vkDestroyImage) X(vkGetImageMemoryRequirements) X(vkAllocateMemory) X(vkFreeMemory) X(vkBindImageMemory) X(vkCreateImageView) \
    X(vkDestroyImageView) X(vkCmdBeginRendering) X(vkCmdEndRendering) X(vkCmdClearAttachments) X(vkCmdPipelineBarrier) X(vkCmdCopyImage) X(vkCmdBlitImage) \
    X(vkCreateQueryPool) X(vkCmdResetQueryPool) X(vkCmdWriteTimestamp) X(vkGetQueryPoolResults)

struct VulkanImage {
    VkImage image = VK_NULL_HANDLE;
    VkDeviceMemory memory = VK_NULL_HANDLE;
    VkImageView view = VK_NULL_HANDLE;
    VkFormat format = VK_FORMAT_UNDEFINED;
    VkExtent2D size{};
    VkImageAspectFlags aspect = VK_IMAGE_ASPECT_COLOR_BIT;  // lo que se dibuja; all, además el stencil
    VkImageAspectFlags all = VK_IMAGE_ASPECT_COLOR_BIT;
};

struct VulkanRect {
    LONG x, y, width, height;
    float value[4];
};

// Lo creado aquí vive hasta el final del proceso, menos lo que se destruya a mano.
class TestVulkan {
public:
    struct Setup {
        bool debug = false;
        bool window = false;               // para presentar
        bool ownQueue = false;             // una cola aparte, como las que aparta OptiScaler
        std::vector<const char*> extensions;
        bool timeline = false;
        uint32_t vendor = 0x10DE;          // la NVIDIA; 0x1002 es AMD
        bool old = false;  // Vulkan 1.1, como RDR2: lo nuevo solo existe como extensión, con su nombre
    };

    explicit TestVulkan(const Setup& s) {
        const HMODULE loader = LoadLibraryW(L"vulkan-1.dll");
        getInstance = reinterpret_cast<PFN_vkGetInstanceProcAddr>(reinterpret_cast<void*>(GetProcAddress(loader, "vkGetInstanceProcAddr")));
        const auto create = reinterpret_cast<PFN_vkCreateInstance>(reinterpret_cast<void*>(GetProcAddress(loader, "vkCreateInstance")));
        if (!getInstance || !create) throw std::runtime_error("no hay vulkan-1.dll");
        VkApplicationInfo app{VK_STRUCTURE_TYPE_APPLICATION_INFO};
        app.apiVersion = s.old ? VK_API_VERSION_1_1 : VK_API_VERSION_1_3;
        std::vector<const char*> extensions;
        const char* layer = "VK_LAYER_KHRONOS_validation";
        if (s.window) extensions = {VK_KHR_SURFACE_EXTENSION_NAME, VK_KHR_WIN32_SURFACE_EXTENSION_NAME, VK_EXT_SWAPCHAIN_COLOR_SPACE_EXTENSION_NAME};
        if (s.debug) extensions.push_back(VK_EXT_DEBUG_UTILS_EXTENSION_NAME);
        VkInstanceCreateInfo ci{VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO};
        ci.pApplicationInfo = &app;
        ci.enabledLayerCount = s.debug;
        ci.ppEnabledLayerNames = &layer;
        ci.enabledExtensionCount = static_cast<uint32_t>(extensions.size());
        ci.ppEnabledExtensionNames = extensions.data();
        VK(create(&ci, nullptr, &instance));
#define X(name) name = reinterpret_cast<PFN_##name>(getInstance(instance, #name));
        PRUEBA_INSTANCIA(X)
#undef X
        if (s.debug) listen();
        pickGpu(s.vendor);
        createDevice(s);
    }

    VulkanImage image(VkFormat format, VkExtent2D size, VkImageUsageFlags usage) const {
        VulkanImage i;
        i.format = format;
        i.size = size;
        if (format == VK_FORMAT_D32_SFLOAT || format == VK_FORMAT_D32_SFLOAT_S8_UINT || format == VK_FORMAT_D16_UNORM) i.aspect = i.all = VK_IMAGE_ASPECT_DEPTH_BIT;
        if (format == VK_FORMAT_D32_SFLOAT_S8_UINT) i.all |= VK_IMAGE_ASPECT_STENCIL_BIT;
        const VkImageCreateInfo ci{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO, nullptr, 0, VK_IMAGE_TYPE_2D, format, {size.width, size.height, 1}, 1, 1, VK_SAMPLE_COUNT_1_BIT,
                                   VK_IMAGE_TILING_OPTIMAL, usage};
        VK(vkCreateImage(device, &ci, nullptr, &i.image));
        VkMemoryRequirements need;
        vkGetImageMemoryRequirements(device, i.image, &need);
        VkPhysicalDeviceMemoryProperties m;
        vkGetPhysicalDeviceMemoryProperties(gpu, &m);
        uint32_t type = 0;
        while (type < m.memoryTypeCount && !(need.memoryTypeBits & (1u << type) && m.memoryTypes[type].propertyFlags & VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT)) ++type;
        const VkMemoryAllocateInfo ai{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO, nullptr, need.size, type};
        VK(vkAllocateMemory(device, &ai, nullptr, &i.memory));
        VK(vkBindImageMemory(device, i.image, i.memory, 0));
        i.view = view(i.image, format, i.aspect);
        return i;
    }
    VkImageView view(VkImage image, VkFormat format, VkImageAspectFlags aspect = VK_IMAGE_ASPECT_COLOR_BIT) const {
        const VkImageViewCreateInfo ci{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO, nullptr, 0, image, VK_IMAGE_VIEW_TYPE_2D, format, {}, {aspect, 0, 1, 0, 1}};
        VkImageView v;
        VK(vkCreateImageView(device, &ci, nullptr, &v));
        return v;
    }
    void destroy(VulkanImage& i) const {
        vkDestroyImageView(device, i.view, nullptr);
        vkDestroyImage(device, i.image, nullptr);
        vkFreeMemory(device, i.memory, nullptr);
        i = {};
    }
    VkSemaphore semaphore() const {
        const VkSemaphoreCreateInfo ci{VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO};
        VkSemaphore s;
        VK(vkCreateSemaphore(device, &ci, nullptr, &s));
        return s;
    }
    VkFence fence(bool signaled) const {
        const VkFenceCreateInfo ci{VK_STRUCTURE_TYPE_FENCE_CREATE_INFO, nullptr, signaled ? VkFenceCreateFlags{VK_FENCE_CREATE_SIGNALED_BIT} : 0u};
        VkFence f;
        VK(vkCreateFence(device, &ci, nullptr, &f));
        return f;
    }
    VkCommandBuffer list() const {
        const VkCommandBufferAllocateInfo ai{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO, nullptr, pool_, VK_COMMAND_BUFFER_LEVEL_PRIMARY, 1};
        VkCommandBuffer c;
        VK(vkAllocateCommandBuffers(device, &ai, &c));
        return c;
    }
    void begin(VkCommandBuffer c) const {
        const VkCommandBufferBeginInfo bi{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO, nullptr, VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT};
        VK(vkBeginCommandBuffer(c, &bi));
    }
    void submit(VkCommandBuffer c, const std::vector<VkSemaphore>& waits = {}, const std::vector<VkSemaphore>& signals = {}, VkFence done = VK_NULL_HANDLE) const {
        VK(vkEndCommandBuffer(c));
        const std::vector<VkPipelineStageFlags> stages(waits.size(), VK_PIPELINE_STAGE_ALL_COMMANDS_BIT);
        const VkSubmitInfo si{VK_STRUCTURE_TYPE_SUBMIT_INFO, nullptr, static_cast<uint32_t>(waits.size()), waits.data(), stages.data(), 1, &c,
                              static_cast<uint32_t>(signals.size()), signals.data()};
        VK(vkQueueSubmit(queue, 1, &si, done));
    }
    // ATTACHMENT_OPTIMAL es de Vulkan 1.3: se cambia por el que ya existía para esa imagen.
    static VkImageLayout known(const VulkanImage& i, VkImageLayout l) {
        if (l != VK_IMAGE_LAYOUT_ATTACHMENT_OPTIMAL) return l;
        return i.aspect == VK_IMAGE_ASPECT_DEPTH_BIT ? VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL : VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
    }
    void barrier(VkCommandBuffer c, const VulkanImage& i, VkImageLayout from, VkImageLayout to) const {
        const VkImageMemoryBarrier b{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER, nullptr, VK_ACCESS_MEMORY_WRITE_BIT, VK_ACCESS_MEMORY_READ_BIT | VK_ACCESS_MEMORY_WRITE_BIT, known(i, from), known(i, to),
                                     VK_QUEUE_FAMILY_IGNORED, VK_QUEUE_FAMILY_IGNORED, i.image, {i.all, 0, 1, 0, 1}};
        vkCmdPipelineBarrier(c, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, 0, 0, nullptr, 0, nullptr, 1, &b);
    }
    // Rectángulos sobre la imagen, que está en ATTACHMENT_OPTIMAL. Se salen sin problema: se recortan.
    void draw(VkCommandBuffer c, const VulkanImage& to, const std::vector<VulkanRect>& rects) const {
        const bool depth = to.aspect == VK_IMAGE_ASPECT_DEPTH_BIT;
        VkRenderingAttachmentInfo a{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO, nullptr, to.view, known(to, VK_IMAGE_LAYOUT_ATTACHMENT_OPTIMAL)};
        a.loadOp = VK_ATTACHMENT_LOAD_OP_LOAD;
        a.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
        VkRenderingInfo r{VK_STRUCTURE_TYPE_RENDERING_INFO, nullptr, 0, {{}, to.size}, 1};
        r.colorAttachmentCount = !depth;
        r.pColorAttachments = &a;
        r.pDepthAttachment = depth ? &a : nullptr;
        vkCmdBeginRendering(c, &r);
        const LONG w = static_cast<LONG>(to.size.width), h = static_cast<LONG>(to.size.height);
        for (const VulkanRect& q : rects) {
            const LONG x0 = std::max(0L, q.x), y0 = std::max(0L, q.y), x1 = std::min(w, q.x + q.width), y1 = std::min(h, q.y + q.height);
            if (x1 <= x0 || y1 <= y0) continue;
            VkClearAttachment clear{to.aspect, 0, {}};
            if (depth) clear.clearValue.depthStencil.depth = q.value[0];
            else std::memcpy(clear.clearValue.color.float32, q.value, sizeof(q.value));
            const VkClearRect area{{{x0, y0}, {static_cast<uint32_t>(x1 - x0), static_cast<uint32_t>(y1 - y0)}}, 0, 1};
            vkCmdClearAttachments(c, 1, &clear, 1, &area);
        }
        vkCmdEndRendering(c);
    }

    static int errors() { return errorCount(); }

    PFN_vkGetInstanceProcAddr getInstance = nullptr;
    VkInstance instance = VK_NULL_HANDLE;
    VkPhysicalDevice gpu = VK_NULL_HANDLE;
    std::string name;
    VkDevice device = VK_NULL_HANDLE;
    VkQueue queue = VK_NULL_HANDLE, other = VK_NULL_HANDLE;
    uint32_t family = 0, otherFamily = 0;
    float period = 1;  // ns por marca de tiempo
#define X(name) PFN_##name name = nullptr;
    PRUEBA_INSTANCIA(X)
    PRUEBA_DISPOSITIVO(X)
#undef X

private:
    static int& errorCount() {
        static int n = 0;
        return n;
    }
    static VKAPI_ATTR VkBool32 VKAPI_CALL onMessage(VkDebugUtilsMessageSeverityFlagBitsEXT, VkDebugUtilsMessageTypeFlagsEXT, const VkDebugUtilsMessengerCallbackDataEXT* d, void*) {
        if (++errorCount() <= 12) std::printf("Vulkan: %.600s\n", d->pMessage);
        return VK_FALSE;
    }
    void listen() const {
        VkDebugUtilsMessengerCreateInfoEXT ci{VK_STRUCTURE_TYPE_DEBUG_UTILS_MESSENGER_CREATE_INFO_EXT};
        ci.messageSeverity = VK_DEBUG_UTILS_MESSAGE_SEVERITY_ERROR_BIT_EXT;
        ci.messageType = VK_DEBUG_UTILS_MESSAGE_TYPE_VALIDATION_BIT_EXT;
        ci.pfnUserCallback = onMessage;
        VkDebugUtilsMessengerEXT made;
        VK(reinterpret_cast<PFN_vkCreateDebugUtilsMessengerEXT>(getInstance(instance, "vkCreateDebugUtilsMessengerEXT"))(instance, &ci, nullptr, &made));
    }
    void pickGpu(uint32_t vendor) {
        uint32_t n = 8;
        VkPhysicalDevice all[8];
        vkEnumeratePhysicalDevices(instance, &n, all);
        for (uint32_t i = 0; i < n; ++i) {
            VkPhysicalDeviceProperties p;
            vkGetPhysicalDeviceProperties(all[i], &p);
            if (p.vendorID == vendor && p.deviceType == VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU) gpu = all[i], period = p.limits.timestampPeriod, name = p.deviceName;
        }
        if (!gpu) throw std::runtime_error("no hay una GPU de esa marca en Vulkan");
    }
    void createDevice(const Setup& s) {
        uint32_t n = 0;
        vkGetPhysicalDeviceQueueFamilyProperties(gpu, &n, nullptr);
        std::vector<VkQueueFamilyProperties> families(n);
        vkGetPhysicalDeviceQueueFamilyProperties(gpu, &n, families.data());
        while (family < n && !(families[family].queueFlags & VK_QUEUE_GRAPHICS_BIT)) ++family;
        otherFamily = family ? 0 : 1;
        const float priority = 1;
        const VkDeviceQueueCreateInfo queues[] = {{VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO, nullptr, 0, family, 1, &priority},
                                                  {VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO, nullptr, 0, otherFamily, 1, &priority}};
        VkPhysicalDeviceVulkan13Features f13{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_3_FEATURES};
        f13.dynamicRendering = f13.synchronization2 = VK_TRUE;
        VkPhysicalDeviceVulkan12Features f12{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_2_FEATURES, &f13};
        f12.timelineSemaphore = s.timeline;
        const VkPhysicalDeviceTimelineSemaphoreFeatures timeline{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_TIMELINE_SEMAPHORE_FEATURES, nullptr, VK_TRUE};
        const VkPhysicalDeviceDynamicRenderingFeatures rendering{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_DYNAMIC_RENDERING_FEATURES,
                                                                 s.timeline ? const_cast<VkPhysicalDeviceTimelineSemaphoreFeatures*>(&timeline) : nullptr, VK_TRUE};
        std::vector<const char*> extensions = s.extensions;
        if (s.old) {
            for (const char* e : {VK_KHR_DYNAMIC_RENDERING_EXTENSION_NAME, VK_KHR_DEPTH_STENCIL_RESOLVE_EXTENSION_NAME, VK_KHR_CREATE_RENDERPASS_2_EXTENSION_NAME}) extensions.push_back(e);
            if (s.timeline) extensions.push_back(VK_KHR_TIMELINE_SEMAPHORE_EXTENSION_NAME);
        }
        if (s.window) extensions.push_back(VK_KHR_SWAPCHAIN_EXTENSION_NAME), extensions.push_back(VK_EXT_HDR_METADATA_EXTENSION_NAME);
        VkDeviceCreateInfo ci{VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO, s.old ? static_cast<const void*>(&rendering) : &f12};
        ci.queueCreateInfoCount = s.ownQueue ? 2 : 1;
        ci.pQueueCreateInfos = queues;
        ci.enabledExtensionCount = static_cast<uint32_t>(extensions.size());
        ci.ppEnabledExtensionNames = extensions.data();
        VK(vkCreateDevice(gpu, &ci, nullptr, &device));
#define X(name) \
    name = reinterpret_cast<PFN_##name>(vkGetDeviceProcAddr(device, #name)); \
    if (!name) name = reinterpret_cast<PFN_##name>(vkGetDeviceProcAddr(device, #name "KHR"));
        PRUEBA_DISPOSITIVO(X)
#undef X
        vkGetDeviceQueue(device, family, 0, &queue);
        if (s.ownQueue) vkGetDeviceQueue(device, otherFamily, 0, &other);
        const VkCommandPoolCreateInfo pc{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO, nullptr, VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT, family};
        VK(vkCreateCommandPool(device, &pc, nullptr, &pool_));
    }
    VkCommandPool pool_ = VK_NULL_HANDLE;
};
