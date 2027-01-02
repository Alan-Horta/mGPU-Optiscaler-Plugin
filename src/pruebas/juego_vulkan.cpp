// Hace de juego de Vulkan: dibuja en la NVIDIA y presenta en la swapchain que le den.
//   juego_vulkan.exe [--plugin <dll>] [--datos] [--hudless] [--multi <2 a 6>] [--dlss] [--formato <bgra8|srgb|rgba8|10bits|hdr10|scrgb>]
//                    [--modo <fifo|mailbox|immediate>] [--imagenes <n>] [--grande] [--ciclos] [--ventana] [--carga <ms>] [--latencia <csv>]
//                    [--vulkan11] [--sin-stencil] [--amd] [--debug] [--fps <n>] [--seconds <s>]
// Con --amd dibuja en la AMD en vez de la NVIDIA.
// Con --version como primera opción, OptiScaler entra como version.dll en vez de dxgi.dll.
// Sin --plugin presenta por Vulkan normal; ahí se engancha OptiScaler si está en su carpeta como dxgi.dll. Con --plugin llama a la
// interfaz ffx como lo haría OptiScaler. --datos entrega profundidad, vectores y, con --hudless, la imagen sin interfaz.
// Con --dlss usa DLSS por las funciones NGX que OptiScaler exporta (FGInput=upscaler).
// --ciclos hace otra swapchain cada segundo, sin esperar a que la pidan; --ventana cambia el tamaño de la ventana y espera a que se la pidan.
// --carga son los milisegundos de trabajo por frame en su GPU. Con --latencia pinta el número de cada frame y anota cuándo empezó.
// Con --vulkan11 usa esa versión, como RDR2: lo más nuevo solo está como extensión. Sin límite de fps si --fps es 0.

#include "pruebas/menu_falso.h"
#include "pruebas/codigo_de_frame.h"
#include "pruebas/comun.h"
#include "pruebas/vulkan_comun.h"

#include <ffx_api.h>
#include <ffx_framegeneration.h>
#include <vk/ffx_api_vk.h>

#pragma warning(push, 0)
#include <nvsdk_ngx.h>
#include <nvsdk_ngx_defs.h>
#include <nvsdk_ngx_params.h>
#include <nvsdk_ngx_helpers_vk.h>
#pragma warning(pop)

#include <algorithm>
#include <chrono>
#include <functional>
#include <string>
#include <thread>

// Como los juegos: piden alto rendimiento.
extern "C" {
__declspec(dllexport) DWORD NvOptimusEnablement = 1;
__declspec(dllexport) int AmdPowerXpressRequestHighPerformance = 1;
}

namespace {

using Clock = std::chrono::steady_clock;
constexpr uint32_t kFramesInFlight = 2;
constexpr LONG kBarStep = 24;  // pixeles de salida por frame

struct Options {
    std::wstring plugin, latencyFile, format = L"bgra8", mode = L"mailbox";
    bool data = false, hudless = false, dlss = false, large = false, cycles = false, window = false, debug = false, old = false, amd = false, stencil = true, experimental = false;
    int multi = 0;
    uint32_t images = 3;
    double fps = 60, seconds = 10, gpuMs = 0;
};

struct ScreenFormat {
    VkFormat format;
    VkColorSpaceKHR space;
};
ScreenFormat screenFormat(const std::wstring& name) {
    if (name == L"bgra8") return {VK_FORMAT_B8G8R8A8_UNORM, VK_COLOR_SPACE_SRGB_NONLINEAR_KHR};
    if (name == L"srgb") return {VK_FORMAT_B8G8R8A8_SRGB, VK_COLOR_SPACE_SRGB_NONLINEAR_KHR};
    if (name == L"rgba8") return {VK_FORMAT_R8G8B8A8_UNORM, VK_COLOR_SPACE_SRGB_NONLINEAR_KHR};
    if (name == L"10bits") return {VK_FORMAT_A2B10G10R10_UNORM_PACK32, VK_COLOR_SPACE_SRGB_NONLINEAR_KHR};
    if (name == L"hdr10") return {VK_FORMAT_A2B10G10R10_UNORM_PACK32, VK_COLOR_SPACE_HDR10_ST2084_EXT};
    if (name == L"scrgb") return {VK_FORMAT_R16G16B16A16_SFLOAT, VK_COLOR_SPACE_EXTENDED_SRGB_LINEAR_EXT};
    throw std::runtime_error("formato desconocido");
}
VkFormat withoutSrgb(VkFormat f) { return f == VK_FORMAT_B8G8R8A8_SRGB ? VK_FORMAT_B8G8R8A8_UNORM : f; }

template <class F>
F function(HMODULE dll, const char* name) {
    const auto f = reinterpret_cast<F>(reinterpret_cast<void*>(GetProcAddress(dll, name)));
    if (!f) throw std::runtime_error(std::string("falta la función ") + name);
    return f;
}

// Lo que hace OptiScaler con el plugin (FSRFG_Vk.cpp), en lo que importa.
class PluginSide {
public:
    PluginSide(const std::wstring& path, TestVulkan& v, int multi, bool experimental) : v_(v) {
        dll_ = LoadLibraryW(path.c_str());
        if (!dll_) throw std::runtime_error("no se pudo cargar el plugin");
        create_ = function<PfnFfxCreateContext>(dll_, "ffxCreateContext");
        destroy_ = function<PfnFfxDestroyContext>(dll_, "ffxDestroyContext");
        configure_ = function<PfnFfxConfigure>(dll_, "ffxConfigure");
        dispatch_ = function<PfnFfxDispatch>(dll_, "ffxDispatch");
        query_ = function<PfnFfxQuery>(dll_, "ffxQuery");
        if (experimental) menu_.load(dll_, FakeMenu::Mode::Still, 2, false, 0, 0, true);
        if (multi) function<void (*)(uint32_t)>(dll_, "OptiFgSetGeneratedFrames")(static_cast<uint32_t>(multi) - 1);
    }
    VkSwapchainKHR createSwapchain(HWND window, const VkSwapchainCreateInfoKHR& info) {
        release();
        function<void (*)(void*)>(dll_, "OptiFgSetWindow")(window);
        VkSwapchainKHR made = VK_NULL_HANDLE;
        ffxCreateContextDescFrameGenerationSwapChainVK d{};
        d.header.type = FFX_API_CREATE_CONTEXT_DESC_TYPE_FGSWAPCHAIN_VK;
        d.physicalDevice = v_.gpu;
        d.device = v_.device;
        d.swapchain = &made;
        d.createInfo = info;
        d.gameQueue = {v_.queue, v_.family, nullptr};
        d.presentQueue = d.imageAcquireQueue = {v_.other, v_.otherFamily, nullptr};
        ffx(create_(&swapchain_, &d.header, nullptr), "ffxCreateContext, salida");
        functions.header.type = FFX_API_QUERY_DESC_TYPE_FGSWAPCHAIN_FUNCTIONS_VK;
        ffx(query_(&swapchain_, &functions.header), "ffxQuery");
        ffxCreateContextDescFrameGeneration g{};
        g.header.type = FFX_API_CREATE_CONTEXT_DESC_TYPE_FRAMEGENERATION;
        g.displaySize = {info.imageExtent.width, info.imageExtent.height};
        g.maxRenderSize = {info.imageExtent.width / 2, info.imageExtent.height / 2};
        g.flags = FFX_FRAMEGENERATION_ENABLE_DEPTH_INVERTED;
        ffx(create_(&generation_, &g.header, nullptr), "ffxCreateContext, generación");
        return made;
    }
    void release() {
        if (generation_) destroy_(&generation_, nullptr);
        if (!swapchain_) return;
        ffxDispatchDescFrameGenerationSwapChainWaitForPresentsVK wait{};
        wait.header.type = FFX_API_DISPATCH_DESC_TYPE_FGSWAPCHAIN_WAIT_FOR_PRESENTS_VK;
        dispatch_(&swapchain_, &wait.header);
        destroy_(&swapchain_, nullptr);
        functions.pOutDestroySwapchainFFXAPI(v_.device, VK_NULL_HANDLE, nullptr, nullptr);
    }
    // Las imágenes están en SHADER_READ_ONLY.
    void prepare(VkCommandBuffer c, uint64_t frame, const VulkanImage& depth, const VulkanImage& motion, const VulkanImage* hudless) {
        ffxConfigureDescFrameGeneration f{};
        f.header.type = FFX_API_CONFIGURE_DESC_TYPE_FRAMEGENERATION;
        f.frameID = frame;
        f.frameGenerationEnabled = true;
        if (hudless) f.HUDLessColor = resource(*hudless);
        ffx(configure_(&generation_, &f.header), "ffxConfigure");
        ffxDispatchDescFrameGenerationPrepare p{};
        p.header.type = FFX_API_DISPATCH_DESC_TYPE_FRAMEGENERATION_PREPARE;
        p.frameID = frame;
        p.commandList = c;
        p.renderSize = {depth.size.width, depth.size.height};
        p.motionVectorScale = {1, 1};
        p.cameraNear = 0.1f;
        p.cameraFar = 1000;
        p.cameraFovAngleVertical = 1;
        p.frameTimeDelta = 16;
        p.depth = resource(depth);
        p.motionVectors = resource(motion);
        ffx(dispatch_(&generation_, &p.header), "ffxDispatch");
    }

    ffxQueryDescSwapchainReplacementFunctionsVK functions{};

private:
    static void ffx(ffxReturnCode_t r, const char* what) {
        if (r != FFX_API_RETURN_OK) throw std::runtime_error(std::string(what) + " falló: " + std::to_string(r));
    }
    static FfxApiResource resource(const VulkanImage& i) {
        FfxApiResource r{};
        r.resource = i.image;
        r.state = FFX_API_RESOURCE_STATE_COMPUTE_READ;
        r.description.type = FFX_API_RESOURCE_TYPE_TEXTURE2D;
        r.description.format = ffxApiGetSurfaceFormatVK(i.format);
        r.description.width = i.size.width;
        r.description.height = i.size.height;
        r.description.depth = r.description.mipCount = 1;
        if (ffxApiIsDepthFormat(i.format)) r.description.usage |= FFX_API_RESOURCE_USAGE_DEPTHTARGET;
        if (ffxApiIsStencilFormat(i.format)) r.description.usage |= FFX_API_RESOURCE_USAGE_STENCILTARGET;
        return r;
    }
    FakeMenu menu_;
    TestVulkan& v_;
    HMODULE dll_ = nullptr;
    PfnFfxCreateContext create_ = nullptr;
    PfnFfxDestroyContext destroy_ = nullptr;
    PfnFfxConfigure configure_ = nullptr;
    PfnFfxDispatch dispatch_ = nullptr;
    PfnFfxQuery query_ = nullptr;
    ffxContext swapchain_ = nullptr, generation_ = nullptr;
};

const wchar_t* optiName = L"dxgi.dll";  // con qué nombre entra OptiScaler

// DLSS por NGX, como lo pide un juego.
class DlssSide {
public:
    DlssSide(TestVulkan& v, VkExtent2D render, VkExtent2D output) : render_(render), output_(output) {
        const HMODULE opti = GetModuleHandleW(optiName);
        using Init = NVSDK_NGX_Result (*)(const char*, NVSDK_NGX_EngineType, const char*, const wchar_t*, VkInstance, VkPhysicalDevice, VkDevice, PFN_vkGetInstanceProcAddr,
                                          PFN_vkGetDeviceProcAddr, NVSDK_NGX_Version, const NVSDK_NGX_FeatureCommonInfo*);
        ngx(function<Init>(opti, "NVSDK_NGX_VULKAN_Init_ProjectID_Ext")("a0f57b54-1daf-4934-90ae-c4035c19df04", NVSDK_NGX_ENGINE_TYPE_CUSTOM, "1.0", L".", v.instance, v.gpu, v.device,
                                                                         v.getInstance, v.vkGetDeviceProcAddr, NVSDK_NGX_Version_API, nullptr), "Init");
        ngx(function<NVSDK_NGX_Result (*)(NVSDK_NGX_Parameter**)>(opti, "NVSDK_NGX_VULKAN_GetCapabilityParameters")(&p_), "GetCapabilityParameters");
        createFeature_ = function<Create>(opti, "NVSDK_NGX_VULKAN_CreateFeature");
        evaluate_ = function<Evaluate>(opti, "NVSDK_NGX_VULKAN_EvaluateFeature");
        release_ = function<NVSDK_NGX_Result (*)(NVSDK_NGX_Handle*)>(opti, "NVSDK_NGX_VULKAN_ReleaseFeature");
    }
    void create(VkCommandBuffer c) {
        p_->Set(NVSDK_NGX_Parameter_CreationNodeMask, 1u);
        p_->Set(NVSDK_NGX_Parameter_VisibilityNodeMask, 1u);
        p_->Set(NVSDK_NGX_Parameter_Width, render_.width);
        p_->Set(NVSDK_NGX_Parameter_Height, render_.height);
        p_->Set(NVSDK_NGX_Parameter_OutWidth, output_.width);
        p_->Set(NVSDK_NGX_Parameter_OutHeight, output_.height);
        p_->Set(NVSDK_NGX_Parameter_PerfQualityValue, static_cast<int>(NVSDK_NGX_PerfQuality_Value_MaxPerf));
        p_->Set(NVSDK_NGX_Parameter_DLSS_Feature_Create_Flags, static_cast<int>(NVSDK_NGX_DLSS_Feature_Flags_MVLowRes | NVSDK_NGX_DLSS_Feature_Flags_DepthInverted | NVSDK_NGX_DLSS_Feature_Flags_AutoExposure));
        ngx(createFeature_(c, NVSDK_NGX_Feature_SuperSampling, p_, &feature_), "CreateFeature");
    }
    void evaluate(VkCommandBuffer c, const VulkanImage& color, const VulkanImage& depth, const VulkanImage& motion, const VulkanImage& output) {
        const auto of = [](const VulkanImage& i, bool write) {
            return NVSDK_NGX_Create_ImageView_Resource_VK(i.view, i.image, {i.aspect, 0, 1, 0, 1}, i.format, i.size.width, i.size.height, write);
        };
        NVSDK_NGX_Resource_VK r[] = {of(color, false), of(depth, false), of(motion, false), of(output, true)};
        p_->Set(NVSDK_NGX_Parameter_Color, static_cast<void*>(&r[0]));
        p_->Set(NVSDK_NGX_Parameter_Depth, static_cast<void*>(&r[1]));
        p_->Set(NVSDK_NGX_Parameter_MotionVectors, static_cast<void*>(&r[2]));
        p_->Set(NVSDK_NGX_Parameter_Output, static_cast<void*>(&r[3]));
        p_->Set(NVSDK_NGX_Parameter_Jitter_Offset_X, 0.0f);
        p_->Set(NVSDK_NGX_Parameter_Jitter_Offset_Y, 0.0f);
        p_->Set(NVSDK_NGX_Parameter_MV_Scale_X, 1.0f);
        p_->Set(NVSDK_NGX_Parameter_MV_Scale_Y, 1.0f);
        p_->Set(NVSDK_NGX_Parameter_Reset, 0);
        p_->Set(NVSDK_NGX_Parameter_DLSS_Render_Subrect_Dimensions_Width, render_.width);
        p_->Set(NVSDK_NGX_Parameter_DLSS_Render_Subrect_Dimensions_Height, render_.height);
        ngx(evaluate_(c, feature_, p_, nullptr), "EvaluateFeature");
    }
    void release() {
        if (feature_) release_(feature_);
        feature_ = nullptr;
    }

private:
    static void ngx(NVSDK_NGX_Result r, const char* what) {
        if (NVSDK_NGX_FAILED(r)) throw std::runtime_error(std::string("NGX ") + what + " falló");
    }
    using Create = NVSDK_NGX_Result (*)(VkCommandBuffer, NVSDK_NGX_Feature, NVSDK_NGX_Parameter*, NVSDK_NGX_Handle**);
    using Evaluate = NVSDK_NGX_Result (*)(VkCommandBuffer, const NVSDK_NGX_Handle*, const NVSDK_NGX_Parameter*, PFN_NVSDK_NGX_ProgressCallback);
    const VkExtent2D render_, output_;
    NVSDK_NGX_Parameter* p_ = nullptr;
    NVSDK_NGX_Handle* feature_ = nullptr;
    Create createFeature_ = nullptr;
    Evaluate evaluate_ = nullptr;
    NVSDK_NGX_Result (*release_)(NVSDK_NGX_Handle*) = nullptr;
};

class Game {
public:
    explicit Game(const Options& o) : o_(o), format_(screenFormat(o.format)), v_(setup(o)) {}

    int run() {
        std::printf("juego en: %s\n", v_.name.c_str());
        createWindow();
        if (!o_.plugin.empty()) plugin_ = std::make_unique<PluginSide>(o_.plugin, v_, o_.multi, o_.experimental);
        for (Turn& t : turns_) t.list = v_.list(), t.done = v_.fence(true), t.acquired = v_.semaphore();
        createImages();
        createSwapchain();
        if (o_.dlss) createDlss();
        if (o_.gpuMs > 0) prepareLoad();
        play();
        VK(v_.vkDeviceWaitIdle(v_.device));
        if (dlss_) dlss_->release();
        destroySwapchain();
        writeLatency();
        std::printf("%u swapchains, la última de %ux%u\n", swapchains_, extent_.width, extent_.height);
        if (o_.debug) std::printf("Vulkan: capa de validación activa, %d errores\n", TestVulkan::errors());
        return TestVulkan::errors() ? 1 : 0;
    }

private:
    struct Turn {  // cada frame que el juego lleva a la vez
        VkCommandBuffer list;
        VkFence done;
        VkSemaphore acquired;
        VulkanImage color, depth, motion, output;
    };
    static TestVulkan::Setup setup(const Options& o) {
        TestVulkan::Setup s;
        s.debug = o.debug;
        s.window = true;
        s.old = o.old;
        if (o.amd) s.vendor = 0x1002;
        if (!o.plugin.empty()) {  // lo que OptiScaler agrega por vulkan_requirements.ini
            s.ownQueue = s.timeline = true;
            s.extensions = {VK_KHR_EXTERNAL_MEMORY_WIN32_EXTENSION_NAME, VK_KHR_EXTERNAL_SEMAPHORE_WIN32_EXTENSION_NAME};
        }
        return s;
    }
    static LRESULT CALLBACK windowProc(HWND w, UINT m, WPARAM wp, LPARAM lp) { return m == WM_CLOSE ? 0 : DefWindowProcW(w, m, wp, lp); }

    void createWindow() {
        SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
        size_ = o_.large ? VkExtent2D{static_cast<uint32_t>(GetSystemMetrics(SM_CXSCREEN)), static_cast<uint32_t>(GetSystemMetrics(SM_CYSCREEN))} : VkExtent2D{1280, 720};
        WNDCLASSW wc{};
        wc.lpfnWndProc = windowProc;
        wc.hInstance = GetModuleHandleW(nullptr);
        wc.lpszClassName = L"juego_vulkan";
        RegisterClassW(&wc);
        window_ = CreateWindowExW(0, wc.lpszClassName, L"juego_vulkan", WS_POPUP | WS_VISIBLE, 0, 0, static_cast<int>(size_.width), static_cast<int>(size_.height), nullptr, nullptr, wc.hInstance, nullptr);
        if (!window_) throw std::runtime_error("no se pudo crear la ventana");
        const VkWin32SurfaceCreateInfoKHR ci{VK_STRUCTURE_TYPE_WIN32_SURFACE_CREATE_INFO_KHR, nullptr, 0, wc.hInstance, window_};
        VK(v_.vkCreateWin32SurfaceKHR(v_.instance, &ci, nullptr, &surface_));
        VkBool32 can = VK_FALSE;
        VK(v_.vkGetPhysicalDeviceSurfaceSupportKHR(v_.gpu, v_.family, surface_, &can));
        if (!can) throw std::runtime_error("esa GPU no puede presentar en esta ventana");
    }

    // Al tamaño más grande: con otro se usa solo una parte.
    void createImages() {
        const VkExtent2D render{size_.width / 2, size_.height / 2};
        constexpr VkImageUsageFlags kRead = VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_SAMPLED_BIT;
        for (Turn& t : turns_) {
            t.color = v_.image(VK_FORMAT_R16G16B16A16_SFLOAT, render, VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | kRead);
            t.depth = v_.image(o_.stencil ? VK_FORMAT_D32_SFLOAT_S8_UINT : VK_FORMAT_D32_SFLOAT, render, VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT | kRead);  // como RDR2
            t.motion = v_.image(VK_FORMAT_R16G16_SFLOAT, render, VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | kRead);
            t.output = v_.image(o_.dlss ? VK_FORMAT_R16G16B16A16_SFLOAT : withoutSrgb(format_.format), size_,
                                VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT | (o_.dlss ? VK_IMAGE_USAGE_STORAGE_BIT : 0u) | kRead);
        }
    }

    void createSwapchain() {
        VkSurfaceCapabilitiesKHR caps;
        VK(v_.vkGetPhysicalDeviceSurfaceCapabilitiesKHR(v_.gpu, surface_, &caps));
        extent_ = caps.currentExtent;
        const VkSwapchainKHR old = swapchain_;
        const std::vector<VkImageView> oldViews = std::exchange(views_, {});
        const std::vector<VkSemaphore> oldDrawn = std::exchange(drawn_, {});
        VkSwapchainCreateInfoKHR ci{VK_STRUCTURE_TYPE_SWAPCHAIN_CREATE_INFO_KHR};
        ci.surface = surface_;
        ci.minImageCount = o_.images;
        ci.imageFormat = format_.format;
        ci.imageColorSpace = format_.space;
        ci.imageExtent = extent_;
        ci.imageArrayLayers = 1;
        ci.imageUsage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
        ci.preTransform = VK_SURFACE_TRANSFORM_IDENTITY_BIT_KHR;
        ci.compositeAlpha = VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR;
        ci.presentMode = o_.mode == L"fifo" ? VK_PRESENT_MODE_FIFO_KHR : o_.mode == L"immediate" ? VK_PRESENT_MODE_IMMEDIATE_KHR : VK_PRESENT_MODE_MAILBOX_KHR;
        ci.clipped = VK_TRUE;
        ci.oldSwapchain = old;
        if (plugin_) swapchain_ = plugin_->createSwapchain(window_, ci);
        else VK(v_.vkCreateSwapchainKHR(v_.device, &ci, nullptr, &swapchain_));
        // Como muchos juegos, lo viejo se destruye después de crear lo nuevo.
        for (VkImageView view : oldViews) v_.vkDestroyImageView(v_.device, view, nullptr);
        for (VkSemaphore s : oldDrawn) v_.vkDestroySemaphore(v_.device, s, nullptr);
        if (old && !plugin_) v_.vkDestroySwapchainKHR(v_.device, old, nullptr);
        ++swapchains_;

        const auto images = plugin_ ? plugin_->functions.pOutGetSwapchainImagesKHR : v_.vkGetSwapchainImagesKHR;
        uint32_t n = 0;
        VK(images(v_.device, swapchain_, &n, nullptr));
        screen_.resize(n);
        VK(images(v_.device, swapchain_, &n, screen_.data()));
        for (VkImage i : screen_) views_.push_back(v_.view(i, format_.format)), drawn_.push_back(v_.semaphore());
        if (format_.space == VK_COLOR_SPACE_HDR10_ST2084_EXT) {
            const VkHdrMetadataEXT m{VK_STRUCTURE_TYPE_HDR_METADATA_EXT, nullptr, {0.708f, 0.292f}, {0.17f, 0.797f}, {0.131f, 0.046f}, {0.3127f, 0.329f}, 1000, 0.001f, 1000, 400};
            (plugin_ ? plugin_->functions.pOutSetHdrMetadataEXT : v_.vkSetHdrMetadataEXT)(v_.device, 1, &swapchain_, &m);
        }
    }
    void destroySwapchain() {
        for (VkImageView view : views_) v_.vkDestroyImageView(v_.device, view, nullptr);
        if (plugin_) plugin_->release();
        else v_.vkDestroySwapchainKHR(v_.device, swapchain_, nullptr);
    }

    void createDlss() {
        dlss_ = std::make_unique<DlssSide>(v_, turns_[0].color.size, turns_[0].output.size);
        once([&](VkCommandBuffer c) { dlss_->create(c); });
    }
    void once(const std::function<void(VkCommandBuffer)>& record) {
        const VkCommandBuffer c = v_.list();
        v_.begin(c);
        record(c);
        v_.submit(c);
        VK(v_.vkDeviceWaitIdle(v_.device));
    }

    // Trabajo para la GPU del juego: copias entre dos imágenes suyas, tantas como quepan en gpuMs.
    void prepareLoad() {
        for (auto& i : load_) i = v_.image(VK_FORMAT_R16G16B16A16_SFLOAT, {3440, 1440}, VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_SAMPLED_BIT);
        once([&](VkCommandBuffer c) {
            for (auto& i : load_) v_.barrier(c, i, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_GENERAL);
        });
        double perCopy = 0;
        for (int round = 0; round < 20; ++round) {  // las primeras suben el reloj de la GPU
            const auto start = Clock::now();
            once([&](VkCommandBuffer c) { loadGpu(c, 200); });
            perCopy = std::chrono::duration<double, std::milli>(Clock::now() - start).count() / 200;
        }
        copies_ = static_cast<unsigned>(o_.gpuMs / perCopy);
        std::printf("carga de %.1f ms: %u copias de %.3f ms\n", o_.gpuMs, copies_, perCopy);
    }
    void loadGpu(VkCommandBuffer c, unsigned copies) {
        const VkImageCopy whole{{VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1}, {}, {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1}, {}, {3440, 1440, 1}};
        for (unsigned i = 0; i < copies; ++i) {
            v_.vkCmdCopyImage(c, load_[0].image, VK_IMAGE_LAYOUT_GENERAL, load_[1].image, VK_IMAGE_LAYOUT_GENERAL, 1, &whole);
            v_.barrier(c, load_[1], VK_IMAGE_LAYOUT_GENERAL, VK_IMAGE_LAYOUT_GENERAL);
        }
    }

    // Una barra que cruza un fondo a cuadros quieto. Los vectores van en pixeles de render, del frame actual al anterior.
    void drawScene(VkCommandBuffer c, Turn& t) {
        const LONG w = static_cast<LONG>(t.color.size.width), h = static_cast<LONG>(t.color.size.height), step = kBarStep / 2, previous = bar_;
        bar_ += step;
        if (bar_ > w) bar_ = -8 * step;
        const VulkanRect bar{bar_, h / 5, 80, h * 3 / 5, {}};
        const auto with = [&](float a, float b = 0, float d = 0) {
            VulkanRect r = bar;
            r.value[0] = a, r.value[1] = b, r.value[2] = d, r.value[3] = 1;
            return r;
        };
        std::vector<VulkanRect> scene{{0, 0, w, h, {0.12f, 0.16f, 0.22f, 1}}};
        for (LONG y = 0; y < h; y += 80)
            for (LONG x = 0; x < w; x += 160) scene.push_back({x + (y / 80 % 2) * 80, y, 80, 80, {0.25f, 0.3f, 0.38f, 1}});
        scene.push_back(with(1, 0.55f, 0.1f));
        for (VulkanImage* i : {&t.color, &t.depth, &t.motion}) v_.barrier(c, *i, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_ATTACHMENT_OPTIMAL);
        v_.draw(c, t.color, scene);
        v_.draw(c, t.depth, {{0, 0, w, h, {0.05f}}, with(0.8f)});
        v_.draw(c, t.motion, {{0, 0, w, h, {}}, with(static_cast<float>(previous - bar_))});
        for (VulkanImage* i : {&t.color, &t.depth, &t.motion}) v_.barrier(c, *i, VK_IMAGE_LAYOUT_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
    }

    void blit(VkCommandBuffer c, const VulkanImage& from, VkImage to, VkExtent2D size) const {
        const auto corner = [](VkExtent2D e) { return VkOffset3D{static_cast<int32_t>(e.width), static_cast<int32_t>(e.height), 1}; };
        const VkImageBlit r{{VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1}, {{}, corner(from.size)}, {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1}, {{}, corner(size)}};
        v_.vkCmdBlitImage(c, from.image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, to, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &r, VK_FILTER_NEAREST);
    }

    // De la escena a la pantalla, con la interfaz encima.
    void drawScreen(VkCommandBuffer c, Turn& t, uint32_t index) {
        VulkanImage screen;
        screen.image = screen_[index];
        screen.view = views_[index];
        screen.format = format_.format;
        screen.size = extent_;
        constexpr auto kSource = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, kTarget = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, kRead = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                       kDraw = VK_IMAGE_LAYOUT_ATTACHMENT_OPTIMAL;
        if (dlss_) {
            v_.barrier(c, t.output, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_GENERAL);
            dlss_->evaluate(c, t.color, t.depth, t.motion, t.output);
            v_.barrier(c, t.output, VK_IMAGE_LAYOUT_GENERAL, kSource);
        } else {
            v_.barrier(c, t.color, kRead, kSource);
            v_.barrier(c, t.output, VK_IMAGE_LAYOUT_UNDEFINED, kTarget);
            blit(c, t.color, t.output.image, t.output.size);
            v_.barrier(c, t.output, kTarget, kSource);
        }
        v_.barrier(c, screen, VK_IMAGE_LAYOUT_UNDEFINED, kTarget);
        blit(c, t.output, screen.image, screen.size);
        v_.barrier(c, screen, kTarget, kDraw);
        std::vector<VulkanRect> ui{{60, 60, 400, 40, {0.1f, 0.9f, 0.3f, 1}}};
        if (!o_.latencyFile.empty()) {
            const auto rect = [](const RECT& r, float v) { return VulkanRect{r.left, r.top, r.right - r.left, r.bottom - r.top, {v, v, v, 1}}; };
            ui.push_back(rect(FrameCode::area(), 0));
            for (const RECT& r : FrameCode::white(static_cast<unsigned>(frame_ % FrameCode::kCount))) ui.push_back(rect(r, 1));
        }
        v_.draw(c, screen, ui);
        v_.barrier(c, screen, kDraw, VK_IMAGE_LAYOUT_PRESENT_SRC_KHR);
        if (plugin_ && o_.data) {
            // La salida mide lo que la pantalla solo si la ventana no cambió.
            const bool hudless = o_.hudless && frame_ % 50 && extent_.width == t.output.size.width && extent_.height == t.output.size.height;
            v_.barrier(c, t.output, kSource, kRead);
            plugin_->prepare(c, frame_, t.depth, t.motion, hudless ? &t.output : nullptr);
        }
    }

    // false si hay que hacer otra swapchain.
    bool frame() {
        Turn& t = turns_[frame_ % kFramesInFlight];
        VK(v_.vkWaitForFences(v_.device, 1, &t.done, VK_TRUE, 5'000'000'000));
        uint32_t index = 0;
        const VkResult got = (plugin_ ? plugin_->functions.pOutAcquireNextImageKHR : v_.vkAcquireNextImageKHR)(v_.device, swapchain_, UINT64_MAX, t.acquired, VK_NULL_HANDLE, &index);
        if (got == VK_ERROR_OUT_OF_DATE_KHR) return false;
        if (got != VK_SUBOPTIMAL_KHR) VK(got);
        ++frame_;
        started_.push_back(now());
        VK(v_.vkResetFences(v_.device, 1, &t.done));
        VK(v_.vkResetCommandBuffer(t.list, 0));
        v_.begin(t.list);
        loadGpu(t.list, copies_);
        drawScene(t.list, t);
        drawScreen(t.list, t, index);
        v_.submit(t.list, {t.acquired}, {drawn_[index]}, t.done);
        VkPresentInfoKHR p{VK_STRUCTURE_TYPE_PRESENT_INFO_KHR, nullptr, 1, &drawn_[index], 1, &swapchain_, &index};
        const VkResult shown = (plugin_ ? plugin_->functions.pOutQueuePresentKHR : v_.vkQueuePresentKHR)(v_.queue, &p);
        if (shown == VK_ERROR_OUT_OF_DATE_KHR || shown == VK_SUBOPTIMAL_KHR) return false;
        VK(shown);
        return true;
    }

    void play() {
        const auto start = Clock::now();
        const auto elapsed = [&] { return std::chrono::duration<double>(Clock::now() - start).count(); };
        unsigned second = 0;
        double longest = 0, last = 0;
        while (elapsed() < o_.seconds) {
            MSG msg;
            while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) DispatchMessageW(&msg);
            bool renew = false;
            if (const auto s = static_cast<unsigned>(elapsed()); s != second) {
                second = s;
                renew = o_.cycles;
                if (o_.cycles || o_.window) {
                    const bool reduced = s % 2;
                    SetWindowPos(window_, nullptr, 0, 0, static_cast<int>(reduced ? 960 : size_.width), static_cast<int>(reduced ? 540 : size_.height), SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
                }
            }
            if (!renew) renew = !frame();
            if (renew) {
                VK(v_.vkDeviceWaitIdle(v_.device));
                // El semáforo pudo quedar señalado si se pidió imagen y no se presentó.
                createSwapchain();
            }
            if (o_.fps > 0) std::this_thread::sleep_until(start + std::chrono::duration_cast<Clock::duration>(std::chrono::duration<double>(frame_ / o_.fps)));
            const double at = elapsed();
            if (last > 0) longest = std::max(longest, at - last);
            last = at;
        }
        std::printf("%llu frames, %.1f fps, el más largo %.1f ms\n", frame_, static_cast<double>(frame_) / elapsed(), longest * 1000);
    }

    static double now() {
        LARGE_INTEGER t, f;
        QueryPerformanceCounter(&t);
        QueryPerformanceFrequency(&f);
        return static_cast<double>(t.QuadPart) * 1000 / static_cast<double>(f.QuadPart);
    }
    void writeLatency() const {
        if (o_.latencyFile.empty()) return;
        FILE* file = nullptr;
        if (_wfopen_s(&file, o_.latencyFile.c_str(), L"w") || !file) throw std::runtime_error("no se pudo escribir el CSV");
        std::fprintf(file, "frame,ms\n");
        for (std::size_t i = 0; i < started_.size(); ++i) std::fprintf(file, "%zu,%.4f\n", i + 1, started_[i]);
        std::fclose(file);
    }

    const Options o_;
    const ScreenFormat format_;
    TestVulkan v_;
    std::unique_ptr<PluginSide> plugin_;
    std::unique_ptr<DlssSide> dlss_;
    HWND window_ = nullptr;
    VkSurfaceKHR surface_ = VK_NULL_HANDLE;
    VkSwapchainKHR swapchain_ = VK_NULL_HANDLE;
    VkExtent2D size_{}, extent_{};
    std::vector<VkImage> screen_;
    std::vector<VkImageView> views_;
    std::vector<VkSemaphore> drawn_;
    Turn turns_[kFramesInFlight]{};
    VulkanImage load_[2];
    unsigned copies_ = 0, swapchains_ = 0;
    LONG bar_ = 0;
    uint64_t frame_ = 0;
    std::vector<double> started_;
};

}  // namespace

int wmain(int argc, wchar_t** argv) try {
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    if (argc > 1 && !std::wcscmp(argv[1], L"--version")) optiName = L"version.dll", --argc, ++argv;
    if (argc > 1 && !std::wcscmp(argv[1], L"--winmm")) optiName = L"winmm.dll", --argc, ++argv;
    LoadLibraryW(optiName);  // OptiScaler, si está: antes que Vulkan, como cuando el juego la importa
    LoadLibraryW(L"xinput9_1_0.dll");  // como los juegos con control; en la carpeta puede haber un envoltorio
    Options o;
    for (int i = 1; i < argc; ++i) {
        const std::wstring a = argv[i];
        const auto value = [&] {
            if (++i >= argc) throw std::runtime_error("falta el valor de una opción");
            return std::wstring(argv[i]);
        };
        if (a == L"--plugin") o.plugin = value();
        else if (a == L"--datos") o.data = true;
        else if (a == L"--hudless") o.hudless = true;
        else if (a == L"--dlss") o.dlss = true;
        else if (a == L"--multi") o.multi = std::stoi(value());
        else if (a == L"--formato") o.format = value();
        else if (a == L"--modo") o.mode = value();
        else if (a == L"--imagenes") o.images = static_cast<uint32_t>(std::stoi(value()));
        else if (a == L"--grande") o.large = true;
        else if (a == L"--ciclos") o.cycles = true;
        else if (a == L"--ventana") o.window = true;
        else if (a == L"--carga") o.gpuMs = std::stod(value());
        else if (a == L"--latencia") o.latencyFile = value();
        else if (a == L"--debug") o.debug = true;
        else if (a == L"--vulkan11") o.old = true;
        else if (a == L"--sin-stencil") o.stencil = false;
        else if (a == L"--amd") o.amd = true;
        else if (a == L"--experimental") o.experimental = true;  // el monitor en la GPU del juego
        else if (a == L"--fps") o.fps = std::stod(value());
        else if (a == L"--seconds") o.seconds = std::stod(value());
        else throw std::runtime_error("opción desconocida");
    }
    return Game(o).run();
} catch (const std::exception& e) {
    std::printf("ERROR: %s\n", e.what());
    return 1;
}
