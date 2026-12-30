// Decodificador AAC de la consola (SceAudiodec) y puerto de SceAudioOut. Sin la parte de H.264 de VivoTube: aquí el vídeo lo
// decodifica el CDM.
#pragma once

#include <psp2/audiodec.h>
#include <psp2/types.h>

#include <cstddef>
#include <cstdint>

#include "../core/fmp4.h"

namespace vt {

class AacDecoder {
public:
    ~AacDecoder() { close(); }
    bool open(const Fmp4Init& init);
    void close();
    // Decodes one raw AAC frame (an ADTS header is added internally) into interleaved S16
    // stereo. Returns samples per channel, or <0 on error.
    int decode(const uint8_t* frame, size_t size, int16_t* pcm);
    int sampleRate() const { return outRate_; }
    int samplesPerFrame() const { return samples_; }

private:
    bool open_ = false;
    bool libInit_ = false;
    Fmp4Init init_;
    uint8_t* es_ = nullptr;
    size_t esCap_ = 0;
    int16_t* pcm_ = nullptr;
    SceAudiodecCtrl ctrl_{};
    SceAudiodecInfo info_{};
    int outRate_ = 44100, samples_ = 1024;
};

class AudioPort {
public:
    ~AudioPort() { close(); }
    bool open(int sampleRate, int grain);
    void close();
    // Blocks until the previous buffer has been consumed, which paces playback.
    void output(const int16_t* stereo);
    int grain() const { return grain_; }
    int rate() const { return rate_; }

private:
    int port_ = -1;
    int grain_ = 0, rate_ = 0;
};

}  // namespace vt
