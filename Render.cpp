#include <AudioToolbox/AudioToolbox.h>
#include <cassert>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <initializer_list>

static float signalData[2][512];
static OSStatus feed(void *, AudioUnitRenderActionFlags *,
                     const AudioTimeStamp *, UInt32, UInt32 n,
                     AudioBufferList *io) {
  for (unsigned c = 0; c < 2; c++) {
    if (!io->mBuffers[c].mData)
      io->mBuffers[c].mData = signalData[c];
    else
      std::memcpy(io->mBuffers[c].mData, signalData[c], n * sizeof(float));
    io->mBuffers[c].mDataByteSize = n * sizeof(float);
  }
  return noErr;
}
int main() {
  AudioComponentDescription desc = {'aufx', 'Bas2', 'BaMx', 0, 0};
  auto comp = AudioComponentFindNext(nullptr, &desc);
  assert(comp);
  AudioUnit au = nullptr;
  assert(!AudioComponentInstanceNew(comp, &au));
  AudioStreamBasicDescription fmt = {48000,
                                     kAudioFormatLinearPCM,
                                     kAudioFormatFlagsNativeFloatPacked |
                                         kAudioFormatFlagIsNonInterleaved,
                                     4,
                                     1,
                                     4,
                                     2,
                                     32,
                                     0};
  for (auto scope : {kAudioUnitScope_Input, kAudioUnitScope_Output})
    assert(!AudioUnitSetProperty(au, kAudioUnitProperty_StreamFormat, scope, 0,
                                 &fmt, sizeof fmt));
  AURenderCallbackStruct cb = {feed, nullptr};
  assert(!AudioUnitSetProperty(au, kAudioUnitProperty_SetRenderCallback,
                               kAudioUnitScope_Input, 0, &cb, sizeof cb));
  assert(!AudioUnitInitialize(au));
  Float64 latency = -1;
  UInt32 size = sizeof latency;
  assert(!AudioUnitGetProperty(au, kAudioUnitProperty_Latency,
                               kAudioUnitScope_Global, 0, &latency, &size));
  assert(latency == 0);
  AudioTimeStamp time{};
  time.mFlags = kAudioTimeStampSampleTimeValid;
  for (int n : {32, 64, 128, 256, 512})
    for (int block = 0; block < 100; block++) {
      float out[2][512]{};
      struct {
        UInt32 count;
        AudioBuffer buffers[2];
      } buffers{2, {}};
      for (int c = 0; c < 2; c++) {
        buffers.buffers[c] = {1, UInt32(n * sizeof(float)), out[c]};
        for (int i = 0; i < n; i++)
          signalData[c][i] = .25f * std::sin((time.mSampleTime + i) * .05 + c);
      }
      AudioUnitRenderActionFlags flags = 0;
      assert(!AudioUnitRender(au, &flags, &time, 0, n,
                              reinterpret_cast<AudioBufferList *>(&buffers)));
      for (int c = 0; c < 2; c++)
        assert(!std::memcmp(signalData[c], buffers.buffers[c].mData,
                            n * sizeof(float)));
      time.mSampleTime += n;
    }
  AudioUnitUninitialize(au);
  AudioComponentInstanceDispose(au);
  puts("500 stereo blocks identical, zero reported latency");
}
