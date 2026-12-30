#include "media.h"

#include <psp2/audioout.h>

#include <malloc.h>
#include <cstring>

#include "../core/util.h"

namespace vt {

namespace {
constexpr uint32_t kAlreadyInit = 0x807F0003;  // SCE_AUDIODEC_ERROR_ALREADY_INITIALIZED
size_t align_up(size_t v, size_t a) { return (v + a - 1) & ~(a - 1); }
}  // namespace

// ---------------------------------------------------------------- AAC

bool AacDecoder::open(const Fmp4Init& init) {
    close();
    init_ = init;
    SceAudiodecInitParam ip;
    memset(&ip, 0, sizeof(ip));
    ip.size = sizeof(ip.aac);
    ip.aac.size = sizeof(ip.aac);
    ip.aac.totalStreams = 1;
    int rc = sceAudiodecInitLibrary(SCE_AUDIODEC_TYPE_AAC, &ip);
    if (rc < 0 && (uint32_t)rc != kAlreadyInit) {
        VT_LOG("aacdec: InitLibrary failed 0x%08X", (unsigned)rc);
        return false;
    }
    libInit_ = rc >= 0;
    memset(&info_, 0, sizeof(info_));
    info_.aac.size = sizeof(info_.aac);
    info_.aac.isAdts = 1;
    info_.aac.ch = (SceUInt32)(init.channels > 0 ? init.channels : 2);
    info_.aac.samplingRate = (SceUInt32)init.sampleRate;
    info_.aac.isSbr = init.sbr ? 1 : 0;
    memset(&ctrl_, 0, sizeof(ctrl_));
    ctrl_.size = sizeof(ctrl_);
    ctrl_.wordLength = SCE_AUDIODEC_WORD_LENGTH_16BITS;
    ctrl_.pInfo = &info_;
    rc = sceAudiodecCreateDecoder(&ctrl_, SCE_AUDIODEC_TYPE_AAC);
    if (rc < 0) {
        VT_LOG("aacdec: CreateDecoder (%d Hz, %d ch, sbr=%d) failed 0x%08X", init.sampleRate, init.channels, init.sbr,
               (unsigned)rc);
        close();
        return false;
    }
    // The decoder may read up to maxEsSize bytes past pEs, so size the buffer generously.
    esCap_ = align_up((ctrl_.maxEsSize > 0 ? ctrl_.maxEsSize : SCE_AUDIODEC_AAC_MAX_ES_SIZE) + 0x200, 0x100);
    size_t pcmCap = align_up(ctrl_.maxPcmSize > 0 ? ctrl_.maxPcmSize : SCE_AUDIODEC_AAC_MAX_SAMPLES * 2 * 2 * 2, 0x100);
    es_ = (uint8_t*)memalign(SCE_AUDIODEC_ALIGNMENT_SIZE, esCap_);
    pcm_ = (int16_t*)memalign(SCE_AUDIODEC_ALIGNMENT_SIZE, pcmCap);
    if (!es_ || !pcm_) {
        close();
        return false;
    }
    memset(es_, 0, esCap_);
    ctrl_.maxPcmSize = (SceUInt32)pcmCap;
    outRate_ = init.sbr ? init.sampleRate * 2 : init.sampleRate;
    samples_ = init.sbr ? 2048 : 1024;
    open_ = true;
    VT_LOG("aacdec: opened aot=%d %d Hz ch=%d sbr=%d (out %d Hz, %d samples)", init.audioObjectType, init.sampleRate,
           init.channels, init.sbr, outRate_, samples_);
    return true;
}

void AacDecoder::close() {
    if (open_) sceAudiodecDeleteDecoder(&ctrl_);
    open_ = false;
    if (libInit_) sceAudiodecTermLibrary(SCE_AUDIODEC_TYPE_AAC);
    libInit_ = false;
    free(es_);
    free(pcm_);
    es_ = nullptr;
    pcm_ = nullptr;
}

int AacDecoder::decode(const uint8_t* frame, size_t size, int16_t* out) {
    if (!open_ || size + 7 > esCap_) return -1;
    make_adts_header(init_, size, es_);
    memcpy(es_ + 7, frame, size);
    memset(es_ + 7 + size, 0, esCap_ - 7 - size < 64 ? esCap_ - 7 - size : 64);
    ctrl_.pEs = es_;
    ctrl_.inputEsSize = (SceUInt32)(size + 7);
    ctrl_.pPcm = pcm_;
    ctrl_.outputPcmSize = 0;
    int rc = sceAudiodecDecode(&ctrl_);
    if (rc < 0) return rc;
    int ch = init_.channels == 1 ? 1 : 2;
    int samples = (int)(ctrl_.outputPcmSize / (2 * ch));
    if (samples > samples_) samples = samples_;
    if (ch == 2) {
        memcpy(out, pcm_, (size_t)samples * 4);
    } else {
        for (int i = 0; i < samples; i++) out[2 * i] = out[2 * i + 1] = pcm_[i];
    }
    return samples;
}

// ---------------------------------------------------------------- output

bool AudioPort::open(int sampleRate, int grain) {
    close();
    port_ = sceAudioOutOpenPort(SCE_AUDIO_OUT_PORT_TYPE_BGM, grain, sampleRate, SCE_AUDIO_OUT_MODE_STEREO);
    if (port_ < 0) {
        VT_LOG("audio: OpenPort(%d Hz, grain %d) failed 0x%08X", sampleRate, grain, (unsigned)port_);
        port_ = -1;
        return false;
    }
    int vol[2] = {SCE_AUDIO_VOLUME_0DB, SCE_AUDIO_VOLUME_0DB};
    sceAudioOutSetVolume(port_, (SceAudioOutChannelFlag)(SCE_AUDIO_VOLUME_FLAG_L_CH | SCE_AUDIO_VOLUME_FLAG_R_CH), vol);
    grain_ = grain;
    rate_ = sampleRate;
    return true;
}

void AudioPort::close() {
    if (port_ >= 0) {
        sceAudioOutOutput(port_, nullptr);
        sceAudioOutReleasePort(port_);
    }
    port_ = -1;
}

void AudioPort::output(const int16_t* stereo) {
    if (port_ >= 0) sceAudioOutOutput(port_, stereo);
}

}  // namespace vt
