// Lleva los frames de la GPU del juego a la que presenta. Un frame ocupa un slot; quién es su dueño
// en cada momento lo decide LatestFrameRing con los números que se leen aquí.
//
// Leer un número lanza si la GPU se perdió.
#pragma once

#include "domain/frame_packet.h"

#include <windows.h>

class Transport {
public:
    virtual ~Transport() = default;

    // ---- Hilo del juego
    // Empieza a llevar las imágenes del paquete, cuando la GPU del juego termine el frame seq. El slot está en Filling.
    // true si además del color van los datos del generador.
    virtual bool send(std::size_t slot, const FramePacket& packet, std::uint64_t seq) = 0;
    // Último frame que salió completo de la GPU del juego.
    virtual std::uint64_t sent() const = 0;
    // Último valor de receive() que la otra GPU terminó de leer.
    virtual std::uint64_t released() const = 0;
    // La GPU del juego no sigue hasta que salga el frame seq. No detiene al hilo.
    virtual void holdGameUntilSent(std::uint64_t seq) = 0;

    // ---- Hilo que genera
    // Último frame que ya se puede recibir en la otra GPU. Puede que aún esté saliendo: arrived() llega antes que sent().
    virtual std::uint64_t arrived() const = 0;
    virtual void notifyWhenArrived(std::uint64_t seq, HANDLE event) = 0;
    // Copia el frame seq a las imágenes `frame` de la otra GPU. El slot está en Reading; al terminar, released()
    // llega a value. true si llegaron también los datos del generador.
    virtual bool receive(std::size_t slot, std::uint64_t seq, std::size_t frame, std::uint64_t value) = 0;

    // Cuánto copió la otra GPU para recibir lo que hay en las imágenes `frame`, ya terminado y sin reutilizar. 0 si no se sabe.
    virtual double receiveMs(std::size_t) const { return 0; }

    // Espera a que las dos GPUs terminen las copias enviadas.
    virtual void drain() = 0;
};
