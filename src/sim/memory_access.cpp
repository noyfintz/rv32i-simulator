#include "rv/sim/memory_access.hpp"

#include <stdexcept>
#include <string>

namespace rv::sim {
    namespace {
        [[noreturn]] void throw_invalid_width(const char* operation,
                                              const arch::AccessWidth width) {
            throw std::logic_error(std::string(operation) + ": invalid AccessWidth " +
                                   std::to_string(static_cast<unsigned>(width)));
        }
    }

    // The switches stay default-less so -Wswitch flags any new AccessWidth.
    uint32_t perform_load(const mem::Memory& memory, const arch::MemoryOp& load) {
        switch (load.width) {
            case arch::AccessWidth::Byte: return memory.load8(load.address);
            case arch::AccessWidth::Half: return memory.load16(load.address);
            case arch::AccessWidth::Word: return memory.load32(load.address);
        }
        throw_invalid_width("perform_load", load.width);
    }

    void perform_store(mem::Memory& memory, const arch::MemoryOp& store) {
        switch (store.width) {
            case arch::AccessWidth::Byte:
                memory.store8(store.address, static_cast<uint8_t>(store.store_value));
                return;
            case arch::AccessWidth::Half:
                memory.store16(store.address, static_cast<uint16_t>(store.store_value));
                return;
            case arch::AccessWidth::Word:
                memory.store32(store.address, store.store_value);
                return;
        }
        throw_invalid_width("perform_store", store.width);
    }
}
