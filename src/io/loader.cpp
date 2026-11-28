#include "rv/io/loader.hpp"

#include <cstdio>
#include <fstream>

namespace rv::io {
    namespace {
        constexpr uint8_t ELF_MAGIC[] = {0x7F, 'E', 'L', 'F'};

        bool starts_with_elf_magic(const std::vector<uint8_t>& image) {
            if (image.size() < sizeof(ELF_MAGIC)) {
                return false;
            }
            for (std::size_t index = 0; index < sizeof(ELF_MAGIC); ++index) {
                if (image[index] != ELF_MAGIC[index]) {
                    return false;
                }
            }
            return true;
        }

        std::string hex(const uint32_t value) {
            char text[11];
            std::snprintf(text, sizeof(text), "0x%08x", static_cast<unsigned>(value));
            return text;
        }

        // Same overflow-safe form as Memory's bounds check.
        void check_fits(const mem::Memory& memory, const uint32_t load_address,
                        const std::size_t size_bytes) {
            if (size_bytes > memory.size() || load_address > memory.size() - size_bytes) {
                throw LoadError("program of " + std::to_string(size_bytes) + " bytes at " +
                                hex(load_address) + " does not fit in " +
                                std::to_string(memory.size()) + "-byte memory");
            }
        }

        void check_load_address(const uint32_t load_address) {
            if (load_address % 4 != 0) {
                throw LoadError("load address " + hex(load_address) + " is not 4-byte aligned");
            }
        }
    }

    LoadedProgram load_flat_image(mem::Memory& memory, const std::vector<uint8_t>& image,
                                  const uint32_t load_address) {
        if (image.empty()) {
            throw LoadError("program image is empty");
        }
        if (starts_with_elf_magic(image)) {
            throw LoadError("ELF input is not supported; convert it with llvm-objcopy -O binary");
        }
        check_load_address(load_address);
        check_fits(memory, load_address, image.size());

        memory.write_block(load_address, image.data(), image.size());

        LoadedProgram program;
        program.load_address = load_address;
        program.size_bytes = image.size();
        program.entry_pc = load_address;
        return program;
    }

    LoadedProgram load_flat_binary(mem::Memory& memory, const std::string& path,
                                   const uint32_t load_address) {
        try {
            std::ifstream file(path, std::ios::binary | std::ios::ate);
            if (!file) {
                throw LoadError("cannot open file");
            }
            const std::streamoff file_size = file.tellg();
            if (file_size < 0) {
                throw LoadError("cannot determine file size");
            }
            const auto size_bytes = static_cast<std::size_t>(file_size);
            check_fits(memory, load_address, size_bytes);

            std::vector<uint8_t> image(size_bytes);
            file.seekg(0);
            if (!file.read(reinterpret_cast<char*>(image.data()), file_size)) {
                throw LoadError("cannot read file");
            }
            return load_flat_image(memory, image, load_address);
        } catch (const LoadError& error) {
            throw LoadError(path + ": " + error.what());
        }
    }
}
