#pragma once

namespace pocketops {
// Physical keys from M5Cardputer 1.2.0's 4 x 14 matrix, before Fn translation.
struct Controls {
    bool fn = false;
    bool esc = false;
    bool exitRequested() const { return fn && esc; }
    bool reserved() const { return fn || esc; }
};

template <typename Keyboard>
Controls readControls(Keyboard& keyboard) {
    Controls state;
    for (const auto& key : keyboard.keyList()) {
        if (key.x == 0 && key.y == 0) state.esc = true;
        if (key.x == 0 && key.y == 2) state.fn = true;
    }
    return state;
}
} // namespace pocketops
