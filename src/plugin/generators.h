// Los generadores que se pueden elegir.
#pragma once

#include "adapters/fsr3/fsr3_interpolator.h"

#include <array>

enum class GeneratorKind : int { Xefg, Fsr3, Helix };

struct GeneratorInfo {
    const char* name;      // en frases del menú y del registro
    const char* choice;    // en la lista del menú: con más de unos 28 caracteres no cabe
    const char* inCounter; // en el contador de fps de OptiScaler: con "mgpu" para no confundirlo con el XeFG o FSR de una GPU
    unsigned maxGenerated;
};

// En el orden de GeneratorKind. Los números se guardan en el .ini: los nuevos van al final.
constexpr std::array kGenerators{GeneratorInfo{"XeFG", "XeFG (up to 6x)", "XeFG mgpu", kMaxGenerated},
                                 GeneratorInfo{"FSR 3", "FSR 3 (faster, 2x only)", "FSR 3 mgpu", kFsr3MaxGenerated},
                                 GeneratorInfo{"HelixSR", "HelixSR (fastest, up to 6x)", "HelixSR mgpu", kMaxGenerated}};

constexpr const GeneratorInfo& infoOf(GeneratorKind kind) { return kGenerators[static_cast<std::size_t>(kind)]; }
