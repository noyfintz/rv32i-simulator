#pragma once
#include <gtest/gtest.h>

#include <cstdint>
#include <cstdio>
#include <fstream>
#include <random>
#include <stdexcept>
#include <string>
#include <vector>

namespace rv::test {
    /**
     * A file path in the test temporary directory, unique per test and per
     * process (CTest runs test cases in parallel processes, possibly from
     * several build directories). The file is removed on destruction; it is
     * only created by write().
     */
    class TempFile {
    public:
        TempFile() {
            const ::testing::TestInfo* test =
                ::testing::UnitTest::GetInstance()->current_test_info();
            const std::string test_name =
                test ? std::string(test->test_suite_name()) + "." + test->name() : "no_test";
            std::random_device random;
            path_ = ::testing::TempDir() + "rv32i_" + test_name + "_" +
                    std::to_string(random()) + std::to_string(random()) + ".bin";
        }

        ~TempFile() { std::remove(path_.c_str()); }

        TempFile(const TempFile&) = delete;
        TempFile& operator=(const TempFile&) = delete;

        const std::string& path() const { return path_; }

        // Replaces the file contents; throws if the file cannot be written.
        void write(const std::vector<uint8_t>& bytes) const {
            std::ofstream file(path_, std::ios::binary | std::ios::trunc);
            file.write(reinterpret_cast<const char*>(bytes.data()),
                       static_cast<std::streamsize>(bytes.size()));
            file.close();
            if (!file) {
                throw std::runtime_error("cannot write temporary file " + path_);
            }
        }

    private:
        std::string path_;
    };
}
