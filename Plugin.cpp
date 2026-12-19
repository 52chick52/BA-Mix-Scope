#include "Balance.h"
#include "BusMeter.h"
#include "Calibration.h"
#include "Character.h"
#include "Fit.h"
#include "Measurement.h"
#include "RockLevels.h"
#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <juce_audio_utils/juce_audio_utils.h>
#include <juce_dsp/juce_dsp.h>
using namespace juce;
struct Meter {
  std::atomic<float> trimDb{0};
  std::function<void()> changed;
  std::atomic<bool> post{false};
  std::atomic<int> source{-1};
  balance::BusMeter history;
  std::atomic<float> power{0}, kPower{0};
  std::atomic<unsigned> resetId{1}, publishedId{0};
  std::atomic<unsigned> stamp{0};
};
using Details = std::array<Array<var>, 5>;
struct Network {
  Details details;
  String referenceName;
  ChildProcess helper;
  File job;
  bool busy = false;
  uint32 poll = 0;
  String message;
  int revision = 0;
  std::array<std::vector<std::array<float, 14>>, 5> blend;
  balance::Levels targets;
  std::vector<float> masters;
  CriticalSection mutex;
  std::vector<Meter *> meters;
};

constexpr int N = 8192, B = 14;
using Curve = std::array<float, B>;
constexpr Curve hz = {40,   63,   100,  160,  250,  400,   630,
                      1000, 1600, 2500, 4000, 6300, 10000, 16000};
class Scope : public AudioProcessor, private AsyncUpdater {
  void handleAsyncUpdate() override {
    updateHostDisplay(
        AudioProcessorListener::ChangeDetails{}.withNonParameterStateChanged(
            true));
  }

public:
  Scope()
      : AudioProcessor(
            BusesProperties()
                .withInput("Input", AudioChannelSet::stereo(), true)
                .withOutput("Output", AudioChannelSet::stereo(), true)) {
    const ScopedLock guard(network->mutex);
    meter.changed = [this] { triggerAsyncUpdate(); };
    network->meters.push_back(&meter);
    sync();
    pull();
  }
  ~Scope() override {
    cancelPendingUpdate();
    const ScopedLock guard(network->mutex);
    auto &list = network->meters;
    list.erase(std::remove(list.begin(), list.end(), &meter), list.end());
  }
  SharedResourcePointer<Network> network;
  Meter meter;
  unsigned historyId = 0;
  balance::Levels levels;
  Details details;
  String referenceName;
  CharacterStats stats;
  float margin = 1;
  bool send = false, flat = false, calibrated = true;

  int seen = 0, version = 0;
  std::vector<float> masters;
  void publish() {
    const ScopedLock guard(network->mutex);
    network->blend = refs;
    network->referenceName = referenceName;
    network->details = details;
    network->targets = levels;
    network->masters = masters;
    seen = ++network->revision;
    for (auto *m : network->meters)
      m->changed();
    ++version;
  }
  void pull() {
    const ScopedLock guard(network->mutex);
    if (seen != network->revision) {
      refs = network->blend;
      referenceName = network->referenceName;
      details = network->details;
      levels = network->targets;
      masters = network->masters;
      seen = network->revision;
      ++version;
    }
  }
  void sync() {
    const ScopedLock guard(network->mutex);
    if (meter.source.load() != role || meter.post.load() != send) {
      meter.trimDb = 0;
      meter.post = send;
      meter.source = role;
      ++meter.resetId;
    }
  }

  // Control only a unique instrument insert. Never change a silent monitor
  // return.
  bool remote(int index, float &db, bool write) {
    const ScopedLock guard(network->mutex);
    if (role != 4 || index < 0 || index >= 4)
      return false;
    int mastersFound = 0;
    Meter *target = nullptr;
    for (auto *m : network->meters) {
      int id = m->source.load();
      if (id == 4)
        ++mastersFound;
      if (id != index || m->post.load())
        continue;
      if (target)
        return false;
      target = m;
    }
    if (!target || mastersFound != 1)
      return false;
    if (write) {
      target->trimDb = jlimit(-12.f, 6.f, db);
      target->changed();
    } else
      db = target->trimDb.load();
    return true;
  }
  balance::Levels usableLevels;
  int levelVersion = -1;
  enum LevelMode { library, denseRock, denseLibrary };
  int levelMode = library, cachedMode = -1;
  bool useK = false;
  int overlap = 0;

  // Original Manager measurements contain aligned stem/master levels. Only
  // those legacy rows can safely be inferred to have used standard HTDemucs.
  bool aligned(int group, int song) const {
    return group >= 0 && group < 4 && song >= 0 && song < int(masters.size()) &&
           levels[group].size() == masters.size() &&
           std::isfinite(masters[song]) && std::isfinite(levels[group][song]);
  }
  int engineFor(int group, int song) const {
    if (group < 0 || group >= 4 || song < 0)
      return -1;
    auto method =
        song < details[group].size()
            ? details[group][song].getProperty("engine", "").toString()
            : String();
    if (method == "htdemucs_ft")
      return 1;
    if (method == "htdemucs")
      return 0;
    if (method.isEmpty() && aligned(group, song))
      return 0;
    return -1;
  }
  bool weak(int group, int song) const {
    if (group < 0 || group >= 4 || song < 0)
      return false;
    if (song < details[group].size() &&
        bool(details[group][song].getProperty("weak", false)))
      return true;
    return aligned(group, song) && levels[group][song] < masters[song] - 18.f;
  }
  void setCalibrated(bool enabled) {
    const ScopedLock lock(stateLock);
    calibrated = enabled;
    ++version;
    notifySettings();
  }
  struct Row {
    float live = NAN, target = NAN, lower = NAN, upper = NAN;
    bool post = false, signal = false, multipleMixes = false;
    int count = 0;
  };
  void prepareLevels() {
    if (levelVersion == version && levelMode == cachedMode)
      return;
    cachedMode = levelMode;
    levelVersion = version;
    useK = true;
    usableLevels = {};
    if (levelMode == denseRock) {
      for (const auto &song : balance::rockLevels)
        for (int i = 0; i < 4; ++i)
          usableLevels[i].push_back(song[i]);
      return;
    }
    auto level = [&](int i, int k, const char *key) {
      auto v =
          k < details[i].size() ? details[i][k].getProperty(key, var()) : var();
      if ((v.isDouble() || v.isInt() || v.isInt64()) &&
          std::isfinite(float(v)) && std::abs(float(v)) < 500)
        return float(v);
      return float(NAN);
    };
    if (levelMode == denseLibrary) {
      // Keep all four parts together. Never substitute a whole-song
      // estimate or a different recording for a missing dense passage.
      for (int k = 0; k < int(masters.size()); ++k) {
        std::array<float, 4> song{};
        bool valid = true;
        for (int i = 0; i < 4; ++i) {
          song[i] = level(i, k, "denseKDb");
          valid &= aligned(i, k) && !weak(i, k) && std::isfinite(song[i]);
        }
        if (valid)
          for (int i = 0; i < 4; ++i)
            usableLevels[i].push_back(song[i]);
      }
      return;
    }
    usableLevels = levels;
    auto weighted = levels;
    bool any = false, complete = true;
    for (int i = 0; i < 4; ++i) {
      for (int k = 0; k < int(usableLevels[i].size()); ++k) {
        if (weak(i, k)) {
          usableLevels[i][k] = weighted[i][k] = NAN;
          continue;
        }
        any = true;
        weighted[i][k] = level(i, k, "activeKDb");
        complete &= std::isfinite(weighted[i][k]);
      }
    }
    // Keep one convention across the entire blend, including legacy songs.
    useK = any && complete;
    if (useK)
      usableLevels = std::move(weighted);
  }
  // Require simultaneous activity in the linked roles. The running average
  // follows the latest 20 seconds so a vocal break cannot pull vocals down
  // or compare a sung chorus against a separate instrumental passage.
  int sharedLevels(const std::array<Meter *, 4> &sources,
                   const std::array<Row, 4> &rows, std::array<float, 4> &live) {
    std::array<balance::RecentPowers::Frames, 4> powers{};
    std::array<double, 4> gate{}, sum{};
    int roles = 0, count = 100;
    live.fill(NAN);
    for (int i = 0; i < 4; ++i) {
      if (!sources[i])
        continue;
      if (rows[i].multipleMixes || rows[i].count != 1 || !rows[i].signal)
        return 0;
      ++roles;
      int n = sources[i]->history.recent.read(powers[i]);
      count = jmin(count, n);
      int used = 0;
      for (int k = 0; k < n; ++k)
        if (powers[i][k] > 1e-10f) {
          gate[i] += powers[i][k];
          ++used;
        }
      if (!used)
        return 0;
      gate[i] = std::max(1e-10, gate[i] * .1 / used);
    }
    if (roles < 2)
      return 0;
    int together = 0;
    for (int k = 0; k < count; ++k) {
      bool activeFrame = true;
      for (int i = 0; i < 4; ++i)
        if (sources[i] && powers[i][k] < gate[i])
          activeFrame = false;
      if (activeFrame) {
        ++together;
        for (int i = 0; i < 4; ++i)
          sum[i] += powers[i][k];
      }
    }
    if (together >= 10)
      for (int i = 0; i < 4; ++i)
        if (sources[i]) {
          float trim = rows[i].post ? 0.f : sources[i]->trimDb.load();
          live[i] = float(10. * std::log10(sum[i] / together)) + trim;
        }
    return together;
  }
  std::array<Row, 4> readings() {
    std::array<Row, 4> rows{};
    std::array<Meter *, 4> sources{};
    const ScopedLock guard(network->mutex);
    auto now = Time::getMillisecondCounter();
    prepareLevels();
    int mixCount = 0;
    auto db = [&](Meter *m) {
      if (m->publishedId.load() != m->resetId.load() ||
          int32(now - m->stamp.load()) >= 750)
        return float(NAN);
      float power = useK ? m->kPower.load() : m->power.load();
      // The stored history precedes this instance's own linear gain.
      // Applying its current dB once makes the meter track trim changes
      // without retaining several seconds of the previous gain.
      float trim = m->post.load() ? 0.f : m->trimDb.load();
      return power > 0 ? 10.f * std::log10(power) + trim : float(NAN);
    };
    for (auto *m : network->meters) {
      int i = m->source.load();
      mixCount += i == 4;
      if (i < 0 || i >= 4)
        continue;
      auto &row = rows[i];
      bool post = m->post.load();
      if (row.post && !post)
        continue;
      if (!row.post && post)
        row = Row{};
      sources[i] = m;
      row.post = post;
      row.live = db(m);
      ++row.count;
    }

    std::array<float, 4> live{}, target{};
    for (int i = 0; i < 4; ++i) {
      auto &row = rows[i];
      row.multipleMixes = mixCount > 1;
      row.signal = std::isfinite(row.live);
      live[i] = row.count == 1 && !row.multipleMixes ? row.live : float(NAN);
    }
    overlap = levelMode != library ? sharedLevels(sources, rows, live) : 0;
    std::array<float, 4> lower{}, upper{};
    balance::relative(usableLevels, live, target, &lower, &upper);
    for (int i = 0; i < 4; i++) {
      rows[i].live = live[i];
      rows[i].target = target[i];
      rows[i].lower = lower[i];
      rows[i].upper = upper[i];
    }
    return rows;
  }
  using Block = std::array<std::array<float, N>, 2>;
  struct Window {
    Block samples;
    unsigned serial = 0;
  };
  static constexpr unsigned capacity = 8;
  std::unique_ptr<Window[]> windows{new Window[capacity]};
  std::atomic<unsigned> head{0}, tail{0};
  Block ring{};
  std::array<float, 2 * N> work{};
  std::array<float, N> win{};
  dsp::FFT fft{13};
  int pos = 0;
  double sr = 44100;

  std::atomic<bool> active{false};
  Curve energy{};
  Measurement<B, N> reading;
  bool showLive = true;
  std::atomic<unsigned> generation{0};

  std::array<int, B> first{}, last{};
  int frames = 0, role = 4;
  std::array<std::vector<Curve>, 5> refs;
  CriticalSection stateLock;
  const String getName() const override { return "BA Mix Scope 2"; }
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

  SmoothedValue<float> gain;
  float requested = 0;
  std::atomic<bool> flush{false};
  int durationFrames() const { return reading.required; }
  void resetMeasurement(bool start = true) {
    frames = 0;
    energy.fill(0);
    reading.reset(sr, start);
    stats = {};
    ++generation;
    tail.store(head.load());
    flush = true;
    ++version;
  }
  void prepareToPlay(double s, int) override {
    const ScopedLock lock(stateLock);
    bool changedRate = sr != s;
    sr = s;
    for (int b = 0; b < B; b++) {
      first[b] = jlimit(1, N / 2, int(std::ceil(hz[b] / 1.26f * N / s)));
      last[b] = jlimit(1, N / 2, int(std::ceil(hz[b] * 1.26f * N / s)));
    }
    if (changedRate || !reading.started)
      resetMeasurement(false);
    requested = meter.trimDb.load();
    gain.reset(s, 0.025);
    gain.setCurrentAndTargetValue(Decibels::decibelsToGain(requested));
    meter.history.prepare(s);
    ++meter.resetId;
    pos = 0;
    tail.store(head.load());
    for (int i = 0; i < N; i++)
      win[i] =
          0.5f - 0.5f * std::cos(2 * MathConstants<float>::pi * i / (N - 1));
  }
  void releaseResources() override { ++meter.resetId; }
  void processBlock(AudioBuffer<float> &a, MidiBuffer &) override {
    auto resetId = meter.resetId.load();
    int source = meter.source.load();
    if (source >= 0 && source < 4 && a.getNumChannels() && a.getNumSamples()) {
      ScopedNoDenormals noDenormals;
      auto &history = meter.history;
      auto now = Time::getMillisecondCounter();
      if (historyId != resetId || now - meter.stamp.load() >= 750) {
        history.reset();
        historyId = resetId;
      }
      history.process(a.getArrayOfReadPointers(), jmin(2, a.getNumChannels()),
                      a.getNumSamples());
      meter.power = history.rmsPower;
      meter.kPower = history.kPower;
      meter.stamp = now;
      meter.publishedId = resetId;
    }
    if (source >= 0 && source < 4 && !meter.post.load()) {
      float goal = meter.trimDb.load();
      if (goal != requested) {
        requested = goal;
        gain.setTargetValue(Decibels::decibelsToGain(goal));
      }
      if (gain.isSmoothing() || requested != 0)
        gain.applyGain(a, a.getNumSamples());
    } else if (requested != 0 || gain.isSmoothing()) {
      requested = 0;
      gain.setCurrentAndTargetValue(1.f);
    }
    if (!active.load() || a.getNumChannels() == 0)
      return;

    auto serial = generation.load();
    if (flush.exchange(false))
      pos = 0;
    for (int i = 0; i < a.getNumSamples();) {
      auto n = jmin(N - pos, a.getNumSamples() - i);
      for (int c = 0; c < 2; c++)
        std::copy_n(a.getReadPointer(jmin(c, a.getNumChannels() - 1), i), n,
                    ring[c].data() + pos);
      pos += n;
      i += n;
      if (pos == N) {
        pos = 0;
        auto index = head.load(std::memory_order_relaxed);
        if (index - tail.load(std::memory_order_acquire) < capacity) {
          auto &w = windows[index % capacity];
          w.samples = ring;
          w.serial = serial;
          head.store(index + 1, std::memory_order_release);
        }
      }
    }
  }
  void analyse() {
    auto cursor = tail.load(std::memory_order_relaxed);
    auto end = head.load(std::memory_order_acquire);
    for (; cursor != end; ++cursor) {
      auto &w = windows[cursor % capacity];
      if (w.serial == generation.load())
        analyseWindow(w.samples);
      tail.store(cursor + 1, std::memory_order_release);
    }
  }
  void analyseWindow(const Block &snapshot) {
    Curve p{};
    for (int c = 0; c < 2; c++) {
      work.fill(0);
      for (int k = 0; k < N; k++)
        work[k] = snapshot[c][k] * win[k];
      fft.performFrequencyOnlyForwardTransform(work.data());

      for (int b = 0; b < B; b++)
        for (int k = first[b]; k < last[b]; k++)
          p[b] += work[k] * work[k];
    }
    float sum = 0;
    for (float x : p)
      sum += x;
    if (std::isfinite(sum) && sum > 1e-7f) {
      float alpha = 1.0f / float(jmin(frames + 1, 5));
      for (int b = 0; b < B; b++)
        energy[b] = energy[b] * (1 - alpha) + p[b] * alpha;
      if (reading.running())
        stats.add(snapshot);
      reading.accept(p, Time::getMillisecondCounter());
      frames = jmin(frames + 1, 1000000);
    }
  }
  Curve live(bool slow = false) {
    Curve x{};
    float mean = 0;
    for (int b = 0; b < B; b++) {
      x[b] = 10 * std::log10(jmax(1e-20f, slow ? reading.power[b] : energy[b]));
      if (b >= 3 && b < 11)
        mean += x[b] / 8;
    }
    for (auto &v : x)
      v -= mean;
    return x;
  }
  void notifySettings() { triggerAsyncUpdate(); }
  bool hasEditor() const override { return true; }
  AudioProcessorEditor *createEditor() override;
  void getStateInformation(MemoryBlock &m) override {
    const ScopedLock lock(stateLock);
    pull();
    DynamicObject::Ptr o = new DynamicObject();
    o->setProperty("role", role);
    o->setProperty("levelMode", levelMode);
    o->setProperty("referenceName", referenceName);
    o->setProperty("margin", margin);
    o->setProperty("calibrated", calibrated);
    o->setProperty("send", send);
    o->setProperty("flat", flat);
    o->setProperty("showLive", showLive);
    o->setProperty("trimDb", meter.trimDb.load());
    Array<var> lv;
    for (auto &group : levels) {
      Array<var> row;
      for (auto v : group)
        row.add(v);
      lv.add(var(row));
    }
    o->setProperty("levels", var(lv));
    Array<var> db;
    for (auto x : masters)
      db.add(x);
    o->setProperty("masters", var(db));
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
    Array<var> info;
    for (auto &group : details)
      info.add(var(group));
    o->setProperty("details", var(info));
    MemoryOutputStream out(m, false);
    out << JSON::toString(var(o.get()));
  }
  void readLibrary(const var &v) {
    refs = {};
    referenceName = v.getProperty("referenceName", "").toString();
    levels = {};
    details = {};
    auto meta = v.getProperty("details", var());
    if (auto *rows = meta.getArray(); rows && rows->size() == 5)
      for (int k = 0; k < 5; k++)
        if (auto *row = (*rows)[k].getArray())
          details[k] = *row;
    masters.clear();
    auto db = v.getProperty("masters", var());
    if (auto *list = db.getArray())
      for (auto &x : *list)
        masters.push_back(float(x));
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
  void setStateInformation(const void *d, int n) override {
    const ScopedLock lock(stateLock);
    auto v = JSON::parse(String::fromUTF8(static_cast<const char *>(d), n));
    if (!v.isObject())
      return;
    role = jlimit(0, 4, int(v.getProperty("role", 0)));
    levelMode = jlimit(0, 2, int(v.getProperty("levelMode", 0)));
    calibrated = bool(v.getProperty("calibrated", true));
    send = bool(v.getProperty("send", false));
    flat = bool(v.getProperty("flat", false));
    showLive = bool(v.getProperty("showLive", true));
    resetMeasurement(false);
    ++meter.resetId;
    sync();
    float restored = float(v.getProperty("trimDb", 0));
    meter.trimDb = role < 4 && !send && std::isfinite(restored)
                       ? jlimit(-12.f, 6.f, restored)
                       : 0.f;
    margin = jlimit(0.f, 6.f, float(v.getProperty("margin", 1)));
    readLibrary(v);
    ++version;
    if (role == 4 && !refs[4].empty())
      publish();
    else {
      seen = 0;
      pull();
    }
  }
};

#include "Editor.h"
AudioProcessorEditor *Scope::createEditor() { return new Editor(*this); }
AudioProcessor *JUCE_CALLTYPE createPluginFilter() { return new Scope(); }
