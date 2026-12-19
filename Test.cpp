#include "Agreement.h"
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

  assert(balance::frequency(65) == 40 && balance::frequency(785) == 16000);
  assert(std::abs(balance::frequency(425) - 800) < 0.01);
  balance::Levels stems;
  stems[0] = {-10, -13, -24};
  stems[1] = {-16, -19, -30};
  std::array<float, 4> target;
  for (float gain : {-30.f, 0.f, 12.f}) {
    live = {-10 + gain, -12 + gain, NAN, NAN};
    assert(balance::relative(stems, live, target) == 2);
    assert(live[0] == 1 && live[1] == -1 && target[0] == 3 && target[1] == -3);
  }
  live = {0, NAN, NAN, NAN};
  assert(balance::relative(stems, live, target) == 1 && std::isnan(live[0]));

  using balance::agreement;
  assert(!agreement({}, 0).allowMove());
  assert(!agreement({1}, 1).known() && agreement({1}, 1).allowMove());
  assert(agreement({-2, 0, 2, 13}, 1).close() == false);
  assert(agreement({0, 0, 2, 13}, 1).close());
  assert(!agreement({-3, 3}, 0).allowMove());
  assert(agreement({-2, 2}, 0).near == 2);
  stems[0] = {NAN, -12, -3};
  stems[1] = {-3, -16, NAN};
  live = {-4, -8, NAN, NAN};
  assert(balance::relative(stems, live, target) == 2 && target[0] == 2 &&
         target[1] == -2);
  stems[1][1] = NAN;
  live = {-4, -8, NAN, NAN};
  assert(balance::relative(stems, live, target) == 0 && std::isnan(live[0]));
}
