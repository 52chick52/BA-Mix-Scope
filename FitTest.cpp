#include "Fit.h"
#include <cassert>
#include <cstdio>
#include <random>
using namespace balance;
constexpr Spectrum bands = {40,   63,   100,  160,  250,  400,   630,
                            1000, 1600, 2500, 4000, 6300, 10000, 16000};
// Independent sample-domain biquad, followed by a bank of measured sine powers.
void apply(std::vector<double> &audio, Move move, double rate) {
  double w = 2 * 3.141592653589793 * move.frequency / rate,
         a = std::pow(10., move.gain / 40.);
  double alpha = std::sin(w) / (2 * move.q), c = -2 * std::cos(w);
  double x1 = 0, x2 = 0, y1 = 0, y2 = 0;
  for (double &s : audio) {
    double y = ((1 + alpha * a) * s + c * x1 + (1 - alpha * a) * x2 - c * y1 -
                (1 - alpha / a) * y2) /
               (1 + alpha / a);
    x2 = x1;
    x1 = s;
    y2 = y1;
    y1 = y;
    s = y;
  }
}
Spectrum measure(const std::vector<double> &audio, int rate) {
  Spectrum x{};
  float average = 0;
  for (int b = 0; b < 14; b++) {
    double re = 0, im = 0, w = 2 * 3.141592653589793 * bands[b] / rate;
    for (int i = rate; i < rate * 2; i++) {
      re += audio[i] * std::cos(w * i);
      im += audio[i] * std::sin(w * i);
    }
    x[b] = 10 * std::log10(re * re + im * im);
    if (b >= 3 && b <= 10)
      average += x[b] / 8;
  }
  for (auto &v : x)
    v -= average;
  return x;
}
float rms(Spectrum x) {
  double s = 0;
  for (auto a : x)
    s += a * a;
  return std::sqrt(s / 14);
}
int main() {
  for (int rate : {44100, 48000, 96000}) {
    std::vector<double> samples(2 * rate);
    for (auto f : bands)
      for (int i = 0; i < 2 * rate; i++)
        samples[i] += .02 * std::sin(2 * 3.141592653589793 * i * f / rate);
    Spectrum zero{};
    assert(fit(bands, zero, zero, zero, rate).empty());
    apply(samples, {100, 3, 1, 0}, rate);
    apply(samples, {2500, -3, 1.4f, 0}, rate);
    auto initial = measure(samples, rate);
    Spectrum low{}, high{};
    low.fill(-3);
    high.fill(3);
    for (float value : {-3.f, -2.f, 0.f, 2.f, 3.f}) {
      auto held = zero;
      held[3] = value;
      assert(correction(value, -3, 3) == 0);
      assert(fit(bands, held, low, high, rate).empty());
    }
    for (float value : {-12.f, -3.1f, -3.01f, 3.01f, 3.1f, 12.f}) {
      auto held = zero;
      held[3] = value;
      auto moves = fit(bands, held, low, high, rate, 2);
      assert(moves.size() == 1 && moves.front().frequency == 160);
      assert(moves[0].gain * value < 0 && std::abs(moves[0].gain) <= 2);
    }
    assert(correction(2, -1, 4) == 0 && correction(-2, -1, 4) == 1);
    auto quiet = zero;
    quiet[0] = -65;
    auto audible = presence(quiet, zero);
    auto subtle = fit(bands, quiet, low, high, rate, 4, false, &audible);
    assert(subtle.size() == 1 && subtle[0].frequency == 40 &&
           subtle[0].gain > 0 && subtle[0].gain <= 1);
    quiet[3] = 5;
    auto ranked = fit(bands, quiet, low, high, rate, 4, false, &audible);
    assert(ranked[0].frequency == 160 && ranked[0].gain < 0);
    auto fixes = fit(bands, initial, zero, zero, rate);
    assert(!fixes.empty() && fixes.size() <= 3);
    for (auto move : fixes)
      apply(samples, move, rate);
    auto end = measure(samples, rate);
    printf("%d Hz, %zu suggestions, RMS band error %.3f to %.3f dB\n", rate,
           fixes.size(), rms(initial), rms(end));
    assert(rms(end) < .5 * rms(initial));
  }
}
