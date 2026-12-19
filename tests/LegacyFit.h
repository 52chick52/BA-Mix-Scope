#pragma once
// Test-only snapshot of Fit.h at 939e9a6c for the historical advice audit.
#include "../Balance.h"

namespace legacy21 {
using balance::Move;
// Response of a digital peaking EQ, averaged over each analyser band.
inline float response(double f, double centre, double q, double gain,
                      double rate) {
  constexpr double tau = 6.283185307179586;
  double a = std::pow(10., gain / 40), w = tau * centre / rate;
  double alpha = std::sin(w) / (2 * q), total = 0;
  int n = 0;
  for (int k = -2; k <= 2; k++) {
    double sample = f * std::exp2(k * 2. / 15.);
    if (sample >= rate * .5)
      continue;
    double angle = tau * sample / rate;
    double x = std::cos(angle) - std::cos(w), y = alpha * std::sin(angle);
    total += (x * x + y * y * a * a) / (x * x + y * y / (a * a));
    ++n;
  }
  return n ? float(10 * std::log10(total / n)) : 0.f;
}
using Spectrum = std::array<float, 14>;
// A few songs can share systematic error. Never assume that averaging
// more than four independent sources removes the residual error.
inline float uncertainty(float p90, int songs) {
  return p90 / std::sqrt(float(std::clamp(songs, 1, 4)));
}
inline float bassOffset(const Spectrum &curve) {
  float offset = 0;
  for (int b = 0; b < 5; ++b)
    offset += curve[b] / 5;
  return offset;
}
inline std::vector<Move> fit(const Spectrum &hz, const Spectrum &live,
                             const Spectrum &low, const Spectrum &high,
                             double rate, float maxMove = 4,
                             const std::array<bool, 14> *allowed = nullptr,
                             bool bassAnchor = false) {
  std::vector<Move> moves;
  Spectrum current = live;
  float peak = *std::max_element(live.begin(), live.end());
  auto active = [&](int b) {
    return (!allowed || (*allowed)[b]) && live[b] >= peak - 45 &&
           hz[b] < rate * .48;
  };
  auto loss = [&](const Spectrum &x) {
    float sum = 0;
    for (int b = 0; b < 14; b++)
      if (active(b)) {
        auto delta = x[b] - std::clamp(x[b], low[b], high[b]);
        sum += delta * delta;
      }
    return sum;
  };
  for (int step = 0; step < 3; step++) {
    float before = loss(current), best = before;
    Spectrum next = current;
    Move choice{};
    for (int b = 0; b < 14; b++) {
      if (!active(b))
        continue;
      float d = std::clamp(current[b], low[b], high[b]) - current[b];
      if (std::abs(d) < 0.8f)
        continue;
      if (std::any_of(moves.begin(), moves.end(),
                      [&](Move m) { return m.frequency == hz[b]; }))
        continue;
      for (float q : {.5f, .7f, 1.f, 1.4f, 2.f})
        for (int n = 2; n * .25f <= std::min(4.f, maxMove); n++) {
          float gain = std::copysign(n * .25f, d);
          Spectrum result = current;
          float offset = 0;
          for (int k = 0; k < 14; k++) {
            float delta = response(hz[k], hz[b], q, gain, rate);
            result[k] += delta;
            if (bassAnchor) {
              if (k < 5)
                offset += delta / 5;
            } else if (k >= 3 && k <= 10)
              offset += delta / 8;
          }
          for (auto &x : result)
            x -= offset;
          float cost = loss(result) + .04f * gain * gain;
          if (cost < best) {
            best = cost;
            next = result;
            choice = {hz[b], gain, q, before - cost};
          }
        }
    }
    if (before - best < .3f)
      break;
    current = next;
    moves.push_back(choice);
  }
  return moves;
}
} // namespace legacy21
