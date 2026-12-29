#include "common/errors.h"

#include <cstdio>

void check(HRESULT hr, const char* what) {
    if (SUCCEEDED(hr)) return;
    char code[16];
    std::snprintf(code, sizeof(code), "0x%08lX", static_cast<unsigned long>(hr));
    throw HrError(hr, std::string(what) + " -> " + code);
}

HRESULT codeOf(const std::exception& e) {
    const auto* hr = dynamic_cast<const HrError*>(&e);
    return hr ? hr->code() : E_FAIL;
}
