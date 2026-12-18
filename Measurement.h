#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

// Measurements count complete, non-silent FFT windows, never wall-clock ticks.
template <int Bands, int Window> struct Measurement {
  int count = 0, required = 1;
  bool started = false;
  std::array<float, Bands> power{};
  std::uint32_t lastAudio = 0;
  void reset(double rate, bool begin = false) {
    required = std::max(1, int(std::ceil(20.0 * rate / Window)));
    count = 0;
    started = begin;
    power.fill(0);
    lastAudio = 0;
  }
  bool done() const { return started && count == required; }
  bool running() const { return started && !done(); }
  float fraction() const { return float(count) / float(required); }
  bool waiting(std::uint32_t now) const {
    return running() && (count == 0 || now - lastAudio > 650);
  }
  void accept(const std::array<float, Bands> &block, std::uint32_t now) {
    if (!running())
      return;
    float total = 0;
    for (auto v : block)
      total += v;
    if (!(total > 1e-7f) || !std::isfinite(total))
      return;
    lastAudio = now;
    ++count;
    for (int b = 0; b < Bands; ++b)
      power[b] += (block[b] - power[b]) / float(count);
  }
};
