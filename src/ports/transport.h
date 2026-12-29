// Lleva los frames de la GPU del juego a la que presenta. Un frame ocupa un slot; quién es su dueño
// en cada momento lo decide LatestFrameRing con los números que se leen aquí.
//
// Leer un número lanza si la GPU se perdió.
#pragma once

#include "domain/frame_packet.h"

#include <windows.h>

#include <cstddef>
#include <cstdint>

class Transport {
public:
    virtual ~Transport() = default;

    // ---- Hilo del juego
    // Empieza a llevar las imágenes del paquete, cuando la GPU del juego termine el frame seq. El slot está en Filling.
    // true si además del color van los datos del generador.
    virtual bool send(std::size_t slot, const FramePacket& packet, std::uint64_t seq) = 0;
    // Último frame que salió de la GPU del juego.
    virtual std::uint64_t sent() const = 0;
    // Último valor de receive() que la otra GPU terminó de leer.
    virtual std::uint64_t released() const = 0;
    // La GPU del juego no sigue hasta que salga el frame seq. No detiene al hilo.
    virtual void holdGameUntilSent(std::uint64_t seq) = 0;

    // ---- Hilo que presenta
    // Último frame que ya se puede leer en la otra GPU.
    virtual std::uint64_t arrived() const = 0;
    virtual void notifyWhenArrived(std::uint64_t seq, HANDLE event) = 0;
    // Pone el frame en la imagen que toca presentar. El slot está en Reading; al terminar, released() llega a releaseValue.
    virtual void receive(std::size_t slot, std::uint64_t releaseValue) = 0;

    // Espera a que la GPU del juego termine las copias enviadas.
    virtual void drain() = 0;
};
