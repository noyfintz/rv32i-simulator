/**
 * @file main.cpp
 * @brief Main program for the RV32I simulator.
 */
#include "rv/version.hpp"
#include <iostream>
#include <cstdio>

int main() {
    std::printf("rv32i_simulator v%s\n", rv::version());
    return 0;
}