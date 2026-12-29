#pragma once
#include <atomic>
#include <cassert>
#include <string>
#include <thread>
#include <vector>

// A single virtual duplex device. Pause closePort to test callback progress.
inline std::atomic<bool> pauseClose{false}, closing{false};
inline std::atomic<int> sent{0};
struct RtMidiError { std::string getMessage() const { return "test"; } };
struct TestPort {
    bool open = false;
    unsigned getPortCount() const { return 1; }
    std::string getPortName(unsigned) const { return "test"; }
    void openPort(unsigned) { open = true; }
    bool isPortOpen() const { return open; }
    void closePort() {
        if (open && pauseClose) {
            closing = true;
            while (pauseClose) std::this_thread::yield();
        }
        open = false;
    }
};
struct RtMidiIn : TestPort {
    bool pending = true;
    void ignoreTypes() {}
    void getMessage(std::vector<unsigned char>* bytes) {
        assert(open);
        if (pending) *bytes = {0x90, 60, 100};
        pending = false;
    }
};
struct RtMidiOut : TestPort {
    void sendMessage(const std::vector<unsigned char>*) { assert(open); ++sent; }
};
