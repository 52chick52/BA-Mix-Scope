#include "Balance.h"
#include "Character.h"
#include "Fit.h"
#include "Measurement.h"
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
  std::atomic<float> power{0};
  std::atomic<unsigned> stamp{0};
};
using Details = std::array<Array<var>, 5>;
struct Network {
  Details details;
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
  balance::Levels levels;
  Details details;
  CharacterStats stats;
  float margin = 1;
  bool send = false, flat = false;

  int seen = 0, version = 0;
  std::vector<float> masters;
  void publish() {
    const ScopedLock guard(network->mutex);
    network->blend = refs;
    network->details = details;
    network->targets = levels;
    network->masters = masters;
    seen = ++network->revision;
    ++version;
  }
  void pull() {
    const ScopedLock guard(network->mutex);
    if (seen != network->revision) {
      refs = network->blend;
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
      meter.power = 0;
    }
    meter.post = send;
    meter.source = role;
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
  struct Row {
    float live = NAN, target = NAN;
    bool post = false;
    int count = 0;
  };
  std::array<Row, 4> readings() {
    std::array<Row, 4> rows{};
    const ScopedLock guard(network->mutex);
    auto now = Time::getMillisecondCounter();
    auto db = [&](Meter *m) {
      float v = m->power.load();
      return now - m->stamp.load() < 750 && v > 1e-8f ? 10.f * std::log10(v)
                                                      : float(NAN);
    };

    for (auto *m : network->meters) {
      int i = m->source.load();
      if (i < 0 || i >= 4)
        continue;
      auto &row = rows[i];
      bool post = m->post.load();
      if (row.post && !post)
        continue;
      if (!row.post && post)
        row = Row{};
      row.post = post;
      row.live = db(m);
      ++row.count;
    }

    std::array<float, 4> live{}, target{};
    for (int i = 0; i < 4; i++)
      live[i] = rows[i].count == 1 ? rows[i].live : float(NAN);
    balance::relative(levels, live, target);
    for (int i = 0; i < 4; i++) {
      rows[i].live = live[i];
      rows[i].target = target[i];
    }
    return rows;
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
  Measurement<B, N> reading;
  bool showLive = true;
  std::atomic<unsigned> generation{0};
  unsigned snapshotGeneration = 0;
  std::array<int, B> first{}, last{};
  int frames = 0, role = 4;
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
    slot = 0;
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
    meter.power = 0;
    pos = 0;
    slot = 0;
    for (int i = 0; i < N; i++)
      win[i] =
          0.5f - 0.5f * std::cos(2 * MathConstants<float>::pi * i / (N - 1));
  }
  void releaseResources() override {}
  void processBlock(AudioBuffer<float> &a, MidiBuffer &) override {
    int source = meter.source.load();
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
    if (source >= 0 && source < 4 && a.getNumChannels() && a.getNumSamples()) {
      float power = 0;
      for (int c = 0; c < a.getNumChannels(); c++) {
        auto rms = a.getRMSLevel(c, 0, a.getNumSamples());
        power += rms * rms / a.getNumChannels();
      }
      float old = meter.power.load();
      meter.power.store(old +
                        float(1 - std::exp(-a.getNumSamples() / (2.0 * sr))) *
                            (power - old));
      meter.stamp.store(Time::getMillisecondCounter());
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
        if (slot.load() == 0) {
          snapshotGeneration = serial;
          snapshot = ring;
          slot.store(1);
        }
      }
    }
  }
  void analyse() {
    if (slot.load() != 1)
      return;
    if (snapshotGeneration != generation.load()) {
      slot.store(0);
      return;
    }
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
    if (sum > 1e-7f) {
      float alpha = 1.0f / float(jmin(frames + 1, 5));
      for (int b = 0; b < B; b++)
        energy[b] = energy[b] * (1 - alpha) + p[b] * alpha;
      if (reading.running() && std::isfinite(sum))
        stats.add(snapshot);
      reading.accept(p, Time::getMillisecondCounter());
      frames = jmin(frames + 1, 1000000);
    }
    slot.store(0);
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
  bool hasEditor() const override { return true; }
  AudioProcessorEditor *createEditor() override;
  void getStateInformation(MemoryBlock &m) override {
    const ScopedLock lock(stateLock);
    pull();
    DynamicObject::Ptr o = new DynamicObject();
    o->setProperty("role", role);
    o->setProperty("margin", margin);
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
    role = jlimit(0, 4, int(v.getProperty("role", 0)));
    send = bool(v.getProperty("send", false));
    flat = bool(v.getProperty("flat", false));
    showLive = bool(v.getProperty("showLive", true));
    resetMeasurement(false);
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
class Editor : public AudioProcessorEditor, private Timer {
  Scope &p;
  ComboBox roles;
  TextButton folder{"Folder"}, library{"Load library"};
  Curve lo{}, hi{}, mid{};
  float targetWidth = NAN, targetCrest = NAN;
  int cached = -1, which = -1, lastFrame = -1;
  float padding = -1;
  String moves;
  TextButton load{"Songs..."}, capture{"Add as target"}, clear{"Clear targets"},
      restart{"Reset average"};
  Label status;
  Slider margin;
  ToggleButton flat{"Flat target"}, liveSwitch{"Live"};
  bool wasWaiting = false;
  void syncReading() {
    auto &r = p.reading;
    restart.setButtonText(r.done()      ? "Measure again"
                          : r.running() ? "Restart"
                                        : "Measure");
    capture.setEnabled(r.done());
    liveSwitch.setToggleState(p.showLive, dontSendNotification);
  }
  TextButton mine{"My references"};
  void browse() {
    auto dir = File::getSpecialLocation(File::userHomeDirectory)
                   .getChildFile(
                       "Library/Application Support/BA Mix Scope/References");
    auto files = dir.findChildFiles(File::findFiles, false, "*.json");
    files.sort();
    PopupMenu menu;
    menu.addItem(1, "Open BA Reference Manager...");
    menu.addItem(2, "Load measurements from file...");
    menu.addSeparator();
    for (int i = 0; i < files.size(); i++)
      menu.addItem(i + 3, files[i].getFileNameWithoutExtension());
    if (files.isEmpty())
      menu.addItem(3, "No measured references yet", false);
    menu.showMenuAsync(
        PopupMenu::Options{}.withTargetComponent(&mine).withMaximumNumColumns(
            2),
        [safe = Component::SafePointer<Editor>(this), files](int id) {
          if (!safe || id == 0)
            return;
          if (id == 1) {
            if (!File("/Applications/BA Reference Manager.app")
                     .startAsProcess())
              safe->status.setText("Open BA Reference Manager in Applications.",
                                   dontSendNotification);
            return;
          }
          if (id == 2) {
            safe->library.triggerClick();
            return;
          }
          if (id - 3 < files.size()) {
            auto file = files[id - 3];
            if (file.existsAsFile()) {
              safe->importFile(file);
              safe->status.setText("Shared target   /   " +
                                       file.getFileNameWithoutExtension(),
                                   dontSendNotification);
            }
          }
        });
  }
  std::array<Slider, 4> faders;
  unsigned ticks = 0;
  int cursorX = -1;
  void refreshFaders() {
    for (int i = 0; i < 4; i++) {
      auto &f = faders[i];
      float v = 0;
      bool enabled = p.remote(i, v, false);
      f.setVisible(enabled);
      if (enabled && !f.isMouseButtonDown())
        f.setValue(v, dontSendNotification);
    }
  }
  void mouseMove(const MouseEvent &e) override {
    int x = e.x >= 65 && e.x <= 785 && e.y >= 110 && e.y <= 355 ? e.x : -1;
    if (x != cursorX) {
      cursorX = x;
      repaint();
    }
  }
  void mouseExit(const MouseEvent &) override {
    cursorX = -1;
    repaint();
  }

  ToggleButton send{"On post-fader aux"};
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
    setSize(820, 725);
    addAndMakeVisible(liveSwitch);
    liveSwitch.onClick = [this] {
      const ScopedLock lock(p.stateLock);
      p.showLive = liveSwitch.getToggleState();
      repaint();
    };
    syncReading();
    addAndMakeVisible(flat);
    addAndMakeVisible(mine);
    flat.setToggleState(p.flat, dontSendNotification);
    flat.onClick = [this] {
      const ScopedLock lock(p.stateLock);
      p.flat = flat.getToggleState();
      repaint();
    };
    mine.onClick = [this] { browse(); };
    for (int i = 0; i < 4; i++) {
      auto &f = faders[i];
      addChildComponent(f);
      f.setRange(-12, 6, 0.1);
      f.setSliderStyle(Slider::LinearHorizontal);
      f.setTextBoxStyle(Slider::TextBoxRight, true, 66, 22);
      f.setTextValueSuffix(" dB");
      f.setDoubleClickReturnValue(true, 0);
      f.setScrollWheelEnabled(false);
      f.setColour(Slider::trackColourId, Colour(0xff7dc5a9));
      f.onValueChange = [this, i] {
        float value = float(faders[i].getValue());
        p.remote(i, value, true);
      };
    }
    refreshFaders();
    addAndMakeVisible(folder);
    addAndMakeVisible(library);
    send.setVisible(p.role != 4);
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
            obj->removeProperty("flat");
            obj->removeProperty("showLive");
            obj->removeProperty("trimDb");
            obj->removeProperty("margin");
            bool ok = fc.getResult().replaceWithText(JSON::toString(root));
            safe->status.setText(ok ? "Saved library" : "Save failed",
                                 dontSendNotification);
          });
    };
    roles.addItemList({"Drums", "Bass", "Guitars / other", "Vocals", "Mix bus"},
                      1);
    roles.setSelectedId(p.role + 1, dontSendNotification);
    roles.onChange = [this] {
      const ScopedLock lock(p.stateLock);
      p.role = jlimit(0, 4, roles.getSelectedId() - 1);
      p.resetMeasurement(false);
      syncReading();
      p.send = false;
      p.sync();
    };
    for (auto *c : std::initializer_list<Component *>{
             &roles, &load, &capture, &clear, &restart, &status})
      addAndMakeVisible(c);
    status.setText("Use Measure to check your mix. Add as target saves your "
                   "own sound as another reference.",
                   dontSendNotification);
    restart.onClick = [this] {
      const ScopedLock lock(p.stateLock);
      p.resetMeasurement(true);
      syncReading();
      repaint();
    };
    clear.onClick = [this] {
      const ScopedLock lock(p.stateLock);
      p.refs[p.role].clear();
      p.details[p.role].clear();
      if (p.role < 4)
        p.levels[p.role].clear();
      else
        p.masters.clear();
      p.publish();
    };
    capture.onClick = [this] {
      const ScopedLock lock(p.stateLock);
      if (p.reading.done()) {
        p.refs[p.role].push_back(p.live(true));
        DynamicObject::Ptr info = new DynamicObject();
        info->setProperty("width", p.stats.width());
        info->setProperty("crest", p.stats.crest());
        p.details[p.role].add(var(info.get()));
        p.publish();
        status.setText("Captured measured tonal average.",
                       dontSendNotification);
      }
    };
    load.onClick = [this] { choose(false); };
    folder.onClick = [this] { choose(true); };
    library.onClick = [this] {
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
    startTimerHz(20);
  }
  ~Editor() override {
    stopTimer();
    p.active = false;
  }

  void choose(bool directory) {
    if (p.network->busy)
      return;
    chooser = std::make_unique<FileChooser>(
        directory ? "Choose a reference folder" : "Choose reference songs",
        File{}, directory ? "*" : "*.mp3;*.wav;*.aif;*.aiff;*.flac");
    chooser->launchAsync(
        FileBrowserComponent::openMode |
            (directory ? FileBrowserComponent::canSelectDirectories
                       : (FileBrowserComponent::canSelectFiles |
                          FileBrowserComponent::canSelectMultipleItems)),
        [safe = Component::SafePointer<Editor>(this)](const FileChooser &fc) {
          if (!safe || fc.getResults().isEmpty())
            return;
          safe->begin(fc.getResults());
        });
  }
  void begin(const Array<File> &files) {
    auto &net = *p.network;
    if (net.busy)
      return;
    Array<var> paths;
    for (auto &f : files)
      paths.add(f.getFullPathName());
    net.job = File::getSpecialLocation(File::tempDirectory)
                  .getChildFile("BAMix-" + Uuid().toString());
    net.busy =
        net.job.createDirectory().wasOk() &&
        net.job.getChildFile("files.json")
            .replaceWithText(JSON::toString(var(paths))) &&
        net.helper.start(
            StringArray{"/usr/bin/nice", "-n", "10",
                        "/Applications/BA Mix Scope/Prepare References.command",
                        "--batch", net.job.getFullPathName()},
            0);
    net.message =
        net.busy ? "Starting local separation. First use downloads the model."
                 : "Cannot launch helper. Run Prepare References in "
                   "Applications and use Load library.";
    status.setText(net.message, dontSendNotification);
  }
  bool watching = false;
  void poll() {
    auto &net = *p.network;
    if (!net.busy) {
      if (watching)
        status.setText(net.message, dontSendNotification);
      watching = false;
      return;
    }
    watching = true;
    auto now = Time::getMillisecondCounter();
    if (now - net.poll > 500) {
      net.poll = now;
      auto progress = net.job.getChildFile("progress").loadFileAsString();
      if (progress.isNotEmpty())
        net.message = progress;
      if (!net.helper.isRunning()) {
        net.busy = false;
        auto ready = net.job.getChildFile("ready.json");
        if (ready.existsAsFile())
          importFile(ready);
        else if (progress.isEmpty() || progress.startsWith("Preparing"))
          net.message = "Separation failed. Try Prepare References in "
                        "Applications, then Load library.";
        for (auto name : {"ready.json", "progress", "files.json"})
          net.job.getChildFile(name).deleteFile();
        net.job.deleteFile();
      }
    }
    status.setText(net.message, dontSendNotification);
  }
  void importFile(File f) {
    auto root = JSON::parse(f);
    if (root.getProperty("refs", var()).size() == 5) {
      const ScopedLock lock(p.stateLock);
      p.readLibrary(root);
      p.publish();
      status.setText("Loaded library", dontSendNotification);
      return;
    }
    balance::Levels lv;
    Details meta;
    std::vector<float> masterDb;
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
                  meta[g].add(song.value.getProperty(names[g], var()));
                  auto db = song.value.getProperty(names[g], var())
                                .getProperty("db", var());
                  if ((db.isDouble() || db.isInt()) && std::isfinite(float(db)))
                    (g == 4 ? masterDb : lv[g]).push_back(float(db));
                }
              }
            }
    const ScopedLock lock(p.stateLock);
    int count = 0;
    for (int g = 0; g < 5; g++)
      if (!incoming[g].empty()) {
        count += int(incoming[g].size());
        p.refs[g] = std::move(incoming[g]);
        p.details[g] = std::move(meta[g]);
        if (g < 4)
          p.levels[g] = std::move(lv[g]);
      }
    if (count) {
      p.masters = masterDb;
      p.publish();
    }
    status.setText(count ? "Imported " + String(count) + " curves."
                         : "No valid curves found.",
                   dontSendNotification);
  }
  void resized() override {
    for (int i = 0; i < 4; i++)
      faders[i].setBounds(573, 560 + 30 * i, 222, 27);
    mine.setBounds(638, 12, 162, 30);
    flat.setBounds(505, 12, 125, 30);
    roles.setBounds(20, 55, 155, 30);
    load.setBounds(183, 55, 88, 30);
    folder.setBounds(277, 55, 78, 30);
    library.setBounds(361, 55, 110, 30);
    capture.setBounds(477, 55, 126, 30);
    clear.setBounds(609, 55, 90, 30);
    clear.setButtonText("Clear role");
    liveSwitch.setBounds(709, 55, 90, 30);
    restart.setBounds(20, 407, 137, 33);
    restart.setColour(TextButton::buttonColourId, Colour(0xff28635c));
    save.setBounds(20, 495, 140, 30);
    send.setBounds(180, 495, 200, 30);
    margin.setBounds(505, 495, 295, 30);
    status.setBounds(20, 467, 780, 23);
  }
  void timerCallback() override {
    const ScopedLock lock(p.stateLock);
    poll();
    p.pull();
    mine.setEnabled(!p.network->busy);
    flat.setToggleState(p.flat, dontSendNotification);
    load.setEnabled(!p.network->busy);
    folder.setEnabled(!p.network->busy);
    library.setEnabled(!p.network->busy);
    roles.setSelectedId(p.role + 1, dontSendNotification);
    send.setToggleState(p.send, dontSendNotification);
    send.setVisible(p.role != 4);
    margin.setValue(p.margin, dontSendNotification);
    refreshFaders();
    auto before = p.frames;
    p.analyse();
    syncReading();
    bool waiting = p.reading.waiting(Time::getMillisecondCounter());
    bool transitioned = wasWaiting != waiting;
    wasWaiting = waiting;
    if (transitioned || before != p.frames || cached != p.version ||
        which != p.role || padding != p.margin ||
        (p.role == 4 && ++ticks % 4 == 0))
      repaint();
  }
  void paint(Graphics &g) override {
    const ScopedLock lock(p.stateLock);
    g.fillAll(Colour(0xff121820));
    g.setColour(Colours::white);
    g.setFont(24);
    g.drawText(p.flat && !p.refs[p.role].empty()
                   ? "BA MIX SCOPE / Difference in dB"
                   : "BA MIX SCOPE / Live bus analysis",
               20, 12, 475, 35, Justification::centredLeft);
    auto r = Rectangle<float>(65, 110, 720, 245);
    auto xx = [&](int b) {
      return r.getX() +
             r.getWidth() * float(std::log(hz[b] / 40.f) / std::log(400.f));
    };
    auto &refs = p.refs[p.role];
    bool relative = p.flat && !refs.empty();
    auto yy = [&](float v) {
      if (relative)
        return r.getCentreY() - jlimit(-12.f, 12.f, v) * r.getHeight() / 24.f;
      return r.getY() + (24.f - jlimit(-48.f, 24.f, v)) * r.getHeight() / 72.f;
    };
    g.setFont(11);
    for (int d = relative ? -12 : -48; d <= (relative ? 12 : 24);
         d += relative ? 3 : 12) {
      g.setColour(Colour(0xff394450));
      g.drawHorizontalLine(int(yy(float(d))), r.getX(), r.getRight());
      g.setColour(Colour(0xff9daab7));
      g.drawText(String(d), 15, int(yy(float(d))) - 8, 42, 16,
                 Justification::right);
    }
    for (int b = 0; b < B; b++) {
      g.setColour(Colour(0xff9daab7));
      g.drawText(String(int(hz[b])), int(xx(b)) - 20, 360, 40, 18,
                 Justification::centred);
    }

    if (cached != p.version || which != p.role || padding != p.margin ||
        p.frames < lastFrame) {
      cached = p.version;
      which = p.role;
      padding = p.margin;
      lastFrame = -1;
      moves.clear();
      auto &meta = p.details[p.role];
      auto metric = [&](const char *key) {
        std::vector<float> vals;
        for (auto &item : meta) {
          auto v = item.getProperty(key, var());
          if ((v.isDouble() || v.isInt()) && std::isfinite(float(v)))
            vals.push_back(float(v));
        }
        return vals.empty() ? float(NAN) : quant(vals, .5f);
      };
      targetWidth = metric("width");
      targetCrest = metric("crest");
      if (!refs.empty())
        for (int b = 0; b < B; b++) {
          std::vector<float> a, lows, highs;
          for (int i = 0; i < int(refs.size()); i++) {
            float v = refs[i][b];
            a.push_back(v);
            auto edge = [&](const char *key) {
              if (i >= meta.size())
                return v;
              auto values = meta[i].getProperty(key, var());
              auto *row = values.getArray();
              if (!row || row->size() != B || !std::isfinite(float((*row)[b])))
                return v;
              return float((*row)[b]);
            };
            lows.push_back(jmin(v, edge("lower")));
            highs.push_back(jmax(v, edge("upper")));
          }
          lo[b] = quant(lows, .25f) - p.margin;
          hi[b] = quant(highs, .75f) + p.margin;
          mid[b] = quant(a, .5f);
        }
    }
    auto plot = [&](float value, int b) {
      return yy(relative ? value - mid[b] : value);
    };
    if (!refs.empty()) {
      Path area;
      area.startNewSubPath(xx(0), plot(lo[0], 0));
      for (int b = 1; b < B; b++)
        area.lineTo(xx(b), plot(lo[b], b));
      for (int b = B - 1; b >= 0; b--)
        area.lineTo(xx(b), plot(hi[b], b));
      area.closeSubPath();
      g.setColour(Colour(0xff345e59));
      g.fillPath(area);
    }
    auto line = [&](Curve c, Colour col) {
      Path path;
      path.startNewSubPath(xx(0), plot(c[0], 0));
      for (int b = 1; b < B; b++)
        path.lineTo(xx(b), plot(c[b], b));
      g.setColour(col);
      g.strokePath(path, PathStrokeType(2));
    };
    if (!refs.empty())
      line(mid, Colour(0xff7dc5a9));
    auto &reading = p.reading;
    bool complete = reading.done();
    auto x = p.live(true);
    if (p.showLive && p.frames > 0)
      line(p.live(), Colour(complete ? 0xb0f1bb70 : 0xfff1bb70));
    if (complete)
      line(x, Colour(0xffa5bdff));
    g.setColour(Colours::white);
    g.setFont(14);
    if (cursorX >= 0) {
      g.setColour(Colour(0xffeeeeee));
      g.drawVerticalLine(cursorX, 110, 355);
      int left = jlimit(65, 689, cursorX - 48);
      g.setColour(Colour(0xffe9f1fb));
      g.fillRoundedRectangle(float(left), 115.f, 96.f, 24.f, 4.f);
      g.setColour(Colour(0xff121820));
      g.drawText(String(roundToInt(balance::frequency(cursorX))) + " Hz", left,
                 115, 96, 24, Justification::centred);
      g.setColour(Colours::white);
    }

    const char *roleName[] = {"Drums", "Bass", "Guitars / other", "Vocals",
                              "Full mix"};
    auto key = [&](int left, Colour c, const String &text) {
      g.setColour(c);
      g.fillRoundedRectangle(float(left), 389.f, 17.f, 3.f, 1.5f);
      g.drawText(text, left + 24, 379, 247, 23, Justification::centredLeft);
    };
    key(20, Colour(0xff7dc5a9),
        String("Target  /  ") + roleName[p.role] + "  (" + String(refs.size()) +
            ")");
    key(305, Colour(0xfff1bb70), p.showLive ? "Your sound now" : "Live hidden");
    key(535, Colour(0xffa5bdff),
        complete ? "Your 20 s average" : "Average after 20 s");
    auto colour = Colour(complete ? 0xff7dc5a9 : 0xffa5bdff);
    bool waiting = reading.waiting(Time::getMillisecondCounter());
    String phase = complete           ? "Complete  /  EQ held"
                   : !reading.started ? "Ready to measure"
                   : waiting ? (reading.count ? "Paused  /  play to resume"
                                              : "Waiting for audio")
                             : "Measuring";
    g.setColour(colour);
    g.drawText(phase, 172, 405, 420, 20, Justification::centredLeft);
    auto elapsed = complete ? 20 : int(double(reading.count) * N / p.sr);
    g.drawText(String(elapsed) + " / 20 s", 665, 405, 135, 20,
               Justification::centredRight);
    g.setColour(Colour(0xff303e4c));
    g.fillRoundedRectangle(172.f, 429.f, 628.f, 9.f, 4.f);
    g.setColour(colour);
    if (reading.count)
      g.fillRoundedRectangle(172.f, 429.f, 628.f * reading.fraction(), 9.f,
                             4.f);
    g.setColour(Colours::white);
    if (!refs.empty() && complete) {
      if (lastFrame < 0) {
        moves.clear();
        lastFrame = p.frames;

        for (auto move : balance::fit(hz, x, lo, hi, p.sr)) {
          moves += String(int(move.frequency)) +
                   " Hz: " + (move.gain > 0 ? "+" : "") + String(move.gain, 2) +
                   " dB  Q " + String(move.q, 2) + "    ";
        }
        if (moves.isEmpty())
          moves = "No suggested moves in active bands.";
      }
    } else if (refs.empty())
      moves = "Choose a reference in My references to compare this role.";
    else if (!reading.started)
      moves = "Press Measure, then play a representative section. Keep this "
              "window open.";
    else
      moves = "Play or loop the section. Your EQ suggestions will appear when "
              "the bar fills.";
    g.drawText("Extra range", 400, 495, 100, 30, Justification::centredLeft);

    if (p.role == 4) {
      auto rows = p.readings();
      auto label = [&](String text, int col, int y, int width) {
        g.drawText(text, col, y, width, 24, Justification::centredLeft);
      };
      g.setColour(Colour(0xff7dc5a9));
      label("BALANCE", 25, 535, 112);
      label("Source", 145, 535, 100);
      label("Yours", 245, 535, 80);
      label("Target", 330, 535, 80);
      label("Difference", 415, 535, 145);
      label("Bus trim    /    double-click to zero", 575, 535, 224);
      const char *names[] = {"Drums", "Bass", "Guitars / other", "Vocals"};
      auto fmt = [](float d) {
        return std::isfinite(d) ? String(d, 1) + " dB" : String("--");
      };
      for (int i = 0; i < 4; i++) {
        auto row = rows[i];
        int y = 562 + 30 * i;
        g.setColour(Colour(0xff202a35));
        g.fillRoundedRectangle(20.f, float(y), 780.f, 25.f, 4.f);
        g.setColour(Colours::white);
        label(names[i], 25, y, 117);
        label(row.count == 0  ? "No link"
              : row.count > 1 ? "Multiple"
              : row.post      ? "Post-fader"
                              : "Pre-fader",
              145, y, 95);
        label(fmt(row.live), 245, y, 80);
        label(fmt(row.target), 330, y, 80);
        float d = row.live - row.target;
        if (std::isfinite(d)) {
          g.setColour(Colour(std::abs(d) < 1 ? 0xff7dc5a9 : 0xfff1bb70));
          label(String(std::abs(d), 1) + (std::abs(d) < 0.05 ? " even"
                                          : d > 0            ? " dB high"
                                                             : " dB low"),
                415, y, 145);
        } else
          label(row.count > 1         ? "Duplicate"
                : row.count == 0      ? "Select role"
                : p.levels[i].empty() ? "Load songs"
                                      : "Play 2+ groups",
                415, y, 145);
        if (!faders[i].isVisible())
          label(row.post ? "Use Logic fader" : "One insert per role", 580, y,
                210);
      }
      g.setColour(Colours::white);
      if (!complete)
        label("Levels relative to active groups. Trim changes audio at the "
              "instrument insert. Leave Logic faders at 0 dB.",
              20, 690, 780);
    } else {
      g.drawText(complete ? "Measured average minus target in dB    /    + "
                            "means above the target, - means below"
                          : "The 14 band differences will appear with the "
                            "completed measurement.",
                 20, 535, 780, 26, Justification::centredLeft);
      if (!refs.empty() && complete)
        for (int b = 0; b < B; b++) {
          float d = x[b] - mid[b];
          int left = 20 + 56 * b;
          g.setColour(Colour(0xff9daab7));
          g.drawText(String(int(hz[b])), left, 565, 54, 22,
                     Justification::centred);
          g.setColour(
              Colour(x[b] < lo[b] || x[b] > hi[b] ? 0xfff1bb70 : 0xff7dc5a9));
          g.drawText((d > 0 ? "+" : "") + String(d, 1), left, 589, 54, 22,
                     Justification::centred);
        }
      g.setColour(Colours::white);
      g.drawText(
          (p.send
               ? String(
                     "Post-fader meter only. Adjust the original Logic fader.")
               : String("Bus trim: ") + String(p.meter.trimDb.load(), 1) +
                     " dB. Adjust on Mix bus. Leave your Logic fader at 0 dB."),
          20, 617, 780, 25, Justification::centredLeft);
      g.drawText("For actual fader moves, use a unity post-fader send to a "
                 "silent aux and tick On post-fader aux there.",
                 20, 645, 780, 25, Justification::centredLeft);
    }
    if (p.role != 4 && !complete)
      g.drawText("After adjusting your EQ, measure the same passage again. "
                 "Turn Live off to hide the orange line.",
                 20, 683, 780, 25, Justification::centredLeft);
    if (complete) {
      auto card = [&](int left, String name, float value, float target,
                      String unit, String advice) {
        g.setColour(Colour(0xff202a35));
        g.fillRoundedRectangle(float(left), 678.f, 385.f, 40.f, 5.f);
        g.setColour(Colour(0xffa5bdff));
        auto comparison = std::isfinite(target)
                              ? "    /    Target " + String(target, 1) + unit
                              : String();
        g.drawText(name + "   " + String(value, 1) + unit + comparison,
                   left + 9, 679, 366, 18, Justification::centredLeft);
        g.setColour(Colours::white);
        g.setFont(13);
        g.drawText(std::isfinite(target)
                       ? advice
                       : String("Reanalyse the reference for comparison."),
                   left + 9, 698, 366, 18, Justification::centredLeft);
        g.setFont(14);
      };
      float w = p.stats.width(), c = p.stats.crest();
      card(20, "Stereo width", w, targetWidth, "%",
           w > 50                ? "Check mono compatibility before widening."
           : w < targetWidth - 5 ? "Narrower. Try wider panning and check mono."
           : w > targetWidth + 5 ? "Wider. Check the centre in mono."
                                 : "Similar side energy.");
      card(415, "Peak / RMS", c, targetCrest, " dB",
           c > targetCrest + 2 ? "More transient. Try light compression by ear."
           : c < targetCrest - 2
               ? "Less punch. Check attack or ease compression."
               : "Similar peak contrast.");
    }
    g.drawText((complete && !refs.empty() ? String("EQ   /   ") : String()) +
                   moves,
               20, 443, 780, 24, Justification::centredLeft);
  }
};
AudioProcessorEditor *Scope::createEditor() { return new Editor(*this); }
AudioProcessor *JUCE_CALLTYPE createPluginFilter() { return new Scope(); }
