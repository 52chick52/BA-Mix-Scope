#pragma once
#include <algorithm>
#include <cmath>

struct CharacterStats {
  double total = 0, side = 0, crestSum = 0;
  template <class Block> void add(const Block &channels) {
    double energy = 0, difference = 0, peak = 0;
    for (size_t k = 0; k < channels[0].size(); ++k) {
      double l = channels[0][k], r = channels[1][k];
      energy += (l * l + r * r) * 0.5;
      difference += (l - r) * (l - r) * 0.25;
      peak = std::max(peak, std::max(std::abs(l), std::abs(r)));
    }
    if (energy <= 0 || !std::isfinite(energy))
      return;
    total += energy;
    side += difference;
    crestSum +=
        energy * 10 *
        std::log10(std::max(1., peak * peak * channels[0].size() / energy));
  }
  float width() const { return total > 0 ? float(100 * side / total) : NAN; }
  float crest() const { return total > 0 ? float(crestSum / total) : NAN; }
};
