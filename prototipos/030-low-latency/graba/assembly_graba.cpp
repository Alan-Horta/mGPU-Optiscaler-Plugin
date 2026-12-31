#include "adapters/xefg/xefg_interpolator.h"
std::unique_ptr<Interpolator> createRecorder(ID3D12Device* device);
#define createXefg createRecorder
#include "plugin/assembly.cpp"
