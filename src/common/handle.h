// Dueño de un HANDLE de Windows.
#pragma once

#include <windows.h>

#include <utility>

class Handle {
public:
    Handle() = default;
    explicit Handle(HANDLE h) : handle_(h) {}
    Handle(Handle&& other) noexcept : handle_(other.handle_) { other.handle_ = nullptr; }
    Handle& operator=(Handle&& other) noexcept {
        std::swap(handle_, other.handle_);
        return *this;
    }
    Handle(const Handle&) = delete;
    Handle& operator=(const Handle&) = delete;
    ~Handle() {
        if (handle_) CloseHandle(handle_);
    }
    HANDLE get() const { return handle_; }
    explicit operator bool() const { return handle_ != nullptr; }

private:
    HANDLE handle_ = nullptr;
};

Handle makeEvent(bool manualReset);
