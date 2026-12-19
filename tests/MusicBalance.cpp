#include "../Plugin.cpp"
#include <cmath>
#include <cstdlib>
#include <fstream>
#include <iostream>

// Driven by check_balance.py. Each .raw frame has four planar stereo stems.
int main(int argc, char **argv) {
  if (argc != 2 || std::atoi(argv[1]) < 1)
    return 9;
  ScopedJuceInitialiser_GUI gui;
  float maxError = 0;
  int points = 0, paused = 0;
  for (int k = 0; k < std::atoi(argv[1]); k++) {
    Scope mix, s[4];
    mix.levelMode = Scope::denseRock;
    for (int i = 0; i < 4; i++) {
      s[i].role = i;
      s[i].sync();
      s[i].prepareToPlay(44100, 128);
    }
    int passed = 0;
    MidiBuffer midi;
    std::string file = "live" + std::to_string(k);
    std::ifstream ref(file + ".expected"),
        audio(file + ".raw", std::ios::binary);
    int frames;
    double db[4];
    AudioBuffer<float> buf(2, 8820);
    while (ref >> frames >> db[0] >> db[1] >> db[2] >> db[3]) {
      for (int i = 0; i < 4; i++) {
        for (int c = 0; c < 2; c++)
          if (!audio.read((char *)buf.getWritePointer(c), 8820 * 4))
            return 1;
        for (int j = 0; j < 8820; j += 128) {
          AudioBuffer<float> sub(buf.getArrayOfWritePointers(), 2, j,
                                 std::min(8820 - j, 128));
          s[i].processBlock(sub, midi);
        }
      }
      auto rows = mix.readings();
      if (frames == 0) {
        for (auto row : rows)
          if (std::isfinite(row.live))
            return 2;
        ++paused;
        continue;
      }
      if (mix.overlap != frames)
        return 3;
      for (int i = 0; i < 4; i++) {
        float err = std::abs(rows[i].live - db[i]);
        if (!(err < .001f))
          return 4;
        maxError = std::max(maxError, err);
      }
      // The per-group mean shifts by -1.5 dB for a -6 dB vocal cut.
      float delta = -6;
      if (!mix.remote(3, delta, true))
        return 5;
      auto adjusted = mix.readings();
      for (int i = 0; i < 4; i++)
        if (!(std::abs(adjusted[i].live - rows[i].live -
                       (i == 3 ? -4.5f : 1.5f)) < .001f))
          return 6;
      delta = 0;
      if (!mix.remote(3, delta, true))
        return 7;
      ++points;
      ++passed;
    }
    std::cout << "Clip " << k + 1 << " compared frames " << passed << std::endl;
    if (!passed || !ref.eof() || audio.peek() != EOF)
      return 8;
  }
  std::cout << "Verified " << points << " comparisons with -6 dB trim, "
            << paused << " waits, max live error " << maxError
            << " dB vs offline K meter" << std::endl;
}
