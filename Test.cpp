#include "Balance.h"
#include <cassert>
int main() {
  balance::Levels refs;
  refs[0] = {-10, -14};
  refs[1] = {-16};
  refs[2] = {-10};
  std::array<float, 4> live{-16, -16, -100, -20};
  assert(balance::trim(refs, live) == 2);
  assert(live[0] == 2 && live[1] == -2 && std::isnan(live[2]) &&
         std::isnan(live[3]));
  live = {-20, -24, -100, -20};
  assert(balance::trim(refs, live) == 2 && live[0] == 0 && live[1] == 0);
  live = {-20, -100, -100, -20};
  assert(balance::trim(refs, live) == 1);
  assert(balance::bellQ(1000, 1000, 1000) > 2);
  assert(balance::bellQ(1000, 630, 1600) < 1);

  std::array<float, 5> freq{40, 63, 100, 160, 250},
      signal{-100, -8, -16, -7, 12}, flat{};
  auto moves = balance::suggest(freq, signal, flat, flat);
  assert(moves.size() == 2 && moves[0].frequency == 100 && moves[0].gain == 4);
  assert(moves[1].frequency == 250 && moves[1].gain == -4 &&
         moves[1].q > moves[0].q);
  assert(balance::suggest(freq, flat, flat, flat).empty());
}
