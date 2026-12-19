#pragma once
#include "Balance.h"

namespace balance {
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
inline float bassOffset(const Spectrum &curve) {
  float offset = 0;
  for (int b = 0; b < 5; ++b)
    offset += curve[b] / 5;
  return offset;
}
// Signed distance back to the visible range. Allow for round-off when a
// completed reading is converted from linear power back into decibels.
inline float correction(float value, float low, float high) {
  float d = std::clamp(value, low, high) - value;
  return std::abs(d) < 1e-5f ? 0.f : d;
}
// Faint parts of a stem can contain mainly separation residue. Weight
// audible bands first when choosing three bells. This never changes the
// graph, eligibility, direction or label of a band.
using Presence = std::array<bool, 14>;
inline Presence presence(const Spectrum &live, const Spectrum &target) {
  Presence audible{};
  float a = *std::max_element(live.begin(), live.end()) - 35;
  float b = *std::max_element(target.begin(), target.end()) - 35;
  for (int i = 0; i < 14; ++i)
    audible[i] = live[i] >= a && target[i] >= b;
  return audible;
}
inline std::vector<Move> fit(const Spectrum &hz, const Spectrum &live,
                             const Spectrum &low, const Spectrum &high,
                             double rate, float maxMove = 4,
                             bool bassAnchor = false,
                             const Presence *audible = nullptr) {
  std::vector<Move> moves;
  Spectrum current = live;
  auto distance = [&](const Spectrum &x, int b) {
    return correction(x[b], low[b], high[b]);
  };
  auto faint = [&](int b) { return audible && !(*audible)[b]; };
  auto loss = [&](const Spectrum &x) {
    float sum = 0;
    for (int b = 0; b < 14; ++b) {
      auto d = distance(x, b);
      // A large error in a nearly silent band should not encourage
      // reshaping the whole spectrum via the level-matching offset.
      sum += faint(b) ? .01f * std::abs(d) : d * d;
    }
    return sum;
  };
  for (int step = 0; step < 3; ++step) {
    float before = loss(current), best = before;
    if (best == 0)
      break;
    Spectrum next = current;
    Move choice{}, nearestEdge{};
    for (int b = 0; b < 14; ++b) {
      float d = distance(current, b);
      // A neighbouring bell can change the prediction. Only suggest centres
      // and directions that still match the original completed reading.
      if (d * distance(live, b) <= 0 || hz[b] >= rate * .5)
        continue;
      if (std::any_of(moves.begin(), moves.end(),
                      [&](Move m) { return m.frequency == hz[b]; }))
        continue;
      // Include the actual distance to the edge so even a small miss has
      // a usable starting gain. Limit how far any single bell can reach.
      float cap = faint(b) ? std::min(1.f, maxMove) : maxMove;
      float edge = std::clamp(std::round(std::abs(d) * 100) / 100, .01f, cap);
      float limit = std::min(cap, 2.f * edge);
      float priority = faint(b) ? .01f * edge : std::abs(d);
      if (step == 0 && priority > nearestEdge.priority)
        nearestEdge = {hz[b], std::copysign(edge, d), 1.4f, priority};
      for (float q : {.5f, .7f, 1.f, 1.4f, 2.f})
        for (int n = 0; n * .25f <= limit; ++n) {
          float gain = std::copysign(n == 0 ? edge : n * .25f, d);
          Spectrum result = current;
          float offset = 0;
          for (int k = 0; k < 14; ++k) {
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
          float cost = loss(result) + (faint(b) ? .0004f : .04f) * gain * gain;
          if (cost < best) {
            best = cost;
            next = result;
            choice = {hz[b], gain, q, before - cost};
          }
        }
    }
    if (!choice.frequency) {
      // If overlapping bands conflict, give one edge-directed starting
      // point instead of stacking filters predicted to work against it.
      if (step == 0 && nearestEdge.frequency)
        moves.push_back(nearestEdge);
      break;
    }
    moves.push_back(choice);
    current = next;
  }
  return moves;
}
} // namespace balance
