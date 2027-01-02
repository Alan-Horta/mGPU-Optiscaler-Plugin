#include "adapters/d3d12_cross_adapter/frame_transport.h"

#include "adapters/d3d12/data_formats.h"
#include "common/log.h"

#include <exception>

namespace {

// Los vectores van justo después de la profundidad.
BufferImage depthAt(const FrameInputs& in) { return {0, dxgiOf(in.depthFormat), in.depth}; }
BufferImage motionAt(const FrameInputs& in) { return {depthAt(in).end(), dxgiOf(in.motionFormat), in.motion}; }

SharedTextures shareLike(ID3D12Device* game, ID3D12Device* output, ID3D12Resource* image, std::size_t slots) {
    const D3D12_RESOURCE_DESC d = image->GetDesc();
    return {game, output, d.Format, d.Width, d.Height, slots};
}

}  // namespace

FrameTransport::FrameTransport(GameQueue& gameQueue, std::shared_ptr<OutputFrames> frames, std::vector<ID3D12Resource*> buffers, const GameInputs& inputs,
                               std::size_t slots, std::shared_ptr<OutputFrames> back)
    : game_(gameQueue),
      frames_(std::move(frames)),
      back_(std::move(back)),
      buffers_(std::move(buffers)),
      inputs_(inputs),
      color_(shareLike(game_.device(), frames_->device(), buffers_.at(0), slots)),
      slots_(slots) {
    ID3D12Device* const game = game_.device();
    ID3D12Device* const output = frames_->device();
    HR(game->CreateFence(0, D3D12_FENCE_FLAG_SHARED | D3D12_FENCE_FLAG_SHARED_CROSS_ADAPTER, IID_PPV_ARGS(&readyOnGame_)));
    openOnOther(game, readyOnGame_.Get(), output, IID_PPV_ARGS(&readyOnOutput_));

    D3D12_COMMAND_QUEUE_DESC qd{};
    qd.Type = D3D12_COMMAND_LIST_TYPE_COPY;
    qd.Priority = D3D12_COMMAND_QUEUE_PRIORITY_HIGH;
    HR(game->CreateCommandQueue(&qd, IID_PPV_ARGS(&sendQueue_)));
    HR(output->CreateCommandQueue(&qd, IID_PPV_ARGS(&receiveQueue_)));
    if (back_) HR(game->CreateCommandQueue(&qd, IID_PPV_ARGS(&backQueue_)));
    receiveTimer_ = std::make_unique<CopyTimer>(output, receiveQueue_.Get(), frames_->count() * kParts);
    receivedParts_.resize(frames_->count());
    for (Slot& s : slots_) {
        for (Commands& c : s.send) c.create(game, D3D12_COMMAND_LIST_TYPE_COPY);
        for (Commands& c : s.receive) c.create(output, D3D12_COMMAND_LIST_TYPE_COPY);
        if (back_) s.back.create(game, D3D12_COMMAND_LIST_TYPE_COPY);
    }
}

// Solo al llegar los primeros datos: sin generación no se gasta esa memoria. Si falla, el color sigue.
bool FrameTransport::prepareInputs(const FrameInputs& inputs) {
    if (data_) {
        // Casi nunca: que el juego pase a un formato más pesado y además a toda la pantalla. El buffer puede estar en uso.
        const bool fits = motionAt(inputs).end() <= data_->bytes();
        if (!fits && !inputsTooBig_) logLine("ERROR, no generated frames: depth and motion vectors no longer fit in the memory shared by both GPUs");
        inputsTooBig_ = !fits;
        return fits;
    }
    if (inputsFailed_) return false;
    try {
        FrameInputs most = inputs;  // hasta la pantalla entera, y con la profundidad de 32 bits aunque ahora venga en 16
        most.depth = most.motion = inputs_.max();
        most.depthFormat = DataFormat::R32Float;
        data_ = std::make_unique<SharedBuffers>(game_.device(), frames_->device(), motionAt(most).end(), slots_.size());
        logLine("depth and motion vectors cross to the second GPU");
        return true;
    } catch (const std::exception& e) {
        inputsFailed_ = true;
        logLine("ERROR, depth and motion vectors can't cross: %s", e.what());
        return false;
    }
}

// Igual, al pedirla. Son unos 20 MB más por frame: a 3440x1440, lo mismo que el color.
bool FrameTransport::prepareHudless() {
    if (hudless_) return true;
    if (hudlessFailed_) return false;
    try {
        hudless_ = std::make_unique<SharedTextures>(shareLike(game_.device(), frames_->device(), buffers_.at(0), slots_.size()));
        logLine("the image without UI crosses to the presenting GPU");
        return true;
    } catch (const std::exception& e) {
        hudlessFailed_ = true;
        logLine("ERROR, the image without UI can't cross: %s", e.what());
        return false;
    }
}

bool FrameTransport::send(std::size_t slot, const FramePacket& packet, std::uint64_t seq) {
    Slot& s = slots_[slot];
    s.inputs = packet.inputs && prepareInputs(*packet.inputs) ? packet.inputs : std::nullopt;
    if (s.inputs) s.inputs->hudless = s.inputs->hudless && prepareHudless();
    HR(sendQueue_->Wait(game_.drawn(), seq));
    if (s.inputs) {
        s.send[kDepth].begin();
        copyToBuffer(s.send[kDepth].list.Get(), data_->onGame(slot), depthAt(*s.inputs), inputs_.depth(*s.inputs));
        s.send[kDepth].submit(sendQueue_.Get());
        HR(sendQueue_->Signal(readyOnGame_.Get(), signalOf(seq, kDepth)));
        s.send[kMotion].begin();
        copyToBuffer(s.send[kMotion].list.Get(), data_->onGame(slot), motionAt(*s.inputs), inputs_.motion(*s.inputs));
        s.send[kMotion].submit(sendQueue_.Get());
        HR(sendQueue_->Signal(readyOnGame_.Get(), signalOf(seq, kMotion)));
    }
    // La imagen sin interfaz sale con el color, en un solo envío: con un envío grande esperando detrás de otro, Reflex deja de
    // frenar al juego si no llega a su límite. De 63 a 110 ms a 3440x1440 y 45 fps. La señal del color vale entonces por las dos.
    const bool withHudless = s.inputs && s.inputs->hudless;
    if (!withHudless) HR(sendQueue_->Signal(readyOnGame_.Get(), signalOf(seq, kHudless)));  // el frame ya se puede empezar a recibir
    // Entero: por regiones, la GPU que lee tarda 1.3 ms más.
    s.send[kColor].begin();
    s.send[kColor].list->CopyResource(color_.onGame(slot), buffers_[packet.buffer]);
    if (withHudless) s.send[kColor].list->CopyResource(hudless_->onGame(slot), inputs_.hudless(*s.inputs));
    s.send[kColor].submit(sendQueue_.Get());
    HR(sendQueue_->Signal(readyOnGame_.Get(), signalOf(seq, kColor)));
    return s.inputs.has_value();
}

bool FrameTransport::receive(std::size_t slot, std::uint64_t seq, std::size_t frame, std::uint64_t value) {
    Slot& s = slots_[slot];
    const bool withInputs = s.inputs && frames_->prepareGeneration(frame, *s.inputs);
    const FrameImages& to = (*frames_)[frame];
    auto& parts = receivedParts_[frame] = {};
    // Espera a que llegue la parte, la copia y la mide.
    const auto submit = [&](Part part, auto&& copy) {
        const std::size_t place = frame * kParts + part;
        Commands& c = s.receive[part];
        c.begin();
        receiveTimer_->begin(c.list.Get(), place);
        copy(c.list.Get());
        receiveTimer_->end(c.list.Get(), place);
        HR(receiveQueue_->Wait(readyOnOutput_.Get(), signalOf(seq, part)));
        c.submit(receiveQueue_.Get());
        parts[part] = true;
    };
    if (withInputs) {
        submit(kDepth, [&](auto* list) { copyFromBuffer(list, to.depth.Get(), data_->onOutput(slot), depthAt(*s.inputs)); });
        submit(kMotion, [&](auto* list) { copyFromBuffer(list, to.motion.Get(), data_->onOutput(slot), motionAt(*s.inputs)); });
    }
    const bool withHudless = withInputs && s.inputs->separateUi && frames_->prepareHudless();
    if (withHudless && s.inputs->hudless) submit(kHudless, [&](auto* list) { list->CopyResource(to.hudless.Get(), hudless_->onOutput(slot)); });
    submit(kColor, [&](auto* list) {
        list->CopyResource(to.real.Get(), color_.onOutput(slot));
        // Si en este frame faltó, el mismo color: la interfaz se mueve con la escena. Quitarla y ponerla obligaría a XeFG a
        // crearse otra vez.
        if (withHudless && !s.inputs->hudless) list->CopyResource(to.hudless.Get(), color_.onOutput(slot));
    });
    HR(receiveQueue_->Signal(frames_->received(), value));
    if (back_) {
        s.back.begin();
        s.back.list->CopyResource((*back_)[frame].real.Get(), color_.onGame(slot));
        HR(backQueue_->Wait(readyOnGame_.Get(), signalOf(seq, kColor)));
        s.back.submit(backQueue_.Get());
        HR(backQueue_->Signal(back_->received(), value));
    }
    return withInputs;
}

double FrameTransport::receiveMs(std::size_t frame) const {
    double ms = 0;
    for (unsigned part = 0; part < kParts; ++part) {
        if (receivedParts_[frame][part]) ms += receiveTimer_->ms(frame * kParts + part);
    }
    return ms;
}

void FrameTransport::drain() {
    // La que recibe usa texturas de aquí: se vacía aunque la del juego se haya perdido.
    std::exception_ptr lost;
    const auto attempt = [&](ID3D12CommandQueue* queue, const char* name) {
        try {
            drainQueue(game_.device(), queue, name);
        } catch (...) {
            if (!lost) lost = std::current_exception();
        }
    };
    attempt(sendQueue_.Get(), "game GPU's copy");
    if (back_) attempt(backQueue_.Get(), "the real frame's copy back");
    drainQueue(frames_->device(), receiveQueue_.Get(), "presenting GPU's copy");
    if (lost) std::rethrow_exception(lost);
}
