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
} // namespace balance
