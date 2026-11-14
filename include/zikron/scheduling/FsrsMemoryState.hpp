#pragma once

namespace zikron::scheduling {

struct FsrsMemoryState {
  float stability_; // The expected memory stability, in days.
  float difficulty_; // A number in the range 1.0-10.0

  // Returns the difficulty normalized to a 0.0-1.0 range.
  float getNormalizedDifficulty() const {
    return (difficulty_ - 1.0f) / 9.0f;
  }

  // Returns the difficulty normalized to a 0.1-1.1 range,
  float getShiftedDifficulty() const {
    return getNormalizedDifficulty() + 0.1f;
  }
};

}
