#include "Balance.h"
#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <juce_audio_utils/juce_audio_utils.h>
#include <juce_dsp/juce_dsp.h>
using namespace juce;
struct Meter {
  std::atomic<int> source{-1};
  std::atomic<float> power{0};
  std::atomic<unsigned> stamp{0};
};
struct Network {
  CriticalSection mutex;
  std::vector<Meter *> meters;
};

constexpr int N = 8192, B = 14;
using Curve = std::array<float, B>;
constexpr Curve hz = {40,   63,   100,  160,  250,  400,   630,
                      1000, 1600, 2500, 4000, 6300, 10000, 16000};
class Scope : public AudioProcessor {
public:
  Scope()
      : AudioProcessor(
            BusesProperties()
                .withInput("Input", AudioChannelSet::stereo(), true)
                .withOutput("Output", AudioChannelSet::stereo(), true)) {
    const ScopedLock guard(network->mutex);
    network->meters.push_back(&meter);
  }
  ~Scope() override {
    const ScopedLock guard(network->mutex);
    auto &list = network->meters;
    list.erase(std::remove(list.begin(), list.end(), &meter), list.end());
  }
  SharedResourcePointer<Network> network;
  Meter meter;
  balance::Levels levels;
  float margin = 1;
  bool send = false;
  void sync() { meter.source.store(send && role < 4 ? role : -1); }
  String report() {
    std::array<float, 4> db{};
    const ScopedLock guard(network->mutex);
    auto now = Time::getMillisecondCounter();
    for (auto *m : network->meters) {
      int i = m->source.load();
      if (i >= 0 && now - m->stamp.load() < 500)
        db[i] += m->power.load();
    }
    for (auto &v : db)
      v = Decibels::gainToDecibels(std::sqrt(v));
    if (balance::trim(levels, db) < 2)
      return "Load stem references and play two or more linked post-fader "
             "returns.";
    const char *names[] = {"Drums", "Bass", "Other", "Vocals"};
    String result;
    for (int i = 0; i < 4; i++)
      if (std::isfinite(db[i]))
        result << names[i] << " " << (db[i] > 0 ? "+" : "") << String(db[i], 1)
               << " dB     ";
    return result;
  }
  std::array<std::array<float, N>, 2> ring{}, snapshot{};
  std::array<float, 2 * N> work{};
  std::array<float, N> win{};
  dsp::FFT fft{13};
  int pos = 0;
  double sr = 44100;
  std::atomic<int> slot{0};
  std::atomic<bool> active{false};
  Curve energy{};
  int frames = 0, role = 0;
  std::array<std::vector<Curve>, 5> refs;
  CriticalSection stateLock;
  const String getName() const override { return "BA Mix Scope"; }
  bool acceptsMidi() const override { return false; }
  bool producesMidi() const override { return false; }
  double getTailLengthSeconds() const override { return 0; }
  int getNumPrograms() override { return 1; }
  int getCurrentProgram() override { return 0; }
  void setCurrentProgram(int) override {}
  const String getProgramName(int) override { return {}; }
  void changeProgramName(int, const String &) override {}
  bool isBusesLayoutSupported(const BusesLayout &l) const override {
    return l.getMainInputChannelSet() == l.getMainOutputChannelSet() &&
           (l.getMainOutputChannelSet() == AudioChannelSet::mono() ||
            l.getMainOutputChannelSet() == AudioChannelSet::stereo());
  }
  void prepareToPlay(double s, int) override {
    const ScopedLock lock(stateLock);
    sr = s;
    frames = 0;
    energy.fill(0);
    meter.power = 0;
    pos = 0;
    slot = 0;
    for (int i = 0; i < N; i++)
      win[i] =
          0.5f - 0.5f * std::cos(2 * MathConstants<float>::pi * i / (N - 1));
  }
  void releaseResources() override {}
  void processBlock(AudioBuffer<float> &a, MidiBuffer &) override {
    if (meter.source.load() >= 0 && a.getNumChannels() && a.getNumSamples()) {
      float power = 0;
      for (int c = 0; c < a.getNumChannels(); c++) {
        auto rms = a.getRMSLevel(c, 0, a.getNumSamples());
        power += rms * rms / a.getNumChannels();
      }
      float old = meter.power.load();
      meter.power.store(old +
                        float(1 - std::exp(-a.getNumSamples() / (0.5 * sr))) *
                            (power - old));
      meter.stamp.store(Time::getMillisecondCounter());
    }
    if (!active.load() || a.getNumChannels() == 0)
      return;
    for (int i = 0; i < a.getNumSamples(); i++) {
      ring[0][pos] = a.getSample(0, i);
      ring[1][pos] = a.getSample(jmin(1, a.getNumChannels() - 1), i);
      if (++pos == N) {
        pos = 0;
        if (slot.load() == 0) {
          snapshot = ring;
          slot.store(1);
        }
      }
    }
  }
  void analyse() {
    if (slot.load() != 1)
      return;
    Curve p{};
    for (int c = 0; c < 2; c++) {
      work.fill(0);
      for (int k = 0; k < N; k++)
        work[k] = snapshot[c][k] * win[k];
      fft.performFrequencyOnlyForwardTransform(work.data());
      for (int k = 1; k < N / 2; k++) {
        float f = float(k * sr / N);
        for (int b = 0; b < B; b++)
          if (f >= hz[b] / 1.26f && f < hz[b] * 1.26f)
            p[b] += work[k] * work[k];
      }
    }
    slot.store(0);
    float sum = 0;
    for (float x : p)
      sum += x;
    if (sum > 1e-7f) {
      float alpha = 1.0f / float(jmin(frames + 1, 5));
      for (int b = 0; b < B; b++)
        energy[b] = energy[b] * (1 - alpha) + p[b] * alpha;
      frames = jmin(frames + 1, 1000000);
    }
  }
  Curve live() {
    Curve x{};
    float mean = 0;
    for (int b = 0; b < B; b++) {
      x[b] = 10 * std::log10(jmax(1e-20f, energy[b]));
      if (b >= 3 && b < 11)
        mean += x[b] / 8;
    }
    for (auto &v : x)
      v -= mean;
    return x;
  }
  bool hasEditor() const override { return true; }
  AudioProcessorEditor *createEditor() override;
  void getStateInformation(MemoryBlock &m) override {
    const ScopedLock lock(stateLock);
    DynamicObject::Ptr o = new DynamicObject();
    o->setProperty("role", role);
    o->setProperty("margin", margin);
    o->setProperty("send", send);
    Array<var> lv;
    for (auto &group : levels) {
      Array<var> row;
      for (auto v : group)
        row.add(v);
      lv.add(var(row));
    }
    o->setProperty("levels", var(lv));
    Array<var> all;
    for (auto &group : refs) {
      Array<var> rows;
      for (auto &curve : group) {
        Array<var> row;
        for (auto v : curve)
          row.add(v);
        rows.add(var(row));
      }
      all.add(var(rows));
    }
    o->setProperty("refs", var(all));
    MemoryOutputStream out(m, false);
    out << JSON::toString(var(o.get()));
  }
  void setStateInformation(const void *d, int n) override {
    const ScopedLock lock(stateLock);
    auto v = JSON::parse(String::fromUTF8(static_cast<const char *>(d), n));
    role = jlimit(0, 4, int(v.getProperty("role", 0)));
    send = bool(v.getProperty("send", false));
    sync();
    margin = jlimit(0.f, 6.f, float(v.getProperty("margin", 1)));
    levels = {};
    auto lv = v.getProperty("levels", var());
    if (auto *rows = lv.getArray(); rows && rows->size() == 4)
      for (int i = 0; i < 4; i++)
        if (auto *row = (*rows)[i].getArray())
          for (auto &item : *row)
            if (std::isfinite(float(item)))
              levels[i].push_back(float(item));
    auto all = v.getProperty("refs", var());
    if (auto *a = all.getArray())
      for (int g = 0; g < jmin(5, a->size()); g++) {
        refs[g].clear();
        if (auto *rows = (*a)[g].getArray())
          for (auto &row : *rows)
            if (auto *r = row.getArray(); r && r->size() == B) {
              Curve c;
              for (int b = 0; b < B; b++)
                c[b] = float((*r)[b]);
              refs[g].push_back(c);
            }
      }
  }
};
class Editor : public AudioProcessorEditor, private Timer {
  Scope &p;
  ComboBox roles;
  TextButton load{"Import targets"}, capture{"Capture reference"},
      clear{"Clear targets"}, restart{"Reset average"};
  Label status;
  Slider margin;
  ToggleButton send{"Link post-fader return"};
  TextButton save{"Save library"};
  std::unique_ptr<FileChooser> chooser;
  static float quant(std::vector<float> a, float q) {
    std::sort(a.begin(), a.end());
    float i = q * (a.size() - 1);
    int k = int(i);
    return a[k] + (a[jmin(k + 1, int(a.size() - 1))] - a[k]) * (i - k);
  }

public:
  Editor(Scope &s) : AudioProcessorEditor(s), p(s) {
    setSize(820, 585);
    addAndMakeVisible(save);
    addAndMakeVisible(send);
    addAndMakeVisible(margin);
    margin.setRange(0, 6, 0.5);
    margin.setSliderStyle(Slider::LinearHorizontal);
    margin.setTextValueSuffix(" dB");
    margin.setValue(p.margin, dontSendNotification);
    margin.onValueChange = [this] {
      const ScopedLock lock(p.stateLock);
      p.margin = float(margin.getValue());
    };
    send.setToggleState(p.send, dontSendNotification);
    send.onClick = [this] {
      const ScopedLock lock(p.stateLock);
      p.send = send.getToggleState();
      p.sync();
    };
    save.onClick = [this] {
      chooser = std::make_unique<FileChooser>(
          "Save target library",
          File::getSpecialLocation(File::userDocumentsDirectory)
              .getChildFile("Targets.json"),
          "*.json");
      chooser->launchAsync(
          FileBrowserComponent::saveMode |
              FileBrowserComponent::canSelectFiles |
              FileBrowserComponent::warnAboutOverwriting,
          [safe = Component::SafePointer<Editor>(this)](const FileChooser &fc) {
            if (!safe || fc.getResult() == File{})
              return;
            MemoryBlock data;
            safe->p.getStateInformation(data);
            auto root = JSON::parse(data.toString());
            auto *obj = root.getDynamicObject();
            if (!obj)
              return;
            obj->removeProperty("role");
            obj->removeProperty("send");
            obj->removeProperty("margin");
            bool ok = fc.getResult().replaceWithText(JSON::toString(root));
            safe->status.setText(ok ? "Saved library" : "Save failed",
                                 dontSendNotification);
          });
    };
    roles.addItemList({"Drums", "Bass", "Guitars / other", "Vocals", "Master"},
                      1);
    roles.setSelectedId(p.role + 1, dontSendNotification);
    roles.onChange = [this] {
      const ScopedLock lock(p.stateLock);
      p.role = jlimit(0, 4, roles.getSelectedId() - 1);
      p.sync();
    };
    for (auto *c : std::initializer_list<Component *>{
             &roles, &load, &capture, &clear, &restart, &status})
      addAndMakeVisible(c);
    status.setText("Import measured targets or capture a reference bus.",
                   dontSendNotification);
    restart.onClick = [this] {
      p.frames = 0;
      p.energy.fill(0);
    };
    clear.onClick = [this] {
      const ScopedLock lock(p.stateLock);
      p.refs[p.role].clear();
      if (p.role < 4)
        p.levels[p.role].clear();
    };
    capture.onClick = [this] {
      const ScopedLock lock(p.stateLock);
      if (p.frames >= 4) {
        p.refs[p.role].push_back(p.live());
        status.setText("Captured current rolling average.",
                       dontSendNotification);
      }
    };
    load.onClick = [this] {
      chooser = std::make_unique<FileChooser>("Choose reference_library.json",
                                              File{}, "*.json");
      chooser->launchAsync(
          FileBrowserComponent::openMode | FileBrowserComponent::canSelectFiles,
          [safe = Component::SafePointer<Editor>(this)](const FileChooser &fc) {
            if (safe != nullptr && fc.getResult().existsAsFile())
              safe->importFile(fc.getResult());
          });
    };
    p.active = true;
    startTimerHz(10);
  }
  ~Editor() override {
    stopTimer();
    p.active = false;
  }
  void importFile(File f) {
    auto root = JSON::parse(f);
    if (root.getProperty("refs", var()).size() == 5) {
      const ScopedLock lock(p.stateLock);
      auto *obj = root.getDynamicObject();
      obj->setProperty("role", p.role);
      obj->setProperty("send", p.send);
      obj->setProperty("margin", p.margin);
      auto str = JSON::toString(root);
      p.setStateInformation(str.toRawUTF8(), int(str.getNumBytesAsUTF8()));
      status.setText("Loaded library", dontSendNotification);
      return;
    }
    balance::Levels lv;
    std::array<std::vector<Curve>, 5> incoming;
    const String names[] = {"drums", "bass", "other", "vocals", "master"};
    if (auto *obj = root.getDynamicObject())
      for (auto &lib : obj->getProperties())
        if (auto *songs = lib.value.getDynamicObject())
          for (auto &song : songs->getProperties())
            for (int g = 0; g < 5; g++) {
              auto eq = song.value.getProperty(names[g], var())
                            .getProperty("eq", var());
              if (auto *a = eq.getArray(); a && a->size() == B) {
                Curve c;
                bool valid = true;
                for (int b = 0; b < B; b++) {
                  c[b] = float((*a)[b]);
                  valid &= std::isfinite(c[b]);
                }
                if (valid) {
                  incoming[g].push_back(c);
                  auto db = song.value.getProperty(names[g], var())
                                .getProperty("db", var());
                  if (g < 4 && db.isDouble() && std::isfinite(float(db)))
                    lv[g].push_back(float(db));
                }
              }
            }
    const ScopedLock lock(p.stateLock);
    int count = 0;
    for (int g = 0; g < 5; g++)
      if (!incoming[g].empty()) {
        count += int(incoming[g].size());
        p.refs[g] = std::move(incoming[g]);
        if (g < 4)
          p.levels[g] = std::move(lv[g]);
      }
    status.setText(count ? "Imported " + String(count) + " curves."
                         : "No valid curves found.",
                   dontSendNotification);
  }
  void resized() override {
    roles.setBounds(20, 55, 155, 30);
    load.setBounds(185, 55, 150, 30);
    capture.setBounds(345, 55, 160, 30);
    clear.setBounds(515, 55, 130, 30);
    restart.setBounds(655, 55, 145, 30);
    save.setBounds(20, 495, 140, 30);
    send.setBounds(180, 495, 200, 30);
    margin.setBounds(505, 495, 295, 30);
    status.setBounds(20, 455, 780, 30);
  }
  void timerCallback() override {
    const ScopedLock lock(p.stateLock);
    roles.setSelectedId(p.role + 1, dontSendNotification);
    send.setToggleState(p.send, dontSendNotification);
    send.setVisible(p.role != 4);
    margin.setValue(p.margin, dontSendNotification);
    p.analyse();
    repaint();
  }
  void paint(Graphics &g) override {
    const ScopedLock lock(p.stateLock);
    g.fillAll(Colour(0xff121820));
    g.setColour(Colours::white);
    g.setFont(24);
    g.drawText("BA MIX SCOPE / Live bus analysis", 20, 12, 780, 35,
               Justification::centredLeft);
    auto r = Rectangle<float>(65, 110, 720, 245);
    auto xx = [&](int b) {
      return r.getX() +
             r.getWidth() * float(std::log(hz[b] / 40.f) / std::log(400.f));
    };
    auto yy = [&](float v) {
      return r.getY() + (24.f - jlimit(-48.f, 24.f, v)) * r.getHeight() / 72.f;
    };
    g.setFont(11);
    for (int d = -48; d <= 24; d += 12) {
      g.setColour(Colour(0xff394450));
      g.drawHorizontalLine(int(yy(float(d))), r.getX(), r.getRight());
      g.drawText(String(d), 15, int(yy(float(d))) - 8, 42, 16,
                 Justification::right);
    }
    for (int b = 0; b < B; b++) {
      g.setColour(Colour(0xff9daab7));
      g.drawText(String(int(hz[b])), int(xx(b)) - 20, 360, 40, 18,
                 Justification::centred);
    }
    auto &refs = p.refs[p.role];
    Curve lo{}, hi{}, mid{};
    if (!refs.empty()) {
      for (int b = 0; b < B; b++) {
        std::vector<float> a;
        for (auto &c : refs)
          a.push_back(c[b]);
        lo[b] = quant(a, .25f);
        hi[b] = quant(a, .75f);
        lo[b] -= p.margin;
        hi[b] += p.margin;
        mid[b] = quant(a, .5f);
      }
      Path area;
      area.startNewSubPath(xx(0), yy(lo[0]));
      for (int b = 1; b < B; b++)
        area.lineTo(xx(b), yy(lo[b]));
      for (int b = B - 1; b >= 0; b--)
        area.lineTo(xx(b), yy(hi[b]));
      area.closeSubPath();
      g.setColour(Colour(0xff345e59));
      g.fillPath(area);
    }
    auto line = [&](Curve c, Colour col) {
      Path path;
      path.startNewSubPath(xx(0), yy(c[0]));
      for (int b = 1; b < B; b++)
        path.lineTo(xx(b), yy(c[b]));
      g.setColour(col);
      g.strokePath(path, PathStrokeType(2));
    };
    if (!refs.empty())
      line(mid, Colour(0xff7dc5a9));
    auto x = p.live();
    if (p.frames > 0)
      line(x, Colour(0xfff1bb70));
    g.setColour(Colours::white);
    g.setFont(14);
    g.drawText("Amber: live | Green: reference median / middle 50% | " +
                   String(refs.size()) + " references",
               20, 385, 790, 24, Justification::centredLeft);
    String moves;
    if (!refs.empty() && p.frames >= 4) {
      std::vector<std::pair<float, int>> candidates;
      for (int b = 0; b < B; b++) {
        float d = jlimit(-4.f, 4.f, jlimit(lo[b], hi[b], x[b]) - x[b]);
        if (std::abs(d) >= 1)
          candidates.emplace_back(d, b);
      }
      std::sort(candidates.begin(), candidates.end(), [](auto a, auto b) {
        return std::abs(a.first) > std::abs(b.first);
      });
      for (int i = 0; i < jmin(3, int(candidates.size())); i++) {
        auto [d, b] = candidates[i];
        moves += String(int(hz[b])) + " Hz: " + (d > 0 ? "+" : "") +
                 String(d, 1) + " dB  Q ";
        int left = b, right = b;
        auto outside = [&](int k) {
          return d > 0 ? x[k] < lo[k] : x[k] > hi[k];
        };
        while (left > 0 && outside(left - 1))
          --left;
        while (right + 1 < B && outside(right + 1))
          ++right;
        moves += String(balance::bellQ(hz[b], hz[left], hz[right]), 2) + "    ";
      }
      if (moves.isEmpty())
        moves = "Within reference range.";
    } else
      moves = "Play audio and load a target to see suggested changes.";
    g.drawText("Extra range", 400, 495, 100, 30, Justification::centredLeft);
    g.drawText(p.role == 4
                   ? p.report()
                   : String("Link only on an aux receiving a unity post-fader "
                            "send. Set its output to No Output."),
               20, 540, 780, 30, Justification::centredLeft);
    g.drawText(moves, 20, 420, 790, 30, Justification::centredLeft);
  }
};
AudioProcessorEditor *Scope::createEditor() { return new Editor(*this); }
AudioProcessor *JUCE_CALLTYPE createPluginFilter() { return new Scope(); }
