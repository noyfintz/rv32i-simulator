#pragma once
#include <cstdint>

namespace rv::arch {
    enum class AccessWidth : uint8_t { Byte = 1, Half = 2, Word = 4 };

    /**
     * Applies load semantics to the raw value Memory returned: keeps the low
     * width bytes, then sign-extends (LB/LH) or zero-extends (LBU/LHU).
     * Called by whoever performs the load (functional commit, pipeline MEM
     * stage), because execute() never sees the loaded value.
     */
    uint32_t extend_load(uint32_t raw_value, AccessWidth width, bool sign_extend);
}
