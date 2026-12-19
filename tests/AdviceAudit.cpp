// Evaluate a known-match situation. The test input is the original isolated
// part. The single-song target is the estimated stem of the same recording.
// Translation by the reference truth cancels in the loss, so zero versus
// signed error is equivalent. Use the measured presence mask from both sides.
#include "../Calibration.h"
#include "../Fit.h"
#include <cassert>
#include <iostream>

using namespace balance;
struct Counts {
  int total = 0, nonempty = 0, moves = 0;
  double gain = 0;
  void add(const std::vector<Move> &result) {
    ++total;
    if (!result.empty())
      ++nonempty;
    moves += int(result.size());
    for (auto m : result)
      gain += std::abs(m.gain);
  }
};
int main() {
  constexpr Spectrum hz = {40,   63,   100,  160,  250,  400,   630,
                           1000, 1600, 2500, 4000, 6300, 10000, 16000};
  int model, role;
  Counts counts[2][3]{};
  int correct[2][3]{}, wrong[2][3]{}, trials[2][3]{};
  while (std::cin >> model >> role) {
    assert(model >= 0 && model < 2 && role >= 0 && role < 4);
    Spectrum error{}, zero{};
    std::array<bool, 14> active{};
    for (auto &x : error)
      std::cin >> x;
    for (auto &x : active)
      std::cin >> x;
    assert(std::cin.good());
    auto &profile = calibration::profiles[model][role];
    for (int stage = 0; stage < 3; ++stage) {
      auto allowed = active;
      bool bass = stage > 0 && role == 1;
      auto lo = zero, hi = zero;
      for (int k = 0; k < 14; k++) {
        float centre = error[k] + (stage ? profile.delta[k] : 0) -
                       (bass ? bassOffset(error) : 0);
        float range = 1;
        if (stage == 2) {
          range = std::max(range, uncertainty(profile.p90[k], 1));
          if (profile.guard[k] == 1)
            range += .75f;
          if (profile.guard[k] == 2)
            allowed[k] = false;
        }
        lo[k] = centre - range;
        hi[k] = centre + range;
      }
      counts[model][stage].add(fit(hz, zero, lo, hi, 44100, 4, &allowed, bass));
      // Sensitivity check using the same filter response model as the fitter.
      // Keep the measured masks fixed. This is not a listening test.
      int centre = role < 2 ? 2 : 9;
      if (!active[centre])
        continue;
      auto bell = [&](float f, float q, float gain) {
        Spectrum shape{};
        for (int k = 0; k < 14; ++k)
          shape[k] = response(hz[k], f, q, gain, 44100);
        float offset = 0;
        if (bass)
          offset = bassOffset(shape);
        else
          for (int k = 3; k <= 10; ++k)
            offset += shape[k] / 8;
        for (auto &v : shape)
          v -= offset;
        return shape;
      };
      for (float gain : {-6.f, 6.f}) {
        ++trials[model][stage];
        auto x = bell(hz[centre], 1.4f, gain);
        auto moves = fit(hz, x, lo, hi, 44100, 4, &allowed, bass);
        float change = 0;
        for (auto m : moves)
          change += bell(m.frequency, m.q, m.gain)[centre];
        float toward = std::abs(x[centre]) - std::abs(x[centre] + change);
        if (toward > .5f)
          ++correct[model][stage];
        if (toward < -.5f)
          ++wrong[model][stage];
      }
    }
  }
  for (auto &m : counts) {
    for (auto &c : m) {
      auto i = &m - counts;
      auto k = &c - m;
      std::cout << "Perturbations " << trials[i][k] << " helped "
                << correct[i][k] << " hurt " << wrong[i][k] << " | ";
      std::cout << c.total << " comparisons, " << c.nonempty
                << " with suggestions, " << c.moves << " moves, " << c.gain
                << " dB total absolute proposed gain\n";
    }
    if (!m[0].total || m[2].moves >= m[0].moves)
      return 1;
  }
}
