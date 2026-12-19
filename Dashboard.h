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
    usable = checked = 0;
    corrections = {};
    std::vector<int> engines;
    mid = {};
    lo = {};
    hi = {};
    std::vector<int> ids;
    std::vector<float> widths, crests;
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
      auto width = info.getProperty("width", var()),
           crest = info.getProperty("crest", var());
      if (number(width))
        widths.push_back(float(width));
      if (number(crest))
        crests.push_back(float(crest));
    }
    usable = int(ids.size());
    targetWidth = widths.empty() ? float(NAN) : quant(widths, .5f);
    targetCrest = crests.empty() ? float(NAN) : quant(crests, .5f);
    if (usable)
      for (int b = 0; b < B; ++b) {
        std::vector<float> lows, highs;
        double sum = 0;
        for (int index = 0; index < usable; ++index) {
          int k = ids[index], engine = engines[index];
          float delta = 0;
          if (engine >= 0 && p.calibrated)
            delta = calibration::profiles[engine][p.role].delta[b];
          if (bassAnchor())
            delta -= balance::bassOffset(refs[k]);
          float v = refs[k][b] + delta;
          sum += v;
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
      }
  }
  if (usable && p.reading.done() && lastFrame < 0) {
    lastFrame = p.frames;
    auto held = comparison(true);
    for (int b = 0; b < B; ++b)
      corrections[b] = balance::correction(held[b], lo[b], hi[b]);
    auto audible = balance::presence(held, mid);
    recommendations =
        balance::fit(hz, held, lo, hi, p.sr, p.role == 4 ? 2.f : 4.f,
                     bassAnchor(), &audible);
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
  bool show = done && usable;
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
  box(g, 172, 19, 33, 22, well, 6);
  text(g, "2.3", 172, 19, 33, 22, mint, 14, true, centre);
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
  constexpr float left = 65, top = 110, width = 790;
  const int height = master ? 164 : 195;
  auto xx = bandX;
  auto bandLevel = [&](int b, int x, int y) {
    auto d = corrections[b];
    auto col = d == 0 ? mint : amber;
    text(g, show ? signedDb(held[b] - mid[b]) : String("--"), x, y, 56, 20,
         show ? col : muted, 15, true, centre);
    if (show)
      text(g,
           d < 0   ? "CUT"
           : d > 0 ? "BOOST"
                   : "IN",
           x, y + 19, 56, 16, col, 11.5f, true, centre);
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
    text(g, freq(hz[b]), x - 22, master ? 279 : 311, 44, 19, muted, 13, false,
         centre);
    if (master)
      bandLevel(b, x - 28, 298);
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
    int cursorHz = roundToInt(40. * std::pow(400., (cursorX - left) / width));
    if (cursorX == roundToInt(xx(nearest)))
      cursorHz = int(hz[nearest]);
    String f = String(cursorHz) + " Hz";
    int b = nearest;
    if (cursorHz != int(hz[b]))
      f += "    /    " + String(int(hz[b])) + " Hz band";
    int x = cursorX > 590 ? cursorX - 259 : cursorX + 9;
    box(g, x, 112, 250, show ? 91 : usable ? 49 : 28, ink, 7);
    text(g, f, x, 115, 250, 21, ground, 14, true, centre);
    if (usable)
      text(g,
           "Range   " + signedDb(lo[b] - mid[b], 2) + " to " +
               signedDb(hi[b] - mid[b], 2) + " dB",
           x, 136, 250, 21, panel, 14, false, centre);
    if (show) {
      text(g, "20 s average   " + signedDb(held[b] - mid[b], 2) + " dB", x, 157,
           250, 21, panel, 14, false, centre);
      float d = corrections[b];
      String action = "In range";
      if (d != 0)
        action =
            (std::abs(d) < .01f ? String("<0.01") : String(std::abs(d), 2)) +
            (d < 0 ? " dB above range   /   CUT"
                   : " dB below range   /   BOOST");
      text(g, action, x, 178, 250, 21, ground, 14, true, centre);
    }
  }
  String note = p.network->busy ? p.network->message : flash;
  if (note.isNotEmpty()) {
    box(g, 84, 229, 752, 34, well, 8);
    text(g, note, 96, 231, 728, 30, ink, 14, false, centre);
  }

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
      text(g, signedDb(m.gain, 2) + " dB", x + 108, 420, 106, 29, amber, 16,
           true, right);
      text(g, "Q  " + String(m.q, 2), x + 12, 445, 80, 19, muted, 13);
      text(g, m.gain > 0 ? "BOOST" : "CUT", x + 124, 445, 90, 19, muted, 12,
           true, right);
    }
  } else {
    bool outside = std::any_of(corrections.begin(), corrections.end(),
                               [](float d) { return d != 0; });
    auto msg = !usable ? (total ? "No usable target for this role"
                                : "Choose a target to compare this role")
               : !reading.started ? "Press Measure for a 20 second EQ reading"
               : !done            ? "Collecting your average"
               : outside          ? "Outside the EQ frequency range"
                                  : "Within reference range";
    auto hint =
        !usable   ? "Load a song or blend from My references."
        : !done   ? "Keep this window open. Suggestions will hold until "
                    "you measure again."
        : outside ? "Check the highest band your project sample rate supports."
                  : "All 14 bands are inside the shading. No EQ suggested.";
    text(g, msg, 170, 417, 681, 26, ink, 16, true);
    text(g, hint, 170, 443, 692, 22, muted, 14);
  }
  box(g, 16, 487, 864, 151, panel, 11);
  if (master) {
    auto rows = p.readings();
    auto fmt = [](float d) {
      return std::isfinite(d) ? String(d, 1) + " dB" : String("--");
    };
    text(g, "Balance", 33, 488, 98, 29, ink, 17, true);
    bool dense = p.levelMode != Scope::library;
    int linked = int(std::count_if(rows.begin(), rows.end(),
                                   [](auto row) { return row.count == 1; }));
    bool missing =
        p.levelMode == Scope::denseLibrary && p.usableLevels[0].empty();
    String mode = p.useK ? "K-weighted" : "RMS";
    if (dense) {
      mode += "    /    " + String(int(p.usableLevels[0].size())) + " songs";
      if (p.levelMode == Scope::denseLibrary)
        mode += " of " + String(int(p.masters.size()));
    }
    text(g, missing ? String("Reanalyse songs for Dense refs") : mode, 306, 489,
         279, 27, missing ? amber : mint, 13, true);
    text(g,
         dense ? String(p.overlap / 5.f, 1) + " s together   /   20 s live"
               : "Live   /   20 s rolling",
         580, 489, 281, 27, muted, 13, false, right);
    text(g, "Instrument", 33, 514, 122, 22, muted, 13, true);
    text(g, "Source", 177, 514, 98, 22, muted, 13, true);
    text(g, "Yours", 283, 514, 94, 22, muted, 13, true);
    text(g, "Target", 373, 514, 94, 22, muted, 13, true);
    text(g, "vs target", 463, 514, 164, 22, muted, 13, true);
    text(g, "Bus trim   /   changes audio", 636, 514, 228, 22, muted, 13, true);
    const char *names[] = {"Drums", "Bass", "Guitars / other", "Vocals"};
    for (int i = 0; i < 4; ++i) {
      auto row = rows[i];
      int y = 536 + 24 * i;
      if (i % 2 == 0)
        box(g, 24, y, 848, 24, well.withAlpha(.66f), 5);
      auto label = [&](String t, int x, int w, Colour c) {
        text(g, t, x, y, w, 24, c, 14);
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
      if (std::isfinite(d)) {
        bool inside = row.live >= row.lower && row.live <= row.upper;
        label(signedDb(d) + " dB   " +
                  (inside ? "In range" : (d > 0 ? "Above" : "Below")),
              463, 168, inside ? mint : amber);
      } else
        label(row.multipleMixes                        ? "Multiple mix buses"
              : row.count > 1                          ? "Duplicate"
              : !row.count                             ? "Choose role on bus"
              : missing                                ? "No dense target"
              : weak                                   ? "Weak stem"
              : p.usableLevels[i].empty()              ? "Load songs"
              : !row.signal                            ? "Waiting for audio"
              : dense && linked >= 2 && p.overlap < 10 ? "Play together"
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
    text(g, "20 s average relative to the green line (dB)", 165, 491, 414, 33,
         muted, 14);
    for (int b = 0; b < B; ++b) {
      int x = 30 + 60 * b;
      box(g, x, 526, 56, 54, well, 6);
      text(g, freq(hz[b]), x, 527, 56, 17, muted, 13, false, centre);
      bandLevel(b, x, 543);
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
    if (done && std::isfinite(value))
      text(g,
           String(value, 1) + unit +
               (std::isfinite(ref) ? "    /    Target " + String(ref, 1) + unit
                                   : ""),
           x + 147, 650, 261, 25, blue, 14, true, right);
    text(g,
         !done                   ? "Available after a 20 second reading."
         : !std::isfinite(value) ? "No measurement available."
         : std::isfinite(ref)    ? advice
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
