#include "procedural_audio.h"

#include <algorithm>
#include <cstddef>
#include <cmath>

#ifdef __ANDROID__
#include <android/log.h>

#define DV_AUDIO_LOGE(...) __android_log_print(ANDROID_LOG_ERROR, "DriveVerseAudio", __VA_ARGS__)
#define DV_AUDIO_LOGI(...) __android_log_print(ANDROID_LOG_INFO, "DriveVerseAudio", __VA_ARGS__)

namespace {
constexpr float kTwoPi = 6.28318530718f;
}
#endif

namespace driveverse {

ProceduralAudio::~ProceduralAudio() {
    shutdown();
}

bool ProceduralAudio::initialize() {
#ifdef __ANDROID__
    if (stream_) return true;

    AAudioStreamBuilder* builder = nullptr;
    aaudio_result_t result = AAudio_createStreamBuilder(&builder);
    if (result != AAUDIO_OK) {
        DV_AUDIO_LOGE("AAudio builder creation failed: %s", AAudio_convertResultToText(result));
        return false;
    }

    AAudioStreamBuilder_setDirection(builder, AAUDIO_DIRECTION_OUTPUT);
    AAudioStreamBuilder_setFormat(builder, AAUDIO_FORMAT_PCM_FLOAT);
    AAudioStreamBuilder_setChannelCount(builder, 2);
    AAudioStreamBuilder_setSampleRate(builder, static_cast<int32_t>(sampleRate_));
    AAudioStreamBuilder_setPerformanceMode(builder, AAUDIO_PERFORMANCE_MODE_LOW_LATENCY);
    AAudioStreamBuilder_setDataCallback(builder, &ProceduralAudio::audioCallback, this);
    result = AAudioStreamBuilder_openStream(builder, &stream_);
    AAudioStreamBuilder_delete(builder);
    if (result != AAUDIO_OK) {
        stream_ = nullptr;
        DV_AUDIO_LOGE("AAudio stream open failed: %s", AAudio_convertResultToText(result));
        return false;
    }

    sampleRate_ = static_cast<uint32_t>(AAudioStream_getSampleRate(stream_));
    result = AAudioStream_requestStart(stream_);
    if (result != AAUDIO_OK) {
        DV_AUDIO_LOGE("AAudio stream start failed: %s", AAudio_convertResultToText(result));
        AAudioStream_close(stream_);
        stream_ = nullptr;
        return false;
    }
    DV_AUDIO_LOGI("Procedural AAudio stream started (%u Hz)", sampleRate_);
    return true;
#else
    return false;
#endif
}

void ProceduralAudio::shutdown() {
    setEngineRpm(0.0f);
    setHornEnabled(false);
    setPoliceSiren(0.0f, false);
    latchFramesRemaining_.store(0, std::memory_order_relaxed);
#ifdef __ANDROID__
    if (stream_) {
        const aaudio_result_t stopResult = AAudioStream_requestStop(stream_);
        if (stopResult != AAUDIO_OK && stopResult != AAUDIO_ERROR_INVALID_STATE) {
            DV_AUDIO_LOGE("AAudio stream stop failed: %s", AAudio_convertResultToText(stopResult));
        }
        const aaudio_result_t closeResult = AAudioStream_close(stream_);
        if (closeResult != AAUDIO_OK) {
            DV_AUDIO_LOGE("AAudio stream close failed: %s", AAudio_convertResultToText(closeResult));
        }
        stream_ = nullptr;
    }
#endif
}

void ProceduralAudio::setEngineRpm(float rpm) {
    engineRpm_.store(std::max(0.0f, rpm), std::memory_order_relaxed);
}

void ProceduralAudio::setHornEnabled(bool enabled) {
    hornEnabled_.store(enabled, std::memory_order_relaxed);
}

void ProceduralAudio::setPoliceSiren(float intensity, bool wailMode) {
    sirenIntensity_.store(std::max(0.0f, std::min(1.0f, intensity)), std::memory_order_relaxed);
    sirenWail_.store(wailMode, std::memory_order_relaxed);
}

void ProceduralAudio::playDoorLatch() {
    const uint32_t samples = static_cast<uint32_t>(sampleRate_ * 0.045f);
    latchFramesRemaining_.store(samples, std::memory_order_relaxed);
}

#ifdef __ANDROID__
aaudio_data_callback_result_t ProceduralAudio::audioCallback(
    AAudioStream* stream, void* userData, void* audioData, int32_t numFrames) {
    auto* audio = static_cast<ProceduralAudio*>(userData);
    const int32_t channels = AAudioStream_getChannelCount(stream);
    return audio->render(static_cast<float*>(audioData), numFrames, channels);
}

aaudio_data_callback_result_t ProceduralAudio::render(
    float* samples, int32_t numFrames, int32_t channels) {
    const float rpm = engineRpm_.load(std::memory_order_relaxed);
    const bool horn = hornEnabled_.load(std::memory_order_relaxed);
    const float sirenLevel = sirenIntensity_.load(std::memory_order_relaxed);
    const bool sirenWail = sirenWail_.load(std::memory_order_relaxed);
    const float sirenLfoStep = kTwoPi * (sirenWail ? 0.55f : 1.65f) / static_cast<float>(sampleRate_);
    const float firingHz = std::max(1.0f, rpm / 30.0f);
    const float engineAmplitude = rpm > 0.0f ? 0.055f + std::min(rpm / 9000.0f, 1.0f) * 0.085f : 0.0f;
    const float engineStep = kTwoPi * firingHz / static_cast<float>(sampleRate_);
    const float hornStepA = kTwoPi * 392.0f / static_cast<float>(sampleRate_);
    const float hornStepB = kTwoPi * 494.0f / static_cast<float>(sampleRate_);

    for (int32_t frame = 0; frame < numFrames; ++frame) {
        float sample = 0.0f;
        if (rpm > 0.0f) {
            const float fundamental = std::sin(enginePhase_);
            sample += engineAmplitude *
                (0.62f * fundamental + 0.25f * std::sin(enginePhase_ * 2.0f) +
                 0.13f * std::sin(enginePhase_ * 3.0f));
            enginePhase_ += engineStep;
            if (enginePhase_ >= kTwoPi) enginePhase_ -= kTwoPi;
        }

        if (horn) {
            sample += 0.11f * (std::sin(hornPhaseA_) + std::sin(hornPhaseB_));
            hornPhaseA_ += hornStepA;
            hornPhaseB_ += hornStepB;
            if (hornPhaseA_ >= kTwoPi) hornPhaseA_ -= kTwoPi;
            if (hornPhaseB_ >= kTwoPi) hornPhaseB_ -= kTwoPi;
        }

        if (sirenLevel > 0.005f) {
            sirenLfoPhase_ += sirenLfoStep;
            if (sirenLfoPhase_ >= kTwoPi) sirenLfoPhase_ -= kTwoPi;
            const float sirenFreq = 680.0f + 440.0f * (0.5f + 0.5f * std::sin(sirenLfoPhase_));
            sirenPhase_ += kTwoPi * sirenFreq / static_cast<float>(sampleRate_);
            if (sirenPhase_ >= kTwoPi) sirenPhase_ -= kTwoPi;
            sample += sirenLevel * 0.14f * (0.75f * std::sin(sirenPhase_) + 0.25f * std::sin(sirenPhase_ * 2.0f));
        }

        uint32_t latchFrames = latchFramesRemaining_.load(std::memory_order_relaxed);
        if (latchFrames > 0 &&
            latchFramesRemaining_.compare_exchange_weak(latchFrames, latchFrames - 1,
                                                        std::memory_order_relaxed)) {
            noiseState_ ^= noiseState_ << 13;
            noiseState_ ^= noiseState_ >> 17;
            noiseState_ ^= noiseState_ << 5;
            const float noise = static_cast<float>(noiseState_ & 0xFFFFu) / 32767.5f - 1.0f;
            const float decay = static_cast<float>(latchFrames) /
                               std::max(1.0f, static_cast<float>(sampleRate_) * 0.045f);
            sample += noise * decay * 0.18f + std::sin(kTwoPi * 1100.0f *
                static_cast<float>(sampleRate_ * 0.045f - latchFrames) /
                static_cast<float>(sampleRate_)) * decay * 0.12f;
        }

        sample = std::max(-0.95f, std::min(0.95f, sample));
        for (int32_t channel = 0; channel < channels; ++channel) {
            samples[static_cast<size_t>(frame) * static_cast<size_t>(channels) +
                    static_cast<size_t>(channel)] = sample;
        }
    }
    return AAUDIO_CALLBACK_RESULT_CONTINUE;
}
#endif

}  // namespace driveverse
