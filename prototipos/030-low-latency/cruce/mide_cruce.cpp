// El cruce de hoy contra el color primero, con la prueba bit a bit de siempre y los tiempos de cada parte.
#define main prueba_de_siempre
#include "../../mgpu-xefg/src/pruebas/prueba_cruce.cpp"
#undef main
int main() {
    SetConsoleOutputCP(CP_UTF8);
    try {
        Bench b;
        bool ok = true;
        for (const bool first : {false, true}) {
            b.transport->drain();
            b.transport->colorFirst = first;
            std::printf("== %s\n", first ? "el color primero" : "hoy");
            ok = sameHudless(b) && ok;
        }
        const ImageSize size{1720, 720};
        const auto depth = createTexture(b.game->device(), DXGI_FORMAT_R32_FLOAT, size.width, size.height, D3D12_RESOURCE_STATE_COMMON);
        const auto motion = createTexture(b.game->device(), DXGI_FORMAT_R16G16_FLOAT, size.width, size.height, D3D12_RESOURCE_STATE_COMMON);
        const auto hudless = createTexture(b.game->device(), DXGI_FORMAT_R10G10B10A2_UNORM, kWidth, kHeight, D3D12_RESOURCE_STATE_COMMON);
        const auto ms = [](auto d) { return std::chrono::duration<double, std::milli>(d).count(); };
        for (int round = 0; round < 2; ++round)
            for (const bool ui : {false, true})
                for (const bool first : {false, true}) {
                    b.transport->drain();
                    b.transport->colorFirst = first;
                    std::vector<double> color, all;
                    for (int i = 0; i < 500; ++i) {
                        b.capture(depth.Get(), motion.Get(), D3D12_RESOURCE_STATE_COMMON, ui, hudless.Get());
                        b.game->drain();
                        const auto start = std::chrono::steady_clock::now();
                        const UINT64 seq = ++b.seq;
                        b.game->markDrawn(seq);
                        const FramePacket packet{0, b.inputs->take()};
                        b.transport->send(seq % kSlots, packet, seq);
                        if (packet.inputs) b.inputs->markSent(seq);
                        b.transport->receive(seq % kSlots, seq, 0, seq);
                        HR(b.transport->colored->SetEventOnCompletion(seq, nullptr));
                        const auto here = std::chrono::steady_clock::now();
                        HR(b.frames->received()->SetEventOnCompletion(seq, nullptr));
                        if (i >= 100) color.push_back(ms(here - start)), all.push_back(ms(std::chrono::steady_clock::now() - start));
                    }
                    std::sort(color.begin(), color.end()), std::sort(all.begin(), all.end());
                    std::printf("%-18s %-22s real en la 6600 a los %.2f ms (99%%: %.2f), todo a los %.2f ms (99%%: %.2f)\n", first ? "color primero" : "hoy", ui ? "con imagen sin interfaz" : "solo datos",
                                color[color.size() / 2], color[color.size() * 99 / 100], all[all.size() / 2], all[all.size() * 99 / 100]);
                }
        std::printf(ok ? "todo bien\n" : "FALLÓ\n");
    } catch (const std::exception& e) {
        std::printf("ERROR: %s\n", e.what());
    }
}
