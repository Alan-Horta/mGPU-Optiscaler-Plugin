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

GenerationStage::GenerationStage(std::shared_ptr<OutputFrames> frames, std::size_t count, InterpolatorChoice choice)
    : frames_(std::move(frames)), choice_(std::move(choice)), queue_(computeQueue(frames_->device())), lists_(count) {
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
    drainQueue(frames_->device(), queue_.Get(), "generation queue");
}

Generation GenerationStage::prepare(std::size_t frame, const FrameInputs* inputs, bool follows, Generation wanted, std::uint64_t value) {
    HR(queue_->Wait(frames_->received(), value));
    Generation made;
    if (inputs && canRecord(*inputs) && (wanted.count = frames_->prepareGenerated(frame, std::min(wanted.count, interpolator_->maxGenerated()))) > 0) {
        lastRecorded_ = value;
        wanted.ahead = wanted.ahead && canGoAhead_;
        // Si algo falla se siguen mostrando los reales: la lista no se envía y el real queda como llegó.
        Commands* open = nullptr;
        try {
            for (unsigned i = 0; i < wanted.count; ++i) {
                Commands& c = lists_[frame][i];
                c.begin();
                open = &c;
                const UINT stamp = static_cast<UINT>(frame) * 2;
                if (i == 0) c.list->EndQuery(stamps_.Get(), D3D12_QUERY_TYPE_TIMESTAMP, stamp);
                interpolator_->record(c.list.Get(), (*frames_)[frame], *inputs, follows && hasPrevious_, i, wanted);
                if (i + 1 == wanted.count) {
                    c.list->EndQuery(stamps_.Get(), D3D12_QUERY_TYPE_TIMESTAMP, stamp + 1);
                    c.list->ResolveQueryData(stamps_.Get(), D3D12_QUERY_TYPE_TIMESTAMP, stamp, 2, stampsRead_.Get(), stamp * sizeof(UINT64));
                }
                open = nullptr;  // submit() la cierra
                c.submit(queue_.Get());
                if (i + 1 < wanted.count) HR(queue_->Signal(frames_->ready(), OutputFrames::signalOf(value, i + 1)));
            }
            hasPrevious_ = true;
            if (interpolator_->succeeded()) made = wanted;
        } catch (const std::exception& e) {
            if (open) open->list->Close();  // no se envía, pero abierta no se podría volver a usar con el que siga
            fail("generation stops", e);
        }
    } else {
        hasPrevious_ = false;
    }
    HR(queue_->Signal(frames_->ready(), OutputFrames::lastSignalOf(value)));
    return made;
}

bool GenerationStage::canRecord(const FrameInputs& inputs) {
    const State now = state_;
    const bool settled = now == State::Ready || now == State::Failed;  // al que se está creando se le deja terminar
    if (settled && (choice_.chosen() != which_ || (now == State::Ready && !interpolator_->fits(inputs)))) state_ = State::Retiring;
    if (state_ == State::Retiring && !retire()) return false;
    if (state_ == State::Idle) {
        which_ = choice_.chosen();
        state_ = State::Creating;
        creates_ = std::thread([this, inputs] { create(inputs); });
    }
    return state_ == State::Ready;
}

// Suelta el generador si la GPU ya no lo usa. false: todavía no.
bool GenerationStage::retire() {
    if (finished() < lastRecorded_) return false;
    if (creates_.joinable()) creates_.join();  // ya terminó: el estado lo cambia al final
    interpolator_.reset();
    canGoAhead_ = false;
    state_ = State::Idle;
    return true;
}

void GenerationStage::fail(const char* what, const std::exception& e) {
    logLine("ERROR, %s: %s", what, e.what());
    if (choice_.failed(which_, e.what())) which_ = kNone;
    state_ = State::Failed;
}

// Unos frames de mentira hacen que compile todo lo que usará con los de verdad, con cada multiplicador y adelantando.
void GenerationStage::create(FrameInputs inputs) {
    try {
        SetThreadDescription(GetCurrentThread(), L"mgpu-xefg creates the generator");
        ID3D12Device* const device = frames_->device();
        auto interpolator = choice_.create(which_, device);
        OutputFrames images(device, frames_->format(), frames_->size(), 1);
        const unsigned fits = images.prepareGenerated(0, interpolator->maxGenerated());
        if (!fits || !images.prepareGeneration(0, inputs)) throw HrError(E_OUTOFMEMORY, "not enough memory to prepare the generator");
        if (inputs.separateUi) images.prepareHudless();
        const auto queue = computeQueue(device);
        Commands c;
        c.create(device, D3D12_COMMAND_LIST_TYPE_COMPUTE);
        const auto pass = [&](bool follows, Generation what) {
            for (unsigned i = 0; i < what.count; ++i) {
                c.begin();
                interpolator->record(c.list.Get(), images[0], inputs, follows, i, what);
                c.submit(queue.Get());
                drainQueue(device, queue.Get(), "generator warm-up");
            }
            if (follows && !interpolator->succeeded()) logLine("ERROR, the generator made no frame while warming up; still trying");
        };
        pass(false, {1});  // el primero no tiene par
        for (unsigned count = 1; count <= fits; ++count) pass(true, {count});
        // Aparte: si esto falla se puede seguir interpolando.
        try {
            canGoAhead_ = interpolator->canGoAhead();
            if (canGoAhead_) pass(true, {fits, true});
        } catch (const std::exception& e) {
            canGoAhead_ = false;
            logLine("ERROR, can't extrapolate: %s", e.what());
        }
        if (!canGoAhead_) logLine("low latency: not available with this generator");
        interpolator_ = std::move(interpolator);
        state_ = State::Ready;
        logLine("generator ready");
    } catch (const std::exception& e) {
        fail("no frames are generated", e);
    }
}
