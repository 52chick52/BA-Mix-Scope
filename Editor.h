#pragma once
#include "Theme.h"
class Editor : public AudioProcessorEditor, private Timer {
  Scope &p;
  ui::Skin skin;
  TooltipWindow tooltips{this, 350};
  std::array<ui::Help, 9> help;
  TextButton options{"More"};
  std::vector<balance::Move> recommendations;
  int usable = 0;
  uint32 until = 0;
  String flash;
  void notice(String msg, NotificationType = dontSendNotification) {
    flash = msg;
    until = Time::getMillisecondCounter() + 5500;
    repaint();
  }
  ComboBox roles, balanceMode;
  TextButton folder{"Folder"}, library{"Load library"};
  Curve lo{}, hi{}, mid{}, corrections{};
  int checked = 0;
  bool bassAnchor() const { return p.role == 1 && checked > 0; }
  Curve comparison(bool held = false) {
    auto c = p.live(held);
    if (bassAnchor()) {
      auto offset = balance::bassOffset(c);
      for (auto &v : c)
        v -= offset;
    }
    return c;
  }
  float targetWidth = NAN, targetCrest = NAN;
  int cached = -1, which = -1, lastFrame = -1;
  float padding = -1;

  TextButton load{"Songs..."}, capture{"Add as target"}, clear{"Clear targets"},
      restart{"Reset average"};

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
    menu.addItem(1, "Open BA Reference Manager 2...");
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
            if (!File("/Applications/BA Reference Manager 2.app")
                     .startAsProcess())
              safe->notice("Open BA Reference Manager 2 in Applications.",
                           dontSendNotification);
            return;
          }
          if (id == 2) {
            safe->library.onClick();
            return;
          }
          if (id - 3 < files.size()) {
            auto file = files[id - 3];
            if (file.existsAsFile()) {
              safe->importFile(file);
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
  static float bandX(int b) {
    return 65.f + 790.f * float(std::log(hz[b] / 40.f) / std::log(400.f));
  }
  void mouseMove(const MouseEvent &e) override {
    int x = e.x >= 65 && e.x <= 855 && e.y >= 110 && e.y <= 340 ? e.x : -1;
    if (p.role != 4 && e.x >= 30 && e.x < 870 && e.y >= 526 && e.y < 580)
      x = roundToInt(bandX((e.x - 30) / 60));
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
  Curve targetCurve() {
    const ScopedLock lock(p.stateLock);
    prepare();
    return mid;
  }
  Curve bandCorrections() {
    const ScopedLock lock(p.stateLock);
    prepare();
    return corrections;
  }
  const auto &suggestedMoves() {
    const ScopedLock lock(p.stateLock);
    prepare();
    return recommendations;
  }
  Editor(Scope &s) : AudioProcessorEditor(s), p(s) {
    setLookAndFeel(&skin);
    setOpaque(true);
    setSize(896, 706);
    setWantsKeyboardFocus(false);
    liveSwitch.setName("live");
    addAndMakeVisible(options);
    options.onClick = [this] {
      PopupMenu menu;
      menu.addItem(1, "Load library...", !p.network->busy);
      menu.addItem(2, "Save library...");
      menu.addSeparator();
      menu.addItem(3, "Add 20 s average as a target", p.reading.done());
      menu.addItem(4, "Clear targets for this role");
      menu.addSeparator();
      menu.addItem(5, "Calibrate instrument targets on this instance",
                   p.role < 4, p.calibrated);
      menu.showMenuAsync(PopupMenu::Options{}.withTargetComponent(&options),
                         [safe = Component::SafePointer<Editor>(this)](int id) {
                           if (!safe)
                             return;
                           if (id == 1)
                             safe->library.onClick();
                           if (id == 2)
                             safe->save.onClick();
                           if (id == 3)
                             safe->capture.onClick();
                           if (id == 4)
                             safe->clear.onClick();
                           if (id == 5) {
                             safe->p.setCalibrated(!safe->p.calibrated);
                             safe->repaint();
                           }
                         });
    };
    restart.setColour(TextButton::buttonColourId, ui::mint);
    restart.setColour(TextButton::textColourOffId, ui::ground);
    mine.setColour(TextButton::buttonColourId, Colour(0xff1b3b3b));
    mine.setColour(TextButton::textColourOffId, ui::mint);
    setupHelp();
    addAndMakeVisible(liveSwitch);
    liveSwitch.onClick = [this] {
      const ScopedLock lock(p.stateLock);
      p.showLive = liveSwitch.getToggleState();
      p.notifySettings();
      repaint();
    };
    syncReading();
    addAndMakeVisible(flat);
    addAndMakeVisible(mine);
    flat.setToggleState(p.flat, dontSendNotification);
    flat.onClick = [this] {
      const ScopedLock lock(p.stateLock);
      p.flat = flat.getToggleState();
      p.notifySettings();
      repaint();
    };
    mine.onClick = [this] { browse(); };
    addChildComponent(balanceMode);
    balanceMode.setName("Balance target");
    balanceMode.addItemList({"My refs", "Dense rock", "Dense refs"}, 1);
    balanceMode.setTooltip(
        "Balance only. My refs uses your library. Dense rock "
        "uses a built-in hard rock target. Dense refs uses "
        "the busiest passages of newly analysed songs. "
        "Your EQ reference stays the same.");
    balanceMode.onChange = [this] {
      const ScopedLock lock(p.stateLock);
      p.levelMode = jlimit(0, 2, balanceMode.getSelectedId() - 1);
      p.notifySettings();
      repaint();
    };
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

    send.setVisible(p.role != 4);

    addChildComponent(send);
    addAndMakeVisible(margin);
    margin.setTextBoxStyle(Slider::TextBoxRight, false, 64, 23);
    margin.setScrollWheelEnabled(false);
    margin.setRange(0, 6, 0.5);
    margin.setSliderStyle(Slider::LinearHorizontal);
    margin.setTextValueSuffix(" dB");
    margin.setValue(p.margin, dontSendNotification);
    margin.onValueChange = [this] {
      const ScopedLock lock(p.stateLock);
      p.margin = float(margin.getValue());
      p.notifySettings();
    };
    send.setToggleState(p.send, dontSendNotification);
    send.onClick = [this] {
      const ScopedLock lock(p.stateLock);
      p.send = send.getToggleState();
      p.notifySettings();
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
            obj->removeProperty("levelMode");
            obj->removeProperty("send");
            obj->removeProperty("flat");
            obj->removeProperty("showLive");
            obj->removeProperty("trimDb");
            obj->removeProperty("margin");
            obj->removeProperty("calibrated");
            bool ok = fc.getResult().replaceWithText(JSON::toString(root));
            safe->notice(ok ? "Saved library" : "Save failed",
                         dontSendNotification);
          });
    };
    roles.addItemList({"Drums", "Bass", "Guitars / other", "Vocals", "Mix bus"},
                      1);
    roles.setSelectedId(p.role + 1, dontSendNotification);
    roles.onChange = [this] {
      const ScopedLock lock(p.stateLock);
      auto newRole = jlimit(0, 4, roles.getSelectedId() - 1);
      if (newRole == p.role)
        return;
      p.role = newRole;
      p.resetMeasurement(false);
      syncReading();
      p.send = false;
      p.notifySettings();
      p.sync();
    };
    for (auto *c : std::initializer_list<Component *>{&roles, &load, &restart})
      addAndMakeVisible(c);
    restart.onClick = [this] {
      const ScopedLock lock(p.stateLock);
      if (p.role == 4) {
        const ScopedLock guard(p.network->mutex);
        for (auto *m : p.network->meters)
          if (m->source.load() < 4)
            ++m->resetId;
      }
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
        info->setProperty("engine", "manual");
        while (p.details[p.role].size() < int(p.refs[p.role].size()) - 1)
          p.details[p.role].add(var());
        p.details[p.role].add(var(info.get()));
        p.publish();
        notice("Captured measured tonal average.", dontSendNotification);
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
    timerCallback();
  }
  ~Editor() override {
    stopTimer();
    p.active = false;
    setLookAndFeel(nullptr);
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
            StringArray{
                "/usr/bin/nice", "-n", "10",
                "/Applications/BA Mix Scope 2/Prepare References.command",
                "--batch", net.job.getFullPathName()},
            0);
    net.message =
        net.busy ? "Starting local separation. First use downloads the model."
                 : "Cannot launch helper. Run Prepare References in "
                   "Applications and use More > Load library.";
    notice(net.message, dontSendNotification);
  }
  bool watching = false;
  void poll() {
    auto &net = *p.network;
    if (!net.busy) {
      if (watching)
        notice(net.message, dontSendNotification);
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
    if (!net.busy)
      notice(net.message);
  }
  void importFile(File f) {
    auto root = JSON::parse(f);
    if (root.getProperty("refs", var()).size() == 5) {
      if (!validLibrary(root)) {
        notice("Invalid library. Existing targets kept.");
        return;
      }
      const ScopedLock lock(p.stateLock);
      p.readLibrary(root);
      p.referenceName = f.getFileNameWithoutExtension();
      p.publish();
      notice("Loaded library", dontSendNotification);
      return;
    }
    balance::Levels lv;
    Details meta;
    std::vector<float> masterDb;
    std::array<std::vector<Curve>, 5> incoming;
    const String names[] = {"drums", "bass", "other", "vocals", "master"};

    auto list = root.getProperty("songs", var());
    if (auto *songs = list.getDynamicObject()) {
      for (auto &song : songs->getProperties()) {
        std::array<Curve, 5> row;
        bool valid = true;
        for (int k = 0; k < 5; k++) {
          auto part = song.value.getProperty(names[k], var());
          if (!readCurve(part.getProperty("eq", var()), row[k]) ||
              !number(part.getProperty("db", var()))) {
            valid = false;
            break;
          }
        }
        if (!valid) {
          notice("Incomplete song. Existing targets kept.");
          return;
        }
        // An old profile and its reanalysis should contribute one vote.
        // Keep all five roles together, preferring specialist measurements.
        auto duplicate =
            std::find(incoming[4].begin(), incoming[4].end(), row[4]);
        if (duplicate != incoming[4].end()) {
          int idx = int(duplicate - incoming[4].begin());
          auto rank = [](const var &drums, const var &master) {
            return (drums.getProperty("engine", "").toString() == "htdemucs_ft"
                        ? 4
                        : 0) +
                   2 * int(number(master.getProperty("denseKDb", var()))) +
                   int(number(master.getProperty("activeKDb", var())));
          };
          if (rank(meta[0][idx], meta[4][idx]) >=
              rank(song.value.getProperty("drums", var()),
                   song.value.getProperty("master", var())))
            continue;
          for (int k = 0; k < 5; ++k) {
            auto part = song.value.getProperty(names[k], var());
            incoming[k][idx] = row[k];
            meta[k].set(idx, part);
            (k == 4 ? masterDb : lv[k])[idx] = float(part.getProperty("db", 0));
          }
          continue;
        }
        for (int k = 0; k < 5; k++) {
          auto part = song.value.getProperty(names[k], var());
          incoming[k].push_back(row[k]);
          meta[k].add(part);
          (k == 4 ? masterDb : lv[k])
              .push_back(float(part.getProperty("db", 0)));
        }
      }
    }
    if (masterDb.empty()) {
      notice("No usable songs. Existing targets kept.");
      return;
    }
    const ScopedLock lock(p.stateLock);
    p.refs = std::move(incoming);
    p.details = std::move(meta);
    p.levels = std::move(lv);
    p.masters = std::move(masterDb);
    p.referenceName = f.getFileNameWithoutExtension();
    if (f.getFileName() == "ready.json") {
      p.referenceName = String(p.masters.size()) + " imported songs";
      auto titles = root.getProperty("titles", var());
      if (auto *namesObj = titles.getDynamicObject();
          p.masters.size() == 1 && namesObj && namesObj->getProperties().size())
        p.referenceName = namesObj->getProperties().getValueAt(0).toString();
    }
    p.publish();
    flash.clear();
  }
  static bool number(const var &value) {
    return (value.isInt() || value.isDouble() || value.isInt64()) &&
           std::isfinite(float(value)) && std::abs(float(value)) <= 500;
  }
  static bool readCurve(const var &eq, Curve &dest) {
    auto *values = eq.getArray();
    if (!values || values->size() != B)
      return false;
    for (int b = 0; b < B; b++) {
      if (!number((*values)[b]))
        return false;
      dest[b] = float((*values)[b]);
    }
    return true;
  }
  static bool validLibrary(const var &root) {
    auto groups = root.getProperty("refs", var());
    auto volumes = root.getProperty("levels", var());
    Curve row;
    if (!groups.isArray() || groups.size() != 5 || !volumes.isArray() ||
        volumes.size() != 4)
      return false;
    for (int i = 0; i < 5; i++) {
      auto *entries = groups[i].getArray();
      if (!entries)
        return false;
      for (auto &entry : *entries)
        if (!readCurve(entry, row))
          return false;
      if (i < 4) {
        auto *items = volumes[i].getArray();
        if (!items || items->size() > entries->size())
          return false;
        for (auto &db : *items)
          if (!number(db))
            return false;
      }
    }
    return true;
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
    balanceMode.setVisible(p.role == 4);
    balanceMode.setSelectedId(p.levelMode + 1, dontSendNotification);
    updateBandHelp();
    margin.setValue(p.margin, dontSendNotification);
    refreshFaders();
    auto before = p.frames;
    p.analyse();
    syncReading();
    bool waiting = p.reading.waiting(Time::getMillisecondCounter());
    bool transitioned = wasWaiting != waiting;
    wasWaiting = waiting;
    if (flash.isNotEmpty() &&
        int32(Time::getMillisecondCounter() - until) >= 0) {
      flash.clear();
      repaint();
    }
    if (p.network->busy || transitioned || before != p.frames ||
        cached != p.version || which != p.role || padding != p.margin ||
        (p.role == 4 && ++ticks % 4 == 0))
      repaint();
  }

  void resized() override {
    roles.setBounds(212, 14, 166, 32);
    mine.setBounds(438, 14, 154, 32);
    load.setBounds(600, 14, 86, 32);
    folder.setBounds(694, 14, 78, 32);
    options.setBounds(780, 14, 76, 32);
    flat.setBounds(675, 68, 110, 28);
    liveSwitch.setBounds(798, 68, 69, 28);
    restart.setBounds(18, 361, 139, 35);
    margin.setBounds(690, 364, 187, 29);
    send.setBounds(676, 496, 188, 25);
    balanceMode.setBounds(157, 491, 136, 24);
    for (int i = 0; i < 4; ++i)
      faders[i].setBounds(636, 536 + 24 * i, 226, 24);
  }
  int helpRole = -1;
  void updateBandHelp() {
    if (helpRole == p.role)
      return;
    helpRole = p.role;
    String desc =
        p.role == 4
            ? "Play a full chorus. Balance follows up to 20 seconds. "
              "Measure restarts it. Dense modes compare overlapping parts. "
              "Numbers are relative to the linked groups. Green is within the "
              "middle half of the songs or 1 dB of target. Pre-fader includes "
              "Bus trim and misses changes after the insert."
            : "Numbers show your 20 second average minus the green line, in "
              "dB. "
              "IN means inside the shading or on its edge. CUT means above the "
              "range and BOOST means below. Hover over a band for its limits.";
    help[6].setTitle(desc);
    help[6].setTooltip(desc);
  }
  void setupHelp() {
    help[0].setup(
        *this, 382, 20,
        "On Stereo Out choose Mix bus. On an instrument group choose its role. "
        "Put this plugin after your EQ. All Mix Scope 2 instances in this host "
        "process share one reference selection.");
    help[1].setup(
        *this, 861, 20,
        "My references opens saved songs, blends and Reference Manager 2. "
        "Songs and Folder prepare audio offline. More saves or loads a "
        "library, adds a measurement or clears one role.");
    help[2].setup(*this, 285, 72,
                  "Green shows the reference average. Shading is the target "
                  "range. Blue holds your 20 second reading. Orange follows "
                  "playback. Hover for frequency and range.");
    help[3].setup(
        *this, 163, 369,
        "Press Measure and play a comparable section for 20 seconds with this "
        "window open. Silence pauses the count. The result holds until you "
        "remeasure. The mix bus uses the original full song.");
    help[4].setup(
        *this, 663, 369,
        "Widen or narrow the shaded range on both sides. Band colours and "
        "EQ suggestions update using your last 20 second reading.");
    help[5].setup(
        *this, 122, 421,
        "Try one bell filter in your own EQ, then replay and measure the same "
        "section. Q sets how narrow the filter is. Moves are limited to 2 dB "
        "on the mix and 4 dB on buses. No automatic EQ.");
    help[6].setup(*this, 134, 498, "");
    updateBandHelp();
    help[7].setup(*this, 139, 652,
                  "Percentage of stereo energy in the side signal. Zero is "
                  "mono. A high reading can indicate cancellation. Check in "
                  "mono before adding width.");
    help[8].setup(*this, 569, 652,
                  "Peak above average level, energy weighted over short "
                  "windows. Arrangement and limiting also affect this number. "
                  "It cannot determine a compressor setting.");
    roles.setTooltip("Choose which part of the reference to compare.");
    mine.setTooltip("Load a shared target or open BA Reference Manager 2.");
    load.setTooltip("Choose one or more songs to separate and blend.");
    folder.setTooltip(
        "Analyse the supported audio files in a folder and its subfolders.");
    options.setTooltip("Load, save, capture or clear targets.");
    flat.setTooltip("Align the target with 0 dB to see the differences.");
    liveSwitch.setTooltip("Show or hide the orange live trace.");
    restart.setTooltip("Start a fresh 20 second reading for this role.");
    send.setTooltip(
        "For a silent post-fader monitoring aux only. Disables insert trim.");
    for (auto &f : faders)
      f.setTooltip("Changes the sound at the linked insert. Double-click to "
                   "reset to 0 dB.");
  }
  void prepare();
  void paint(Graphics &) override;
};
#include "Dashboard.h"
