#pragma once
#include <iostream>

// Run before creating other linked instances. Each 10 ms block has an integer
// number of sine cycles, so the test levels are exact even at a block boundary.
inline bool checkBusBalance() {
#define CHECK_BUS(condition)                                                   \
  do {                                                                         \
    if (!(condition)) {                                                        \
      std::cerr << "Bus balance failed at line " << __LINE__ << ": "           \
                << #condition << std::endl;                                    \
      return false;                                                            \
    }                                                                          \
  } while (false)

  constexpr int rate = 48000, n = 480, vocal = 3;
  Scope mix, buses[4];
  float tone[4][n];
  for (int k = 0; k < 4; ++k) {
    buses[k].role = k;
    buses[k].sync();
    buses[k].prepareToPlay(rate, n);
    mix.levels[k] = {-20.f};
    for (int j = 0; j < n; ++j)
      tone[k][j] = .1 * std::sqrt(2.) *
                   std::sin(MathConstants<double>::twoPi * (3 + 2 * k) * j / n);
  }
  mix.masters = {-14.f};
  mix.publish();
  mix.prepareToPlay(rate, n);

  MidiBuffer midi;
  AudioBuffer<float> bus(2, n), sum(2, n);
  auto play = [&](int ms, bool singing, float masterDb = 0.f,
                  float faderDb = 0.f, Scope *post = nullptr) {
    const float gain = singing ? Decibels::decibelsToGain(3.f) : 0.f;
    for (int block = 0; block < ms / 10; ++block) {
      sum.clear();
      for (int k = 0; k < 4; ++k) {
        for (int c = 0; c < 2; ++c)
          bus.copyFrom(c, 0, tone[k], n, k == vocal ? gain : 1.f);
        buses[k].processBlock(bus, midi);
        if (k == vocal) {
          bus.applyGain(Decibels::decibelsToGain(faderDb));
          if (post)
            post->processBlock(bus, midi);
        }
        for (int c = 0; c < 2; ++c)
          sum.addFrom(c, 0, bus, c, 0, n);
      }
      sum.applyGain(Decibels::decibelsToGain(masterDb));
      mix.processBlock(sum, midi);
    }
    return mix.readings();
  };
  // With four equal targets, a 3 dB change moves the average by 0.75 dB.
  auto matches = [&](const auto &rows, float vocalDb) {
    for (int k = 0; k < 4; ++k) {
      const auto &r = rows[k];
      const float expected = vocalDb * (k == vocal ? .75f : -.25f);
      if (r.count != 1 || !(std::abs(r.target) < .1f) ||
          !(std::abs(r.live - expected) < .1f))
        return false;
    }
    return true;
  };
  auto rows = play(20000, true);
  CHECK_BUS(!rows[vocal].post && matches(rows, 3));
  rows = play(4000, false);
  CHECK_BUS(!std::isfinite(rows[vocal].live));
  for (int k = 0; k < vocal; ++k)
    CHECK_BUS(std::abs(rows[k].live - rows[k].target) < .1f);
  CHECK_BUS(matches(play(400, true), 3));

  // Older songs must not silently turn into a dense reference.
  mix.levelMode = Scope::denseLibrary;
  CHECK_BUS(!std::isfinite(mix.readings()[3].target));
  for (int k = 0; k < 4; ++k) {
    DynamicObject::Ptr info = new DynamicObject;
    info->setProperty("activeKDb", -20.f);
    info->setProperty("denseKDb", k == vocal ? -16.f : -20.f);
    mix.details[k].add(var(info.get()));
  }
  mix.publish();
  rows = mix.readings();
  CHECK_BUS(mix.useK && std::abs(rows[3].target - 3) < .001f);
  CHECK_BUS(mix.overlap >= 79 && mix.overlap <= 82);
  auto denseVocal = rows[3].live;
  CHECK_BUS(std::isfinite(denseVocal));
  // Musical level changes in the gap cannot influence a shared comparison.
  rows = play(4000, false);
  for (auto &r : rows)
    CHECK_BUS(!std::isfinite(r.live));
  rows = play(600, true);
  CHECK_BUS(std::abs(rows[3].live - denseVocal) < .1f);
  // Exercise the actual embedded preset as well as the synthetic reference.
  // Match the four relative centres, then move only Vocals around that mix.
  mix.levelMode = Scope::denseRock;
  rows = mix.readings();
  std::array<float, 4> centreTrim{};
  for (int k = 0; k < 4; ++k) {
    centreTrim[k] = rows[k].target - rows[k].live - 3.f;
    CHECK_BUS(centreTrim[k] >= -12 && centreTrim[k] <= 6);
    CHECK_BUS(mix.remote(k, centreTrim[k], true));
  }
  for (const auto &row : play(1000, true))
    CHECK_BUS(std::abs(row.live - row.target) < .05f);
  float up = centreTrim[vocal] + 3;
  CHECK_BUS(mix.remote(vocal, up, true));
  rows = play(4000, false);
  CHECK_BUS(!std::isfinite(rows[vocal].live));
  auto high = play(400, true)[vocal];
  CHECK_BUS(high.live > high.upper &&
            std::abs(high.live - high.target - 2.25f) < .05f);
  float down = centreTrim[vocal] - 3;
  CHECK_BUS(mix.remote(vocal, down, true));
  auto low = play(400, true)[vocal];
  CHECK_BUS(low.live < low.lower &&
            std::abs(low.live - low.target + 2.25f) < .05f);
  for (int k = 0; k < 4; ++k) {
    float zero = 0;
    CHECK_BUS(mix.remote(k, zero, true));
  }
  std::cout << "Dense rock matched at centre and tracked both vocal directions"
            << std::endl;
  mix.levelMode = Scope::library;
  rows = mix.readings();
  CHECK_BUS(mix.useK && std::abs(rows[3].target) < .001f);
  mix.details = {};
  mix.publish();
  CHECK_BUS(matches(mix.readings(), 3) && !mix.useK);
  float trim = -6;
  CHECK_BUS(mix.remote(vocal, trim, true));
  CHECK_BUS(matches(play(100, true), -3));
  for (int c = 0; c < 2; ++c)
    CHECK_BUS(std::abs(Decibels::gainToDecibels(bus.getRMSLevel(c, 0, n)) +
                       23.f) < .01f);
  CHECK_BUS(matches(play(1000, true, -18), -3));

  {
    Scope duplicate;
    duplicate.role = vocal;
    duplicate.sync();
    rows = mix.readings();
    CHECK_BUS(rows[vocal].count == 2 && !std::isfinite(rows[vocal].live));
    CHECK_BUS(!mix.remote(vocal, trim, true));
  }
  // The insert cannot see a downstream +6 dB fader. A unity post-fader
  // send does, and muting it must never fall back to the active insert.
  CHECK_BUS(matches(play(1000, true, 0, 6), -3));
  Scope aux;
  aux.role = vocal;
  aux.send = true;
  aux.sync();
  aux.prepareToPlay(rate, n);
  rows = play(2000, true, 0, 6, &aux);
  CHECK_BUS(rows[vocal].post && matches(rows, 3));
  rows = play(4000, true, 0, -120, &aux);
  CHECK_BUS(rows[vocal].post && !std::isfinite(rows[vocal].live));
  CHECK_BUS(matches(play(400, true, 0, 6, &aux), 3));

  std::cout << "Bus balance passed vocal gaps, trim, master gain, duplicates "
               "and post-fader routing"
            << std::endl;
  return true;
#undef CHECK_BUS
}
