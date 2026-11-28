#pragma once
#include <cstdint>

#include "rv/arch/execute.hpp"
#include "rv/mem/memory.hpp"

// Performs the memory access described by an ExecResult. Shared by all
// simulators so memory semantics exist once.
namespace rv::sim {
    // Returns the raw value; load extension is the caller's (arch::extend_load).
    // Guest errors throw mem::MemoryFault. An invalid AccessWidth is a simulator
    // bug and throws std::logic_error, also in Release builds.
    uint32_t perform_load(const mem::Memory& memory, const arch::MemoryOp& load);

    // Writes store_value truncated to the access width. Throws like perform_load.
    void perform_store(mem::Memory& memory, const arch::MemoryOp& store);
}
