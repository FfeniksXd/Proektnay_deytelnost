#pragma once

#include <algorithm>

// Match the team rules for supported Classic board sizes (3–20).
constexpr int classicWinLength(int size) {
    return size == 4 ? 4 : std::clamp(size - 1, 3, 5);
}
