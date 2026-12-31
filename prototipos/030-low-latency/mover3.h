// Corre mueve2.hlsl sobre los frames del banco.
#pragma once
#define B(x) (1u << (x))
struct Camera { float eye[3], fwd[3], right[3], up[3]; };
class Mover3 {
public:
    explicit Mover3(Bench& b, const wchar_t* file = L"mueve3.hlsl") : b_(b) {
        ID3D12Device* d = b.device_.Get();
        D3D12_DESCRIPTOR_RANGE r[3]{{D3D12_DESCRIPTOR_RANGE_TYPE_SRV, 15, 0, 0, 0}, {D3D12_DESCRIPTOR_RANGE_TYPE_UAV, 3, 0, 0, 15}, {D3D12_DESCRIPTOR_RANGE_TYPE_UAV, 2, 4, 0, 18}};
        D3D12_ROOT_PARAMETER p[5]{};
        p[0].ParameterType = D3D12_ROOT_PARAMETER_TYPE_32BIT_CONSTANTS;
        p[0].Constants.Num32BitValues = 28;
        p[1].ParameterType = D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE;
        p[1].DescriptorTable = {3, r};
        p[2].ParameterType = D3D12_ROOT_PARAMETER_TYPE_UAV;
        p[2].Descriptor = {3, 0};
        p[3] = p[4] = p[2];
        p[3].Descriptor = {6, 0}, p[4].Descriptor = {7, 0};
        D3D12_STATIC_SAMPLER_DESC s{};
        s.Filter = D3D12_FILTER_MIN_MAG_LINEAR_MIP_POINT;
        s.AddressU = s.AddressV = s.AddressW = D3D12_TEXTURE_ADDRESS_MODE_CLAMP;
        const D3D12_ROOT_SIGNATURE_DESC rd{5, p, 1, &s, D3D12_ROOT_SIGNATURE_FLAG_NONE};
        ComPtr<ID3DBlob> blob, why;
        HR(D3D12SerializeRootSignature(&rd, D3D_ROOT_SIGNATURE_VERSION_1, &blob, &why));
        HR(d->CreateRootSignature(0, blob->GetBufferPointer(), blob->GetBufferSize(), IID_PPV_ARGS(&root_)));
        for (const char* name : {"watch", "fit", "next", "prepare", "clean", "hide", "settle", "settleColor", "place", "gather", "reset", "easy", "count", "hard"}) {
            ComPtr<ID3DBlob> code;
            if (FAILED(D3DCompileFromFile(file, nullptr, nullptr, name, "cs_5_0", D3DCOMPILE_OPTIMIZATION_LEVEL3, 0, &code, &why)))
                throw std::runtime_error(why ? static_cast<const char*>(why->GetBufferPointer()) : "no encuentro el shader");
            D3D12_COMPUTE_PIPELINE_STATE_DESC pd{};
            pd.pRootSignature = root_.Get();
            pd.CS = {code->GetBufferPointer(), code->GetBufferSize()};
            HR(d->CreateComputePipelineState(&pd, IID_PPV_ARGS(&pipe_[name])));
        }
        const D3D12_DESCRIPTOR_HEAP_DESC hd{D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV, 20 * 256, D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE, 0};
        HR(d->CreateDescriptorHeap(&hd, IID_PPV_ARGS(&heap_)));
        const auto make = [&](DXGI_FORMAT f, UINT w, UINT h) {
            auto t = createTexture(d, f, w, h, kWrite, D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS);
            state_[t.Get()] = kWrite;
            return t;
        };
        for (auto& t : color_) t = make(b.format_, kOut.width, kOut.height);
        for (auto& t : shown_) t = make(DXGI_FORMAT_R16G16B16A16_FLOAT, kIn.width, kIn.height);
        for (auto& t : behind_) t = make(DXGI_FORMAT_R16G16B16A16_FLOAT, kIn.width, kIn.height);
        for (auto& t : splat_) t = make(DXGI_FORMAT_R32_UINT, kIn.width, kIn.height);
        for (auto& t : moves_) t = make(DXGI_FORMAT_R16G16_FLOAT, kIn.width, kIn.height);
        for (auto& t : still_) t = make(DXGI_FORMAT_R8_UNORM, kOut.width, kOut.height);
        out_ = make(b.format_, kOut.width, kOut.height);
        list_ = buffer(D3D12_HEAP_TYPE_DEFAULT, 4 + UINT64{kOut.width} * kOut.height * 4, D3D12_RESOURCE_STATE_COMMON, D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS);
        groups_ = buffer(D3D12_HEAP_TYPE_DEFAULT, 256, D3D12_RESOURCE_STATE_COMMON, D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS);
        D3D12_INDIRECT_ARGUMENT_DESC arg{};
        arg.Type = D3D12_INDIRECT_ARGUMENT_TYPE_DISPATCH;
        const D3D12_COMMAND_SIGNATURE_DESC cs{12, 1, &arg, 0};
        HR(d->CreateCommandSignature(&cs, nullptr, IID_PPV_ARGS(&indirect_)));
        D3D12_QUERY_HEAP_DESC qh{D3D12_QUERY_HEAP_TYPE_TIMESTAMP, 16, 0};
        HR(d->CreateQueryHeap(&qh, IID_PPV_ARGS(&query_)));
        times_ = buffer(D3D12_HEAP_TYPE_READBACK, 256, D3D12_RESOURCE_STATE_COPY_DEST, D3D12_RESOURCE_FLAG_NONE);
        cam_ = buffer(D3D12_HEAP_TYPE_DEFAULT, 256, D3D12_RESOURCE_STATE_UNORDERED_ACCESS, D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS);
    }
    double newReal(unsigned mode) {
        begin();
        SRV s;
        base(s, mode);
        const int was = now_;
        now_ ^= 1;
        s[13] = still_[was].Get();
        if (mode & 4) run("watch", s, {{0, still_[now_].Get()}}, mode, kOut.width, kOut.height);
        s[13] = still_[now_].Get();
        run("fit", s, {}, mode, 1, 1, 1);
        run("prepare", s, {{0, shown_[now_].Get()}}, mode, kIn.width, kIn.height);
        s[5] = shown_[now_].Get(), s[6] = shown_[was].Get(), s[7] = behind_[was].Get(), s[8] = color_[was].Get();
        run("clean", s, {{1, splat_[0].Get()}, {2, splat_[1].Get()}}, mode, kIn.width, kIn.height);
        run("hide", s, {{1, splat_[0].Get()}}, mode, kIn.width, kIn.height);
        s[9] = splat_[0].Get();
        run("settle", s, {{0, behind_[now_].Get()}}, mode, kIn.width, kIn.height);
        run("settleColor", s, {{0, color_[now_].Get()}}, mode, kOut.width, kOut.height);
        first_ = false;
        return end();
    }
    void forget() { first_ = true; }
    double make(float ahead, unsigned mode, const float (*known)[4] = nullptr) {
        begin();
        ahead_ = ahead;
        if (known) std::memcpy(known_, known, sizeof known_), mode |= B(8);
        SRV s;
        base(s, mode);
        s[5] = shown_[now_].Get(), s[7] = behind_[now_].Get(), s[8] = color_[now_].Get(), s[13] = still_[now_].Get(), s[6] = shown_[now_ ^ 1].Get();
        run("next", s, {}, mode, 1, 1, 1);
        run("clean", s, {{1, splat_[0].Get()}, {2, splat_[1].Get()}}, mode, kIn.width, kIn.height);
        run("place", s, {{1, splat_[0].Get()}, {2, splat_[1].Get()}, {4, moves_[0].Get()}, {5, moves_[1].Get()}}, mode, kIn.width, kIn.height);
        s[9] = splat_[0].Get(), s[10] = splat_[1].Get(), s[11] = moves_[0].Get(), s[12] = moves_[1].Get();
        if (mode & B(15)) {
            run("gather", s, {{0, out_.Get()}}, mode, kOut.width, kOut.height);
        } else {
            run("reset", s, {}, mode, 1, 1, 1);
            run("easy", s, {{0, out_.Get()}}, mode, kOut.width, kOut.height);
            run("count", s, {}, mode, 1, 1, 1);
            run("hard", s, {{0, out_.Get()}}, mode, 0, 0);
        }
        return end();
    }
    Image read() { return b_.read(out_.Get(), state_[out_.Get()]); }
    void camera(float (&c)[28]) {
        auto& l = b_.list_;
        l.begin();
        const auto in = transition(cam_.Get(), kWrite, D3D12_RESOURCE_STATE_COPY_SOURCE), out = transition(cam_.Get(), D3D12_RESOURCE_STATE_COPY_SOURCE, kWrite);
        l.list->ResourceBarrier(1, &in);
        l.list->CopyBufferRegion(times_.Get(), 64, cam_.Get(), 0, 112);
        l.list->ResourceBarrier(1, &out);
        b_.run("cámara");
        void* p = nullptr;
        HR(times_->Map(0, nullptr, &p));
        std::memcpy(c, static_cast<char*>(p) + 64, 112);
        times_->Unmap(0, nullptr);
    }

private:
    using SRV = std::map<int, ID3D12Resource*>;
    ComPtr<ID3D12Resource> buffer(D3D12_HEAP_TYPE type, UINT64 size, D3D12_RESOURCE_STATES state, D3D12_RESOURCE_FLAGS flags) {
        D3D12_RESOURCE_DESC bd{};
        bd.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
        bd.Width = size;
        bd.Height = bd.DepthOrArraySize = bd.MipLevels = 1;
        bd.SampleDesc.Count = 1;
        bd.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
        bd.Flags = flags;
        D3D12_HEAP_PROPERTIES hp{};
        hp.Type = type;
        ComPtr<ID3D12Resource> r;
        HR(b_.device_->CreateCommittedResource(&hp, D3D12_HEAP_FLAG_NONE, &bd, type == D3D12_HEAP_TYPE_READBACK ? state : D3D12_RESOURCE_STATE_COMMON, nullptr, IID_PPV_ARGS(&r)));
        return r;
    }
    void base(SRV& s, unsigned mode) {
        const FrameImages& i = (*b_.frames_)[b_.value_ % 3];
        s[0] = i.real.Get(), s[1] = i.depth.Get(), s[2] = i.motion.Get();
        if (mode & 8) s[0] = i.hudless.Get(), s[3] = i.real.Get();
        if (mode & 16) s[3] = i.hudless.Get();
        const FrameImages& last = (*b_.frames_)[(b_.value_ + 2) % 3];
        s[4] = mode & 8 ? last.hudless.Get() : last.real.Get();
        if (!s[4]) s[4] = s[0];
        s[14] = last.motion.Get();
    }
    void begin() {
        b_.list_.begin();
        ID3D12DescriptorHeap* h[] = {heap_.Get()};
        auto* l = b_.list_.list.Get();
        l->SetDescriptorHeaps(1, h);
        l->SetComputeRootSignature(root_.Get());
        l->SetComputeRootUnorderedAccessView(2, cam_->GetGPUVirtualAddress());
        l->SetComputeRootUnorderedAccessView(3, list_->GetGPUVirtualAddress());
        l->SetComputeRootUnorderedAccessView(4, groups_->GetGPUVirtualAddress());
        l->EndQuery(query_.Get(), D3D12_QUERY_TYPE_TIMESTAMP, 0);
        slot_ = 0, marks_.clear();
    }
    double end() {
        auto* l = b_.list_.list.Get();
        const UINT marks = static_cast<UINT>(marks_.size());
        l->EndQuery(query_.Get(), D3D12_QUERY_TYPE_TIMESTAMP, marks + 1);
        l->ResolveQueryData(query_.Get(), D3D12_QUERY_TYPE_TIMESTAMP, 0, marks + 2, times_.Get(), 0);
        b_.run("mover");
        UINT64 f = 0, *t = nullptr;
        HR(b_.queue_->GetTimestampFrequency(&f));
        HR(times_->Map(0, nullptr, reinterpret_cast<void**>(&t)));
        const double ms = static_cast<double>(t[marks + 1] - t[0]) * 1000 / static_cast<double>(f);
        for (UINT i = 0; i < marks; ++i) parts[marks_[i]].push_back(static_cast<double>(t[i + 1] - t[i]) * 1000 / static_cast<double>(f));
        times_->Unmap(0, nullptr);
        return ms;
    }
    void uav(ID3D12Resource* r) {
        D3D12_RESOURCE_BARRIER x{};
        x.Type = D3D12_RESOURCE_BARRIER_TYPE_UAV;
        x.UAV.pResource = r;
        b_.list_.list->ResourceBarrier(1, &x);
    }
    void to(ID3D12Resource* r, D3D12_RESOURCE_STATES s) {
        const auto it = state_.find(r);
        if (it == state_.end()) return;
        if (it->second != s) {
            const auto x = transition(r, it->second, s);
            b_.list_.list->ResourceBarrier(1, &x);
            it->second = s;
        } else if (s == kWrite) uav(r);
    }
    void run(const char* name, const SRV& in, const SRV& outs, unsigned mode, UINT w, UINT h, UINT group = 8) {
        ID3D12Device* d = b_.device_.Get();
        const UINT inc = d->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);
        const UINT at = slot_++ * 20;
        auto cpu = heap_->GetCPUDescriptorHandleForHeapStart();
        cpu.ptr += SIZE_T{at} * inc;
        constexpr auto k16 = DXGI_FORMAT_R16G16B16A16_FLOAT;
        const DXGI_FORMAT kinds[15] = {b_.format_, DXGI_FORMAT_R32_FLOAT, DXGI_FORMAT_R16G16_FLOAT, b_.format_, b_.format_, k16, k16, k16, b_.format_,
                                       DXGI_FORMAT_R32_UINT, DXGI_FORMAT_R32_UINT, DXGI_FORMAT_R16G16_FLOAT, DXGI_FORMAT_R16G16_FLOAT, DXGI_FORMAT_R8_UNORM, DXGI_FORMAT_R16G16_FLOAT};
        for (int i = 0; i < 15; ++i, cpu.ptr += inc) {
            const auto f = in.find(i);
            ID3D12Resource* r = f == in.end() ? nullptr : f->second;
            for (const auto& [slot, o] : outs) if (o == r) r = nullptr;
            D3D12_SHADER_RESOURCE_VIEW_DESC v{kinds[i], D3D12_SRV_DIMENSION_TEXTURE2D, D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING, {}};
            v.Texture2D.MipLevels = 1;
            if (r) to(r, kRead);
            d->CreateShaderResourceView(r, &v, cpu);
        }
        const int slots[5] = {0, 1, 2, 4, 5};
        const DXGI_FORMAT empty[5] = {k16, DXGI_FORMAT_R32_UINT, DXGI_FORMAT_R32_UINT, DXGI_FORMAT_R16G16_FLOAT, DXGI_FORMAT_R16G16_FLOAT};
        for (int i = 0; i < 5; ++i, cpu.ptr += inc) {
            const auto f = outs.find(slots[i]);
            ID3D12Resource* r = f == outs.end() ? nullptr : f->second;
            D3D12_UNORDERED_ACCESS_VIEW_DESC v{};
            v.Format = r ? r->GetDesc().Format : empty[i];
            v.ViewDimension = D3D12_UAV_DIMENSION_TEXTURE2D;
            if (r) to(r, kWrite);
            d->CreateUnorderedAccessView(r, nullptr, &v, cpu);
        }
        uav(nullptr);
        auto* l = b_.list_.list.Get();
        auto gpu = heap_->GetGPUDescriptorHandleForHeapStart();
        gpu.ptr += UINT64{at} * inc;
        l->SetComputeRootDescriptorTable(1, gpu);
        struct { float ow, oh, iw, ih, ahead; UINT mode, first; float pace, tx, ty, nearPlane, u1, jx, jy, u2, u3, known[12]; } c{};
        static_assert(sizeof c == 112);
        c.ow = (float)kOut.width, c.oh = (float)kOut.height, c.iw = (float)kIn.width, c.ih = (float)kIn.height, c.ahead = ahead_, c.mode = mode, c.first = first_;
        c.ty = std::tan(fov / 2), c.tx = c.ty * c.ow / c.oh, c.nearPlane = 0.1f, c.pace = 1;
        if (jitter) jitter(c.jx, c.jy);
        std::memcpy(c.known, known_, sizeof known_);
        l->SetComputeRoot32BitConstants(0, 28, &c, 0);
        l->SetPipelineState(pipe_[name].Get());
        if (w) {
            l->Dispatch((w + group - 1) / group, (h + group - 1) / group, 1);
        } else {
            const auto in2 = transition(groups_.Get(), kWrite, D3D12_RESOURCE_STATE_INDIRECT_ARGUMENT), out2 = transition(groups_.Get(), D3D12_RESOURCE_STATE_INDIRECT_ARGUMENT, kWrite);
            l->ResourceBarrier(1, &in2);
            l->ExecuteIndirect(indirect_.Get(), 1, groups_.Get(), 0, nullptr, 0);
            l->ResourceBarrier(1, &out2);
        }
        marks_.push_back(name);
        l->EndQuery(query_.Get(), D3D12_QUERY_TYPE_TIMESTAMP, static_cast<UINT>(marks_.size()));
    }

public:
    float fov = 1;  // vertical, en radianes
    std::map<std::string, std::vector<double>> parts;  // ms de cada paso, desde que acabó el anterior
    std::function<void(float&, float&)> jitter;

private:
    Bench& b_;
    ComPtr<ID3D12RootSignature> root_;
    std::map<std::string, ComPtr<ID3D12PipelineState>> pipe_;
    std::map<ID3D12Resource*, D3D12_RESOURCE_STATES> state_;
    ComPtr<ID3D12DescriptorHeap> heap_;
    ComPtr<ID3D12Resource> color_[2], shown_[2], behind_[2], splat_[2], moves_[2], still_[2], out_, times_, cam_, list_, groups_;
    ComPtr<ID3D12CommandSignature> indirect_;
    ComPtr<ID3D12QueryHeap> query_;
    UINT slot_ = 0;
    std::vector<std::string> marks_;
    int now_ = 0;
    float ahead_ = 0, known_[3][4]{};
    bool first_ = true;
};
