#pragma once
#include "Balance.h"

namespace balance {
// This describes the recorded references, never the quality of a separation.
struct Agreement {
  int near = 0, total = 0;
  bool known() const { return total >= 2; }
  bool close() const { return known() && near * 4 >= total * 3; }
  bool allowMove() const { return total == 1 || close(); }
};
inline Agreement agreement(const std::vector<float> &centres, float mid) {
  Agreement result;
  result.total = int(centres.size());
  for (float v : centres)
    if (std::abs(v - mid) <= 2.f)
      ++result.near;
  return result;
}
} // namespace balance
