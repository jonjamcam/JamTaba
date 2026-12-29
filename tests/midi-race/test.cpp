#include "midi/RtMidiDriver.h"
#include <QLoggingCategory>
Q_LOGGING_CATEGORY(jtMidi, "test.midi", QtWarningMsg)

int main() {
    const QList<bool> on{true};
    midi::RtMidiDriver driver(on, on);
    assert(driver.getBuffer().empty());
    driver.start(on, on);
    assert(driver.getBuffer().size() == 1);
    driver.sendClockStart();
    assert(sent == 1);
    pauseClose = true;
    std::thread release([&]{ driver.release(); });
    while (!closing) std::this_thread::yield();
    assert(driver.getBuffer().empty());
    driver.sendClockPulse();
    assert(sent == 1);
    pauseClose = false;
    release.join();

    std::atomic<bool> running{true};
    std::thread audio([&]{
        while (running) {
            driver.getBuffer();
            driver.sendClockPulse();
        }
    });
    for (int i = 0; i < 5000; ++i) {
        driver.start(on, on);
        driver.stop();
        driver.release();
    }
    running = false;
    audio.join();
    driver.start(on, on);
    assert(driver.getBuffer().size() == 1);
    driver.release();
}
