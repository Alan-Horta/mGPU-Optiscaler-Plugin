#include "adapters/d3d12_cross_adapter/return_stage.h"

#include "common/log.h"

#include <algorithm>
#include <exception>

namespace {

constexpr unsigned kTimedFrames = 300;  // los que promedia la línea del registro

}  // namespace

ReturnStage::ReturnStage(std::unique_ptr<Generator> generator, std::shared_ptr<OutputFrames> made, std::shared_ptr<OutputFrames> back, std::size_t count)
    : generator_(std::move(generator)), made_(std::move(made)), back_(std::move(back)), count_(count), lists_(count), copies_(count) {
    D3D12_COMMAND_QUEUE_DESC qd{};
    qd.Type = D3D12_COMMAND_LIST_TYPE_COPY;
    qd.Priority = D3D12_COMMAND_QUEUE_PRIORITY_HIGH;
    HR(made_->device()->CreateCommandQueue(&qd, IID_PPV_ARGS(&outQueue_)));
    HR(back_->device()->CreateCommandQueue(&qd, IID_PPV_ARGS(&inQueue_)));
    HR(made_->device()->CreateFence(0, D3D12_FENCE_FLAG_SHARED | D3D12_FENCE_FLAG_SHARED_CROSS_ADAPTER, IID_PPV_ARGS(&returned_)));
    openOnOther(made_->device(), returned_.Get(), back_->device(), IID_PPV_ARGS(&returnedOnGame_));
    outTimer_ = std::make_unique<CopyTimer>(made_->device(), outQueue_.Get(), count * kMaxGenerated);
    inTimer_ = std::make_unique<CopyTimer>(back_->device(), inQueue_.Get(), count * kMaxGenerated);
    for (auto& lists : lists_) {
        for (Lists& l : lists) {
            l.out.create(made_->device(), D3D12_COMMAND_LIST_TYPE_COPY);
            l.in.create(back_->device(), D3D12_COMMAND_LIST_TYPE_COPY);
        }
    }
}

// Cuántas imágenes de ese frame tienen por dónde cruzar y a dónde llegar.
unsigned ReturnStage::prepareImages(std::size_t frame, unsigned count) {
    for (unsigned i = 0; i < std::min(count, fits_); ++i) {
        if (shared_[i]) continue;
        try {
            shared_[i] = std::make_unique<SharedTextures>(back_->device(), made_->device(), made_->format(), made_->size().width, made_->size().height, count_);
        } catch (const std::exception& e) {
            logLine("ERROR, generated frames above %ux can't return to the game's GPU: %s", i + 1, e.what());
            fits_ = i;
        }
    }
    return back_->prepareGenerated(frame, std::min(count, fits_));
}

double ReturnStage::copiesMs(const CopyTimer& timer, std::size_t frame) const {
    double ms = 0;
    for (unsigned image = 1; image <= copies_[frame]; ++image) ms += timer.ms(placeOf(frame, image));
    return ms;
}

// El frame vuelve a ser nuestro: sus copias de la vez pasada ya terminaron. Una línea por recorrido.
void ReturnStage::logTimes(std::size_t frame) {
    if (!copies_[frame] || timedFrames_ >= kTimedFrames) return;
    outMs_ += copiesMs(*outTimer_, frame);
    inMs_ += copiesMs(*inTimer_, frame);
    timedCopies_ += copies_[frame];
    if (++timedFrames_ == kTimedFrames) {
        logLine("return: each generated frame takes %.2f ms to leave the second GPU and %.2f ms to reach the game's", outMs_ / timedCopies_, inMs_ / timedCopies_);
    }
}

Generation ReturnStage::prepare(std::size_t frame, const FrameInputs* inputs, bool follows, Generation wanted, std::uint64_t value) {
    logTimes(frame);
    if (inputs) wanted.count = prepareImages(frame, wanted.count);
    const Generation made = generator_->prepare(frame, wanted.count ? inputs : nullptr, follows, wanted, value);
    const UINT64 last = OutputFrames::lastSignalOf(value);
    lastSent_ = last;
    for (unsigned image = 1; image <= made.count; ++image) {
        const SharedTextures& shared = *shared_[image - 1];
        // La última lleva el valor que cierra el frame, igual que en GenerationStage.
        const UINT64 signal = image == made.count ? last : OutputFrames::signalOf(value, image);
        Lists& lists = lists_[frame][image - 1];
        lists.out.begin();
        outTimer_->begin(lists.out.list.Get(), placeOf(frame, image));
        lists.out.list->CopyResource(shared.onOutput(frame), (*made_)[frame].generated[image - 1].Get());
        outTimer_->end(lists.out.list.Get(), placeOf(frame, image));
        HR(outQueue_->Wait(made_->ready(), signal));
        lists.out.submit(outQueue_.Get());
        HR(outQueue_->Signal(returned_.Get(), signal));
        lists.in.begin();
        inTimer_->begin(lists.in.list.Get(), placeOf(frame, image));
        lists.in.list->CopyResource((*back_)[frame].generated[image - 1].Get(), shared.onGame(frame));
        inTimer_->end(lists.in.list.Get(), placeOf(frame, image));
        HR(inQueue_->Wait(returnedOnGame_.Get(), signal));
        lists.in.submit(inQueue_.Get());
        HR(inQueue_->Signal(back_->ready(), signal));
    }
    copies_[frame] = made.count;
    if (!made.count) {
        HR(outQueue_->Wait(made_->ready(), last));
        HR(outQueue_->Signal(returned_.Get(), last));
        HR(inQueue_->Wait(returnedOnGame_.Get(), last));
        HR(inQueue_->Signal(back_->ready(), last));
    }
    return made;
}

// Cada cola por su lado: la del juego usa texturas de aquí y tiene que soltarlas aunque se haya perdido la otra GPU. En ese
// caso nadie más va a señalar returned, así que se suelta a mano; lo que copie ya no se muestra.
void ReturnStage::drain() {
    std::exception_ptr lost;
    const auto attempt = [&](auto&& wait) {
        try {
            wait();
        } catch (...) {
            if (!lost) lost = std::current_exception();
        }
    };
    attempt([&] { generator_->drain(); });
    attempt([&] { drainQueue(made_->device(), outQueue_.Get(), "generated frames leaving"); });
    if (lost) returnedOnGame_->Signal(lastSent_);
    attempt([&] { drainQueue(back_->device(), inQueue_.Get(), "generated frames returning"); });
    if (lost) std::rethrow_exception(lost);
}
