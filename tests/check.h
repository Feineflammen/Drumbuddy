#pragma once
#include <cmath>
#include <iostream>
#include <stdexcept>
#include <string>

inline void check(bool condition, const char* message) {
    if (!condition) throw std::runtime_error(message);
}
inline void near(double actual, double expected, double tolerance, const char* message) {
    check(std::isfinite(actual) && std::abs(actual - expected) <= tolerance, message);
}
template<class Function> void runTest(const char* name, Function function, int& passed) {
    function();
    ++passed;
    std::cout << "PASS " << name << '\n';
}
