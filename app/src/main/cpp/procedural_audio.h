#pragma once

#include <atomic>
#include <cstdint>

#ifdef __ANDROID__
#include <aaudio/AAudio.h>
#endif

namespace driveverse {

class ProceduralAudio {
public:
    ProceduralAudio() = default;
    ~ProceduralAudio();

    bool initialize();
    void shutdown();
    void setEngineRpm(float rpm);
    void setHornEnabled(bool enabled);
    void playDoorLatch();
    void setPoliceSiren(float intensity, bool wailMode);

private:
#ifdef __ANDROID__
    static aaudio_data_callback_result_t audioCallback(
        AAudioStream* stream, void* userData, void* audioData, int32_t numFrames);
    aaudio_data_callback_result_t render(float* samples, int32_t numFrames, int32_t channels);
    AAudioStream* stream_ = nullptr;
#endif
    std::atomic<float> engineRpm_{0.0f};
    std::atomic<bool> hornEnabled_{false};
    std::atomic<uint32_t> latchFramesRemaining_{0};
    uint32_t sampleRate_ = 48000;
    float enginePhase_ = 0.0f;
    float hornPhaseA_ = 0.0f;
    float hornPhaseB_ = 0.0f;
    uint32_t noiseState_ = 0xC001D00Du;
    std::atomic<float> sirenIntensity_{0.0f};
    std::atomic<bool> sirenWail_{false};
    float sirenPhase_ = 0.0f;
    float sirenLfoPhase_ = 0.0f;
};

}  // namespace driveverse
