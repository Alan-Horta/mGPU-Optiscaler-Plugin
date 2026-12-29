#include "support.h"

#include <cstdarg>
#include <cstdio>
#include <mutex>

namespace {

std::wstring logPath() {
    HMODULE self = nullptr;
    GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                       reinterpret_cast<LPCWSTR>(&logPath), &self);
    std::wstring path(32768, L'\0');
    path.resize(GetModuleFileNameW(self, path.data(), static_cast<DWORD>(path.size())));
    return path.substr(0, path.find_last_of(L"\\/") + 1) + L"mgpu-xefg.log";
}

}  // namespace

void check(HRESULT hr, const char* what) {
    if (SUCCEEDED(hr)) return;
    char code[16];
    std::snprintf(code, sizeof(code), "0x%08lX", static_cast<unsigned long>(hr));
    throw HrError(hr, std::string(what) + " -> " + code);
}

void logLine(const char* format, ...) {
    static std::mutex mutex;
    static FILE* file = nullptr;  // sin destructor: el sistema lo cierra al terminar el proceso
    std::lock_guard lock(mutex);
    if (!file) file = _wfsopen(logPath().c_str(), L"w", _SH_DENYWR);
    if (!file) return;
    SYSTEMTIME t;
    GetLocalTime(&t);
    std::fprintf(file, "%02u:%02u:%02u.%03u  ", t.wHour, t.wMinute, t.wSecond, t.wMilliseconds);
    va_list args;
    va_start(args, format);
    std::vfprintf(file, format, args);
    va_end(args);
    std::fputc('\n', file);
    std::fflush(file);
}

Handle makeEvent(bool manualReset) {
    Handle h(CreateEventW(nullptr, manualReset, FALSE, nullptr));
    if (!h) throw HrError(HRESULT_FROM_WIN32(GetLastError()), "CreateEvent");
    return h;
}

bool sameLuid(LUID a, LUID b) { return a.LowPart == b.LowPart && a.HighPart == b.HighPart; }

UINT64 completed(ID3D12Fence* fence) {
    const UINT64 value = fence->GetCompletedValue();
    if (value == UINT64_MAX) throw HrError(DXGI_ERROR_DEVICE_REMOVED, "fence perdido: la GPU se reinició");
    return value;
}

void drain(ID3D12Device* device, ID3D12CommandQueue* queue, const char* name) {
    ComPtr<ID3D12Fence> fence;
    HR(device->CreateFence(0, D3D12_FENCE_FLAG_NONE, IID_PPV_ARGS(&fence)));
    HR(queue->Signal(fence.Get(), 1));
    const Handle done = makeEvent(true);
    HR(fence->SetEventOnCompletion(1, done.get()));
    if (WaitForSingleObject(done.get(), 5000) != WAIT_OBJECT_0) {
        throw HrError(DXGI_ERROR_DEVICE_HUNG, std::string("no terminó en 5 s: ") + name);
    }
}

void Commands::create(ID3D12Device* device, D3D12_COMMAND_LIST_TYPE type) {
    HR(device->CreateCommandAllocator(type, IID_PPV_ARGS(&allocator)));
    HR(device->CreateCommandList(0, type, allocator.Get(), nullptr, IID_PPV_ARGS(&list)));
    HR(list->Close());
}

void Commands::begin() {
    HR(allocator->Reset());
    HR(list->Reset(allocator.Get(), nullptr));
}

void Commands::submit(ID3D12CommandQueue* queue) {
    HR(list->Close());
    ID3D12CommandList* lists[] = {list.Get()};
    queue->ExecuteCommandLists(1, lists);
}
