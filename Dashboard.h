#pragma once

inline void Editor::prepare() {
  auto &refs = p.refs[p.role];
  auto &meta = p.details[p.role];
  if (cached != p.version || which != p.role || padding != p.margin ||
      p.frames < lastFrame) {
    cached = p.version;
    which = p.role;
    padding = p.margin;
    lastFrame = -1;
    recommendations.clear();
    usable = matching = checked = 0;
    adjustment = {};
    tolerance = {};
    guard = {};
    std::vector<int> engines;
    allowed = {};
    agreement = {};
    mid = {};
    lo = {};
    hi = {};
    std::vector<int> ids;
    std::vector<float> widths, crests;
    int specialist = 0, manual = 0;
    for (int k = 0; k < int(refs.size()); ++k) {
      if (p.weak(p.role, k))
        continue;
      ids.push_back(k);
      auto engine = p.engineFor(p.role, k);
      engines.push_back(engine);
      if (engine >= 0 && p.calibrated)
        ++checked;
      if (k >= meta.size())
        continue;
      auto info = meta[k];
      auto method = info.getProperty("engine", "").toString();
      specialist += method == "htdemucs_ft";
      manual += method == "manual";
      auto width = info.getProperty("width", var()),
           crest = info.getProperty("crest", var());
      if (number(width))
        widths.push_back(float(width));
      if (number(crest))
        crests.push_back(float(crest));
    }
    usable = int(ids.size());
    engineLabel = usable == 0        ? ""
                  : manual == usable ? "Manual"
                  : p.role == 4      ? (manual ? "Mix + manual" : "Full mix")
                  : specialist == usable ? "Demucs FT"
                  : specialist           ? "Mixed models"
                                         : "Standard / legacy";
    targetWidth = widths.empty() ? float(NAN) : quant(widths, .5f);
    targetCrest = crests.empty() ? float(NAN) : quant(crests, .5f);
    if (usable)
      for (int b = 0; b < B; ++b) {
        std::vector<float> a, lows, highs;
        double sum = 0;
        int risk = 0;
        for (int index = 0; index < usable; ++index) {
          int k = ids[index], engine = engines[index];
          float delta = 0;
          if (engine >= 0 && p.calibrated) {
            auto &entry = calibration::profiles[engine][p.role];
            delta = entry.delta[b];
            risk = jmax(risk, entry.guard[b]);
            tolerance[b] += entry.p90[b] / usable;
          }
          adjustment[b] += delta / usable;
          if (bassAnchor())
            delta -= balance::bassOffset(refs[k]);
          float v = refs[k][b] + delta;
          sum += v;
          a.push_back(v);
          auto edge = [&](const char *key) {
            if (k >= meta.size())
              return v;
            auto row = meta[k].getProperty(key, var());
            return row.isArray() && row.size() == B && number(row[b])
                       ? float(row[b]) + delta
                       : v;
          };
          lows.push_back(jmin(v, edge("lower")));
          highs.push_back(jmax(v, edge("upper")));
        }
        // Every distinct usable song contributes equally in dB. Very skewed
        // blends still need to enclose their mean in the displayed range.
        mid[b] = float(sum / usable);
        lo[b] = jmin(mid[b], quant(lows, .25f)) - padding;
        hi[b] = jmax(mid[b], quant(highs, .75f)) + padding;
        guard[b] = risk;
        agreement[b] = balance::agreement(a, mid[b]);
        matching += agreement[b].close();
      }
  }
  if (p.reading.done() && lastFrame < 0) {
    lastFrame = p.frames;
    auto x = comparison(true);
    float floor = *std::max_element(x.begin(), x.end()) - 35.f;
    float refFloor = *std::max_element(mid.begin(), mid.end()) - 35.f;
    Curve eqLo = lo, eqHi = hi;
    for (int b = 0; b < B; ++b) {
      allowed[b] = guard[b] < 2 && agreement[b].allowMove() && x[b] >= floor &&
                   mid[b] >= refFloor;
      // Increase the threshold for proposing a move, never the reference
      // shading.
      auto uncertainty = balance::uncertainty(tolerance[b], usable);
      eqLo[b] = jmin(eqLo[b], mid[b] - uncertainty);
      eqHi[b] = jmax(eqHi[b], mid[b] + uncertainty);
      if (guard[b] == 1) {
        eqLo[b] -= .75f;
        eqHi[b] += .75f;
      }
    }
    if (usable)
      recommendations =
          balance::fit(hz, x, eqLo, eqHi, p.sr, p.role == 4 ? 2.f : 4.f,
                       &allowed, bassAnchor());
  }
}

inline void Editor::paint(Graphics &g) {
  const ScopedLock lock(p.stateLock);
  prepare();
  using namespace ui;
  constexpr auto centre = Justification::centred;
  constexpr auto right = Justification::centredRight;
  const bool master = p.role == 4;
  auto &reading = p.reading;
  bool done = reading.done();
  bool relative = p.flat && usable;
  auto held = comparison(true);
  auto total = int(p.refs[p.role].size());
  auto skipped = total - usable;
  auto signedDb = [](float d, int n = 1) {
    if (std::abs(d) < .5f * std::pow(10.f, -n))
      d = 0;
    return (d > 0 ? "+" : String()) + String(d, n);
  };
  auto freq = [](float f) {
    return f < 1000 ? String(int(f))
                    : String(f / 1000.f, int(f) % 1000 ? 1 : 0) + "k";
  };
  g.fillAll(ground);
  // Header and signal mark.
  for (int i = 0; i < 5; ++i) {
    constexpr int heights[] = {10, 21, 32, 17, 8};
    int h = heights[i];
    box(g, 20 + i * 6, 30 - h / 2, 4, h, i == 2 ? blue : mint, 2);
  }
  text(g, "MIX SCOPE", 59, 10, 118, 40, ink, 21, true);
  box(g, 175, 19, 22, 22, well, 6);
  text(g, "2", 175, 19, 22, 22, mint, 15, true, centre);
  box(g, 16, 60, 864, 290, panel, 12);
  String title = usable  ? p.referenceName.isNotEmpty() ? p.referenceName
                                                        : "Measured target"
                 : total ? "Weak stems excluded"
                         : "Choose a reference";
  text(g, title, 33, 65, 246, 33, ink, 16, true);
  auto key = [&](int x, Colour c, String name) {
    box(g, x, 81, 15, 3, c, 1.5f);
    text(g, name, x + 21, 68, 102, 29, c, 13, true);
  };
  key(327, mint, "Target");
  key(425, p.showLive ? amber : quiet, "Live");
  key(507, done ? blue : quiet, "20 s average");
  constexpr float left = 65, top = 110, width = 790, height = 163;
  auto xx = [](int b) {
    return 65.f + 790.f * float(std::log(hz[b] / 40.f) / std::log(400.f));
  };
  auto yy = [&](float v) {
    return relative ? top + height * (12.f - jlimit(-12.f, 12.f, v)) / 24.f
                    : top + height * (24.f - jlimit(-48.f, 24.f, v)) / 72.f;
  };
  for (int d = relative ? -12 : -48; d <= (relative ? 12 : 24);
       d += relative ? 3 : 12) {
    auto y = int(yy(float(d)));
    g.setColour(d ? edge : quiet.withAlpha(.6f));
    g.drawHorizontalLine(y, left, left + width);
    text(g, String(d), 18, y - 8, 36, 16, d ? muted : ink, 12, false, right);
  }
  text(g, "dB", 22, 88, 32, 16, quiet, 11, true, right);
  int nearest = 0;
  for (int b = 0; b < B; ++b) {
    int x = roundToInt(xx(b));
    if (std::abs(cursorX - x) < std::abs(cursorX - xx(nearest)))
      nearest = b;
    g.setColour(edge.withAlpha(.55f));
    g.drawVerticalLine(x, top, top + height);
    text(g, freq(hz[b]), x - 22, 277, 44, 19, muted, 12.5f, false, centre);
    auto c = !agreement[b].known() ? edge : agreement[b].close() ? mint : amber;
    box(g, x - 19, 301, 38, 4, c, 2);
  }
  auto plot = [&](float v, int b) { return yy(relative ? v - mid[b] : v); };
  if (usable) {
    Path area;
    area.startNewSubPath(xx(0), plot(lo[0], 0));
    for (int b = 1; b < B; ++b)
      area.lineTo(xx(b), plot(lo[b], b));
    for (int b = B - 1; b >= 0; --b)
      area.lineTo(xx(b), plot(hi[b], b));
    area.closeSubPath();
    g.setColour(mint.withAlpha(.17f));
    g.fillPath(area);
  }
  auto line = [&](const Curve &c, Colour col, float stroke) {
    Path path;
    path.startNewSubPath(xx(0), plot(c[0], 0));
    for (int b = 1; b < B; ++b)
      path.lineTo(xx(b), plot(c[b], b));
    g.setColour(col);
    g.strokePath(path, PathStrokeType(stroke, PathStrokeType::curved,
                                      PathStrokeType::rounded));
  };
  if (usable)
    line(mid, mint, 2);
  if (p.showLive && p.frames)
    line(comparison(), amber.withAlpha(done ? .65f : 1.f), 1.7f);
  if (done)
    line(held, blue, 2.5f);
  if (!usable && !p.frames) {
    box(g, 213, 164, 470, 51, well, 10);
    text(g,
         total ? "No reliable target for this role"
               : "Start with My references or choose Songs",
         218, 166, 460, 24, ink, 16, true, centre);
    text(g,
         total ? "Try another recording or use the original mix."
               : "Load once to share the target across your buses.",
         218, 189, 460, 20, muted, 14, false, centre);
  }
  if (cursorX >= 0) {
    g.setColour(ink.withAlpha(.65f));
    g.drawVerticalLine(cursorX, top, top + height);
    String f =
        String(roundToInt(40. * std::pow(400., (cursorX - left) / width))) +
        " Hz";
    String detail = "Nearest band  " + freq(hz[nearest]) + " Hz";
    if (done && usable)
      f += "    " + signedDb(held[nearest] - mid[nearest]) + " dB at " +
           freq(hz[nearest]);
    if (usable >= 2)
      detail = freq(hz[nearest]) + " Hz    " + String(agreement[nearest].near) +
               " of " + String(usable) + " within 2 dB";
    int x = jlimit(66, 633, cursorX - 110);
    box(g, x, 112, 220, checked ? 68 : 47, ink, 7);
    if (checked) {
      String cue = (guard[nearest] == 2 || !agreement[nearest].allowMove())
                       ? "EQ withheld"
                   : guard[nearest] == 1 ? "Cautious EQ"
                                         : "Standard EQ";
      text(g, "Cal " + signedDb(adjustment[nearest], 2) + " dB   /   " + cue, x,
           155, 220, 21, panel, 13, false, centre);
    }
    text(g, f, x, 114, 220, 21, ground, 14, true, centre);
    text(g, detail, x, 135, 220, 20, panel, 13, false, centre);
  }
  text(g, "Agreement", 33, 318, 101, 27, ink, 15, true);
  String summary = usable > 1 ? String(matching) + " / 14 bands agree   /   " +
                                    String(usable) + " targets"
                   : usable   ? "Single target   /   Agreement unavailable"
                   : total    ? "No usable stems"
                              : "Load two or more songs";
  text(g, summary, 166, 318, 308, 27, usable > 1 ? mint : muted, 14, true);
  String note = engineLabel;
  if (checked)
    note += "   /   Calibrated";
  else if (!p.calibrated && !master && usable)
    note += "   /   Original";
  if (skipped)
    note +=
        (note.isEmpty() ? "" : "   /   ") + String(skipped) + " weak skipped";
  if (flash.isNotEmpty())
    note = flash;
  if (p.network->busy)
    note = p.network->message;
  text(g, note, 445, 318, 415, 27, skipped ? amber : muted, 13, false, right);

  bool waiting = reading.waiting(Time::getMillisecondCounter());
  auto phase = done               ? "Complete   /   EQ held"
               : !reading.started ? "Play a representative section"
               : waiting ? (reading.count ? "Paused   /   Play to resume"
                                          : "Waiting for audio")
                         : "Measuring";
  int elapsed = done ? 20 : int(double(reading.count) * N / p.sr);
  text(g, phase, 196, 356, 289, 25, done ? mint : ink, 14, true);
  text(g, String(elapsed) + " / 20 s", 485, 356, 66, 25, muted, 14, false,
       right);
  box(g, 196, 385, 355, 6, edge, 3);
  if (reading.count)
    box(g, 196, 385, roundToInt(355 * reading.fraction()), 6,
        done ? mint : blue, 3);
  text(g, "Extra range", 573, 363, 91, 30, muted, 14, true);

  // Suggestions always have their own space, including on Stereo Out.
  box(g, 16, 408, 864, 69, panel, 11);
  text(g, master ? "Mix EQ" : "Bus EQ", 33, 417, 87, 27, ink, 18, true);
  text(g, "Manual bells", 33, 444, 104, 20, muted, 13);
  if (!recommendations.empty()) {
    for (int i = 0; i < int(recommendations.size()); ++i) {
      auto m = recommendations[i];
      int x = 164 + 235 * i;
      box(g, x, 418, 226, 49, well, 8);
      text(g, String(int(m.frequency)) + " Hz", x + 12, 420, 108, 29, ink, 17,
           true);
      text(g, signedDb(m.gain, 2) + " dB", x + 108, 420, 106, 29,
           m.gain > 0 ? amber : blue, 16, true, right);
      text(g, "Q  " + String(m.q, 2), x + 12, 445, 80, 19, muted, 13);
      text(g, m.gain > 0 ? "BOOST" : "CUT", x + 124, 445, 90, 19, muted, 12,
           true, right);
    }
  } else {
    auto msg = !usable ? (total ? "EQ withheld for weak stems"
                                : "Choose a target to compare this role")
               : !reading.started ? "Press Measure for a 20 second EQ reading"
               : !done            ? "Collecting your average"
                                  : "No clear EQ moves";
    auto hint = !usable ? "Load a song or blend from My references."
                : !done ? "Keep this window open. Suggestions will hold until "
                          "you measure again."
                        : "Small or uncertain differences may be skipped. "
                          "Compare by ear before making changes.";
    text(g, msg, 170, 417, 681, 26, ink, 16, true);
    text(g, hint, 170, 443, 692, 22, muted, 14);
  }
  box(g, 16, 487, 864, 151, panel, 11);
  if (master) {
    auto rows = p.readings();
    auto fmt = [](float d) {
      return std::isfinite(d) ? String(d, 1) + " dB" : String("--");
    };
    text(g, "Balance", 33, 491, 98, 33, ink, 17, true);
    text(g, "Source", 177, 491, 98, 33, muted, 13, true);
    text(g, "Yours", 283, 491, 94, 33, muted, 13, true);
    text(g, "Target", 373, 491, 94, 33, muted, 13, true);
    text(g, "Difference", 463, 491, 164, 33, muted, 13, true);
    text(g, "Bus trim   /   changes audio", 636, 491, 228, 33, muted, 13, true);
    const char *names[] = {"Drums", "Bass", "Guitars / other", "Vocals"};
    for (int i = 0; i < 4; ++i) {
      auto row = rows[i];
      int y = 519 + 28 * i;
      if (i % 2 == 0)
        box(g, 24, y, 848, 26, well.withAlpha(.66f), 5);
      auto label = [&](String t, int x, int w, Colour c) {
        text(g, t, x, y, w, 26, c, 14);
      };
      label(names[i], 33, 139, ink);
      label(!row.count      ? "No link"
            : row.count > 1 ? "Multiple"
            : row.post      ? "Post-fader"
                            : "Pre-fader",
            177, 103, muted);
      label(fmt(row.live), 283, 88, ink);
      label(fmt(row.target), 373, 88, mint);
      float d = row.live - row.target;
      bool weak =
          !p.usableLevels[i].empty() &&
          std::none_of(p.usableLevels[i].begin(), p.usableLevels[i].end(),
                       [](float v) { return std::isfinite(v); });
      if (std::isfinite(d))
        label(std::abs(d) < .05f
                  ? "Even"
                  : String(std::abs(d), 1) + (d > 0 ? " dB high" : " dB low"),
              463, 165, std::abs(d) < 1 ? mint : amber);
      else
        label(row.count > 1         ? "Duplicate"
              : !row.count          ? "Choose role on bus"
              : weak                ? "Weak stem"
              : p.levels[i].empty() ? "Load songs"
                                    : "Need 2+ valid buses",
              463, 168, weak ? amber : muted);
      if (!faders[i].isVisible())
        label(row.post    ? "Use Logic fader"
              : row.count ? "Check links"
                          : "--",
              636, 215, muted);
    }
  } else {
    text(g, "Band levels", 33, 491, 102, 33, ink, 16, true);
    text(g, "20 s average minus target in dB", 165, 491, 414, 33, muted, 14);
    for (int b = 0; b < B; ++b) {
      int x = 30 + 60 * b;
      box(g, x, 526, 56, 54, well, 6);
      text(g, freq(hz[b]), x, 530, 56, 20, muted, 13, false, centre);
      bool show = done && usable;
      auto col = !show || !allowed[b]                 ? muted
                 : held[b] < lo[b] || held[b] > hi[b] ? amber
                                                      : mint;
      text(g, show ? signedDb(held[b] - mid[b]) : String("--"), x, 549, 56, 25,
           col, 15, true, centre);
    }
    text(g,
         p.send ? "Post-fader monitoring   /   Adjust the original Logic fader."
                : "Insert trim    " + signedDb(p.meter.trimDb.load()) +
                      " dB   /   Adjust on Mix bus and leave the Logic fader "
                      "at 0 dB.",
         33, 586, 829, 23, ink, 14);
    text(g,
         p.role == 2 ? "Guitars / other includes keys and accompaniment. Check "
                       "the part by ear."
                     : "For real fader readings, use a unity post-fader send "
                       "to a silent aux and select On post-fader aux there.",
         33, 608, 825, 22, muted, 13);
  }
  auto card = [&](int x, String name, float value, float ref, String unit,
                  String advice) {
    box(g, x, 647, 426, 51, panel, 9);
    text(g, name, x + 16, 650, 112, 25, ink, 15, true);
    if (done)
      text(g,
           String(value, 1) + unit +
               (std::isfinite(ref) ? "    /    Target " + String(ref, 1) + unit
                                   : ""),
           x + 147, 650, 261, 25, blue, 14, true, right);
    text(g,
         !done                ? "Available after a 20 second reading."
         : std::isfinite(ref) ? advice
                              : "Load a measured reference for comparison.",
         x + 16, 673, 397, 20, muted, 13);
  };
  float w = p.stats.width(), c = p.stats.crest();
  card(16, "Stereo width", w, targetWidth, "%",
       w > 50                ? "Check mono compatibility before widening."
       : w < targetWidth - 5 ? "Narrower. Try wider panning and check mono."
       : w > targetWidth + 5 ? "Wider. Check the centre in mono."
                             : "Similar side energy.");
  card(454, "Peak / RMS", c, targetCrest, " dB",
       c > targetCrest + 2   ? "Higher peaks. Audition gentle compression."
       : c < targetCrest - 2 ? "Less peak contrast. Listen for lost punch."
                             : "Similar peak contrast.");
}
