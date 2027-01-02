// Trabajo de cómputo parecido al de un juego: por píxel, lecturas repartidas de una textura y cuentas.
#pragma once

#include "pruebas/comun.h"

#include <d3dcompiler.h>

class ShaderLoad {
public:
    void create(ID3D12Device* device, ID3D12Resource* from, ID3D12Resource* to) {
        static constexpr char kSource[] = R"hlsl(
Texture2D<float4> from : register(t0);
RWTexture2D<float4> to : register(u0);
[RootSignature("DescriptorTable(SRV(t0), UAV(u0))")]
[numthreads(8, 8, 1)]
void main(uint2 p : SV_DispatchThreadID) {
    float4 sum = 0;
    for (uint i = 0; i < 12; ++i) {
        const uint2 at = (p + uint2(i * 97, i * 61) * (1 + p.x % 3)) % uint2(3440, 1440);
        sum += from.Load(int3(at, 0));
        for (uint k = 0; k < 6; ++k) sum = sin(sum * 1.37 + k) * cos(sum.wzyx);
    }
    to[p] = sum;
})hlsl";
        ComPtr<ID3DBlob> code, why;
        const HRESULT hr = D3DCompile(kSource, sizeof(kSource) - 1, nullptr, nullptr, nullptr, "main", "cs_5_1", D3DCOMPILE_OPTIMIZATION_LEVEL3, 0, &code, &why);
        if (FAILED(hr)) throw std::runtime_error(why ? static_cast<const char*>(why->GetBufferPointer()) : "no compiló el shader de carga");
        HR(device->CreateRootSignature(0, code->GetBufferPointer(), code->GetBufferSize(), IID_PPV_ARGS(&root_)));
        D3D12_COMPUTE_PIPELINE_STATE_DESC pd{};
        pd.pRootSignature = root_.Get();
        pd.CS = {code->GetBufferPointer(), code->GetBufferSize()};
        HR(device->CreateComputePipelineState(&pd, IID_PPV_ARGS(&pipeline_)));
        const D3D12_DESCRIPTOR_HEAP_DESC hd{D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV, 2, D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE, 0};
        HR(device->CreateDescriptorHeap(&hd, IID_PPV_ARGS(&heap_)));
        auto at = heap_->GetCPUDescriptorHandleForHeapStart();
        device->CreateShaderResourceView(from, nullptr, at);
        at.ptr += device->GetDescriptorHandleIncrementSize(hd.Type);
        device->CreateUnorderedAccessView(to, nullptr, nullptr, at);
    }
    UINT pieces = 1;  // hasta 180: cada pasada cubre solo esa parte de la imagen, para tener muchas cortas
    void record(ID3D12GraphicsCommandList* list, UINT passes) {
        ID3D12DescriptorHeap* heaps[] = {heap_.Get()};
        list->SetDescriptorHeaps(1, heaps);
        list->SetPipelineState(pipeline_.Get());
        list->SetComputeRootSignature(root_.Get());
        list->SetComputeRootDescriptorTable(0, heap_->GetGPUDescriptorHandleForHeapStart());
        D3D12_RESOURCE_BARRIER wait{};
        wait.Type = D3D12_RESOURCE_BARRIER_TYPE_UAV;  // una tras otra, como las pasadas de un juego
        for (UINT i = 0; i < passes; ++i) {
            list->Dispatch(3440 / 8, 1440 / 8 / pieces, 1);
            list->ResourceBarrier(1, &wait);
        }
    }

private:
    ComPtr<ID3D12RootSignature> root_;
    ComPtr<ID3D12PipelineState> pipeline_;
    ComPtr<ID3D12DescriptorHeap> heap_;
};
