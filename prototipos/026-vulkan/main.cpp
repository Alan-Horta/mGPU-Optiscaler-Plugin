// Prototipo de la tarea 026: ¿puede un juego de Vulkan en una GPU usar el cruce de DirectX 12 que ya tiene el plugin?
//
//   Vulkan dibuja en texturas de DirectX 12 importadas, en la misma GPU, y avisa con un fence de DirectX 12 (drawn).
//   Una cola de DirectX 12 (el puente) espera ese aviso y desde ahí todo es el código del plugin, sin cambios.
//   Vulkan no vuelve a tocar una textura hasta que el fence del cruce dice que ya salió.
//
//   vulkan026              comprueba bit a bit cada formato
//   vulkan026 --costo      mide cuánto le quita a la GPU del juego
//   vulkan026 --sin-esperar  lo mismo sin la espera al dibujo: tiene que salir mal
//   --debug                con las capas de validación de los dos lados
#include "adapters/d3d12/data_formats.h"
#include "adapters/d3d12_cross_adapter/frame_transport.h"
#include "common/handle.h"

#include <d3d12sdklayers.h>
#include <dxgi1_6.h>
#include <vulkan/vulkan.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <functional>

namespace {

constexpr UINT kWidth = 3440, kHeight = 1440;
constexpr ImageSize kScreen{kWidth, kHeight}, kData{1720, 720};
constexpr std::size_t kSlots = 3, kBuffers = 3;
using Bytes = std::vector<BYTE>;
using Clock = std::chrono::steady_clock;

const uint32_t kVert[] =
#include "pantalla.vert.inc"
    ;
const uint32_t kLoad[] =
#include "carga.frag.inc"
    ;
const uint32_t kDepth[] =
#include "profundidad.frag.inc"
    ;

void vk(VkResult r, const char* what) {
    if (r != VK_SUCCESS) throw std::runtime_error(std::string(what) + " -> VkResult " + std::to_string(r));
}
#define VK(expression) vk((expression), #expression)

// El fence del cruce es privado en el plugin; el prototipo lo toma sin cambiarlo.
template <auto Member>
struct Peek {
    friend ID3D12Fence* readyFence(FrameTransport& t) { return (t.*Member).Get(); }
};
ID3D12Fence* readyFence(FrameTransport& t);
template struct Peek<&FrameTransport::readyOnGame_>;

// ---------------------------------------------------------- Vulkan

bool breakWait = false;  // --sin-esperar: a propósito mal, para ver que la comparación lo nota
int validationErrors = 0;
VKAPI_ATTR VkBool32 VKAPI_CALL onMessage(VkDebugUtilsMessageSeverityFlagBitsEXT, VkDebugUtilsMessageTypeFlagsEXT, const VkDebugUtilsMessengerCallbackDataEXT* d, void*) {
    if (++validationErrors <= 12) std::printf("Vulkan: %.400s\n", d->pMessage);
    return VK_FALSE;
}

struct Image {
    VkImage image = VK_NULL_HANDLE;
    VkDeviceMemory memory = VK_NULL_HANDLE;
    VkImageView view = VK_NULL_HANDLE;
    VkFormat format = VK_FORMAT_UNDEFINED;
    VkImageAspectFlags aspect = VK_IMAGE_ASPECT_COLOR_BIT;
    ImageSize size;
};
struct Buffer {
    VkBuffer buffer = VK_NULL_HANDLE;
    VkDeviceMemory memory = VK_NULL_HANDLE;
    BYTE* data = nullptr;
};
struct Wait {
    VkSemaphore semaphore;
    uint64_t value;
};

// Prototipo: lo creado vive hasta el final del proceso.
class Vulkan {
public:
    explicit Vulkan(bool debug) {
        VkApplicationInfo app{VK_STRUCTURE_TYPE_APPLICATION_INFO};
        app.apiVersion = VK_API_VERSION_1_3;
        const char* layers[] = {"VK_LAYER_KHRONOS_validation"};
        const char* extensions[] = {VK_EXT_DEBUG_UTILS_EXTENSION_NAME};
        VkDebugUtilsMessengerCreateInfoEXT messenger{VK_STRUCTURE_TYPE_DEBUG_UTILS_MESSENGER_CREATE_INFO_EXT};
        messenger.messageSeverity = VK_DEBUG_UTILS_MESSAGE_SEVERITY_ERROR_BIT_EXT;
        messenger.messageType = VK_DEBUG_UTILS_MESSAGE_TYPE_VALIDATION_BIT_EXT;
        messenger.pfnUserCallback = onMessage;
        VkInstanceCreateInfo ci{VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO};
        ci.pApplicationInfo = &app;
        if (debug) ci.enabledLayerCount = ci.enabledExtensionCount = 1, ci.ppEnabledLayerNames = layers, ci.ppEnabledExtensionNames = extensions;
        VK(vkCreateInstance(&ci, nullptr, &instance_));
        if (debug) {
            VkDebugUtilsMessengerEXT made;
            VK(load<PFN_vkCreateDebugUtilsMessengerEXT>("vkCreateDebugUtilsMessengerEXT")(instance_, &messenger, nullptr, &made));
        }
        uint32_t n = 8;
        VkPhysicalDevice all[8];
        vkEnumeratePhysicalDevices(instance_, &n, all);
        for (uint32_t i = 0; i < n; ++i) {
            VkPhysicalDeviceProperties p;
            vkGetPhysicalDeviceProperties(all[i], &p);
            if (p.vendorID == 0x10DE) gpu_ = all[i], period_ = p.limits.timestampPeriod;
        }
        if (!gpu_) throw std::runtime_error("no hay GPU NVIDIA en Vulkan");
        VkPhysicalDeviceIDProperties id{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_ID_PROPERTIES};
        VkPhysicalDeviceProperties2 p2{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PROPERTIES_2, &id};
        vkGetPhysicalDeviceProperties2(gpu_, &p2);
        std::memcpy(&luid, id.deviceLUID, sizeof(luid));

        const float priority = 1;
        VkDeviceQueueCreateInfo q{VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO};  // la familia 0 dibuja en NVIDIA
        q.queueCount = 1;
        q.pQueuePriorities = &priority;
        VkPhysicalDeviceVulkan13Features f13{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_3_FEATURES};
        f13.dynamicRendering = f13.synchronization2 = VK_TRUE;
        VkPhysicalDeviceVulkan12Features f12{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_2_FEATURES, &f13};
        f12.timelineSemaphore = VK_TRUE;
        const char* deviceExtensions[] = {VK_KHR_EXTERNAL_MEMORY_WIN32_EXTENSION_NAME, VK_KHR_EXTERNAL_SEMAPHORE_WIN32_EXTENSION_NAME};
        VkDeviceCreateInfo dc{VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO, &f12};
        dc.queueCreateInfoCount = 1;
        dc.pQueueCreateInfos = &q;
        dc.enabledExtensionCount = 2;
        dc.ppEnabledExtensionNames = deviceExtensions;
        VK(vkCreateDevice(gpu_, &dc, nullptr, &device));
        vkGetDeviceQueue(device, 0, 0, &queue);
        VkCommandPoolCreateInfo pc{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO, nullptr, VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT, 0};
        VK(vkCreateCommandPool(device, &pc, nullptr, &pool_));
        VkPushConstantRange range{VK_SHADER_STAGE_FRAGMENT_BIT, 0, 8};
        VkPipelineLayoutCreateInfo lc{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
        lc.pushConstantRangeCount = 1;
        lc.pPushConstantRanges = &range;
        VK(vkCreatePipelineLayout(device, &lc, nullptr, &layout_));
    }

    // Qué dice el driver de importar esto, antes de intentarlo.
    bool canImport(VkFormat f, VkImageUsageFlags usage) const {
        VkPhysicalDeviceExternalImageFormatInfo external{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_EXTERNAL_IMAGE_FORMAT_INFO, nullptr, VK_EXTERNAL_MEMORY_HANDLE_TYPE_D3D12_RESOURCE_BIT};
        VkPhysicalDeviceImageFormatInfo2 info{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_IMAGE_FORMAT_INFO_2, &external, f, VK_IMAGE_TYPE_2D, VK_IMAGE_TILING_OPTIMAL, usage, 0};
        VkExternalImageFormatProperties properties{VK_STRUCTURE_TYPE_EXTERNAL_IMAGE_FORMAT_PROPERTIES};
        VkImageFormatProperties2 out{VK_STRUCTURE_TYPE_IMAGE_FORMAT_PROPERTIES_2, &properties};
        return vkGetPhysicalDeviceImageFormatProperties2(gpu_, &info, &out) == VK_SUCCESS &&
               (properties.externalMemoryProperties.externalMemoryFeatures & VK_EXTERNAL_MEMORY_FEATURE_IMPORTABLE_BIT);
    }
    bool canImportFences() const {
        VkSemaphoreTypeCreateInfo type{VK_STRUCTURE_TYPE_SEMAPHORE_TYPE_CREATE_INFO, nullptr, VK_SEMAPHORE_TYPE_TIMELINE};
        VkPhysicalDeviceExternalSemaphoreInfo info{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_EXTERNAL_SEMAPHORE_INFO, &type, VK_EXTERNAL_SEMAPHORE_HANDLE_TYPE_D3D12_FENCE_BIT};
        VkExternalSemaphoreProperties out{VK_STRUCTURE_TYPE_EXTERNAL_SEMAPHORE_PROPERTIES};
        vkGetPhysicalDeviceExternalSemaphoreProperties(gpu_, &info, &out);
        return out.externalSemaphoreFeatures & VK_EXTERNAL_SEMAPHORE_FEATURE_IMPORTABLE_BIT;
    }

    // d3d12: la textura que respalda la imagen; vacío la hace propia de Vulkan.
    Image image(VkFormat format, ImageSize size, VkImageUsageFlags usage, ID3D12Device* owner = nullptr, ID3D12Resource* d3d12 = nullptr,
                VkImageAspectFlags aspect = VK_IMAGE_ASPECT_COLOR_BIT) {
        Image out;
        out.format = format;
        out.size = size;
        out.aspect = aspect;
        VkExternalMemoryImageCreateInfo external{VK_STRUCTURE_TYPE_EXTERNAL_MEMORY_IMAGE_CREATE_INFO, nullptr, VK_EXTERNAL_MEMORY_HANDLE_TYPE_D3D12_RESOURCE_BIT};
        VkImageCreateInfo ci{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO, d3d12 ? &external : nullptr, 0, VK_IMAGE_TYPE_2D, format, {size.width, size.height, 1}, 1, 1,
                             VK_SAMPLE_COUNT_1_BIT, VK_IMAGE_TILING_OPTIMAL, usage};
        VK(vkCreateImage(device, &ci, nullptr, &out.image));
        VkMemoryRequirements need;
        vkGetImageMemoryRequirements(device, out.image, &need);
        VkMemoryDedicatedAllocateInfo dedicated{VK_STRUCTURE_TYPE_MEMORY_DEDICATED_ALLOCATE_INFO, nullptr, out.image};
        VkImportMemoryWin32HandleInfoKHR import{VK_STRUCTURE_TYPE_IMPORT_MEMORY_WIN32_HANDLE_INFO_KHR, &dedicated, VK_EXTERNAL_MEMORY_HANDLE_TYPE_D3D12_RESOURCE_BIT};
        Handle handle;
        uint32_t types = need.memoryTypeBits;
        if (d3d12) {
            HANDLE h = nullptr;
            HR(owner->CreateSharedHandle(d3d12, nullptr, GENERIC_ALL, nullptr, &h));
            handle = Handle(h);
            VkMemoryWin32HandlePropertiesKHR p{VK_STRUCTURE_TYPE_MEMORY_WIN32_HANDLE_PROPERTIES_KHR};
            VK(deviceFunction<PFN_vkGetMemoryWin32HandlePropertiesKHR>("vkGetMemoryWin32HandlePropertiesKHR")(device, import.handleType, h, &p));
            types &= p.memoryTypeBits;
            import.handle = h;
        }
        VkMemoryAllocateInfo ai{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO, d3d12 ? static_cast<const void*>(&import) : &dedicated, need.size, memoryType(types, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT)};
        VK(vkAllocateMemory(device, &ai, nullptr, &out.memory));
        VK(vkBindImageMemory(device, out.image, out.memory, 0));
        if (usage & (VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT)) {
            VkImageViewCreateInfo vc{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO, nullptr, 0, out.image, VK_IMAGE_VIEW_TYPE_2D, format, {}, {aspect, 0, 1, 0, 1}};
            VK(vkCreateImageView(device, &vc, nullptr, &out.view));
        }
        return out;
    }
    void destroy(Image& i) {
        vkDeviceWaitIdle(device);
        if (i.view) vkDestroyImageView(device, i.view, nullptr);
        vkDestroyImage(device, i.image, nullptr);
        vkFreeMemory(device, i.memory, nullptr);
        i = {};
    }
    Buffer buffer(VkDeviceSize bytes, bool local) {
        Buffer b;
        VkBufferCreateInfo ci{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO, nullptr, 0, bytes, VK_BUFFER_USAGE_TRANSFER_SRC_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT};
        VK(vkCreateBuffer(device, &ci, nullptr, &b.buffer));
        VkMemoryRequirements need;
        vkGetBufferMemoryRequirements(device, b.buffer, &need);
        VkMemoryAllocateInfo ai{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO, nullptr, need.size,
                                memoryType(need.memoryTypeBits, local ? VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT
                                                                      : VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT | VK_MEMORY_PROPERTY_HOST_CACHED_BIT)};
        VK(vkAllocateMemory(device, &ai, nullptr, &b.memory));
        VK(vkBindBufferMemory(device, b.buffer, b.memory, 0));
        if (!local) VK(vkMapMemory(device, b.memory, 0, VK_WHOLE_SIZE, 0, reinterpret_cast<void**>(&b.data)));
        return b;
    }
    VkSemaphore import(ID3D12Device* owner, ID3D12Fence* fence) {
        VkSemaphoreTypeCreateInfo type{VK_STRUCTURE_TYPE_SEMAPHORE_TYPE_CREATE_INFO, nullptr, VK_SEMAPHORE_TYPE_TIMELINE};
        VkSemaphoreCreateInfo ci{VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO, &type};
        VkSemaphore s;
        VK(vkCreateSemaphore(device, &ci, nullptr, &s));
        HANDLE h = nullptr;
        HR(owner->CreateSharedHandle(fence, nullptr, GENERIC_ALL, nullptr, &h));
        const Handle handle(h);
        VkImportSemaphoreWin32HandleInfoKHR info{VK_STRUCTURE_TYPE_IMPORT_SEMAPHORE_WIN32_HANDLE_INFO_KHR, nullptr, s, 0, VK_EXTERNAL_SEMAPHORE_HANDLE_TYPE_D3D12_FENCE_BIT, h};
        VK(deviceFunction<PFN_vkImportSemaphoreWin32HandleKHR>("vkImportSemaphoreWin32HandleKHR")(device, &info));
        return s;
    }
    VkSemaphore timeline() {
        VkSemaphoreTypeCreateInfo type{VK_STRUCTURE_TYPE_SEMAPHORE_TYPE_CREATE_INFO, nullptr, VK_SEMAPHORE_TYPE_TIMELINE};
        VkSemaphoreCreateInfo ci{VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO, &type};
        VkSemaphore s;
        VK(vkCreateSemaphore(device, &ci, nullptr, &s));
        return s;
    }
    void waitFor(VkSemaphore s, uint64_t value) const {
        VkSemaphoreWaitInfo w{VK_STRUCTURE_TYPE_SEMAPHORE_WAIT_INFO, nullptr, 0, 1, &s, &value};
        VK(vkWaitSemaphores(device, &w, 5'000'000'000));
    }

    VkCommandBuffer list() {
        VkCommandBufferAllocateInfo ai{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO, nullptr, pool_, VK_COMMAND_BUFFER_LEVEL_PRIMARY, 1};
        VkCommandBuffer c;
        VK(vkAllocateCommandBuffers(device, &ai, &c));
        return c;
    }
    static void begin(VkCommandBuffer c) {
        VkCommandBufferBeginInfo bi{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO, nullptr, VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT};
        VK(vkBeginCommandBuffer(c, &bi));
    }
    void submit(VkCommandBuffer c, const std::vector<Wait>& waits, const std::vector<Wait>& signals) {
        VK(vkEndCommandBuffer(c));
        const auto infos = [](const std::vector<Wait>& from) {
            std::vector<VkSemaphoreSubmitInfo> to;
            for (const Wait& w : from) to.push_back({VK_STRUCTURE_TYPE_SEMAPHORE_SUBMIT_INFO, nullptr, w.semaphore, w.value, VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT});
            return to;
        };
        const auto w = infos(waits), s = infos(signals);
        VkCommandBufferSubmitInfo ci{VK_STRUCTURE_TYPE_COMMAND_BUFFER_SUBMIT_INFO, nullptr, c};
        VkSubmitInfo2 si{VK_STRUCTURE_TYPE_SUBMIT_INFO_2, nullptr, 0, static_cast<uint32_t>(w.size()), w.data(), 1, &ci, static_cast<uint32_t>(s.size()), s.data()};
        VK(vkQueueSubmit2(queue, 1, &si, VK_NULL_HANDLE));
    }
    // Barrera completa. Con external, la imagen pasa de DirectX 12 a Vulkan (in) o al revés.
    static void barrier(VkCommandBuffer c, const Image& i, VkImageLayout from, VkImageLayout to, uint32_t fromFamily = VK_QUEUE_FAMILY_IGNORED, uint32_t toFamily = VK_QUEUE_FAMILY_IGNORED) {
        VkImageMemoryBarrier2 b{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2, nullptr, VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT, VK_ACCESS_2_MEMORY_WRITE_BIT, VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT,
                                VK_ACCESS_2_MEMORY_READ_BIT | VK_ACCESS_2_MEMORY_WRITE_BIT, from, to, fromFamily, toFamily, i.image, {i.aspect, 0, 1, 0, 1}};
        if (i.format == VK_FORMAT_D32_SFLOAT_S8_UINT || i.format == VK_FORMAT_D24_UNORM_S8_UINT) b.subresourceRange.aspectMask |= VK_IMAGE_ASPECT_STENCIL_BIT;
        VkDependencyInfo d{VK_STRUCTURE_TYPE_DEPENDENCY_INFO};
        d.imageMemoryBarrierCount = 1;
        d.pImageMemoryBarriers = &b;
        vkCmdPipelineBarrier2(c, &d);
    }
    static void toD3D12(VkCommandBuffer c, const Image& i, VkImageLayout from) { barrier(c, i, from, VK_IMAGE_LAYOUT_GENERAL, 0, VK_QUEUE_FAMILY_EXTERNAL); }
    static void bufferBarrier(VkCommandBuffer c) {
        VkMemoryBarrier2 b{VK_STRUCTURE_TYPE_MEMORY_BARRIER_2, nullptr, VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT, VK_ACCESS_2_MEMORY_WRITE_BIT, VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT,
                           VK_ACCESS_2_MEMORY_READ_BIT | VK_ACCESS_2_MEMORY_WRITE_BIT};
        VkDependencyInfo d{VK_STRUCTURE_TYPE_DEPENDENCY_INFO};
        d.memoryBarrierCount = 1;
        d.pMemoryBarriers = &b;
        vkCmdPipelineBarrier2(c, &d);
    }
    static VkBufferImageCopy whole(const Image& i) { return {0, 0, 0, {i.aspect, 0, 0, 1}, {}, {i.size.width, i.size.height, 1}}; }

    VkPipeline pipeline(const uint32_t* fragment, std::size_t bytes, VkFormat color, VkFormat depth, bool stencil) {
        const auto module = [&](const uint32_t* code, std::size_t size) {
            VkShaderModuleCreateInfo ci{VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO, nullptr, 0, size, code};
            VkShaderModule m;
            VK(vkCreateShaderModule(device, &ci, nullptr, &m));
            return m;
        };
        VkPipelineShaderStageCreateInfo stages[2]{};
        for (auto& s : stages) s.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, s.pName = "main";
        stages[0].stage = VK_SHADER_STAGE_VERTEX_BIT, stages[0].module = module(kVert, sizeof(kVert));
        stages[1].stage = VK_SHADER_STAGE_FRAGMENT_BIT, stages[1].module = module(fragment, bytes);
        VkPipelineVertexInputStateCreateInfo vi{VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO};
        VkPipelineInputAssemblyStateCreateInfo ia{VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO, nullptr, 0, VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST};
        VkPipelineViewportStateCreateInfo vp{VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO, nullptr, 0, 1, nullptr, 1};
        VkPipelineRasterizationStateCreateInfo rs{VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO};
        rs.lineWidth = 1;
        VkPipelineMultisampleStateCreateInfo ms{VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO, nullptr, 0, VK_SAMPLE_COUNT_1_BIT};
        VkPipelineDepthStencilStateCreateInfo ds{VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO};
        ds.depthTestEnable = ds.depthWriteEnable = depth != VK_FORMAT_UNDEFINED;
        ds.depthCompareOp = VK_COMPARE_OP_ALWAYS;
        VkPipelineColorBlendAttachmentState ba{};
        ba.colorWriteMask = 15;
        VkPipelineColorBlendStateCreateInfo cb{VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO};
        cb.attachmentCount = color != VK_FORMAT_UNDEFINED;
        cb.pAttachments = &ba;
        const VkDynamicState states[] = {VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR};
        VkPipelineDynamicStateCreateInfo dy{VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO, nullptr, 0, 2, states};
        VkPipelineRenderingCreateInfo rendering{VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO};
        rendering.colorAttachmentCount = cb.attachmentCount;
        rendering.pColorAttachmentFormats = &color;
        rendering.depthAttachmentFormat = depth;
        rendering.stencilAttachmentFormat = stencil ? depth : VK_FORMAT_UNDEFINED;
        VkGraphicsPipelineCreateInfo ci{VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO, &rendering, 0, 2, stages, &vi, &ia, nullptr, &vp, &rs, &ms, &ds, &cb, &dy, layout_};
        VkPipeline p;
        VK(vkCreateGraphicsPipelines(device, nullptr, 1, &ci, nullptr, &p));
        return p;
    }
    // Un triángulo que cubre la imagen; queda en ATTACHMENT_OPTIMAL.
    void draw(VkCommandBuffer c, VkPipeline p, const Image& to, uint32_t frame, uint32_t loops, bool stencil = false) const {
        const bool depth = to.aspect == VK_IMAGE_ASPECT_DEPTH_BIT;
        barrier(c, to, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_ATTACHMENT_OPTIMAL);
        VkRenderingAttachmentInfo a{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO, nullptr, to.view, VK_IMAGE_LAYOUT_ATTACHMENT_OPTIMAL};
        a.loadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
        a.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
        const VkRect2D area{{}, {to.size.width, to.size.height}};
        VkRenderingInfo r{VK_STRUCTURE_TYPE_RENDERING_INFO, nullptr, 0, area, 1};
        r.colorAttachmentCount = !depth;
        r.pColorAttachments = &a;
        r.pDepthAttachment = depth ? &a : nullptr;
        r.pStencilAttachment = depth && stencil ? &a : nullptr;
        vkCmdBeginRendering(c, &r);
        vkCmdBindPipeline(c, VK_PIPELINE_BIND_POINT_GRAPHICS, p);
        const VkViewport v{0, 0, static_cast<float>(to.size.width), static_cast<float>(to.size.height), 0, 1};
        vkCmdSetViewport(c, 0, 1, &v);
        vkCmdSetScissor(c, 0, 1, &area);
        const uint32_t push[] = {frame, loops};
        vkCmdPushConstants(c, layout_, VK_SHADER_STAGE_FRAGMENT_BIT, 0, 8, push);
        vkCmdDraw(c, 3, 1, 0, 0);
        vkCmdEndRendering(c);
    }

    LUID luid{};
    VkDevice device = VK_NULL_HANDLE;
    VkQueue queue = VK_NULL_HANDLE;

private:
    template <class F>
    F load(const char* name) const { return reinterpret_cast<F>(vkGetInstanceProcAddr(instance_, name)); }
    template <class F>
    F deviceFunction(const char* name) const { return reinterpret_cast<F>(vkGetDeviceProcAddr(device, name)); }
    uint32_t memoryType(uint32_t bits, VkMemoryPropertyFlags wanted) const {
        VkPhysicalDeviceMemoryProperties m;
        vkGetPhysicalDeviceMemoryProperties(gpu_, &m);
        for (uint32_t i = 0; i < m.memoryTypeCount; ++i) {
            if (bits & (1u << i) && (m.memoryTypes[i].propertyFlags & wanted) == wanted) return i;
        }
        throw std::runtime_error("no hay memoria de Vulkan de ese tipo");
    }
    VkInstance instance_ = VK_NULL_HANDLE;
    VkPhysicalDevice gpu_ = VK_NULL_HANDLE;
    VkCommandPool pool_ = VK_NULL_HANDLE;
    VkPipelineLayout layout_ = VK_NULL_HANDLE;
    float period_ = 1;
};

// ---------------------------------------------------------- las dos GPUs en DirectX 12

struct Gpus {
    explicit Gpus(LUID vulkan) {
        ComPtr<IDXGIFactory4> factory;
        HR(CreateDXGIFactory2(0, IID_PPV_ARGS(&factory)));
        ComPtr<IDXGIAdapter1> adapter;
        for (UINT i = 0; factory->EnumAdapters1(i, &adapter) == S_OK; ++i) {
            DXGI_ADAPTER_DESC1 d{};
            HR(adapter->GetDesc1(&d));
            const bool same = d.AdapterLuid.LowPart == vulkan.LowPart && d.AdapterLuid.HighPart == vulkan.HighPart;
            if (same) HR(D3D12CreateDevice(adapter.Get(), D3D_FEATURE_LEVEL_12_0, IID_PPV_ARGS(&game)));
            else if (d.VendorId == 0x1002 && !output) HR(D3D12CreateDevice(adapter.Get(), D3D_FEATURE_LEVEL_12_0, IID_PPV_ARGS(&output)));
        }
        if (!game || !output) throw std::runtime_error("DirectX 12 no encuentra las dos GPUs");
        const D3D12_COMMAND_QUEUE_DESC qd{};
        HR(game->CreateCommandQueue(&qd, IID_PPV_ARGS(&bridge)));
        HR(output->CreateCommandQueue(&qd, IID_PPV_ARGS(&outputQueue)));
    }
    ComPtr<ID3D12Resource> shared(DXGI_FORMAT format, ImageSize size) const {
        D3D12_RESOURCE_DESC rd{};
        rd.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D;
        rd.Width = size.width;
        rd.Height = size.height;
        rd.DepthOrArraySize = rd.MipLevels = 1;
        rd.Format = format;
        rd.SampleDesc.Count = 1;
        rd.Flags = D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET | D3D12_RESOURCE_FLAG_ALLOW_SIMULTANEOUS_ACCESS;
        D3D12_HEAP_PROPERTIES heap{};
        heap.Type = D3D12_HEAP_TYPE_DEFAULT;
        ComPtr<ID3D12Resource> t;
        HR(game->CreateCommittedResource(&heap, D3D12_HEAP_FLAG_SHARED, &rd, D3D12_RESOURCE_STATE_COMMON, nullptr, IID_PPV_ARGS(&t)));
        return t;
    }
    ComPtr<ID3D12Device> game, output;
    ComPtr<ID3D12CommandQueue> bridge, outputQueue;
};

Bytes readBack(Gpus& g, ID3D12Resource* texture, ImageSize size, UINT pixelBytes) {
    const UINT row = size.width * pixelBytes, pitch = (row + 255) / 256 * 256;
    D3D12_RESOURCE_DESC d{};
    d.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
    d.Width = UINT64{pitch} * size.height;
    d.Height = d.DepthOrArraySize = d.MipLevels = 1;
    d.SampleDesc.Count = 1;
    d.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
    D3D12_HEAP_PROPERTIES heap{};
    heap.Type = D3D12_HEAP_TYPE_READBACK;
    ComPtr<ID3D12Resource> buffer;
    HR(g.output->CreateCommittedResource(&heap, D3D12_HEAP_FLAG_NONE, &d, D3D12_RESOURCE_STATE_COPY_DEST, nullptr, IID_PPV_ARGS(&buffer)));
    Commands c;
    c.create(g.output.Get(), D3D12_COMMAND_LIST_TYPE_DIRECT);
    c.begin();
    const D3D12_TEXTURE_COPY_LOCATION from{texture, D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX, {}};
    D3D12_TEXTURE_COPY_LOCATION to{buffer.Get(), D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT, {}};
    to.PlacedFootprint.Footprint = {texture->GetDesc().Format, size.width, size.height, 1, pitch};
    const D3D12_BOX box{0, 0, 0, size.width, size.height, 1};
    c.list->CopyTextureRegion(&to, 0, 0, 0, &from, &box);
    c.submit(g.outputQueue.Get());
    drainQueue(g.output.Get(), g.outputQueue.Get(), "lectura");
    Bytes out(std::size_t{row} * size.height);
    BYTE* data = nullptr;
    HR(buffer->Map(0, nullptr, reinterpret_cast<void**>(&data)));
    for (UINT y = 0; y < size.height; ++y) std::memcpy(&out[std::size_t{y} * row], data + std::size_t{y} * pitch, row);
    buffer->Unmap(0, nullptr);
    return out;
}

// ---------------------------------------------------------- el puente

struct DepthKind {
    VkFormat format;
    bool stencil;
    DataFormat data;
    VkFormat color;  // la misma cuenta de bits, para la textura compartida
};

// Lo que sería la salida del plugin para un juego de Vulkan. El juego dibuja en color[i] y deja profundidad y vectores
// en texturas compartidas; present() se las entrega al cruce del plugin.
class Output {
public:
    Output(Vulkan& v, Gpus& g, VkFormat vkColor, DXGI_FORMAT color, const DepthKind& depth, VkFormat vkMotion, DXGI_FORMAT motion) : v_(v), g_(g) {
        constexpr VkImageUsageFlags kUsage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT;
        for (std::size_t i = 0; i < kBuffers; ++i) {
            d3dColor_[i] = g.shared(color, kScreen);
            d3dDepth_[i] = g.shared(dxgiOf(depth.data), kData);
            d3dMotion_[i] = g.shared(motion, kData);
            this->color[i] = v.image(vkColor, kScreen, kUsage, g.game.Get(), d3dColor_[i].Get());
            this->depth[i] = v.image(depth.color, kData, kUsage, g.game.Get(), d3dDepth_[i].Get());
            this->motion[i] = v.image(vkMotion, kData, kUsage, g.game.Get(), d3dMotion_[i].Get());
            lists_[i].create(g.game.Get(), D3D12_COMMAND_LIST_TYPE_DIRECT);
        }
        game_ = std::make_unique<GameQueue>(g.bridge.Get());
        frames = std::make_shared<OutputFrames>(g.output.Get(), color, kScreen, 1);
        inputs_.reset(kScreen, color);
        std::vector<ID3D12Resource*> buffers;
        for (auto& b : d3dColor_) buffers.push_back(b.Get());
        transport = std::make_unique<FrameTransport>(*game_, frames, buffers, inputs_, kSlots);
        HR(g.game->CreateFence(0, D3D12_FENCE_FLAG_SHARED, IID_PPV_ARGS(&drawn_)));
        drawn = v.import(g.game.Get(), drawn_.Get());
        sent = v.import(g.game.Get(), readyFence(*transport));
        HR(g.game->CreateFence(0, D3D12_FENCE_FLAG_SHARED, IID_PPV_ARGS(&captured_)));
        captured = v.import(g.game.Get(), captured_.Get());
    }
    ~Output() {
        vkDeviceWaitIdle(v_.device);
        game_->drain();
        transport->drain();
        for (auto* set : {&color, &depth, &motion}) {
            for (Image& i : *set) v_.destroy(i);
        }
        for (VkSemaphore s : {drawn, sent, captured}) vkDestroySemaphore(v_.device, s, nullptr);
    }

    std::size_t current() const { return static_cast<std::size_t>(frame_ % kBuffers); }
    // Lo que Vulkan espera antes de tocar las texturas de este turno.
    std::vector<Wait> free() const {
        std::vector<Wait> w;
        if (sentAt_[current()]) w.push_back({sent, sentAt_[current()] * 4});  // cuatro partes por frame (FrameTransport::kParts)
        if (capturedAt_[current()]) w.push_back({captured, capturedAt_[current()]});
        return w;
    }
    std::vector<Wait> done() const { return {{drawn, frame_ + 1}}; }

    // Después de mandar el frame a Vulkan. false: no había lugar y este frame no cruza.
    bool present(bool withData, bool bridgeCopy = true) {
        const std::size_t i = current();
        const UINT64 value = ++frame_;
        std::size_t slot = 0;
        while (slot < kSlots && slotSeq_[slot] > transport->released()) ++slot;
        sentAt_[i] = capturedAt_[i] = 0;
        if (slot == kSlots) return false;
        if (!breakWait) HR(g_.bridge->Wait(drawn_.Get(), value));
        if (withData) {
            InputTextures t;
            t.list = lists_[i].list.Get();
            t.depth = d3dDepth_[i].Get();
            t.motion = d3dMotion_[i].Get();
            t.render = kData;
            if (!inputs_.accept(g_.game.Get(), t)) throw std::runtime_error("el plugin no aceptó los datos");
            if (const UINT64 busy = inputs_.busyUntil()) transport->holdGameUntilSent(busy);
            if (listAt_[i]) HR(captured_->SetEventOnCompletion(listAt_[i], nullptr));
            lists_[i].begin();
            inputs_.record(t);
            if (bridgeCopy) lists_[i].submit(g_.bridge.Get());
            else HR(lists_[i].list->Close());
            HR(g_.bridge->Signal(captured_.Get(), value));
            capturedAt_[i] = listAt_[i] = value;
        }
        const UINT64 seq = ++seq_;
        game_->markDrawn(seq);
        const FramePacket packet{static_cast<UINT>(i), inputs_.take()};
        transport->send(slot, packet, seq);
        if (packet.inputs) inputs_.markSent(seq);
        sentAt_[i] = slotSeq_[slot] = seq;
        transport->receive(slot, seq, 0, seq);
        return true;
    }
    void waitReceived() const { HR(frames->received()->SetEventOnCompletion(seq_, nullptr)); }

    std::array<Image, kBuffers> color, depth, motion;
    std::shared_ptr<OutputFrames> frames;
    std::unique_ptr<FrameTransport> transport;
    VkSemaphore drawn, sent, captured;

private:
    Vulkan& v_;
    Gpus& g_;
    std::array<ComPtr<ID3D12Resource>, kBuffers> d3dColor_, d3dDepth_, d3dMotion_;
    std::array<Commands, kBuffers> lists_;
    std::unique_ptr<GameQueue> game_;
    GameInputs inputs_;
    ComPtr<ID3D12Fence> drawn_, captured_;
    std::array<UINT64, kBuffers> sentAt_{}, capturedAt_{}, listAt_{};
    std::array<UINT64, kSlots> slotSeq_{};
    UINT64 frame_ = 0, seq_ = 0;
};

// Copia la profundidad del juego a la textura compartida, pasando por un buffer: Vulkan no copia directo entre las dos.
void copyDepth(VkCommandBuffer c, const Image& from, const Image& to, VkBuffer through) {
    Vulkan::barrier(c, from, VK_IMAGE_LAYOUT_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);
    const auto a = Vulkan::whole(from), b = Vulkan::whole(to);
    vkCmdCopyImageToBuffer(c, from.image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, through, 1, &a);
    Vulkan::bufferBarrier(c);
    Vulkan::barrier(c, to, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
    vkCmdCopyBufferToImage(c, through, to.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &b);
    Vulkan::toD3D12(c, to, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
}

Bytes noise(ImageSize s, UINT seed, UINT pixelBytes) {
    Bytes p(std::size_t{s.width} * s.height * pixelBytes);
    UINT x = seed * 2654435761u + 1;
    for (std::size_t i = 0; i + 1 < p.size(); i += 2) {
        x ^= x << 13, x ^= x >> 17, x ^= x << 5;
        std::memcpy(&p[i], &x, 2);
    }
    return p;
}

bool compare(Vulkan& v, Gpus& g) {
    struct Case {
        const char* name;
        VkFormat vkColor;
        DXGI_FORMAT color;
        UINT colorBytes;
        DepthKind depth;
        UINT depthBytes;
        VkFormat vkMotion;
        DXGI_FORMAT motion;
        UINT motionBytes;
    };
    constexpr DepthKind d32{VK_FORMAT_D32_SFLOAT, false, DataFormat::R32Float, VK_FORMAT_R32_SFLOAT};
    constexpr DepthKind d32s8{VK_FORMAT_D32_SFLOAT_S8_UINT, true, DataFormat::R32Float, VK_FORMAT_R32_SFLOAT};
    constexpr DepthKind d16{VK_FORMAT_D16_UNORM, false, DataFormat::R16Unorm, VK_FORMAT_R16_UNORM};
    const Case cases[] = {
        {"BGRA8, D32, RG16F", VK_FORMAT_B8G8R8A8_UNORM, DXGI_FORMAT_B8G8R8A8_UNORM, 4, d32, 4, VK_FORMAT_R16G16_SFLOAT, DXGI_FORMAT_R16G16_FLOAT, 4},
        {"RGBA8, D32S8, RG16F", VK_FORMAT_R8G8B8A8_UNORM, DXGI_FORMAT_R8G8B8A8_UNORM, 4, d32s8, 4, VK_FORMAT_R16G16_SFLOAT, DXGI_FORMAT_R16G16_FLOAT, 4},
        {"RGB10A2, D16, RG32F", VK_FORMAT_A2B10G10R10_UNORM_PACK32, DXGI_FORMAT_R10G10B10A2_UNORM, 4, d16, 2, VK_FORMAT_R32G32_SFLOAT, DXGI_FORMAT_R32G32_FLOAT, 8},
        {"RGBA16F, D32S8, RGBA16F", VK_FORMAT_R16G16B16A16_SFLOAT, DXGI_FORMAT_R16G16B16A16_FLOAT, 8, d32s8, 4, VK_FORMAT_R16G16B16A16_SFLOAT, DXGI_FORMAT_R16G16B16A16_FLOAT, 8},
        // El juego puede pedir la salida en sRGB; en DirectX 12 esa textura se crea sin sRGB.
        {"BGRA8 sRGB, D32, RG16F", VK_FORMAT_B8G8R8A8_SRGB, DXGI_FORMAT_B8G8R8A8_UNORM, 4, d32, 4, VK_FORMAT_R16G16_SFLOAT, DXGI_FORMAT_R16G16_FLOAT, 4},
        {"RGBA8 sRGB, D32S8, RG16F", VK_FORMAT_R8G8B8A8_SRGB, DXGI_FORMAT_R8G8B8A8_UNORM, 4, d32s8, 4, VK_FORMAT_R16G16_SFLOAT, DXGI_FORMAT_R16G16_FLOAT, 4},
    };
    const Buffer upload = v.buffer(UINT64{kWidth} * kHeight * 8, false), uploadMotion = v.buffer(UINT64{kData.width} * kData.height * 8, false),
                 depthBack = v.buffer(UINT64{kData.width} * kData.height * 4, false);
    const VkCommandBuffer c = v.list();
    const VkSemaphore finished = v.timeline();
    uint64_t submitted = 0;
    bool ok = true;
    UINT seed = 0;
    for (const Case& k : cases) {
        const bool can = v.canImport(k.vkColor, VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT);
        Output out(v, g, k.vkColor, k.color, k.depth, k.vkMotion, k.motion);
        Image depth = v.image(k.depth.format, kData, VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT, nullptr, nullptr, VK_IMAGE_ASPECT_DEPTH_BIT);
        const VkPipeline drawDepth = v.pipeline(kDepth, sizeof(kDepth), VK_FORMAT_UNDEFINED, k.depth.format, k.depth.stencil);
        int goodColor = 0, goodDepth = 0, goodMotion = 0;
        constexpr int kTimes = 7;  // cada textura y cada slot, más de una vez
        for (int i = 0; i < kTimes; ++i) {
            const Bytes color = noise(kScreen, ++seed, k.colorBytes), motion = noise(kData, ++seed, k.motionBytes);
            std::memcpy(upload.data, color.data(), color.size());
            std::memcpy(uploadMotion.data, motion.data(), motion.size());
            const std::size_t at = out.current();
            Vulkan::begin(c);
            const auto copy = [&](const Buffer& from, const Image& to) {
                Vulkan::barrier(c, to, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
                const auto region = Vulkan::whole(to);
                vkCmdCopyBufferToImage(c, from.buffer, to.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &region);
                Vulkan::toD3D12(c, to, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
            };
            copy(upload, out.color[at]);
            copy(uploadMotion, out.motion[at]);
            v.draw(c, drawDepth, depth, ++seed, 0, k.depth.stencil);
            copyDepth(c, depth, out.depth[at], depthBack.buffer);
            auto signals = out.done();
            signals.push_back({finished, ++submitted});
            v.submit(c, out.free(), signals);
            if (!out.present(true)) throw std::runtime_error("no había lugar en el cruce");
            out.waitReceived();
            v.waitFor(finished, submitted);
            const FrameImages& got = (*out.frames)[0];
            const Bytes z(depthBack.data, depthBack.data + std::size_t{kData.width} * kData.height * k.depthBytes);
            goodColor += readBack(g, got.real.Get(), kScreen, k.colorBytes) == color;
            goodDepth += readBack(g, got.depth.Get(), kData, k.depthBytes) == z;
            goodMotion += readBack(g, got.motion.Get(), kData, k.motionBytes) == motion;
        }
        const bool good = goodColor == kTimes && goodDepth == kTimes && goodMotion == kTimes;
        std::printf("%s  %-25s color %d/%d, profundidad %d/%d, vectores %d/%d%s\n", good ? "bien" : "MAL ", k.name, goodColor, kTimes, goodDepth, kTimes, goodMotion, kTimes,
                    can ? "" : "  (el driver no anuncia que se pueda)");
        ok = ok && good;
        v.destroy(depth);
        vkDestroyPipeline(v.device, drawDepth, nullptr);
    }
    return ok;
}

// ---------------------------------------------------------- costo

// Copies: Vulkan copia los datos, pero solo cruza el color. Direct: cruzan, sin la copia de DirectX 12 en medio
// (el contenido no se mira; solo el tiempo). All: con esa copia, como en compare().
enum class Mode { Own, Shared, Color, Copies, Direct, All };
constexpr std::size_t kModes = 6;

// Un juego que no para: dos frames en vuelo, sin límite. Devuelve fps.
double run(Vulkan& v, Gpus& g, Mode mode, uint32_t loops, double seconds, double& lostPercent) {
    constexpr DepthKind d32{VK_FORMAT_D32_SFLOAT, false, DataFormat::R32Float, VK_FORMAT_R32_SFLOAT};
    constexpr VkFormat kColor = VK_FORMAT_A2B10G10R10_UNORM_PACK32;
    Output out(v, g, kColor, DXGI_FORMAT_R10G10B10A2_UNORM, d32, VK_FORMAT_R16G16_SFLOAT, DXGI_FORMAT_R16G16_FLOAT);
    std::array<Image, kBuffers> own;
    for (Image& i : own) i = v.image(kColor, kScreen, VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT);
    Image depth = v.image(VK_FORMAT_D32_SFLOAT, kData, VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT, nullptr, nullptr, VK_IMAGE_ASPECT_DEPTH_BIT);
    Image motion = v.image(VK_FORMAT_R16G16_SFLOAT, kData, VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT);
    const Buffer through = v.buffer(UINT64{kData.width} * kData.height * 4, true);
    const VkPipeline load = v.pipeline(kLoad, sizeof(kLoad), kColor, VK_FORMAT_UNDEFINED, false), drawDepth = v.pipeline(kDepth, sizeof(kDepth), VK_FORMAT_UNDEFINED, VK_FORMAT_D32_SFLOAT, false),
                     drawMotion = v.pipeline(kLoad, sizeof(kLoad), VK_FORMAT_R16G16_SFLOAT, VK_FORMAT_UNDEFINED, false);
    const VkSemaphore finished = v.timeline();
    constexpr uint64_t kInFlight = 2;
    const VkCommandBuffer lists[] = {v.list(), v.list()};
    uint64_t n = 0, first = 0, lost = 0;
    auto start = Clock::now();
    const auto begin = start;
    for (;;) {
        const auto now = Clock::now();
        if (!first && now - begin > std::chrono::seconds(1)) first = n, start = now, lost = 0;  // sube el reloj de las GPUs
        if (first && now - start > std::chrono::duration<double>(seconds)) break;
        if (n >= kInFlight) v.waitFor(finished, n + 1 - kInFlight);
        const VkCommandBuffer c = lists[n % kInFlight];
        const std::size_t at = out.current();
        Vulkan::begin(c);
        // Igual en todos los modos, para que solo cambie lo que se mide.
        v.draw(c, drawDepth, depth, static_cast<uint32_t>(n), 0);
        v.draw(c, drawMotion, motion, static_cast<uint32_t>(n), 1);
        const Image& target = mode == Mode::Own ? own[n % kBuffers] : out.color[at];
        v.draw(c, load, target, static_cast<uint32_t>(n), loops);
        if (mode != Mode::Own) Vulkan::toD3D12(c, target, VK_IMAGE_LAYOUT_ATTACHMENT_OPTIMAL);
        if (mode >= Mode::Copies) {
            copyDepth(c, depth, out.depth[at], through.buffer);
            Vulkan::barrier(c, motion, VK_IMAGE_LAYOUT_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);
            Vulkan::barrier(c, out.motion[at], VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
            const VkImageCopy whole{{VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1}, {}, {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1}, {}, {kData.width, kData.height, 1}};
            vkCmdCopyImage(c, motion.image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, out.motion[at].image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &whole);
            Vulkan::toD3D12(c, out.motion[at], VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
        }
        ++n;
        const bool crosses = mode >= Mode::Color;
        std::vector<Wait> signals = crosses ? out.done() : std::vector<Wait>{};
        signals.push_back({finished, n});
        v.submit(c, crosses ? out.free() : std::vector<Wait>{}, signals);
        if (crosses && !out.present(mode >= Mode::Direct, mode == Mode::All)) ++lost;
    }
    const double fps = static_cast<double>(n - first) / std::chrono::duration<double>(Clock::now() - start).count();
    vkDeviceWaitIdle(v.device);
    lostPercent = 100.0 * static_cast<double>(lost) / static_cast<double>(n - first);
    for (Image& i : own) v.destroy(i);
    v.destroy(depth);
    v.destroy(motion);
    for (VkPipeline p : {load, drawDepth, drawMotion}) vkDestroyPipeline(v.device, p, nullptr);
    return fps;
}

void cost(Vulkan& v, Gpus& g, uint32_t loops) {
    constexpr const char* names[] = {"imagen propia de Vulkan", "imagen compartida, sin cruzar", "cruzando el color", "y Vulkan copia los datos", "y los datos cruzan", "y otra copia en DirectX 12"};
    std::array<std::vector<double>, kModes> fps;
    std::array<double, kModes> lost{};
    for (int round = 0; round < 3; ++round) {
        for (std::size_t i = 0; i < kModes; ++i) {
            const std::size_t m = (i + static_cast<std::size_t>(round) * 2) % kModes;
            fps[m].push_back(run(v, g, static_cast<Mode>(m), loops, 2, lost[m]));
        }
    }
    const auto median = [](std::vector<double> x) { std::sort(x.begin(), x.end()); return x[x.size() / 2]; };
    const double base = 1000 / median(fps[0]);
    for (std::size_t m = 0; m < kModes; ++m) {
        const double ms = 1000 / median(fps[m]);
        std::printf("%-30s %6.1f fps  %6.3f ms  %+.3f ms   no cruzaron %2.0f%%   corridas:", names[m], 1000 / ms, ms, ms - base, lost[m]);
        for (double f : fps[m]) std::printf(" %.1f", f);
        std::printf("\n");
    }
}

std::size_t errors(ID3D12Device* device, const char* who) {
    ComPtr<ID3D12InfoQueue> info;
    if (FAILED(device->QueryInterface(IID_PPV_ARGS(&info)))) return 0;
    std::size_t bad = 0;
    for (UINT64 i = 0; i < info->GetNumStoredMessages(); ++i) {
        SIZE_T size = 0;
        info->GetMessage(i, nullptr, &size);
        std::vector<char> bytes(size);
        auto* m = reinterpret_cast<D3D12_MESSAGE*>(bytes.data());
        if (FAILED(info->GetMessage(i, m, &size)) || m->Severity > D3D12_MESSAGE_SEVERITY_ERROR) continue;
        if (++bad <= 6) std::printf("%s: %s\n", who, m->pDescription);
    }
    std::printf("%s: capa de depuración, %zu errores\n", who, bad);
    return bad;
}

}  // namespace

int main(int argc, char** argv) {
    SetConsoleOutputCP(CP_UTF8);
    setvbuf(stdout, nullptr, _IONBF, 0);
    bool debug = false, measure = false;
    uint32_t loops = 0;
    for (int i = 1; i < argc; ++i) {
        if (!std::strcmp(argv[i], "--debug")) debug = true;
        else if (!std::strcmp(argv[i], "--costo")) measure = true;
        else if (!std::strcmp(argv[i], "--sin-esperar")) breakWait = true;
        else if (!std::strcmp(argv[i], "--vueltas") && i + 1 < argc) loops = static_cast<uint32_t>(std::atoi(argv[++i]));
    }
    try {
        if (ComPtr<ID3D12Debug> layer; debug && SUCCEEDED(D3D12GetDebugInterface(IID_PPV_ARGS(&layer)))) layer->EnableDebugLayer();
        Vulkan v(debug);
        Gpus g(v.luid);
        std::printf("fence de DirectX 12 como semáforo de Vulkan: %s\n", v.canImportFences() ? "sí" : "el driver no lo anuncia");
        bool ok = true;
        if (measure) cost(v, g, loops ? loops : 300);
        else ok = compare(v, g);
        if (debug) {
            std::printf("Vulkan: %d errores de validación\n", validationErrors);
            ok = !errors(g.game.Get(), "GPU del juego") && !errors(g.output.Get(), "GPU que presenta") && !validationErrors && ok;
        }
        return ok ? 0 : 1;
    } catch (const std::exception& e) {
        std::printf("ERROR: %s\n", e.what());
        return 1;
    }
}
