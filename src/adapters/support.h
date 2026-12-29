// Errores y registro que comparten los adaptadores.
#pragma once

#include <windows.h>

#include <d3d12.h>
#include <dxgi1_6.h>
#include <wrl/client.h>

#include <stdexcept>
#include <string>

using Microsoft::WRL::ComPtr;

class HrError : public std::runtime_error {
public:
    HrError(HRESULT code, const std::string& what) : std::runtime_error(what), code_(code) {}
    HRESULT code() const { return code_; }

private:
    HRESULT code_;
};

void check(HRESULT hr, const char* what);
#define HR(expression) check((expression), #expression)

// Escribe una línea en mgpu-xefg.log, junto al DLL. No llamar en cada frame.
void logLine(const char* format, ...);

class Handle {
public:
    Handle() = default;
    explicit Handle(HANDLE h) : handle_(h) {}
    Handle(Handle&& other) noexcept : handle_(other.handle_) { other.handle_ = nullptr; }
    Handle& operator=(Handle&& other) noexcept {
        std::swap(handle_, other.handle_);
        return *this;
    }
    Handle(const Handle&) = delete;
    Handle& operator=(const Handle&) = delete;
    ~Handle() {
        if (handle_) CloseHandle(handle_);
    }
    HANDLE get() const { return handle_; }
    explicit operator bool() const { return handle_ != nullptr; }

private:
    HANDLE handle_ = nullptr;
};

Handle makeEvent(bool manualReset);
bool sameLuid(LUID a, LUID b);

// Valor alcanzado por el fence. Si el dispositivo se perdió, lanza: UINT64_MAX no es trabajo terminado.
UINT64 completed(ID3D12Fence* fence);

// Espera a que termine todo lo enviado a la cola. Lanza si no termina en 5 s.
void drain(ID3D12Device* device, ID3D12CommandQueue* queue, const char* name);

struct Commands {
    ComPtr<ID3D12CommandAllocator> allocator;
    ComPtr<ID3D12GraphicsCommandList> list;

    void create(ID3D12Device* device, D3D12_COMMAND_LIST_TYPE type);
    void begin();
    void submit(ID3D12CommandQueue* queue);
};
