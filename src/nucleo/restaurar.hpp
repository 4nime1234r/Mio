#pragma once
#include <atomic>
#include <cstddef>
#include <cstdint>

namespace mio {
    void remember(void* object, uintptr_t offset, size_t size, const std::atomic<bool>* option);
    void restoreValues();
}
