#include "core/engine.h"
#include "core/state.h"
#include "check.h"
#include <cstdlib>
#include <limits>
#include <new>

namespace { bool track = false; std::size_t allocations = 0, frees = 0; }
void* operator new(std::size_t size) {
    if (track) ++allocations;
    if (void* pointer = std::malloc(size ? size : 1)) return pointer;
    throw std::bad_alloc();
}
void* operator new[](std::size_t size) { return ::operator new(size); }
void operator delete(void* pointer) noexcept { if (track && pointer) ++frees; std::free(pointer); }
void operator delete[](void* pointer) noexcept { ::operator delete(pointer); }
void operator delete(void* pointer, std::size_t) noexcept { ::operator delete(pointer); }
void operator delete[](void* pointer, std::size_t) noexcept { ::operator delete(pointer); }

using namespace drumbuddy;

int main() {
    int passed = 0;
    try {
        runTest("silence and explicit test mapping", [] {
            Engine engine;
            check(engine.prepare(48000), "prepare");
            for (int i = 0; i < 500; ++i) near(engine.nextFrame()[0], 0, 0, "initial silence");
            engine.noteOn(1, 35, 100);
            engine.noteOn(1, 36, 0);
            engine.noteOn(0, 36, 100);
            engine.noteOn(17, 36, 100);
            engine.noteOn(1, 36, 128);
            check(engine.activeVoices() == 0, "invalid note or velocity must not start voices");
            engine.noteOn(16, 36, 1);
            check(engine.activeVoices() == 1, "channel 16 and velocity 1");
        }, passed);
        runTest("finite stereo one-shot at 44.1/48/96 kHz", [] {
            for (double rate : {44100.0, 48000.0, 96000.0}) {
                Engine engine;
                check(engine.prepare(rate), "sample rate");
                engine.noteOn(1, 36, 127);
                double energy = 0;
                int frames = 0;
                while (engine.activeVoices() && frames < 100000) {
                    const auto output = engine.nextFrame();
                    near(output[0], output[1], 0, "stereo equality");
                    check(std::isfinite(output[0]), "finite sample");
                    energy += output[0] * output[0];
                    ++frames;
                }
                check(energy > 1, "audible test sample");
                check(std::abs(frames - rate * 0.5) <= 1, "resampled duration");
                near(engine.nextFrame()[0], 0, 0, "finished sample silence");
            }
        }, passed);
        runTest("neutral velocity has no extra amplitude gain", [] {
            Engine soft, hard;
            soft.noteOn(1, 36, 1);
            hard.noteOn(1, 36, 127);
            for (int i = 0; i < 24000; ++i) near(soft.nextFrame()[0], hard.nextFrame()[0], 0, "velocity amplitude");
        }, passed);
        runTest("master gain factor", [] {
            Engine a, b;
            a.setMasterDb(0);
            b.setMasterDb(-6);
            a.noteOn(1, 36, 127); b.noteOn(1, 36, 127);
            for (int i = 0; i < 4000; ++i)
                near(b.nextFrame()[0], a.nextFrame()[0] * std::pow(10, -6.0 / 20), 1e-12, "dB gain");
        }, passed);
        runTest("1000 hits bounded polyphony and panic", [] {
            Engine engine;
            for (int i = 0; i < 1000; ++i) {
                engine.noteOn(1, 36, 127);
                check(engine.activeVoices() <= kMaxVoices, "voice pool bound");
                check(std::isfinite(engine.nextFrame()[0]), "finite polyphony");
            }
            check(engine.activeVoices() == kMaxVoices, "full pool");
            engine.panic();
            near(engine.nextFrame()[0], 0, 0, "panic silence");
        }, passed);
        runTest("no heap work during 1000 note triggers and rendering", [] {
            Engine engine;
            allocations = frees = 0;
            track = true;
            for (int i = 0; i < 1000; ++i) {
                engine.noteOn(1, 36, 100);
                engine.setMasterDb(-12);
                for (int frame = 0; frame < 64; ++frame) (void)engine.nextFrame();
            }
            engine.panic();
            track = false;
            check(allocations == 0 && frees == 0, "heap allocation or deletion in core audio path");
        }, passed);
        runTest("prepare rejects invalid rates and clears voices", [] {
            Engine engine;
            check(!engine.prepare(0) && !engine.prepare(std::numeric_limits<double>::quiet_NaN()), "invalid rate");
            engine.noteOn(1, 36, 100);
            check(engine.prepare(96000) && engine.activeVoices() == 0, "rate-change reset");
        }, passed);
        runTest("versioned little-endian state roundtrip", [] {
            for (double db : {-96.0, -12.0, 0.0, 12.0}) {
                auto bytes = encodeState(db);
                double restored = 99;
                check(decodeState(bytes, restored), "valid state");
                near(db, restored, 0, "state gain");
                near(normalizedToDb(dbToNormalized(db)), db, 1e-12, "parameter mapping");
            }
            const auto zero = encodeState(0);
            for (std::size_t i = 8; i < zero.size(); ++i) check(zero[i] == 0, "zero binary64");
            const auto one = encodeState(1);
            check(one[14] == 0xf0 && one[15] == 0x3f, "little endian binary64");
        }, passed);
        runTest("invalid state leaves prior state unchanged", [] {
            double db = -12;
            auto bytes = encodeState(0); bytes[4] = 2;
            check(!decodeState(bytes, db) && db == -12, "unknown version");
            bytes = encodeState(0); bytes[0] = 0;
            check(!decodeState(bytes, db) && db == -12, "invalid magic");
            for (double invalid : {-97.0, 13.0, std::numeric_limits<double>::infinity(),
                                   std::numeric_limits<double>::quiet_NaN()})
                check(!decodeState(encodeState(invalid), db) && db == -12, "invalid master dB");
        }, passed);
    } catch (const std::exception& error) {
        track = false;
        std::cerr << "FAIL " << error.what() << '\n';
        return 1;
    }
    std::cout << passed << " core tests passed\n";
}
