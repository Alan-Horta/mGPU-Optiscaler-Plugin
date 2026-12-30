#include "adapters/d3d12/generation_stage.h"

#include "common/log.h"

#include <algorithm>

namespace {

ComPtr<ID3D12CommandQueue> computeQueue(ID3D12Device* device) {
    D3D12_COMMAND_QUEUE_DESC qd{};
    qd.Type = D3D12_COMMAND_LIST_TYPE_COMPUTE;
    ComPtr<ID3D12CommandQueue> queue;
    HR(device->CreateCommandQueue(&qd, IID_PPV_ARGS(&queue)));
    return queue;
}

}  // namespace

GenerationStage::GenerationStage(std::shared_ptr<OutputFrames> frames, std::size_t count, InterpolatorFactory factory)
    : frames_(std::move(frames)), factory_(std::move(factory)), queue_(computeQueue(frames_->device())), lists_(count) {
    for (auto& lists : lists_) {
        for (Commands& c : lists) c.create(frames_->device(), D3D12_COMMAND_LIST_TYPE_COMPUTE);
    }
    const UINT total = static_cast<UINT>(count) * 2;
    const D3D12_QUERY_HEAP_DESC qd{D3D12_QUERY_HEAP_TYPE_TIMESTAMP, total, 0};
    HR(frames_->device()->CreateQueryHeap(&qd, IID_PPV_ARGS(&stamps_)));
    D3D12_RESOURCE_DESC rd{};
    rd.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
    rd.Width = total * sizeof(UINT64);
    rd.Height = rd.DepthOrArraySize = rd.MipLevels = 1;
    rd.SampleDesc.Count = 1;
    rd.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
    D3D12_HEAP_PROPERTIES heap{};
    heap.Type = D3D12_HEAP_TYPE_READBACK;
    HR(frames_->device()->CreateCommittedResource(&heap, D3D12_HEAP_FLAG_NONE, &rd, D3D12_RESOURCE_STATE_COPY_DEST, nullptr, IID_PPV_ARGS(&stampsRead_)));
    void* data = nullptr;
    HR(stampsRead_->Map(0, nullptr, &data));
    stampsData_ = static_cast<const UINT64*>(data);
    HR(queue_->GetTimestampFrequency(&stampsPerSecond_));
}

GenerationStage::~GenerationStage() {
    if (creates_.joinable()) creates_.join();
}

double GenerationStage::workMs(std::size_t frame) const {
    const UINT64 begin = stampsData_[frame * 2], end = stampsData_[frame * 2 + 1];
    return end > begin ? static_cast<double>(end - begin) * 1000 / static_cast<double>(stampsPerSecond_) : 0;
}

void GenerationStage::drain() {
    if (creates_.joinable()) creates_.join();
    drainQueue(frames_->device(), queue_.Get(), "cola que genera");
}

Generation GenerationStage::prepare(std::size_t frame, const FrameInputs* inputs, bool follows, Generation wanted, std::uint64_t value) {
    HR(queue_->Wait(frames_->received(), value));
    Generation made;
    if (inputs && canRecord(*inputs) && (wanted.count = frames_->prepareGenerated(frame, wanted.count)) > 0) {
        wanted.ahead = wanted.ahead && canGoAhead_;
        // Si algo falla se siguen mostrando los reales: la lista no se envía y el real queda como llegó.
        try {
            for (unsigned i = 0; i < wanted.count; ++i) {
                Commands& c = lists_[frame][i];
                c.begin();
                const UINT stamp = static_cast<UINT>(frame) * 2;
                if (i == 0) c.list->EndQuery(stamps_.Get(), D3D12_QUERY_TYPE_TIMESTAMP, stamp);
                interpolator_->record(c.list.Get(), (*frames_)[frame], *inputs, follows && hasPrevious_, i, wanted);
                if (i + 1 == wanted.count) {
                    c.list->EndQuery(stamps_.Get(), D3D12_QUERY_TYPE_TIMESTAMP, stamp + 1);
                    c.list->ResolveQueryData(stamps_.Get(), D3D12_QUERY_TYPE_TIMESTAMP, stamp, 2, stampsRead_.Get(), stamp * sizeof(UINT64));
                }
                c.submit(queue_.Get());
                if (i + 1 < wanted.count) HR(queue_->Signal(frames_->ready(), signalOf(value, i + 1)));
            }
            hasPrevious_ = true;
            if (interpolator_->succeeded()) made = wanted;
        } catch (const std::exception& e) {
            logLine("ERROR, se deja de generar: %s", e.what());
            state_ = State::Failed;
        }
    } else {
        hasPrevious_ = false;
    }
    HR(queue_->Signal(frames_->ready(), lastSignalOf(value)));
    return made;
}

bool GenerationStage::canRecord(const FrameInputs& inputs) {
    if (state_ == State::Idle) {
        state_ = State::Creating;
        creates_ = std::thread([this, inputs] { create(inputs); });
    }
    return state_ == State::Ready;
}

// Unos frames de mentira hacen que compile todo lo que usará con los de verdad, con cada multiplicador y adelantando.
void GenerationStage::create(FrameInputs inputs) {
    try {
        SetThreadDescription(GetCurrentThread(), L"mgpu-xefg crea el generador");
        ID3D12Device* const device = frames_->device();
        auto interpolator = factory_(device);
        OutputFrames images(device, frames_->format(), frames_->size(), 1);
        const unsigned fits = images.prepareGenerated(0, kMaxGenerated);
        if (!fits || !images.prepareGeneration(0, inputs.depth, inputs.motion)) throw HrError(E_OUTOFMEMORY, "sin memoria para preparar el generador");
        if (inputs.separateUi) images.prepareHudless();
        const auto queue = computeQueue(device);
        Commands c;
        c.create(device, D3D12_COMMAND_LIST_TYPE_COMPUTE);
        const auto pass = [&](bool follows, Generation what) {
            for (unsigned i = 0; i < what.count; ++i) {
                c.begin();
                interpolator->record(c.list.Get(), images[0], inputs, follows, i, what);
                c.submit(queue.Get());
                drainQueue(device, queue.Get(), "preparación del generador");
            }
            if (follows && !interpolator->succeeded()) logLine("ERROR, el generador no generó en la preparación; se sigue intentando");
        };
        pass(false, {1});  // el primero no tiene par
        for (unsigned count = 1; count <= fits; ++count) pass(true, {count});
        // Aparte: si esto falla se puede seguir interpolando.
        try {
            canGoAhead_ = interpolator->canGoAhead();
            if (canGoAhead_) pass(true, {fits, true});
        } catch (const std::exception& e) {
            canGoAhead_ = false;
            logLine("ERROR, no se puede extrapolar: %s", e.what());
        }
        if (!canGoAhead_) logLine("latencia baja: no disponible con este generador");
        interpolator_ = std::move(interpolator);
        state_ = State::Ready;
        logLine("generador listo");
    } catch (const std::exception& e) {
        logLine("ERROR, no se generan frames: %s", e.what());
        state_ = State::Failed;
    }
}
