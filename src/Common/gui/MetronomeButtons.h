#pragma once

#include <QPushButton>

// Unlike an exclusive button group, allow both monitoring modes to be off.
// Connect before the audio handlers so the old mode clears first.
inline void linkMetronomeButtons(QPushButton *mute, QPushButton *solo)
{
    QObject::connect(mute, &QPushButton::toggled, solo, [solo](bool on) {
        if (on) solo->setChecked(false);
    });
    QObject::connect(solo, &QPushButton::toggled, mute, [mute](bool on) {
        if (on) mute->setChecked(false);
    });
}
