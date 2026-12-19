#pragma once
#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>

namespace balance {
// 20 seconds of 200 ms mean powers. The audio thread owns this storage.
// Publish only the result. A missing part never becomes a very quiet part.
// Only the completed 200 ms powers cross between instances. No audio
// leaves the bus. Read the most recent complete history without locks.
class RecentPowers {
  std::array<std::atomic<float>, 100> values{};
  std::atomic<unsigned> sequence{0};

public:
  using Frames = std::array<float, 100>;
  void reset() { sequence.store(0); }
  void publish(float power) {
    auto current = sequence.load();
    values[current % values.size()].store(power);
    sequence.store(current + 1);
  }
  int read(Frames &copy) const {
    auto current = sequence.load();
    int n = int(std::min<size_t>(current, values.size()));
    for (int i = 0; i < n; ++i)
      copy[i] = values[(current - 1 - i) % values.size()].load();
    return sequence.load() == current ? n : 0;
  }
};

class BusMeter {
  struct Filter {
    double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0;
    std::array<double, 2> x{}, y{};
    void configure(double rate, double frequency, double q, bool shelf) {
      double k = std::tan(3.141592653589793 * frequency / rate);
      double a0 = 1 + k / q + k * k;
      a1 = 2 * (k * k - 1) / a0;
      a2 = (1 - k / q + k * k) / a0;
      if (shelf) {
        double h = std::pow(10., 3.999843853973347 / 20.);
        double b = std::pow(h, .4996667741545416);
        b0 = (h + b * k / q + k * k) / a0;
        b1 = 2 * (k * k - h) / a0;
        b2 = (h - b * k / q + k * k) / a0;
      } else {
        b0 = b2 = 1;
        b1 = -2;
      }
    }
    double apply(int c, double s) {
      double v = b0 * s + x[c];
      x[c] = b1 * s - a1 * v + y[c];
      y[c] = b2 * s - a2 * v;
      return v;
    }
    void clear() {
      x = {};
      y = {};
    }
  };
  struct History {
    std::array<double, 100> powers{};
    double sum = 0;
    float finish(int index, int count, int samples) {
      powers[index] = sum / samples;
      sum = 0;
      double total = 0;
      int used = 0;
      for (double v : powers)
        if (v > 1e-10) {
          total += v;
          ++used;
        }
      if (!used)
        return 0;
      // Same relative activity threshold as reference preparation.
      double gate = std::max(1e-10, .1 * total / used);
      if (std::max(powers[index], powers[(index + 99) % 100]) < gate)
        return 0;
      total = 0;
      used = 0;
      for (double v : powers)
        if (v >= gate) {
          total += v;
          ++used;
        }
      return count >= 5 && used >= 2 ? float(total / used) : 0;
    }
  };
  Filter shelf, highpass;
  History plain, weighted;
  int length = 9600, position = 0, index = 0, count = 0;

public:
  float rmsPower = 0, kPower = 0;
  RecentPowers recent;
  void reset() {
    recent.reset();
    shelf.clear();
    highpass.clear();
    plain = {};
    weighted = {};
    position = index = count = 0;
    rmsPower = kPower = 0;
  }
  void prepare(double rate) {
    reset();
    length = std::max(1, int(std::round(rate / 5)));
    // BS.1770 K-weighting. Channel mean and relative gating here are for
    // instrument balance, not an absolute LUFS measurement.
    shelf.configure(rate, 1681.974450955533, .7071752369554196, true);
    highpass.configure(rate, 38.13547087602444, .5003270373238773, false);
  }
  void process(const float *const *input, int channels, int samples) {
    for (int start = 0; start < samples;) {
      int n = std::min(samples - start, length - position);
      for (int c = 0; c < channels; ++c) {
        double raw = 0, k = 0;
        for (int i = start; i < start + n; ++i) {
          double s = input[c][i];
          if (!std::isfinite(s))
            s = 0;
          double v = highpass.apply(c, shelf.apply(c, s));
          raw += s * s;
          k += v * v;
        }
        plain.sum += raw / channels;
        weighted.sum += k / channels;
      }
      start += n;
      position += n;
      if (position == length) {
        count = std::min(count + 1, 100);
        rmsPower = plain.finish(index, count, length);
        kPower = weighted.finish(index, count, length);
        recent.publish(float(weighted.powers[index]));
        index = (index + 1) % 100;
        position = 0;
      }
    }
  }
};
} // namespace balance
