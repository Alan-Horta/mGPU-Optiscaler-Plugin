#pragma once

#include <cstdint>

// La red de fusión de XeFG, lo que más tarda, a menos resolución que la que XeFG pide. El trabajo lo hace
// terceros/parches/0002-red-reducida.patch; aquí se elige cuánto. Solo en GPUs que usan los productos punto por D3D12
// (RDNA2); en las demás no cambia nada.

// Lo que elige el usuario, de más calidad a más velocidad.
enum class NetworkDetail { Full, ThreeQuarters, Fast, Half };
inline constexpr int kNetworkDetails = 4;

// Cuánto se reduce una imagen: 0 nada, 1 a 3/4, 2 a la mitad. index desde 0, de count generadas.
// Fast deja a la mitad las que están lejos del centro entre dos reales, y las del centro a 3/4.
std::uint32_t reductionFor(NetworkDetail detail, unsigned index, unsigned count);

// El de la imagen que este hilo está grabando. Lo lee NetworkPort::RecordUNet.
extern thread_local std::uint32_t reducedUNet;
