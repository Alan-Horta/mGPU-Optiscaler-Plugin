// Anota por qué se cierra un juego: diagnostico_cierre.asi va en OptiScaler\plugins y escribe diagnostico_cierre.log a su lado.
// Solo para buscar fallos: no se publica. Apunta las excepciones graves y quién cierra el proceso, con módulo + desplazamiento, y la
// primera llamada de D3D12 que deja perdida la GPU, con sus datos.

#include <windows.h>

#include <d3d12.h>
#include <wrl/client.h>

#include <detours/detours.h>

#include <atomic>
#include <cstdarg>
#include <cstdio>
#include <string>

namespace {

HANDLE gLog = INVALID_HANDLE_VALUE;
std::atomic_int gNoted = 0;
using TerminateFn = LONG(NTAPI*)(HANDLE, LONG);
TerminateFn gTerminate = nullptr;

void note(const char* format, ...) {
    char text[600];
    va_list args;
    va_start(args, format);
    const int n = vsnprintf(text, sizeof(text), format, args);
    va_end(args);
    DWORD written;
    WriteFile(gLog, text, static_cast<DWORD>(min(n, static_cast<int>(sizeof(text)) - 1)), &written, nullptr);
}

void noteAddress(const char* what, DWORD64 address) {
    HMODULE module = nullptr;
    char path[MAX_PATH] = "?";
    GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, reinterpret_cast<LPCSTR>(address), &module);
    if (module) GetModuleFileNameA(module, path, MAX_PATH);
    const char* name = strrchr(path, '\\');
    note("  %s %s+0x%llX\r\n", what, name ? name + 1 : path, address - reinterpret_cast<DWORD64>(module));
}

void noteStack(CONTEXT context) {
    for (int i = 0; i < 40 && context.Rip; ++i) {
        noteAddress(i ? "  por" : "en", context.Rip);
        DWORD64 base = 0, frame = 0;
        void* handler = nullptr;
        __try {
            if (PRUNTIME_FUNCTION f = RtlLookupFunctionEntry(context.Rip, &base, nullptr)) {
                RtlVirtualUnwind(UNW_FLAG_NHANDLER, base, context.Rip, f, &context, &handler, &frame, nullptr);
            } else {
                context.Rip = *reinterpret_cast<DWORD64*>(context.Rsp);
                context.Rsp += 8;
            }
        } __except (EXCEPTION_EXECUTE_HANDLER) {
            return;
        }
    }
}

LONG CALLBACK onException(EXCEPTION_POINTERS* e) {
    thread_local bool inside = false;
    const EXCEPTION_RECORD& r = *e->ExceptionRecord;
    // Las de C++ y las de depuración son normales; estas no.
    const bool grave = r.ExceptionCode == EXCEPTION_ACCESS_VIOLATION || r.ExceptionCode == EXCEPTION_ILLEGAL_INSTRUCTION || r.ExceptionCode == EXCEPTION_BREAKPOINT ||
                       r.ExceptionCode == EXCEPTION_STACK_OVERFLOW || r.ExceptionCode == EXCEPTION_INT_DIVIDE_BY_ZERO || r.ExceptionCode == EXCEPTION_NONCONTINUABLE_EXCEPTION;
    if (!grave || inside || gNoted.fetch_add(1) >= 60) return EXCEPTION_CONTINUE_SEARCH;
    inside = true;
    SYSTEMTIME t;
    GetLocalTime(&t);
    note("%02u:%02u:%02u.%03u hilo %lu, excepción 0x%08lX, dato 0x%llX 0x%llX\r\n", t.wHour, t.wMinute, t.wSecond, t.wMilliseconds, GetCurrentThreadId(), r.ExceptionCode,
         r.NumberParameters > 0 ? static_cast<unsigned long long>(r.ExceptionInformation[0]) : 0, r.NumberParameters > 1 ? static_cast<unsigned long long>(r.ExceptionInformation[1]) : 0);
    noteStack(*e->ContextRecord);
    inside = false;
    return EXCEPTION_CONTINUE_SEARCH;
}

LONG NTAPI onTerminate(HANDLE process, LONG code) {
    if (!process || GetProcessId(process) == GetCurrentProcessId()) {
        SYSTEMTIME t;
        GetLocalTime(&t);
        note("%02u:%02u:%02u.%03u hilo %lu cierra el proceso con 0x%08lX\r\n", t.wHour, t.wMinute, t.wSecond, t.wMilliseconds, GetCurrentThreadId(), code);
        CONTEXT here;
        RtlCaptureContext(&here);
        noteStack(here);
    }
    return gTerminate(process, code);
}

// ---------------------------------------------------------- D3D12

using Microsoft::WRL::ComPtr;
std::atomic_bool gLost = false, gHooked = false;

// Qué hacía la GPU al perderse (DRED): listas sin terminar y dirección que falló.
void noteDred(ID3D12Device* device) {
    ComPtr<ID3D12DeviceRemovedExtendedData> dred;
    if (FAILED(device->QueryInterface(IID_PPV_ARGS(&dred)))) return note("  sin DRED\r\n");
    D3D12_DRED_AUTO_BREADCRUMBS_OUTPUT crumbs{};
    if (SUCCEEDED(dred->GetAutoBreadcrumbsOutput(&crumbs))) {
        int left = 20;
        for (const D3D12_AUTO_BREADCRUMB_NODE* n = crumbs.pHeadAutoBreadcrumbNode; n && left; n = n->pNext) {
            const UINT done = n->pLastBreadcrumbValue ? *n->pLastBreadcrumbValue : 0;
            if (done >= n->BreadcrumbCount) continue;
            --left;
            note("  lista '%ls' en cola '%ls': %u de %u, se quedó en la operación %d\r\n", n->pCommandListDebugNameW ? n->pCommandListDebugNameW : L"",
                 n->pCommandQueueDebugNameW ? n->pCommandQueueDebugNameW : L"", done, n->BreadcrumbCount, n->pCommandHistory ? static_cast<int>(n->pCommandHistory[done]) : -1);
        }
    }
    D3D12_DRED_PAGE_FAULT_OUTPUT fault{};
    if (SUCCEEDED(dred->GetPageFaultAllocationOutput(&fault))) {
        note("  dirección que falló: 0x%llX\r\n", fault.PageFaultVA);
        for (const D3D12_DRED_ALLOCATION_NODE* n = fault.pHeadExistingAllocationNode; n; n = n->pNext) note("    existe '%ls' tipo %d\r\n", n->ObjectNameW ? n->ObjectNameW : L"", n->AllocationType);
        for (const D3D12_DRED_ALLOCATION_NODE* n = fault.pHeadRecentFreedAllocationNode; n; n = n->pNext) note("    liberado '%ls' tipo %d\r\n", n->ObjectNameW ? n->ObjectNameW : L"", n->AllocationType);
    }
}

// La primera vez que la GPU aparece perdida, quién y con qué.
bool lost(ID3D12Device* device, const char* when, const char* call) {
    const HRESULT reason = device->GetDeviceRemovedReason();
    if (SUCCEEDED(reason)) return false;
    if (gLost.exchange(true)) return false;
    SYSTEMTIME t;
    GetLocalTime(&t);
    note("%02u:%02u:%02u.%03u hilo %lu, GPU PERDIDA %s %s: 0x%08lX\r\n", t.wHour, t.wMinute, t.wSecond, t.wMilliseconds, GetCurrentThreadId(), when, call,
         static_cast<unsigned long>(reason));
    CONTEXT here;
    RtlCaptureContext(&here);
    noteStack(here);
    noteDred(device);
    return true;
}

void noteResource(ID3D12Resource* r) {
    if (!r) return note("  sin recurso\r\n");
    const D3D12_RESOURCE_DESC d = r->GetDesc();
    wchar_t name[100] = L"";
    UINT size = sizeof(name) - sizeof(wchar_t);
    r->GetPrivateData(WKPDID_D3DDebugObjectNameW, &size, name);
    note("  recurso %p '%ls': dimensión %d, %llux%u, capas %u, mips %u, formato %d, muestras %u, marcas 0x%X\r\n", static_cast<void*>(r), name, d.Dimension, d.Width, d.Height,
         d.DepthOrArraySize, d.MipLevels, d.Format, d.SampleDesc.Count, d.Flags);
}

bool ours(ID3D12Resource* r) {
    static std::atomic_int times = 0;
    if (!r || times > 40) return false;
    wchar_t name[40] = L"";
    UINT size = sizeof(name) - sizeof(wchar_t);
    r->GetPrivateData(WKPDID_D3DDebugObjectNameW, &size, name);
    return !wcsncmp(name, L"mgpu-xefg", 9) && ++times;
}

template <class Desc>
void noteView(const char* call, ID3D12Resource* r, const Desc* d) {
    note("%s, hilo %lu: vista %s, formato %d, dimensión %d\r\n", call, GetCurrentThreadId(), d ? "propia" : "por defecto", d ? d->Format : 0, d ? static_cast<int>(d->ViewDimension) : 0);
    noteResource(r);
}

template <int Slot, class Desc>
struct View {
    using Fn = void(STDMETHODCALLTYPE*)(ID3D12Device*, ID3D12Resource*, const Desc*, D3D12_CPU_DESCRIPTOR_HANDLE);
    static inline Fn original = nullptr;
    static inline const char* name = "";
    static void STDMETHODCALLTYPE hook(ID3D12Device* device, ID3D12Resource* r, const Desc* d, D3D12_CPU_DESCRIPTOR_HANDLE h) {
        lost(device, "antes de", name);
        original(device, r, d, h);
        if (lost(device, "EN", name) || ours(r)) noteView(name, r, d);
    }
};
using Srv = View<18, D3D12_SHADER_RESOURCE_VIEW_DESC>;
using Rtv = View<20, D3D12_RENDER_TARGET_VIEW_DESC>;

void(STDMETHODCALLTYPE* gUav)(ID3D12Device*, ID3D12Resource*, ID3D12Resource*, const D3D12_UNORDERED_ACCESS_VIEW_DESC*, D3D12_CPU_DESCRIPTOR_HANDLE);
void STDMETHODCALLTYPE onUav(ID3D12Device* device, ID3D12Resource* r, ID3D12Resource* counter, const D3D12_UNORDERED_ACCESS_VIEW_DESC* d, D3D12_CPU_DESCRIPTOR_HANDLE h) {
    lost(device, "antes de", "CreateUnorderedAccessView");
    gUav(device, r, counter, d, h);
    if (lost(device, "EN", "CreateUnorderedAccessView") || ours(r)) noteView("CreateUnorderedAccessView", r, d);
}

void(STDMETHODCALLTYPE* gExecute)(ID3D12CommandQueue*, UINT, ID3D12CommandList* const*);
void STDMETHODCALLTYPE onExecute(ID3D12CommandQueue* queue, UINT n, ID3D12CommandList* const* lists) {
    ComPtr<ID3D12Device> device;
    queue->GetDevice(IID_PPV_ARGS(&device));
    if (device) lost(device.Get(), "antes de", "ExecuteCommandLists");
    gExecute(queue, n, lists);
    if (device) lost(device.Get(), "EN", "ExecuteCommandLists");
}

HRESULT(STDMETHODCALLTYPE* gClose)(ID3D12GraphicsCommandList*);
HRESULT STDMETHODCALLTYPE onClose(ID3D12GraphicsCommandList* list) {
    const HRESULT hr = gClose(list);
    static std::atomic_int times = 0;
    if (FAILED(hr) && times++ < 5) {
        note("Close de una lista -> 0x%08lX\r\n", static_cast<unsigned long>(hr));
        CONTEXT here;
        RtlCaptureContext(&here);
        noteStack(here);
    }
    return hr;
}

template <class Fn>
void take(void* object, int slot, Fn& original, Fn hook) {
    original = reinterpret_cast<Fn>((*reinterpret_cast<void***>(object))[slot]);
    DetourAttach(reinterpret_cast<void**>(&original), reinterpret_cast<void*>(hook));
}

void hookDevice(ID3D12Device* given) {
    if (gHooked.exchange(true)) return;
    // ReShade envuelve el dispositivo pero no los fences: por ahí se llega al de verdad.
    ComPtr<ID3D12Fence> fence;
    ComPtr<ID3D12Device> device;
    ComPtr<ID3D12CommandQueue> queue;
    ComPtr<ID3D12CommandAllocator> allocator;
    ComPtr<ID3D12GraphicsCommandList> list;
    const D3D12_COMMAND_QUEUE_DESC qd{};
    if (FAILED(given->CreateFence(0, D3D12_FENCE_FLAG_NONE, IID_PPV_ARGS(&fence))) || FAILED(fence->GetDevice(IID_PPV_ARGS(&device))) ||
        FAILED(device->CreateCommandQueue(&qd, IID_PPV_ARGS(&queue))) || FAILED(device->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT, IID_PPV_ARGS(&allocator))) ||
        FAILED(device->CreateCommandList(0, D3D12_COMMAND_LIST_TYPE_DIRECT, allocator.Get(), nullptr, IID_PPV_ARGS(&list)))) {
        return note("no se pudo vigilar D3D12\r\n");
    }
    Srv::name = "CreateShaderResourceView";
    Rtv::name = "CreateRenderTargetView";
    DetourTransactionBegin();
    DetourUpdateThread(GetCurrentThread());
    take(device.Get(), 18, Srv::original, &Srv::hook);
    take(device.Get(), 19, gUav, &onUav);
    take(device.Get(), 20, Rtv::original, &Rtv::hook);
    take(queue.Get(), 10, gExecute, &onExecute);
    take(list.Get(), 9, gClose, &onClose);
    note("vigila D3D12: %s\r\n", DetourTransactionCommit() == NO_ERROR ? "sí" : "NO");
    list->Close();
}

PFN_D3D12_CREATE_DEVICE gCreateDevice = nullptr;
HRESULT WINAPI onCreateDevice(IUnknown* adapter, D3D_FEATURE_LEVEL level, REFIID id, void** out) {
    static const bool dred = [] {
        ComPtr<ID3D12DeviceRemovedExtendedDataSettings> settings;
        if (FAILED(D3D12GetDebugInterface(IID_PPV_ARGS(&settings)))) return false;
        settings->SetAutoBreadcrumbsEnablement(D3D12_DRED_ENABLEMENT_FORCED_ON);
        settings->SetPageFaultEnablement(D3D12_DRED_ENABLEMENT_FORCED_ON);
        note("historial de la GPU: sí\r\n");
        return true;
    }();
    const HRESULT hr = gCreateDevice(adapter, level, id, out);
    ComPtr<ID3D12Device> device;
    if (SUCCEEDED(hr) && out && *out && SUCCEEDED(static_cast<IUnknown*>(*out)->QueryInterface(IID_PPV_ARGS(&device)))) hookDevice(device.Get());
    return hr;
}

}  // namespace

BOOL WINAPI DllMain(HINSTANCE self, DWORD reason, void*) {
    if (reason != DLL_PROCESS_ATTACH) return TRUE;
    wchar_t path[MAX_PATH];
    GetModuleFileNameW(self, path, MAX_PATH);
    std::wstring log = path;
    log.replace(log.rfind(L'.'), std::wstring::npos, L".log");
    gLog = CreateFileW(log.c_str(), GENERIC_WRITE, FILE_SHARE_READ, nullptr, CREATE_ALWAYS, 0, nullptr);
    note("diagnóstico cargado\r\n");
    AddVectoredExceptionHandler(1, onException);
    gTerminate = reinterpret_cast<TerminateFn>(GetProcAddress(GetModuleHandleW(L"ntdll.dll"), "NtTerminateProcess"));
    DetourTransactionBegin();
    DetourUpdateThread(GetCurrentThread());
    DetourAttach(reinterpret_cast<void**>(&gTerminate), reinterpret_cast<void*>(&onTerminate));
    if (const HMODULE d3d12 = LoadLibraryW(L"d3d12.dll")) {
        gCreateDevice = reinterpret_cast<PFN_D3D12_CREATE_DEVICE>(GetProcAddress(d3d12, "D3D12CreateDevice"));
        DetourAttach(reinterpret_cast<void**>(&gCreateDevice), reinterpret_cast<void*>(&onCreateDevice));
    }
    note("aviso de cierre: %s\r\n", DetourTransactionCommit() == NO_ERROR ? "sí" : "NO");
    return TRUE;
}
