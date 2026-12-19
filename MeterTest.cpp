#include "BusMeter.h"
#include <cassert>
#include <cstdio>
#include <vector>

int main() {
  // Independent NumPy frequency-domain reference at each sample rate.
  const double expected[][3] = {{-8.576100615, -2.309850190, 1.035549006},
                                {-8.579922183, -2.312607549, 1.031581260},
                                {-8.601544010, -2.329910598, 1.009236127}};
  constexpr int rates[] = {44100, 48000, 96000}, hz[] = {40, 1000, 10000};
  for (int r = 0; r < 3; ++r) {
    for (int i = 0; i < 3; ++i) {
      balance::BusMeter m;
      m.prepare(rates[r]);
      std::vector<float> samples(10 * rates[r]);
      for (size_t k = 0; k < samples.size(); ++k)
        samples[k] = std::sin(k * (6.283185307179586 * hz[i] / rates[r]));
      for (int channels : {1, 2}) {
        m.reset();
        for (size_t k = 0; k < samples.size(); k += 173) {
          const float *block[] = {samples.data() + k, samples.data() + k};
          m.process(block, channels, std::min<size_t>(173, samples.size() - k));
        }
        assert(std::abs(10. * std::log10(m.kPower) - expected[r][i]) < .001);
        assert(std::abs(m.rmsPower - .5f) < 1.e-5f);
      }
    }
    std::printf("%d Hz mono and stereo K levels match offline reference within "
                "0.001 dB\n",
                rates[r]);
  }
}
