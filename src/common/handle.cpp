#include "common/handle.h"

#include "common/errors.h"

Handle makeEvent(bool manualReset) {
    Handle h(CreateEventW(nullptr, manualReset, FALSE, nullptr));
    if (!h) throw HrError(HRESULT_FROM_WIN32(GetLastError()), "CreateEvent");
    return h;
}
