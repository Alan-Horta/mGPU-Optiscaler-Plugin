// Errores de Windows como excepciones.
#pragma once

#include <windows.h>

#include <stdexcept>
#include <string>

class HrError : public std::runtime_error {
public:
    HrError(HRESULT code, const std::string& what) : std::runtime_error(what), code_(code) {}
    HRESULT code() const { return code_; }

private:
    HRESULT code_;
};

void check(HRESULT hr, const char* what);
#define HR(expression) check((expression), #expression)

// El código que lleva la excepción, o E_FAIL si no es de Windows.
HRESULT codeOf(const std::exception& e);
