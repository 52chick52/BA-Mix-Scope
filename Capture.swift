import Foundation
import ScreenCaptureKit
import AVFoundation
import SwiftUI

// Work only on the serial audio delivery queue. No screen or microphone output.
final class SegmentWriter {
    let directory: URL
    let label: String
    let playlist: Bool
    private var file: AVAudioFile?
    private var active = 0
    private var length = 0
    private var gap = 0
    private var video: String?
    // Called on the same serial queue as consume. A late update after a gap
    // must not split the first few buffers of the new song a second time.
    func trackChanged(_ id:String?) {
        guard playlist, !finished else {return}
        if let id = id, let prior = video, id != prior, active >= 48000*5 {
            closeTrack()
        }
        video = id
    }
    private var total = 0
    private var pending: [AVAudioPCMBuffer] = []
    private(set) var saved: [URL] = []
    private(set) var lastLevel = -100.0
    private(set) var finished = false
    var seconds: Int { total / 48000 }
    var silent: Int { gap / 48000 }
    var segments: Int { saved.count + (file == nil ? 0 : 1) }

    init(_ directory:URL, _ label:String, _ playlist:Bool) {
        self.directory = directory
        let cleaned = label.components(separatedBy:CharacterSet(charactersIn:"/:").union(.controlCharacters)).joined(separator:" ").trimmingCharacters(in:CharacterSet(charactersIn:" ."))
        self.label = cleaned.isEmpty ? "Capture" : String(cleaned.unicodeScalars.prefix(45).map{Character(String($0))})
        self.playlist = playlist
    }
    func closeTrack() {
        pending.removeAll()
        guard let url = file?.url else {return}
        file = nil
        if active >= 48000*5 { saved.append(url) }
        else { try? FileManager.default.removeItem(at:url) }
        active = 0
        length = 0
    }
    func finish() -> [URL] {
        finished = true
        closeTrack()
        return saved
    }
    func consume(_ buffer:AVAudioPCMBuffer) throws {
        guard !finished else {return}
        guard let samples = buffer.floatChannelData,buffer.format.channelCount == 2,
              buffer.format.sampleRate == 48000, !buffer.format.isInterleaved else {
            throw CaptureError.format
        }
        let n = Int(buffer.frameLength)
        if n == 0 {return}
        var power:Double = 0
        for c in 0..<2 {
            for i in 0..<n {
                let x = Double(samples[c][i])
                power += x*x
            }
        }
        lastLevel = 10*log10(max(1e-10,power/Double(2*n)))
        total += n
        if lastLevel < -55 {
            gap += n
            if file != nil {
                if playlist && video == nil && gap >= 96000 { closeTrack() }
                else if gap <= 96000 { pending.append(buffer) }
                else if !playlist || video != nil {
                    for item in pending {try file?.write(from:item)}
                    pending.removeAll()
                    try file?.write(from:buffer)
                    length += n
                }
            }
        } else {
            if file == nil {
                let number = String(format:" %03d",saved.count+1)
                let url = directory.appendingPathComponent(label+(playlist ? number : "")+".wav")
                file = try AVAudioFile(forWriting:url,settings:[AVFormatIDKey:kAudioFormatLinearPCM, AVSampleRateKey:48000, AVNumberOfChannelsKey:2, AVLinearPCMBitDepthKey:24, AVLinearPCMIsFloatKey:false, AVLinearPCMIsBigEndianKey:false, AVLinearPCMIsNonInterleaved:false])
            }
            for item in pending {try file?.write(from:item);length += Int(item.frameLength)}
            pending.removeAll()
            gap = 0
            try file?.write(from:buffer)
            length += n
            active += n
        }
        if length >= 48000*600 {
            closeTrack()
            if !playlist {finished = true}
        }
        if total >= 48000*7200 || gap >= 48000*(segments == 0 ? 60:30) {finished = true}
    }
}

enum CaptureError: LocalizedError {
    case format, display
    var errorDescription:String? {
        switch self {
        case .format: return "The system audio format changed or could not be read."
        case .display: return "No display available for system audio capture."
        }
    }
}

final class SystemCapture:NSObject, SCStreamOutput, SCStreamDelegate {
    private let queue = DispatchQueue(label:"com.badactress.mixscope2.capture")
    private let writer:SegmentWriter
    private var streamRef:SCStream?
    private var problem:String?
    private var lastAudio = Date()
    init(_ writer:SegmentWriter){self.writer = writer;super.init()}

    func start() async throws {
        let content = try await SCShareableContent.excludingDesktopWindows(false,onScreenWindowsOnly:true)
        guard let display = content.displays.first else {throw CaptureError.display}
        let filter = SCContentFilter(display:display,excludingWindows:[])
        let config = SCStreamConfiguration()
        config.width = 16
        config.height = 16
        config.minimumFrameInterval = CMTime(value:1,timescale:1)
        config.capturesAudio = true
        config.excludesCurrentProcessAudio = true
        config.channelCount = 2
        config.sampleRate = 48000
        let stream = SCStream(filter:filter,configuration:config,delegate:self)
        try stream.addStreamOutput(self,type:.audio,sampleHandlerQueue:queue)
        streamRef = stream
        queue.sync {lastAudio = Date()}
        try await stream.startCapture()
    }
    func stream(_ stream:SCStream,didStopWithError error:Error){
        queue.async {self.problem = error.localizedDescription}
    }
    func stream(_ stream:SCStream,didOutputSampleBuffer sample:CMSampleBuffer,of type:SCStreamOutputType){
        accept(sample,type)
    }
    func accept(_ sample:CMSampleBuffer,_ type:SCStreamOutputType){
        guard type == .audio, problem == nil, !writer.finished, sample.isValid,
              sample.numSamples > 0, let desc = sample.formatDescription else {return}
        do {
            let format = AVAudioFormat(cmAudioFormatDescription:desc)
            guard let pcm = AVAudioPCMBuffer(pcmFormat:format,frameCapacity:AVAudioFrameCount(sample.numSamples)) else {throw CaptureError.format}
            pcm.frameLength = pcm.frameCapacity
            guard CMSampleBufferCopyPCMDataIntoAudioBufferList(sample,at:0,frameCount:Int32(sample.numSamples),into:pcm.mutableAudioBufferList) == noErr else {throw CaptureError.format}
            try writer.consume(pcm)
            lastAudio = Date()
        } catch {problem = error.localizedDescription}
    }
    func updateVideo(_ id:String?) {
        queue.async { self.writer.trackChanged(id) }
    }
    func status() -> (String,Bool,String?) {
        queue.sync {
            if Date().timeIntervalSince(lastAudio)>60 {problem = "No audio stream received. Check permissions and playback."}
            let level = writer.lastLevel < -55 ? "Quiet" : String(format:"%.0f dBFS",writer.lastLevel)
            let text = String(format:"%02d:%02d",writer.seconds/60,writer.seconds%60)+"   "+level+"   ·   "+String(writer.segments)+" tracks"
            return (text,writer.finished || problem != nil,problem)
        }
    }
    func stop() async -> [URL] {
        if let s = streamRef {
            try? await s.stopCapture()
            try? s.removeStreamOutput(self,type:.audio)
        }
        streamRef = nil
        return queue.sync {writer.finish()}
    }
}

func captureTest(_ directory:URL) throws {
    try FileManager.default.createDirectory(at:directory,withIntermediateDirectories:true)
    let format = AVAudioFormat(standardFormatWithSampleRate:48000,channels:2)!
    func packet(_ hz:Double) -> AVAudioPCMBuffer {
        let buffer = AVAudioPCMBuffer(pcmFormat:format,frameCapacity:4800)!
        buffer.frameLength = 4800
        for i in 0..<4800 {
            let x = Float(0.25*sin(2*Double.pi*hz*Double(i)/48000))
            buffer.floatChannelData![0][i] = x
            buffer.floatChannelData![1][i] = x*0.5
        }
        return buffer
    }
    let first = packet(440), second = packet(110), quiet = packet(0)
    let playlist = SegmentWriter(directory,"Test/playlist",true)
    let source = SystemCapture(playlist)
    // Exercise the same Core Media conversion used by the stream delegate.
    func transfer(_ buffer:AVAudioPCMBuffer, _ blocks:Int) throws {
        var sample:CMSampleBuffer?
        var timing = CMSampleTimingInfo(duration:CMTime(value:1,timescale:48000),presentationTimeStamp:.zero,decodeTimeStamp:.invalid)
        let status = CMSampleBufferCreate(allocator:kCFAllocatorDefault,dataBuffer:nil,dataReady:false,
            makeDataReadyCallback:nil,refcon:nil,formatDescription:buffer.format.formatDescription,
            sampleCount:Int(buffer.frameLength),sampleTimingEntryCount:1,sampleTimingArray:&timing,
            sampleSizeEntryCount:0,sampleSizeArray:nil,sampleBufferOut:&sample)
        guard status == noErr, let packet = sample,
              CMSampleBufferSetDataBufferFromAudioBufferList(packet,blockBufferAllocator:kCFAllocatorDefault,
                  blockBufferMemoryAllocator:kCFAllocatorDefault,flags:0,bufferList:buffer.audioBufferList) == noErr,
              CMSampleBufferSetDataReady(packet) == noErr else {throw CaptureError.format}
        for _ in 0..<blocks {source.accept(packet,.audio)}
    }
    for _ in 0..<10 {try playlist.consume(quiet)}
    try transfer(first,30)
    for _ in 0..<5 {try playlist.consume(quiet)}
    try transfer(first,30)
    for _ in 0..<20 {try playlist.consume(quiet)}
    try transfer(second,60)
    for _ in 0..<300 {try playlist.consume(quiet)}
    precondition(playlist.finished)
    let urls = playlist.finish()
    precondition(urls.count == 2)
    let file = try AVAudioFile(forReading:urls[0])
    precondition(file.length == 65*4800 && file.fileFormat.channelCount == 2)
    let readback = AVAudioPCMBuffer(pcmFormat:file.processingFormat,frameCapacity:4800)!
    try file.read(into:readback)
    for c in 0..<2 {
        for i in 0..<4800 {
            precondition(abs(readback.floatChannelData![c][i]-first.floatChannelData![c][i])<0.00001)
        }
    }
    let continuous = SegmentWriter(directory,"Continuous",true)
    continuous.trackChanged("aaaaaaaaaaa")
    for _ in 0..<30 {try continuous.consume(first)}
    for _ in 0..<24 {try continuous.consume(quiet)}
    for _ in 0..<30 {try continuous.consume(first)}
    continuous.trackChanged("aaaaaaaaaaa")
    precondition(continuous.saved.isEmpty)
    continuous.trackChanged("bbbbbbbbbbb")
    for _ in 0..<60 {try continuous.consume(second)}
    let parts = continuous.finish()
    precondition(parts.count==2)
    for part in parts {try FileManager.default.removeItem(at:part)}
    print("Gapless ID change split two tracks and kept a 2.4 second pause inside the first song")
    let single = SegmentWriter(directory,"Discard",false)
    try single.consume(first)
    precondition(single.finish().isEmpty)
    let empty = SegmentWriter(directory,"Empty",true)
    for _ in 0..<600 {try empty.consume(quiet)}
    precondition(empty.finished && empty.finish().isEmpty)
    try JSONEncoder().encode(urls.map{$0.path}).write(to:directory.appendingPathComponent("files.json"))
    print("Capture tests passed: Core Media stereo readback, WAV, short pause, playlist split, automatic stop and silence rejection")
}
