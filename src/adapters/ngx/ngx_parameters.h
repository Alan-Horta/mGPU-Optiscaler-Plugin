// Los parámetros con que se le habla a dlssg-to-xefg y a HelixSR, que imitan la interfaz NGX de NVIDIA.
#pragma once

#include "NGX.h"

#include <d3d12.h>

#include <map>
#include <string>
#include <variant>

// Las claves se crean la primera vez; después, cambiar un valor no pide memoria.
class NgxParameters final : public NGXParameter {
public:
    void Set(const char* n, unsigned long long v) override { set(n, static_cast<double>(v)); }
    void Set(const char* n, float v) override { set(n, static_cast<double>(v)); }
    void Set(const char* n, double v) override { set(n, v); }
    void Set(const char* n, unsigned int v) override { set(n, static_cast<double>(v)); }
    void Set(const char* n, int v) override { set(n, static_cast<double>(v)); }
    void Set(const char*, ID3D11Resource*) override {}
    void Set(const char* n, ID3D12Resource* v) override { set(n, v); }
    void Set(const char* n, void* v) override { set(n, v); }

    NGXResult Get(const char* n, unsigned long long* v) const override { return number(n, v); }
    NGXResult Get(const char* n, float* v) const override { return number(n, v); }
    NGXResult Get(const char* n, double* v) const override { return number(n, v); }
    NGXResult Get(const char* n, unsigned int* v) const override { return number(n, v); }
    NGXResult Get(const char* n, int* v) const override { return number(n, v); }
    NGXResult Get(const char*, ID3D11Resource**) const override { return NGX_FAIL_INVALID_PARAMETER; }
    NGXResult Get(const char* n, ID3D12Resource** v) const override { return find(n, v); }
    // Una imagen también se puede pedir así.
    NGXResult Get(const char* n, void** v) const override {
        ID3D12Resource* image = nullptr;
        if (find(n, &image) != NGX_SUCCESS) return find(n, v);
        *v = image;
        return NGX_SUCCESS;
    }
    void Reset() override { values_.clear(); }

private:
    using Value = std::variant<double, ID3D12Resource*, void*>;

    void set(const char* n, Value v) {
        if (const auto it = values_.find(n); it != values_.end()) it->second = v;
        else values_.emplace(n, v);
    }
    template <class T>
    NGXResult find(const char* n, T* v) const {
        const auto it = values_.find(n);
        if (it == values_.end() || !std::holds_alternative<T>(it->second)) return NGX_FAIL_INVALID_PARAMETER;
        *v = std::get<T>(it->second);
        return NGX_SUCCESS;
    }
    template <class T>
    NGXResult number(const char* n, T* v) const {
        double d = 0;
        const NGXResult r = find(n, &d);
        if (r == NGX_SUCCESS) *v = static_cast<T>(d);
        return r;
    }
    std::map<std::string, Value, std::less<>> values_;
};
