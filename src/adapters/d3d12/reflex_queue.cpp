#include "adapters/d3d12/reflex_queue.h"

#include "common/log.h"

namespace {

// De nvapi.h y nvapi_interface.h de NVIDIA (MIT). Solo lo que se usa.
constexpr unsigned kInitialize = 0x0150e828, kNotifyOutOfBandCommandQueue = 0x03d6e8cb;
constexpr int kOk = 0, kOutOfBandPresent = 1;
using QueryInterface = void*(__cdecl*)(unsigned);
using Initialize = int(__cdecl*)();
using NotifyOutOfBandCommandQueue = int(__cdecl*)(ID3D12CommandQueue*, int);

}  // namespace

void tellReflexItPresents(ID3D12CommandQueue* queue) {
    const HMODULE dll = GetModuleHandleW(L"nvapi64.dll");  // el juego ya la cargó si usa Reflex
    const auto query = dll ? reinterpret_cast<QueryInterface>(reinterpret_cast<void*>(GetProcAddress(dll, "nvapi_QueryInterface"))) : nullptr;
    if (!query) return;
    const auto initialize = reinterpret_cast<Initialize>(query(kInitialize));
    const auto notify = reinterpret_cast<NotifyOutOfBandCommandQueue>(query(kNotifyOutOfBandCommandQueue));
    if (!initialize || !notify || initialize() != kOk) return;
    const int result = notify(queue, kOutOfBandPresent);
    if (result == kOk) logLine("Reflex knows which queue presents generated frames");
    else logLine("Reflex wasn't told which queue presents (NVAPI error %d): latency can go up when the game's GPU is at its limit", result);
}
