// Evaluate a known-match situation. The test input is the original isolated
// part. The single-song target is the estimated stem of the same recording.
// Translation by the reference truth cancels in the loss, so zero versus
// signed error is equivalent. The 2.2 fitter uses the measured presence mask to
// rank moves.
#include "../Calibration.h"
#include "../Fit.h"
#include "LegacyFit.h"
#include <cassert>
#include <iostream>

using namespace balance;
enum Stage { raw, calibrated, guarded, visible, stages };
struct Counts {
  int trials = 0, correct = 0, wrong = 0;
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
  Counts counts[2][stages]{};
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
    for (int stage = 0; stage < stages; ++stage) {
      Counts &c = counts[model][stage];
      auto allowed = active;
      bool bass = stage != raw && role == 1;
      auto anchor =
          stage == visible ? balance::bassOffset : legacy21::bassOffset;
      auto responseAt =
          stage == visible ? balance::response : legacy21::response;
      auto lo = zero, hi = zero;
      for (int k = 0; k < 14; k++) {
        float centre = error[k] + (stage == raw ? 0 : profile.delta[k]) -
                       (bass ? anchor(error) : 0);
        float range = 1;
        if (stage == guarded) {
          range = std::max(range, legacy21::uncertainty(profile.p90[k], 1));
          if (profile.guard[k] == 1)
            range += .75f;
          if (profile.guard[k] == 2)
            allowed[k] = false;
        }
        lo[k] = centre - range;
        hi[k] = centre + range;
      }
      auto advice = [&](const Spectrum &live) {
        if (stage == visible)
          return balance::fit(hz, live, lo, hi, 44100, 4, bass, &active);
        return legacy21::fit(hz, live, lo, hi, 44100, 4, &allowed, bass);
      };
      c.add(advice(zero));
      // Apply the same perturbations to each policy. Select trials with
      // signal at the test centre, independent of the fitter's band choices.
      int centre = role < 2 ? 2 : 9;
      if (!active[centre])
        continue;
      auto bell = [&](float f, float q, float gain) {
        Spectrum shape{};
        for (int k = 0; k < 14; ++k)
          shape[k] = responseAt(hz[k], f, q, gain, 44100);
        float offset = 0;
        if (bass)
          offset = anchor(shape);
        else
          for (int k = 3; k <= 10; ++k)
            offset += shape[k] / 8;
        for (auto &v : shape)
          v -= offset;
        return shape;
      };
      for (float gain : {-6.f, 6.f}) {
        ++c.trials;
        auto x = bell(hz[centre], 1.4f, gain);
        auto moves = advice(x);
        float change = 0;
        for (auto m : moves)
          change += bell(m.frequency, m.q, m.gain)[centre];
        float toward = std::abs(x[centre]) - std::abs(x[centre] + change);
        if (toward > .5f)
          ++c.correct;
        if (toward < -.5f)
          ++c.wrong;
      }
    }
  }
  const char *labels[stages] = {"Original", "Calibration only", "2.1 guarded",
                                "2.2 visible range"};
  for (int i = 0; i < 2; ++i) {
    const auto &m = counts[i];
    for (int k = 0; k < stages; ++k) {
      const Counts &c = m[k];
      std::cout << (i ? "FT" : "Standard") << " / " << labels[k] << " | "
                << "Perturbations " << c.trials << " helped " << c.correct
                << " hurt " << c.wrong << " | " << c.total << " comparisons, "
                << c.nonempty << " with suggestions, " << c.moves << " moves, "
                << c.gain << " dB total absolute proposed gain\n";
    }
    if (!m[raw].total || m[guarded].moves >= m[raw].moves)
      return 1;
  }
}
