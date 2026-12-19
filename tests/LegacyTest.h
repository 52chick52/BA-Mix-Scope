#pragma once

// Frozen 2.0 processor state from one synthetic Manager reference. Keep this
// independent of the current writer so schema changes cannot mask regressions.
// Call with an isolated instance before other editors share their references.
inline bool checkLegacy(Scope &scope, Editor &editor) {
  constexpr char saved[] = R"JSON(
{"role": 0, "referenceName": "Old studio", "margin": 1.5, "send": false, "flat": true, "showLive": false, "trimDb": -2.5,
"levels": [[-14.0], [-15.0], [-17.0], [-32.0]], "masters": [-9.0],
"refs": [[[-12.0, -8.0, -3.0, 5.0, -4.0, 2.0, -1.0, 1.0, 4.0, -3.0, -4.0, -6.0, -9.0, -12.0]],
 [[-13.0, -9.0, -3.0, 4.0, -3.0, 1.0, 0.0, 1.0, 4.0, -3.0, -4.0, -6.0, -9.0, -12.0]],
 [[-14.0, -10.0, -3.0, 3.0, -2.0, 0.0, 1.0, 1.0, 4.0, -3.0, -4.0, -6.0, -9.0, -12.0]],
 [[-15.0, -11.0, -3.0, 2.0, -1.0, -1.0, 2.0, 1.0, 4.0, -3.0, -4.0, -6.0, -9.0, -12.0]],
 [[-16.0, -12.0, -3.0, 1.0, 0.0, -2.0, 3.0, 1.0, 4.0, -3.0, -4.0, -6.0, -9.0, -12.0]]],
"details": [[{"eq": [-12, -8, -3, 5, -4, 2, -1, 1, 4, -3, -4, -6, -9, -12],
   "lower": [-13, -9, -4, 4, -5, 1, -2, 0, 3, -4, -5, -7, -10, -13],
   "upper": [-10, -6, -1, 7, -2, 4, 1, 3, 6, -1, -2, -4, -7, -10],
   "db": -14, "width": 11, "crest": 10, "engine": "htdemucs_ft", "weak": false}],
 [{"eq": [-13, -9, -3, 4, -3, 1, 0, 1, 4, -3, -4, -6, -9, -12],
   "lower": [-14, -10, -4, 3, -4, 0, -1, 0, 3, -4, -5, -7, -10, -13],
   "upper": [-11, -7, -1, 6, -1, 3, 2, 3, 6, -1, -2, -4, -7, -10],
   "db": -15, "width": 12, "crest": 11, "engine": "htdemucs_ft", "weak": false}],
 [{"eq": [-14, -10, -3, 3, -2, 0, 1, 1, 4, -3, -4, -6, -9, -12],
   "lower": [-15, -11, -4, 2, -3, -1, 0, 0, 3, -4, -5, -7, -10, -13],
   "upper": [-12, -8, -1, 5, 0, 2, 3, 3, 6, -1, -2, -4, -7, -10],
   "db": -17, "width": 13, "crest": 12, "engine": "htdemucs_ft", "weak": false}],
 [{"eq": [-15, -11, -3, 2, -1, -1, 2, 1, 4, -3, -4, -6, -9, -12],
   "lower": [-16, -12, -4, 1, -2, -2, 1, 0, 3, -4, -5, -7, -10, -13],
   "upper": [-13, -9, -1, 4, 1, 1, 4, 3, 6, -1, -2, -4, -7, -10],
   "db": -32, "width": 14, "crest": 13, "engine": "htdemucs_ft", "weak": true}],
 [{"eq": [-16, -12, -3, 1, 0, -2, 3, 1, 4, -3, -4, -6, -9, -12],
   "lower": [-17, -13, -4, 0, -1, -3, 2, 0, 3, -4, -5, -7, -10, -13],
   "upper": [-14, -10, -1, 3, 2, 0, 5, 3, 6, -1, -2, -4, -7, -10],
   "db": -9, "width": 15, "crest": 14, "engine": "original", "weak": false}]]}
)JSON";
  auto source = JSON::parse(saved);
  auto original = source.getProperty("details", var());
  auto unchanged = [&] {
    editor.timerCallback();
    editor.suggestedMoves(); // Force the display to calculate derived targets.
    if (scope.role != 0 || scope.meter.trimDb.load() != -2.5f || scope.send ||
        !scope.flat || scope.showLive || scope.margin != 1.5f)
      return false;
    for (int group = 0; group < 5; ++group) {
      if (scope.refs[group].size() != 1 || scope.details[group].size() != 1 ||
          scope.weak(group, 0) != (group == 3))
        return false;
      auto row = scope.details[group][0];
      auto &expected = original[group][0];
      for (int b = 0; b < B; ++b)
        if (scope.refs[group][0][b] !=
            float(expected.getProperty("eq", var())[b]))
          return false;
      for (auto key :
           {"engine", "weak", "width", "crest", "eq", "lower", "upper", "db"})
        if (JSON::toString(row.getProperty(key, var())) !=
            JSON::toString(expected.getProperty(key, var())))
          return false;
    }
    MemoryBlock copy;
    scope.getStateInformation(copy);
    auto state = JSON::parse(copy.toString());
    for (auto key : {"levels", "masters", "refs", "details", "role", "trimDb",
                     "send", "showLive", "margin", "flat"})
      if (JSON::toString(state.getProperty(key, var())) !=
          JSON::toString(source.getProperty(key, var())))
        return false;
    return true;
  };

  scope.setStateInformation(saved, int(sizeof saved - 1));
  if (scope.referenceName != "Old studio" || !unchanged())
    return false;

  // More > Save library in 2.0 strips the insert-specific settings.
  auto library = source.clone();
  for (auto key : {"role", "send", "flat", "showLive", "trimDb", "margin"})
    library.getDynamicObject()->removeProperty(key);
  TemporaryFile profile(".json");
  auto file = profile.getFile();
  if (!file.replaceWithText(JSON::toString(library)))
    return false;
  editor.importFile(file);
  if (scope.referenceName != file.getFileNameWithoutExtension() || !unchanged())
    return false;

  // Manager keeps measurements under named roles. Load from a different
  // instance so the drum insert must pull the new selection over the link.
  DynamicObject::Ptr song = new DynamicObject;
  const char *names[] = {"drums", "bass", "other", "vocals", "master"};
  for (int i = 0; i < 5; ++i)
    song->setProperty(names[i], original[i][0]);
  TemporaryFile manager(".json");
  auto path = manager.getFile();
  if (!path.replaceWithText("{\"songs\":{\"0\":" + JSON::toString(song.get()) +
                            "}}"))
    return false;
  Scope bus;
  Editor mix(bus);
  mix.importFile(path);
  return unchanged() &&
         scope.referenceName == path.getFileNameWithoutExtension();
}
