#pragma once
#include <cstddef>
#include <cstdint>
#include <stdexcept>
#include <string>
#include <vector>

#include "rv/mem/memory.hpp"

namespace rv::io {
    // Invalid program input (unreadable file, unsupported format, image does
    // not fit). A host-level error raised before simulation, not a guest fault.
    class LoadError : public std::runtime_error {
    public:
        using std::runtime_error::runtime_error;
    };

    struct LoadedProgram {
        uint32_t load_address = 0;
        std::size_t size_bytes = 0;
        uint32_t entry_pc = 0;  // flat binary: the load address
    };

    /**
     * Copies a flat binary image into memory at load_address. Validates
     * everything before writing, so a failed load leaves memory unchanged.
     * Rejects empty images, ELF images (unsupported), load addresses that are
     * not 4-byte aligned, and images that do not fit.
     */
    LoadedProgram load_flat_image(mem::Memory& memory, const std::vector<uint8_t>& image,
                                  uint32_t load_address = 0);

    // Reads a flat binary file and loads it as load_flat_image() does. Files
    // larger than memory are rejected before being read.
    LoadedProgram load_flat_binary(mem::Memory& memory, const std::string& path,
                                   uint32_t load_address = 0);
}
