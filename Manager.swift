import SwiftUI
import AppKit
import UniformTypeIdentifiers

struct BandData: Codable, Equatable {
    let eq: [Double]
    let db: Double
    var lower: [Double]? = nil
    var upper: [Double]? = nil
    var width: Double? = nil
    var crest: Double? = nil
    var engine: String? = nil
    var weak: Bool? = nil
    var activeKDb: Double? = nil
    var denseKDb: Double? = nil
}
typealias Song = [String: BandData]
struct Library: Codable {
    var songs: [String: Song]
    var titles: [String:String]?
    func validate() throws {
        guard !songs.isEmpty else { throw CocoaError(.fileReadCorruptFile) }
        for song in songs.values {
            for role in ["master","bass","drums","vocals","other"] {
                guard let b = song[role], b.eq.count == 14, b.db.isFinite,
                      b.eq.allSatisfy({ $0.isFinite && abs($0) < 500 }) else {
                    throw CocoaError(.fileReadCorruptFile)
                }
            }
        }
    }
}
struct Pick: Codable, Identifiable {
    let id: String
    var title: String
    var url: URL { URL(string:"https://music.youtube.com/watch?v=" + id)! }
}
func videoIDs(_ text:String) -> [String] {
    let pattern = #"(?i)(?:https?://(?:(?:music\.|www\.|m\.)?youtube\.com/watch\?(?:[^\s"<>]*?&)?v=|youtu\.be/)|^)([a-zA-Z0-9_-]{11})(?=[^a-zA-Z0-9_-]|$)"#
    let re = try! NSRegularExpression(pattern:pattern,options:.anchorsMatchLines)
    var unique = Set<String>()
    return re.matches(in:text,range:NSRange(text.startIndex...,in:text)).compactMap { match in
        let id = (text as NSString).substring(with:match.range(at:1))
        return unique.insert(id).inserted ? id : nil
    }
}
func name(_ url:URL) -> String { url.deletingPathExtension().lastPathComponent }
// URL processing stays local. No scripts are injected into web pages.
func youtubeTrack(_ raw:String) -> String? {
    guard let url = URLComponents(string:raw),url.scheme == "https",
          ["www.youtube.com","youtube.com","music.youtube.com"].contains(url.host ?? ""),
          url.path == "/watch", let id = url.queryItems?.first(where:{$0.name=="v"})?.value,
          id.count==11,videoIDs(id)==[id] else {return nil}
    return id
}

@MainActor final class BrowserWatch {
    private var script:NSAppleScript?
    private var browserID = ""
    private(set) var denied = false
    func configure(_ browser:String){
        script = nil
        denied = false
        let target:String
        switch browser {
        case "Safari":
            browserID = "com.apple.Safari"
            target = "URL of current tab of front window"
        case "Chrome":
            browserID = "com.google.Chrome"
            target = "URL of active tab of front window"
        default:return
        }
        script = NSAppleScript(source:"""
        with timeout of 1 second
            tell application id "\(browserID)"
                if (count of windows) is 0 then return ""
                set u to \(target)
                if u starts with "https://music.youtube.com/watch?" or u starts with "https://www.youtube.com/watch?" or u starts with "https://youtube.com/watch?" then return u
            end tell
        end timeout
        return ""
        """)
    }
    func current() -> String? {
        guard let script = script,!denied,
              !NSRunningApplication.runningApplications(withBundleIdentifier:browserID).isEmpty else {return nil}
        var error:NSDictionary?
        let raw = script.executeAndReturnError(&error).stringValue ?? ""
        if (error?["NSAppleScriptErrorNumber"] as? NSNumber)?.intValue == -1743 {denied = true}
        return youtubeTrack(raw)
    }
}
struct SavedProfile: Codable {
    let refs: [[[Double]]]
    let levels: [[Double]]
    let masters: [Double]
    var details: [[BandData]]? = nil
    func convert() throws -> Library {
        let roles = ["drums","bass","other","vocals","master"]
        let db = levels + [masters]
        guard refs.count == roles.count, db.count == roles.count, !masters.isEmpty,
              refs.allSatisfy({$0.count == masters.count}),
              db.allSatisfy({$0.count == masters.count}) else { throw CocoaError(.fileReadCorruptFile) }
        var library = Library(songs:[:])
        for i in masters.indices {
            var song = Song()
            for k in roles.indices {
                var data = BandData(eq:refs[k][i],db:db[k][i])
                if let info = details, k < info.count, i < info[k].count {
                    let row = info[k][i]
                    data.lower = row.lower
                    data.upper = row.upper
                    data.width = row.width
                    data.crest = row.crest
                    data.engine = row.engine
                    data.weak = row.weak
                    data.activeKDb = row.activeKDb
                    data.denseKDb = row.denseKDb
                }
                song[roles[k]] = data
            }
            library.songs[String(i)] = song
        }
        return library
    }
}
struct Store {
    let root: URL
    var refs: URL { root.appendingPathComponent("References", isDirectory:true) }
    var links: URL { root.appendingPathComponent("Picks.json") }
    func setup() throws { try FileManager.default.createDirectory(at:refs,withIntermediateDirectories:true) }
    func read(_ url:URL) throws -> Library {
        let data = try Data(contentsOf:url)
        let lib:Library
        if let decoded = try? JSONDecoder().decode(Library.self,from:data) { lib = decoded }
        else { lib = try JSONDecoder().decode(SavedProfile.self,from:data).convert() }
        try lib.validate()
        return lib
    }
    @discardableResult func write(_ lib:Library,_ title:String) throws -> URL {
        try lib.validate()
        let clean = title.components(separatedBy:CharacterSet(charactersIn:"/:").union(.controlCharacters)).joined(separator:" ").trimmingCharacters(in:CharacterSet.whitespacesAndNewlines.union(CharacterSet(charactersIn:".")))
        let stem = clean.isEmpty ? "Reference" : String(clean.prefix(55))
        var file = refs.appendingPathComponent(stem+".json")
        var n = 1
        let contents = try JSONEncoder().encode(lib)
        while FileManager.default.fileExists(atPath:file.path) {
            if let old = try? read(file), old.songs == lib.songs { return file }
            n += 1
            file = refs.appendingPathComponent(stem+" (\(n)).json")
        }
        try contents.write(to:file,options:.atomic)
        return file
    }
    func combine(_ files:[URL],_ title:String) throws -> URL {
        var result = Library(songs:[:],titles:[:])
        var seen = [[Float]:String]()
        for file in files {
            let lib = try read(file)
            for k in lib.songs.keys.sorted() {
                guard let song = lib.songs[k], let master = song["master"] else {continue}
                let key = master.eq.map {Float($0)}
                // Align with the AU's per-song vote. Prefer a specialist
                // reanalysis when a legacy profile describes the same mix.
                let id = seen[key] ?? String(result.songs.count)
                func rank(_ row: Song) -> Int {
                    let specialist = row["drums"]?.engine == "htdemucs_ft"
                    let dense = row.values.allSatisfy { $0.denseKDb != nil }
                    let active = row["master"]?.activeKDb != nil
                    return (specialist ? 4 : 0) + (dense ? 2 : 0) + (active ? 1 : 0)
                }
                if let current = result.songs[id], rank(current) >= rank(song) {continue}
                seen[key] = id
                result.songs[id] = song
                result.titles?[id] = lib.titles?[k] ?? name(file)
            }
        }
        return try write(result,title)
    }
    func publish(_ lib:Library,alias:String? = nil) throws -> [URL] {
        try lib.validate()
        return try lib.songs.keys.sorted().map { key in
            let title = alias ?? lib.titles?[key] ?? "Song "+key
            return try write(Library(songs:["0":lib.songs[key]!],titles:["0":title]),title)
        }
    }
}
func selfTest(export:URL? = nil) throws {
    let store = Store(root:FileManager.default.temporaryDirectory.appendingPathComponent(UUID().uuidString))
    try store.setup()
    defer { try? FileManager.default.removeItem(at:store.root) }
    let ids = videoIDs("https://music.youtube.com/watch?v=abcdefghijk&list=ABC\nhttps://youtu.be/abcdefghijk\n12345678901,2026")
    precondition(ids == ["abcdefghijk","12345678901"])
    var song = Song()
    for role in ["master","bass","drums","vocals","other"] {
        song[role] = BandData(eq:Array(repeating:0,count:14),db:-10)
    }
    precondition(youtubeTrack("https://music.youtube.com/watch?v=abcdefghijk&list=123") == "abcdefghijk")
    precondition(youtubeTrack("https://www.youtube.com/watch?list=test&v=abcdefghijk") == "abcdefghijk")
    precondition(youtubeTrack("https://other.example/watch?v=abcdefghijk") == nil)
    var profile = SavedProfile(refs:Array(repeating:[Array(repeating:0.0,count:14)],count:5), levels:Array(repeating:[-10.0],count:4),masters:[-10.0])
    let converted = try profile.convert()
    precondition(converted.songs["0"] == song)
    // Keep the offline engine and low-level warning intact through AU saves and blends.
    song["drums"]?.engine = "htdemucs_ft"
    song["drums"]?.weak = true
    song["drums"]?.activeKDb = -9.75
    song["drums"]?.denseKDb = -8.5
    profile.details = [[song["drums"]!],[],[],[],[]]
    let upgraded = try profile.convert()
    precondition(upgraded.songs["0"] == song)
    let a = song
    song["master"] = BandData(eq:Array(repeating:1,count:14),db:-15)
    let files = try store.publish(Library(songs:["0":a,"1":song],titles:["0":"A","1":"A"]))
    let blend = try store.combine(files+files,"Rock")
    let result = try store.read(blend)
    precondition(result.songs.count == 2 && files[0] != files[1])
    precondition(result.songs.values.allSatisfy {
        $0["drums"]?.engine == "htdemucs_ft" && $0["drums"]?.weak == true &&
        $0["drums"]?.activeKDb == -9.75 && $0["drums"]?.denseKDb == -8.5
    })
    // A mixed legacy/FT blend will be opened by the actual AU processor in CI.
    var legacy = Song()
    for role in ["drums","bass","other","vocals","master"] {
        legacy[role] = BandData(eq:[4.0]+Array(repeating:0.0,count:13),db:-12)
    }
    var ft = a
    ft["drums"]?.weak = false
    ft["drums"]?.denseKDb = nil
    var dense = ft
    for role in ["master","drums","bass","other","vocals"] {
        dense[role]?.denseKDb = -8.5
    }
    let denseFiles = try store.publish(Library(songs:["0":ft,"1":dense]))
    let preferred = try store.read(store.combine(denseFiles + denseFiles,"Dense"))
    precondition(preferred.songs.count == 1 && preferred.songs["0"] == dense)
    var duplicate = legacy
    duplicate["master"] = ft["master"]
    let mixedFiles = try store.publish(Library(songs:["0":duplicate,"1":ft,"2":legacy]))
    let mixedURL = try store.combine(mixedFiles,"Mixed")
    let mixed = try store.read(mixedURL)
    precondition(mixed.songs.count==2 && mixed.songs.values.contains(ft) && mixed.songs.values.contains(legacy))
    if let output = export {
        try FileManager.default.copyItem(at:mixedURL,to:output)
    }
    print("Manager passed engine metadata, link parsing, library publication, duplicate and blend checks")
}

@MainActor final class Model: ObservableObject {
    let store = Store(root:FileManager.default.homeDirectoryForCurrentUser.appendingPathComponent("Library/Application Support/BA Mix Scope"))
    @Published var files = [URL]()
    @Published var picks = [Pick]()
    @Published var selected = Set<URL>()
    @Published var message = "Measured songs and blends appear in My references in Logic."
    @Published var busy = false
    @Published var search = ""
    @Published var title = ""
    @Published var captureName = ""
    @Published var playlist = true
    @Published var browser = "Safari"
    private var autoName:String?
    private let watch = BrowserWatch()
    @Published var recording = false
    @Published var indicator = ""
    private var capture: SystemCapture?
    private var clock: Timer?
    private var captureDir: URL?
    private var stopInFlight = false
    private var cancelStart = false
    private var activity:NSObjectProtocol?
    func closeCaptureWindow(){
        cancelStart = true
        if recording {stopCapture(discard:true)}
    }
    private func endActivity(){
        if let token = activity {ProcessInfo.processInfo.endActivity(token)}
        activity = nil
    }
    private var started = Date()
    var progress: Timer?
    private func eraseCapture() {
        guard let dir = captureDir else {return}
        do {
            if FileManager.default.fileExists(atPath:dir.path) {try FileManager.default.removeItem(at:dir)}
            UserDefaults.standard.removeObject(forKey:"pendingCapture")
        } catch {message = "Could not delete temporary audio. Quit and reopen the manager to retry."}
        captureDir = nil
    }
    func startCapture() {
        guard !busy else {return}
        cancelStart = false
        let token = UUID()
        let dir = FileManager.default.temporaryDirectory.appendingPathComponent("BA-Capture-"+token.uuidString)
        let title = captureName.trimmingCharacters(in:.whitespacesAndNewlines)
        let base = title.isEmpty ? "Capture "+Date().formatted(date:.numeric,time:.shortened) : title
        autoName = playlist ? base : nil
        let recorder = SystemCapture(SegmentWriter(dir,base,playlist))
        watch.configure(playlist ? browser : "Gaps only")
        busy = true
        message = "Requesting system audio access. Allow BA Reference Manager 2 in macOS Privacy & Security."
        Task {
            do {
                try FileManager.default.createDirectory(at:dir,withIntermediateDirectories:false,attributes:[.posixPermissions:0o700])
                captureDir = dir
                UserDefaults.standard.set(token.uuidString,forKey:"pendingCapture")
                recorder.updateVideo(watch.current())
                if cancelStart {throw CancellationError()}
                try await recorder.start()
                if cancelStart {
                    _ = await recorder.stop()
                    eraseCapture()
                    busy = false
                    message = "Capture cancelled."
                    return
                }
                activity = ProcessInfo.processInfo.beginActivity(options:[.idleSystemSleepDisabled,.userInitiated],reason:"Capturing reference audio")
                capture = recorder
                recording = true
                indicator = "Waiting for playback"
                started = Date()
                message = "Recording system audio. Silence for 30 seconds after a song ends the session."
                clock = Timer.scheduledTimer(withTimeInterval:0.5,repeats:true){ [weak self] _ in
                    Task { @MainActor in self?.tick() }
                }
            } catch {
                _ = await recorder.stop()
                message = "Capture unavailable. Check Screen & System Audio Recording in Privacy & Security and reopen the app. "+error.localizedDescription
                eraseCapture()
                busy = false
            }
        }
    }
    func tick(){
        guard let recorder = capture, !stopInFlight else {return}
        let (text,done,problem) = recorder.status()
        if playlist {
            let id = watch.current()
            recorder.updateVideo(id)
            indicator = text + (id != nil ? "   ·   YouTube linked" : "   ·   Gaps only")
            if watch.denied {message = "Automation access denied. Using two-second gaps instead."}
        } else {indicator = text}
        if done || Date().timeIntervalSince(started)>7200 {stopCapture(discard:false,problem:problem)}
    }
    func stopCapture(discard:Bool,problem:String? = nil){
        guard let recorder = capture, let dir = captureDir, !stopInFlight else {return}
        stopInFlight = true
        clock?.invalidate()
        indicator = "Stopping…"
        Task {
            let files = await recorder.stop()
            endActivity()
            stopInFlight = false
            recording = false
            capture = nil
            if discard || files.isEmpty {
                message = discard ? "Capture discarded." : (problem ?? "No usable audio. Play at least five seconds of unprotected audio and check the meter.")
                eraseCapture()
                busy = false
                return
            }
            runAnalysis(files,dir,nil)
        }
    }
    func quitCleanup(){
        endActivity()
        clock?.invalidate()
        eraseCapture()
    }
    init() {
        do {
            if let saved = UserDefaults.standard.string(forKey:"pendingCapture"),let id = UUID(uuidString:saved) {
                captureDir = FileManager.default.temporaryDirectory.appendingPathComponent("BA-Capture-"+id.uuidString)
                eraseCapture()
            }
            try store.setup()
            if FileManager.default.fileExists(atPath:store.links.path) {
                picks = try JSONDecoder().decode([Pick].self,from:Data(contentsOf:store.links))
            }
            refresh()
        } catch { message = error.localizedDescription }
    }
    func refresh(){
        do {
            files = try FileManager.default.contentsOfDirectory(at:store.refs,includingPropertiesForKeys:nil).filter{$0.pathExtension=="json"}.sorted{name($0).localizedStandardCompare(name($1)) == .orderedAscending}
            selected.formIntersection(files)
        } catch { message = error.localizedDescription }
    }
    func savePicks() {
        do { try JSONEncoder().encode(picks).write(to:store.links,options:.atomic) }
        catch { message = error.localizedDescription }
    }
    func add(_ text:String) {
        let ids = videoIDs(text).filter { id in !picks.contains(where:{$0.id==id}) }
        guard !ids.isEmpty else { message = "No new songs. Paste individual track links or copy the track rows from your playlist.";return }
        picks += ids.map{Pick(id:$0,title:$0)}
        savePicks()
        message = "Added \(ids.count) song links. Attach permitted audio to measure each song."
        Task {
            for id in ids {
                let endpoint = URL(string:"https://www.youtube.com/oembed?format=json&url=https%3A%2F%2Fwww.youtube.com%2Fwatch%3Fv%3D"+id)!
                guard let (data,_) = try? await URLSession.shared.data(from:endpoint),
                      let meta = try? JSONSerialization.jsonObject(with:data) as? [String:Any],
                      let label = meta["title"] as? String, let i = picks.firstIndex(where:{$0.id==id}) else { continue }
                picks[i].title = (meta["author_name"] as? String ?? "YouTube")+" - "+label
                savePicks()
            }
        }
    }
    func paste(){
        let board = NSPasteboard.general
        var text = board.string(forType:.string) ?? ""
        if let html = board.string(forType:.html) { text += "\n"+html }
        add(text)
    }
    func csv(){
        let panel = NSOpenPanel()
        panel.allowedContentTypes = [.commaSeparatedText]
        if panel.runModal() == .OK, let url = panel.url, let contents = try? String(contentsOf:url,encoding:.utf8) {
            add(contents.replacingOccurrences(of:"\"",with:""))
        }
    }
    func blend(){
        do {
            let output = try store.combine(files.filter{selected.contains($0)},title)
            message = "Saved "+name(output)+" in My references."
            title = ""; selected.removeAll(); refresh()
        } catch { message = error.localizedDescription }
    }
    func importProfiles() {
        let panel = NSOpenPanel()
        panel.allowedContentTypes = [.json]
        panel.allowsMultipleSelection = true
        guard panel.runModal() == .OK else {return}
        var count = 0
        for url in panel.urls {
            do { try store.write(store.read(url), name(url)); count += 1 }
            catch { continue }
        }
        refresh()
        message = "Imported \(count) of \(panel.urls.count) libraries. A complete set of five roles and levels is required."
    }
    func analyse(_ pick:Pick? = nil){
        let panel = NSOpenPanel()
        panel.allowedContentTypes = ["wav","mp3","aiff","aif","flac"].compactMap{UTType(filenameExtension:$0)}
        panel.canChooseDirectories = pick == nil
        panel.allowsMultipleSelection = pick == nil
        panel.message = pick.map{"Select the matching audio for "+$0.title} ?? "Select audio or folders to analyse on this Mac."
        guard panel.runModal() == .OK else {return}
        let dir = FileManager.default.temporaryDirectory.appendingPathComponent(UUID().uuidString)
        runAnalysis(panel.urls,dir,pick)
    }
    func runAnalysis(_ files:[URL],_ dir:URL,_ pick:Pick?) {
        do {
            try FileManager.default.createDirectory(at:dir,withIntermediateDirectories:true)
            try JSONEncoder().encode(files.map{$0.path}).write(to:dir.appendingPathComponent("files.json"))
            let task = Process()
            task.executableURL = URL(fileURLWithPath:"/usr/bin/nice")
            task.arguments = ["-n","10","/Applications/BA Mix Scope 2/Prepare References.command","--batch",dir.path]
            task.terminationHandler = { [weak self] _ in
                DispatchQueue.main.async { self?.finish(dir,pick) }
            }
            try task.run()
            busy = true
            message = "Preparing instrument estimates. First use downloads the models. Keep this window open."
            progress = Timer.scheduledTimer(withTimeInterval:1,repeats:true){ [weak self] _ in
                if let info = try? String(contentsOf:dir.appendingPathComponent("progress"),encoding:.utf8) {
                    DispatchQueue.main.async { self?.message = info }
                }
            }
        } catch { message = error.localizedDescription;busy = false;eraseCapture() }
    }
    func finish(_ dir:URL,_ pick:Pick?) {
        progress?.invalidate(); busy = false
        defer {
            if dir == captureDir {eraseCapture()} else {try? FileManager.default.removeItem(at:dir)}
        }
        do {
            let lib = try store.read(dir.appendingPathComponent("ready.json"))
            let output = try store.publish(lib,alias:pick?.title)
            if let p = pick { picks.removeAll{$0.id==p.id};savePicks() }
            refresh(); selected = Set(output);search = ""
            if dir == captureDir, let base = autoName {
                do {
                    let blend = try store.combine(output, "Blend - "+base)
                    refresh()
                    let summary = (try? String(contentsOf:dir.appendingPathComponent("progress"),encoding:.utf8)) ?? ""
                    message = name(blend)+"   ·   "+summary
                } catch {message = "Individual tracks saved. Could not save blend. "+error.localizedDescription}
                return
            }
            message = (try? String(contentsOf:dir.appendingPathComponent("progress"),encoding:.utf8)) ?? "Ready in My references."
        } catch { message = "No measurements saved. Check the files and the first-run internet connection." }
    }
}

struct HelpTip: View {
    let text: String
    @State private var open = false
    init(_ text: String) { self.text = text }
    var body: some View {
        Button { open.toggle() } label: {
            Image(systemName:"questionmark.circle").foregroundColor(.secondary)
                .frame(width:18,height:18).contentShape(Rectangle())
        }.buttonStyle(.plain)
            .help(text)
            .accessibilityLabel("Help")
            .accessibilityHint(Text(text))
            .popover(isPresented:$open) {
                Text(text).frame(width:260,alignment:.leading).fixedSize(horizontal:false,vertical:true).padding()
            }
    }
}

struct CapturePanel: View {
    @ObservedObject var model: Model
    var body: some View {
        VStack(alignment:.leading,spacing:8) {
            HStack(spacing:5) {
                Label("System audio",systemImage:"waveform").font(.headline)
                HelpTip("Start capture, then play a song or playlist. Stop and analyse when finished, or wait for 30 seconds of silence. All audible apps are included.")
                Spacer()
                if !model.recording {
                    Toggle("Auto blend",isOn:$model.playlist).disabled(model.busy)
                    HelpTip("Save individual songs and one blend. Choose your browser to detect YouTube track changes, or use Gaps only to split at two seconds of silence.")
                }
            }
            if model.recording {
                HStack {
                    Circle().fill(Color.red).frame(width:12,height:12)
                    Text("RECORDING").bold()
                    Text(model.indicator).monospacedDigit()
                    Spacer()
                    Button("Discard"){model.stopCapture(discard:true)}
                    Button("Stop & Analyse"){model.stopCapture(discard:false)}.buttonStyle(.borderedProminent)
                }
            } else {
                HStack {
                    TextField("Song or playlist name",text:$model.captureName)
                    if model.playlist {
                        Picker("Track changes",selection:$model.browser){
                            ForEach(["Safari","Chrome","Gaps only"],id:\.self){Text($0)}
                        }.frame(width:205)
                    }
                    Button("Capture System Audio"){model.startCapture()}.buttonStyle(.borderedProminent)
                }.disabled(model.busy)
            }
            if model.playlist && model.browser != "Gaps only" {
                Text("Keep YouTube in the selected browser’s active tab. Automation checks the tab URL for track changes.").font(.caption)
            }
            Text("All system sound, including notifications. No microphone or video. Only record permitted audio. Temporary recordings are deleted after analysis.").font(.caption).foregroundColor(.secondary)
        }.padding(14).background(Color.teal.opacity(0.08)).cornerRadius(12)
    }
}
struct Content: View {
    @ObservedObject var model: Model
    var body: some View {
        VStack(alignment:.leading,spacing:14){
            HStack {
                Image(systemName:"waveform.circle.fill").font(.largeTitle).foregroundColor(.teal)
                Text("BA Reference Manager 2").font(.title2.bold())
                Spacer()
                Button("Import profiles…"){model.importProfiles()}
                Button("Add audio or folder…"){model.analyse()}.disabled(model.busy).buttonStyle(.borderedProminent)
                HelpTip("Choose audio for fresh analysis on this Mac, or import a saved set of five targets. Mix Scope 2 checks and calibrates supported targets when loaded. Saved measurements stay unchanged.")
            }
            HStack{
                Link("YouTube Music",destination:URL(string:"https://music.youtube.com/")!)
                Button("Paste song links"){ model.paste() }
                Button("Playlist CSV…"){ model.csv() }
                HelpTip("Links and exported playlist rows create a list of songs to find. Attach a local recording to each, or use system audio capture below.")
                Spacer()
                Button("Show library"){NSWorkspace.shared.open(model.store.refs)}
                Button("Refresh"){model.refresh()}
            }
            CapturePanel(model:model)
            HStack {
                Label("Library",systemImage:"music.note.list").font(.headline)
                HelpTip("Open My references in BA Mix Scope 2 to load a song or blend. Older profiles can be added here. Both older Manager and specialist profiles get automatic checks in the plugin. Only a new separation needs the original audio.")
                Spacer()
                TextField("Search titles and blends",text:$model.search).textFieldStyle(.roundedBorder).frame(width:280)
            }
            List {
                Section(header:Text("Ready in Mix Scope   ·   \(model.files.count)")){
                    ForEach(model.files.filter{model.search.isEmpty || name($0).localizedCaseInsensitiveContains(model.search)},id:\.self){ file in
                        Toggle(name(file),isOn:Binding(get:{model.selected.contains(file)},set:{ on in
                            if on {model.selected.insert(file)} else {model.selected.remove(file)}
                        })).toggleStyle(.checkbox)
                    }
                }
                Section(header:Text("Needs audio   ·   \(model.picks.count)")){
                    ForEach(model.picks.filter{model.search.isEmpty || $0.title.localizedCaseInsensitiveContains(model.search)}){ pick in
                        HStack {
                            Link(pick.title,destination:pick.url).lineLimit(1)
                            Spacer()
                            Button("Attach audio…"){model.analyse(pick)}.disabled(model.busy)
                            Button("Remove"){model.picks.removeAll{$0.id==pick.id};model.savePicks()}
                        }
                    }
                }
            }
            HStack{
                Text("\(model.selected.count) selected").monospacedDigit()
                HelpTip("Select two or more measured titles and give the blend a name. Each distinct song contributes equally. You can still load each title separately.")
                Button("Clear selection"){model.selected.removeAll()}
                TextField("Blend name, e.g. Modern rock",text:$model.title)
                Button("Save blend"){model.blend()}.buttonStyle(.borderedProminent).disabled(model.selected.count<2 || model.title.trimmingCharacters(in:.whitespaces).isEmpty)
            }
            HStack {
                if model.busy {ProgressView().controlSize(.small)}
                Text(model.message).foregroundColor(.secondary).lineLimit(2)
            }.frame(height:34)
        }.padding(22).frame(minWidth:820,minHeight:590).tint(Color(red:0.03,green:0.46,blue:0.44))
    }
}
@main struct Manager: App {
    @StateObject private var model = Model()
    init(){
        if CommandLine.arguments.contains("--test") {
            let path = CommandLine.arguments.count==3 ? URL(fileURLWithPath:CommandLine.arguments[2]) : nil
            try! selfTest(export:path)
            let dir = FileManager.default.temporaryDirectory.appendingPathComponent(UUID().uuidString)
            try! captureTest(dir)
            try! FileManager.default.removeItem(at:dir)
            exit(0)
        }
        if CommandLine.arguments.count == 3 && CommandLine.arguments[1] == "--fixture" {
            try! captureTest(URL(fileURLWithPath:CommandLine.arguments[2]))
            exit(0)
        }
    }
    var body: some Scene {Window("BA Reference Manager 2",id:"library") {Content(model:model)
        .onReceive(NotificationCenter.default.publisher(for:NSApplication.willTerminateNotification)){_ in model.quitCleanup()}
        .onDisappear {model.closeCaptureWindow()}
    }}
}
