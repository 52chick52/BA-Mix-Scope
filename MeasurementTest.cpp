#include "Measurement.h"
#include <cassert>
#include <cstdio>
int main() {
  for (int rate : {44100, 48000, 96000}) {
    Measurement<2, 8192> m;
    m.reset(rate);
    m.accept({1, 0}, 1);
    assert(!m.started && m.fraction() == 0);
    m.reset(rate, true);
    assert(m.waiting(10));
    m.accept({0, 0}, 100);
    assert(m.count == 0);
    for (int k = 0; k < m.required; ++k) {
      assert(!m.done());
      m.accept(k % 2 ? std::array<float, 2>{0, 1} : std::array<float, 2>{1, 0},
               100);
      if (k == 1) {
        assert(!m.waiting(110) && m.waiting(1000));
        m.accept({0, 0}, 1500);
        assert(m.count == 2 && m.power[0] == .5f);
      }
    }
    assert(m.done() && m.fraction() == 1);
    auto held = m.power;
    for (int k = 0; k < 100; k++)
      m.accept({100, 0}, 5000);
    assert(m.power == held && std::abs(held[0] - .5) < .01);
    m.reset(rate, true);
    assert(m.count == 0 && !m.done() && m.power[0] == 0);
    printf("%d Hz passed manual start, pause, averaging, hold and restart\n",
           rate);
  }
}
