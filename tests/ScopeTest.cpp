#include "../Plugin.cpp"
#include "BalanceTest.h"
#include "LegacyTest.h"
#include <iostream>
#undef check
#define check(a)                                                               \
  if (!(a)) {                                                                  \
    std::cerr << "failed line " << __LINE__ << std::endl;                      \
    return 1;                                                                  \
  }
void screenshot(Editor &ed, String name) {
  Image image(Image::ARGB, ed.getWidth(), ed.getHeight(), true);
  Graphics g(image);
  ed.paintEntireComponent(g, true);
  FileOutputStream out(
      File::getCurrentWorkingDirectory().getChildFile(name + ".png"));
  out.setPosition(0);
  out.truncate();
  PNGImageFormat().writeImageToStream(image, out);
}
int main(int argc, char **argv) {
  ScopedJuceInitialiser_GUI gui;
  check(checkBusBalance());
  {
    Scope saved;
    Editor restored(saved);
    check(checkLegacy(saved, restored));
    auto ft = restored.targetCurve();
    saved.setCalibrated(false);
    check(restored.targetCurve() == saved.refs[0][0]);
    saved.setCalibrated(true);
    check(restored.targetCurve() == ft);
    for (int b = 0; b < B; ++b)
      check(std::abs(ft[b] - saved.refs[0][0][b] -
                     calibration::profiles[1][0].delta[b]) < .0001);
    saved.role = 1;
    saved.sync();
    auto bassTarget = restored.targetCurve();
    check(std::abs(balance::bassOffset(bassTarget)) < .001f);
    saved.role = 0;
    saved.sync();
    saved.meter.trimDb = -2.5f;
    if (argc == 2) {
      restored.importFile(File(String::fromUTF8(argv[1])));
      check(saved.refs[0].size() == 2 &&
            saved.engineFor(0, 0) + saved.engineFor(0, 1) == 1);
      auto corrected = restored.targetCurve();
      for (int b = 0; b < B; ++b) {
        float expected =
            (b == 0 ? 2.f : 0.f) + .5f * (calibration::profiles[0][0].delta[b] +
                                          calibration::profiles[1][0].delta[b]);
        check(std::abs(corrected[b] - expected) < .0001);
      }
      MemoryBlock state;
      saved.getStateInformation(state);
      saved.setStateInformation(state.getData(), int(state.getSize()));
      check(restored.targetCurve() == corrected);
      saved.setCalibrated(false);
      check(restored.targetCurve()[0] == 2.f);
      check(saved.meter.trimDb.load() == -2.5f);
      std::cout
          << "Manager blend calibrated exactly once, original state retained"
          << std::endl;
    }
  }
  // A widely spread two-song blend has its mean at zero and quartiles
  // at +/-2 dB at 160 Hz. Add 1 dB to make the visible edges +/-3.
  for (int role : {0, 4}) {
    Scope bus;
    bus.role = role;
    bus.sync();
    bus.prepareToPlay(48000, 128);
    Editor view(bus);
    Curve a{}, b{};
    a[3] = -4;
    b[3] = 4;
    bus.refs[role] = {a, b};
    bus.referenceName = "Wide blend";
    for (float db : {-3.f, -2.5f, 3.f, 3.1f, -3.1f, 4.f}) {
      bus.flat = true;
      bus.showLive = false;
      bus.margin = 1;
      bus.resetMeasurement();
      Curve power{};
      power.fill(1);
      // Cancel out level normalisation without adding any other overshoots.
      power[3] = std::pow(10.f, db / 10);
      for (int i = 4; i <= 10; ++i)
        power[i] = std::pow(10.f, -db / 70);
      while (bus.reading.count < bus.durationFrames() - 1)
        bus.reading.accept(power, 1);
      check(view.suggestedMoves().empty());
      bus.reading.accept(power, 2);
      bus.frames = bus.durationFrames();
      view.timerCallback();
      check(view.targetCurve()[3] == 0 && bus.reading.done());
      auto delta = view.bandCorrections();
      auto moves = view.suggestedMoves();
      if (std::abs(db) <= 3) {
        check(delta[3] == 0 && moves.empty());
        if (role == 0 && db == 3)
          screenshot(view, "edge22");
      } else {
        check(std::abs(delta[3] - (std::copysign(3.f, db) - db)) < .0001f);
        check(moves.size() == 1 && moves[0].frequency == 160 &&
              moves[0].gain * db < 0);
        if (role == 0 && db == 4)
          screenshot(view, "cut22");
        bus.energy.fill(10);
        bus.flat = !bus.flat;
        check(delta == view.bandCorrections());
        bus.margin = 2;
        check(view.bandCorrections()[3] == 0 && view.suggestedMoves().empty());
        bus.margin = 1;
        check(view.suggestedMoves().size() == 1);
      }
    }
    std::cout << "160 Hz blend, inclusive edges, held advice and Extra range "
                 "passed for role "
              << role << std::endl;
  }
  Scope mix, drums, bass;
  Editor master(mix), ed(drums);
  drums.role = 0;
  drums.sync();
  bass.role = 1;
  bass.sync();

  auto folder = File::getSpecialLocation(File::tempDirectory)
                    .getChildFile(Uuid().toString());
  check(folder.createDirectory().wasOk());
  auto file = folder.getChildFile("Modern Rock.json");
  DynamicObject::Ptr songs = new DynamicObject;
  Random rng(421);
  for (int i = 0; i < 5; ++i) {
    DynamicObject::Ptr song = new DynamicObject;
    for (auto role : {"drums", "bass", "other", "vocals", "master"}) {
      Curve base = {-6, -4, 0, 0, -2, -4, -4, -6, -7, -8, -7, -8, -10, -14};
      float mean = 0;
      for (int b = 0; b < B; b++) {
        base[b] += (b == 3 || b == 7 || b == 13) ? float((i - 2) * 3)
                                                 : 2 * rng.nextFloat() - 1;
        if (b >= 3 && b <= 10)
          mean += base[b] / 8;
      }
      Array<var> eq, lo, hi;
      for (float v : base) {
        eq.add(v - mean);
        lo.add(v - mean - 1);
        hi.add(v - mean + 1);
      }
      DynamicObject::Ptr part = new DynamicObject;
      part->setProperty("eq", eq);
      part->setProperty("lower", lo);
      part->setProperty("upper", hi);
      part->setProperty("width", 17);
      part->setProperty("crest", 11);
      part->setProperty("engine", "htdemucs_ft");
      part->setProperty("weak", false);
      part->setProperty("db", String(role) == "drums" ? -12 : -18);
      song->setProperty(role, part.get());
    }
    songs->setProperty("s" + String(i), song.get());
  }
  DynamicObject::Ptr root = new DynamicObject;
  root->setProperty("songs", songs.get());
  check(file.replaceWithText(JSON::toString(root.get())));

  master.importFile(file);
  MidiBuffer midi;
  AudioBuffer<float> a(2, N);
  for (auto sr : {48000, 44100, 96000}) {
    for (auto *p : {&mix, &drums, &bass})
      p->prepareToPlay(sr, 128);
    ed.timerCallback();
    master.timerCallback();
    check(mix.refs[4].size() == 5);
    auto target = master.targetCurve();
    for (int b = 0; b < B; ++b) {
      float mean = 0;
      for (auto &x : mix.refs[4])
        mean += x[b] / 5;
      check(std::abs(target[b] - mean) < .0001f);
    }
    auto start = [&](Editor &e) {
      for (auto *child : e.getChildren())
        if (auto *b = dynamic_cast<TextButton *>(child);
            b && b->getButtonText().startsWith("Measure")) {
          b->onClick();
          return true;
        }
      return false;
    };
    check(start(master) && start(ed));
    check(mix.reading.running());

    AudioBuffer<float> signal(2, N);
    for (int c = 0; c < 2; c++)
      for (int i = 0; i < N; i++) {
        float v = 0;
        for (int b = 0; b < 14; b++)
          v += std::sin(i * 2 * MathConstants<double>::pi * hz[b] / sr +
                        .15 * c) *
               std::pow(10.,
                        (std::array<float, 14>{-7, -4, -4, -2, -4, -8, -9, -8,
                                               -9, -5, -10, -15, -18, -21})[b] /
                            20.);
        signal.setSample(c, i, v);
      }
    auto feed = [&](Scope &s, float value, bool analyse = true) {
      for (int c = 0; c < 2; c++)
        a.copyFrom(c, 0, signal.getReadPointer(c), N, value);
      s.processBlock(a, midi);
      if (analyse)
        s.analyse();
    };
    feed(mix, 0);
    check(mix.reading.count == 0);
    for (int b = 0; b < 4; b++)
      feed(mix, .09, false);
    mix.analyse();
    check(mix.reading.count == 4);
    for (int i = 0; i < mix.durationFrames(); ++i) {
      if (i >= 4)
        feed(mix, .09);
      feed(drums, .08);
      feed(bass, .055);
      if (i == 50 && sr == 48000) {
        master.timerCallback();
        screenshot(master, "during2");
      }
    }
    master.timerCallback();
    ed.timerCallback();
    check(mix.reading.done() && drums.reading.done());

    check(master.suggestedMoves().size() <= 3);
    if (sr == 48000) {
      screenshot(master, "master2");
      ComboBox *selector = nullptr;
      for (auto *child : master.getChildren())
        if (child->getName() == "Balance target")
          selector = dynamic_cast<ComboBox *>(child);
      check(selector && selector->isVisible());
      auto prior = master.targetCurve();
      auto previousEQ = master.bandCorrections();
      selector->setSelectedId(2, sendNotificationSync);
      auto linked = mix.readings();
      check(mix.levelMode == Scope::denseRock && mix.useK);
      check(mix.usableLevels[0].size() >= 4 && mix.overlap == 100);
      check(std::isfinite(linked[0].target) && std::isfinite(linked[1].target));
      check(std::abs(linked[0].target + linked[1].target) < .001f);
      check(prior == master.targetCurve() &&
            previousEQ == master.bandCorrections());
      {
        Scope guitars, vocals;
        guitars.role = 2;
        vocals.role = 3;
        for (auto *group : {&guitars, &vocals}) {
          group->sync();
          group->prepareToPlay(sr, 128);
        }
        for (int i = 0; i < mix.durationFrames(); ++i) {
          feed(drums, .08);
          feed(bass, .055);
          feed(guitars, .087);
          feed(vocals, .096);
        }
        master.timerCallback();
        screenshot(master, "dense23");
        auto rows = mix.readings();
        check(std::isfinite(rows[3].live));
        float before = rows[3].live;
        float trim = -4;
        check(mix.remote(3, trim, true));
        check(std::abs(mix.readings()[3].live - before + 3) < .001f);
      }
      MemoryBlock state;
      mix.getStateInformation(state);
      selector->setSelectedId(1, sendNotificationSync);
      {
        Scope recalled;
        recalled.setStateInformation(state.getData(), int(state.getSize()));
        check(recalled.levelMode == Scope::denseRock &&
              recalled.refs[4].size() == 5);
        check(!std::isfinite(mix.readings()[0].target));
      }
      master.timerCallback();
      drums.flat = true;
      ed.timerCallback();
      screenshot(ed, "drum2");
      MouseEvent event(Desktop::getInstance().getMainMouseSource(),
                       {415.f, 552.f}, {}, 0, 0, 0, 0, 0, &ed, &ed,
                       Time::getCurrentTime(), {415.f, 552.f},
                       Time::getCurrentTime(), 0, false);
      static_cast<Component &>(ed).mouseMove(event);
      screenshot(ed, "hover2");
      static_cast<Component &>(ed).mouseExit(event);
      int tips = 0;
      for (auto *child : ed.getChildren())
        if (auto *tip = dynamic_cast<ui::Help *>(child)) {
          check(tip->getTooltip().isNotEmpty());
          ++tips;
        }
      check(tips == 9);
    }
    check(!master.suggestedMoves().empty());
    for (auto *view : {&master, &ed}) {
      auto delta = view->bandCorrections();
      for (auto move : view->suggestedMoves()) {
        auto b = std::find(hz.begin(), hz.end(), move.frequency) - hz.begin();
        check(b < B && move.gain * delta[b] > 0);
        check(std::abs(move.gain) <= (view == &master ? 2 : 4));
      }
    }
    auto held = mix.live(true);
    feed(mix, .02);
    check(held == mix.live(true));

    float adjust = -6;
    check(mix.remote(0, adjust, true));
    MemoryBlock state;
    drums.getStateInformation(state);
    {
      Scope restored;
      restored.setStateInformation(state.getData(), int(state.getSize()));
      check(restored.role == 0 && restored.meter.trimDb == -6 &&
            restored.flat == drums.flat);

      check(restored.refs == drums.refs &&
            restored.referenceName == "Modern Rock");

      check(!mix.remote(0, adjust, true));
    }
    adjust = 0;
    check(mix.remote(0, adjust, true));
    std::cout << sr << " Hz passed: " << master.suggestedMoves().size()
              << " held master moves, queue, manual start and silence"
              << std::endl;
  }

  auto saved = mix.refs;
  check(file.replaceWithText("{\"songs\":{\"broken\":{}}}"));

  master.importFile(file);
  check(mix.refs == saved);
  for (auto &song : songs->getProperties()) {
    auto data = song.value.getProperty("drums", var());
    data.getDynamicObject()->setProperty("weak", true);
  }
  check(file.replaceWithText(JSON::toString(root.get())));

  master.importFile(file);
  ed.timerCallback();
  check(ed.suggestedMoves().empty());
  check(std::isnan(mix.readings()[0].target));

  check(folder.deleteRecursively());
  std::cout
      << "Weak stem, import integrity, role, duplicate and trim tests passed"
      << std::endl;
}
