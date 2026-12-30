// Lo que el juego dibuja con Vulkan se lee igual desde DirectX 12: copia cada tipo de imagen que puede llegar y compara pixel por pixel.
#include "adapters/vulkan/formats.h"
#include "adapters/vulkan/vulkan_input_copier.h"
#include "pruebas/vulkan_comun.h"

#include <cmath>
#include <functional>

namespace {

constexpr ImageSize kCopy{640, 360};  // más grande que lo que llega, como en el plugin
constexpr VkExtent2D kSizes[] = {{640, 360}, {427, 241}};
constexpr LONG kSquare = 7;

struct Case {
    const char* name;
    VkFormat game;
    DXGI_FORMAT copy;
    unsigned pixelBytes;
    bool depth, stencil;
    // El valor de un cuadro, y el primer componente del pixel copiado.
    std::function<float(const std::uint8_t*)> read;
};

float asFloat(const std::uint8_t* p) {
    float v;
    std::memcpy(&v, p, 4);
    return v;
}
float half(const std::uint8_t* p) {
    std::uint16_t h;
    std::memcpy(&h, p, 2);
    const int exponent = (h >> 10) & 31;
    const float m = static_cast<float>(h & 1023) / 1024;
    const float v = exponent ? std::ldexp(1 + m, exponent - 15) : std::ldexp(m, -14);
    return h & 0x8000 ? -v : v;
}
float unorm16(const std::uint8_t* p) {
    std::uint16_t v;
    std::memcpy(&v, p, 2);
    return static_cast<float>(v) / 65535;
}

const Case kCases[] = {
    {"profundidad D32 con stencil", VK_FORMAT_D32_SFLOAT_S8_UINT, DXGI_FORMAT_R32_FLOAT, 4, true, true, asFloat},
    {"profundidad D32", VK_FORMAT_D32_SFLOAT, DXGI_FORMAT_R32_FLOAT, 4, true, false, asFloat},
    {"profundidad D16", VK_FORMAT_D16_UNORM, DXGI_FORMAT_R16_UNORM, 2, true, false, unorm16},
    {"profundidad en R32", VK_FORMAT_R32_SFLOAT, DXGI_FORMAT_R32_FLOAT, 4, false, false, asFloat},
    {"vectores RG16", VK_FORMAT_R16G16_SFLOAT, DXGI_FORMAT_R16G16_FLOAT, 4, false, false, half},
    {"vectores RG32", VK_FORMAT_R32G32_SFLOAT, DXGI_FORMAT_R32G32_FLOAT, 8, false, false, asFloat},
    {"imagen RGBA8", VK_FORMAT_R8G8B8A8_UNORM, DXGI_FORMAT_R8G8B8A8_UNORM, 4, false, false, [](const std::uint8_t* p) { return p[0] / 255.0f; }},
    {"imagen de 10 bits", VK_FORMAT_A2B10G10R10_UNORM_PACK32, DXGI_FORMAT_R10G10B10A2_UNORM, 4, false, false,
     [](const std::uint8_t* p) {
         std::uint32_t v;
         std::memcpy(&v, p, 4);
         return static_cast<float>(v & 1023) / 1023;
     }},
};

// Distinto en cada cuadro y en cada ronda, de 0 a 1.
float valueAt(LONG x, LONG y, int round) { return static_cast<float>((x / kSquare * 37 + y / kSquare * 101 + round * 53) % 251) / 250; }

// Lee la textura con DirectX 12, en la misma GPU.
class Reader {
public:
    explicit Reader(ID3D12Device* device) : device_(device) {
        const D3D12_COMMAND_QUEUE_DESC qd{D3D12_COMMAND_LIST_TYPE_COPY};
        HR(device->CreateCommandQueue(&qd, IID_PPV_ARGS(&queue_)));
        HR(device->CreateCommandAllocator(qd.Type, IID_PPV_ARGS(&allocator_)));
        HR(device->CreateCommandList(0, qd.Type, allocator_.Get(), nullptr, IID_PPV_ARGS(&list_)));
        HR(list_->Close());
        HR(device->CreateFence(0, D3D12_FENCE_FLAG_NONE, IID_PPV_ARGS(&fence_)));
    }
    std::vector<std::uint8_t> read(ID3D12Resource* texture, UINT& pitch) {
        const D3D12_RESOURCE_DESC d = texture->GetDesc();
        D3D12_PLACED_SUBRESOURCE_FOOTPRINT layout{};
        UINT64 bytes = 0;
        device_->GetCopyableFootprints(&d, 0, 1, 0, &layout, nullptr, nullptr, &bytes);
        const D3D12_HEAP_PROPERTIES heap{D3D12_HEAP_TYPE_READBACK};
        D3D12_RESOURCE_DESC bd{};
        bd.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
        bd.Width = bytes;
        bd.Height = bd.DepthOrArraySize = bd.MipLevels = 1;
        bd.SampleDesc.Count = 1;
        bd.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
        ComPtr<ID3D12Resource> buffer;
        HR(device_->CreateCommittedResource(&heap, D3D12_HEAP_FLAG_NONE, &bd, D3D12_RESOURCE_STATE_COPY_DEST, nullptr, IID_PPV_ARGS(&buffer)));
        HR(allocator_->Reset());
        HR(list_->Reset(allocator_.Get(), nullptr));
        D3D12_TEXTURE_COPY_LOCATION to{buffer.Get(), D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT}, from{texture, D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX};
        to.PlacedFootprint = layout;
        list_->CopyTextureRegion(&to, 0, 0, 0, &from, nullptr);
        HR(list_->Close());
        ID3D12CommandList* lists[] = {list_.Get()};
        queue_->ExecuteCommandLists(1, lists);
        HR(queue_->Signal(fence_.Get(), ++value_));
        HR(fence_->SetEventOnCompletion(value_, nullptr));
        void* data = nullptr;
        HR(buffer->Map(0, nullptr, &data));
        std::vector<std::uint8_t> out(static_cast<const std::uint8_t*>(data), static_cast<const std::uint8_t*>(data) + bytes);
        buffer->Unmap(0, nullptr);
        pitch = layout.Footprint.RowPitch;
        return out;
    }

private:
    ComPtr<ID3D12Device> device_;
    ComPtr<ID3D12CommandQueue> queue_;
    ComPtr<ID3D12CommandAllocator> allocator_;
    ComPtr<ID3D12GraphicsCommandList> list_;
    ComPtr<ID3D12Fence> fence_;
    UINT64 value_ = 0;
};

int run() {
    TestVulkan::Setup setup;
    setup.debug = setup.timeline = true;
    setup.extensions = {VK_KHR_EXTERNAL_MEMORY_WIN32_EXTENSION_NAME, VK_KHR_EXTERNAL_SEMAPHORE_WIN32_EXTENSION_NAME};
    TestVulkan v(setup);
    const auto vulkan = std::make_shared<VulkanDevice>(v.gpu, v.device);
    ComPtr<IDXGIFactory4> factory;
    HR(CreateDXGIFactory2(0, IID_PPV_ARGS(&factory)));
    ComPtr<IDXGIAdapter1> adapter;
    HR(factory->EnumAdapterByLuid(vulkan->luid(), IID_PPV_ARGS(&adapter)));
    ComPtr<ID3D12Device> device;
    HR(D3D12CreateDevice(adapter.Get(), D3D_FEATURE_LEVEL_12_0, IID_PPV_ARGS(&device)));
    Reader reader(device.Get());
    const VkCommandBuffer list = v.list();

    int bad = 0;
    for (const Case& c : kCases) {
        VulkanInputCopier copier(vulkan, device, v.family);
        const ComPtr<ID3D12Resource> copy = copier.create(c.copy, kCopy);
        double worst = 0;
        std::size_t wrong = 0, different = 0;
        for (int round = 0; round < 4; ++round) {
            const VkExtent2D size = kSizes[round % 2];
            VulkanImage image = v.image(c.game, size, (c.depth ? VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT : VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT) |
                                                          VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_SAMPLED_BIT);
            std::vector<VulkanRect> squares;
            for (LONG y = 0; y < static_cast<LONG>(size.height); y += kSquare)
                for (LONG x = 0; x < static_cast<LONG>(size.width); x += kSquare) squares.push_back({x, y, kSquare, kSquare, {valueAt(x, y, round), 0, 0, 1}});
            v.begin(list);
            v.barrier(list, image, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_ATTACHMENT_OPTIMAL);
            v.draw(list, image, squares);
            v.barrier(list, image, VK_IMAGE_LAYOUT_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
            InputImage from;
            from.resource = image.image;
            from.format = c.copy;
            from.size = {size.width, size.height};
            from.state = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
            from.plain = true;
            from.depth = c.depth;
            from.stencil = c.stencil;
            copier.copy(list, copy.Get(), from);
            v.submit(list);
            VK(v.vkDeviceWaitIdle(v.device));
            UINT pitch = 0;
            const auto data = reader.read(copy.Get(), pitch);
            for (LONG y = 0; y < static_cast<LONG>(size.height); ++y)
                for (LONG x = 0; x < static_cast<LONG>(size.width); ++x) {
                    const float got = c.read(data.data() + std::size_t{pitch} * y + std::size_t{c.pixelBytes} * x);
                    const double error = std::abs(double{got} - valueAt(x, y, round));
                    worst = std::max(worst, error);
                    wrong += error > 0.003;
                    // La misma cuenta con otra ronda: si también "saliera bien", la prueba no serviría.
                    different += std::abs(double{got} - valueAt(x, y, round + 1)) > 0.003;
                }
            v.destroy(image);
        }
        const bool ok = !wrong && different > 1000;
        std::printf("%s  %-28s %zu pixeles mal, error máximo %.5f\n", ok ? "bien" : "MAL ", c.name, wrong, worst);
        bad += !ok;
    }
    const int errors = TestVulkan::errors();
    std::printf(bad || errors ? "%d casos mal, %d errores de Vulkan\n" : "todo bien\n", bad, errors);
    return bad || errors;
}

}  // namespace

int main() try {
    SetConsoleOutputCP(CP_UTF8);
    return run();
} catch (const std::exception& e) {
    std::printf("ERROR: %s\n", e.what());
    return 1;
}
