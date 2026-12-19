#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <vector>
namespace balance {
using Levels = std::array<std::vector<float>, 4>;
inline float median(std::vector<float> v) {
  std::sort(v.begin(), v.end());
  return (v[v.size() / 2] + v[(v.size() - 1) / 2]) * 0.5f;
}
inline int trim(const Levels &targets, std::array<float, 4> &db) {
  float sum = 0;
  int n = 0;
  for (int i = 0; i < 4; ++i) {
    if (targets[i].empty() || db[i] < -75) {
      db[i] = NAN;
      continue;
    }
    db[i] = median(targets[i]) - db[i];
    sum += db[i];
    ++n;
  }
  if (n >= 2)
    for (auto &x : db)
      if (std::isfinite(x))
        x = std::clamp(x - sum / n, -6.f, 6.f);
  return n;
}
inline float bellQ(float centre, float bottom, float top) {
  return std::clamp(centre / (top * 1.26f - bottom / 1.26f), 0.45f, 2.2f);
}

struct Move {
  float frequency, gain, q, priority;
};
template <class Curve>
std::vector<Move> suggest(const Curve &hz, const Curve &live, const Curve &low,
                          const Curve &high) {
  std::vector<Move> moves;
  auto peak = *std::max_element(live.begin(), live.end());
  auto delta = [&](size_t b) {
    if (live[b] < peak - 45.f)
      return 0.f;
    return std::clamp(live[b], low[b], high[b]) - live[b];
  };
  for (size_t i = 0; i < live.size();) {
    float d = delta(i);
    if (std::abs(d) < 1) {
      ++i;
      continue;
    }
    size_t first = i, best = i;
    while (++i < live.size() && delta(i) * (d > 0 ? 1.f : -1.f) >= 1.f)
      if (std::abs(delta(i)) > std::abs(delta(best)))
        best = i;
    auto gain = delta(best);
    moves.push_back({hz[best], std::clamp(gain, -4.f, 4.f),
                     bellQ(hz[best], hz[first], hz[i - 1]), std::abs(gain)});
  }
  std::stable_sort(moves.begin(), moves.end(),
                   [](auto a, auto b) { return a.priority > b.priority; });
  if (moves.size() > 3)
    moves.resize(3);
  return moves;
}
} // namespace balance

namespace balance {
inline double frequency(int x) { return 40. * std::pow(400., (x - 65) / 720.); }
inline int relative(const Levels &levels, std::array<float, 4> &live,
                    std::array<float, 4> &target,
                    std::array<float, 4> *lower = nullptr,
                    std::array<float, 4> *upper = nullptr) {
  target.fill(NAN);
  float sum = 0;
  int count = 0;
  for (int i = 0; i < 4; i++) {
    if (!std::isfinite(live[i]) ||
        std::none_of(levels[i].begin(), levels[i].end(),
                     [](float v) { return std::isfinite(v); })) {
      live[i] = NAN;
      continue;
    }
    sum += live[i];
    count++;
  }
  if (count < 2) {
    live.fill(NAN);
    return count;
  }
  // Centre each song before blending so mastering loudness has no vote.
  size_t songs = levels[0].max_size();
  for (int i = 0; i < 4; i++)
    if (std::isfinite(live[i]))
      songs = std::min(songs, levels[i].size());
  // Retain only songs with usable stems for every participating bus.
  // Filtering each column separately would quietly pair different songs.
  std::vector<float> centres;
  std::vector<size_t> indices;
  for (size_t k = 0; k < songs; ++k) {
    float centre = 0;
    for (int i = 0; i < 4; i++)
      if (std::isfinite(live[i]))
        centre += levels[i][k] / count;
    if (std::isfinite(centre)) {
      centres.push_back(centre);
      indices.push_back(k);
    }
  }
  if (indices.empty()) {
    live.fill(NAN);
    return 0;
  }
  float ref = 0;
  for (int i = 0; i < 4; i++)
    if (std::isfinite(live[i])) {
      live[i] -= sum / count;
      auto values = centres;
      for (size_t k = 0; k < indices.size(); k++)
        values[k] = levels[i][indices[k]] - centres[k];
      target[i] = median(values);
      if (lower && upper) {
        std::sort(values.begin(), values.end());
        auto quartile = [&](float fraction) {
          float pos = fraction * (values.size() - 1);
          size_t k = size_t(pos);
          return values[k] +
                 (pos - k) *
                     (values[std::min(k + 1, values.size() - 1)] - values[k]);
        };
        // Leave room for ordinary variation and small separation errors.
        (*lower)[i] = std::min(target[i] - 1.f, quartile(.25f));
        (*upper)[i] = std::max(target[i] + 1.f, quartile(.75f));
      }
      ref += target[i];
    }
  for (int i = 0; i < 4; ++i) {
    target[i] -= ref / count;
    if (lower && upper && std::isfinite(target[i])) {
      (*lower)[i] -= ref / count;
      (*upper)[i] -= ref / count;
    }
  }
  return count;
}
} // namespace balance
