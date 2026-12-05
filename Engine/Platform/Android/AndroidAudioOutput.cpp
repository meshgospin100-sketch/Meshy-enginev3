#include "Engine/Platform/Android/AndroidAudioOutput.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdint>

#ifdef __ANDROID__
#include <SLES/OpenSLES.h>
#include <SLES/OpenSLES_Android.h>
#endif

namespace meshy {

struct AndroidAudioOutput::Impl {
#ifdef __ANDROID__
    static constexpr std::size_t Frames = 512;
    static constexpr std::uint32_t SampleRate = 44100;

    AudioEngine* engine = nullptr;
    SLObjectItf engineObject = nullptr;
    SLEngineItf engineInterface = nullptr;
    SLObjectItf outputMixObject = nullptr;
    SLObjectItf playerObject = nullptr;
    SLPlayItf playInterface = nullptr;
    SLAndroidSimpleBufferQueueItf queueInterface = nullptr;
    std::array<std::array<std::int16_t, Frames * 2>, 2> buffers{};
    std::size_t nextBuffer = 0;
    std::atomic<bool> running{false};

    static void queueCallback(SLAndroidSimpleBufferQueueItf, void* context) {
        auto* self = static_cast<Impl*>(context);
        if (self) self->enqueueNext();
    }

    void enqueueNext() {
        if (!running.load() || !queueInterface || !engine) return;
        std::array<float, Frames * 2> mixed{};
        engine->mix(mixed.data(), Frames, SampleRate);
        auto& buffer = buffers[nextBuffer];
        for (std::size_t i = 0; i < mixed.size(); ++i) {
            const float value = std::clamp(mixed[i], -1.0f, 1.0f);
            buffer[i] = static_cast<std::int16_t>(
                std::lrint(value * (value < 0.0f ? 32768.0f : 32767.0f)));
        }
        (*queueInterface)->Enqueue(queueInterface, buffer.data(),
            static_cast<SLuint32>(buffer.size() * sizeof(std::int16_t)));
        nextBuffer = (nextBuffer + 1) % buffers.size();
    }
#endif
};

AndroidAudioOutput::AndroidAudioOutput(AudioEngine& engine)
    : impl_(std::make_unique<Impl>()), engine_(engine) {}

AndroidAudioOutput::~AndroidAudioOutput() { shutdown(); }

bool AndroidAudioOutput::initialize() {
#ifdef __ANDROID__
    if (isRunning()) return true;
    Impl& state = *impl_;
    state.engine = &engine_;

    if (slCreateEngine(&state.engineObject, 0, nullptr, 0, nullptr, nullptr) != SL_RESULT_SUCCESS)
        return false;
    if ((*state.engineObject)->Realize(state.engineObject, SL_BOOLEAN_FALSE) != SL_RESULT_SUCCESS) {
        shutdown(); return false;
    }
    if ((*state.engineObject)->GetInterface(state.engineObject, SL_IID_ENGINE,
                                             &state.engineInterface) != SL_RESULT_SUCCESS) {
        shutdown(); return false;
    }
    if ((*state.engineInterface)->CreateOutputMix(state.engineInterface,
            &state.outputMixObject, 0, nullptr, nullptr) != SL_RESULT_SUCCESS) {
        shutdown(); return false;
    }
    if ((*state.outputMixObject)->Realize(state.outputMixObject,
                                          SL_BOOLEAN_FALSE) != SL_RESULT_SUCCESS) {
        shutdown(); return false;
    }

    SLDataLocator_AndroidSimpleBufferQueue queueLocator = {
        SL_DATALOCATOR_ANDROIDSIMPLEBUFFERQUEUE, 2
    };
    SLDataFormat_PCM pcmFormat = {
        SL_DATAFORMAT_PCM,
        2,
        SL_SAMPLINGRATE_44_1,
        SL_PCMSAMPLEFORMAT_FIXED_16,
        SL_PCMSAMPLEFORMAT_FIXED_16,
        SL_SPEAKER_FRONT_LEFT | SL_SPEAKER_FRONT_RIGHT,
        SL_BYTEORDER_LITTLEENDIAN
    };
    SLDataSource source = {&queueLocator, &pcmFormat};
    SLDataLocator_OutputMix outputLocator = {
        SL_DATALOCATOR_OUTPUTMIX, state.outputMixObject
    };
    SLDataSink sink = {&outputLocator, nullptr};
    const SLInterfaceID interfaceIds[] = {SL_IID_ANDROIDSIMPLEBUFFERQUEUE};
    const SLboolean interfaceRequired[] = {SL_BOOLEAN_TRUE};

    if ((*state.engineInterface)->CreateAudioPlayer(state.engineInterface,
            &state.playerObject, &source, &sink, 1, interfaceIds,
            interfaceRequired) != SL_RESULT_SUCCESS) {
        shutdown(); return false;
    }
    if ((*state.playerObject)->Realize(state.playerObject,
                                       SL_BOOLEAN_FALSE) != SL_RESULT_SUCCESS) {
        shutdown(); return false;
    }
    if ((*state.playerObject)->GetInterface(state.playerObject, SL_IID_PLAY,
                                             &state.playInterface) != SL_RESULT_SUCCESS ||
        (*state.playerObject)->GetInterface(state.playerObject,
            SL_IID_ANDROIDSIMPLEBUFFERQUEUE, &state.queueInterface) != SL_RESULT_SUCCESS) {
        shutdown(); return false;
    }
    if ((*state.queueInterface)->RegisterCallback(state.queueInterface,
            &Impl::queueCallback, &state) != SL_RESULT_SUCCESS) {
        shutdown(); return false;
    }

    state.nextBuffer = 0;
    state.running.store(true);
    if ((*state.playInterface)->SetPlayState(state.playInterface,
                                              SL_PLAYSTATE_PLAYING) != SL_RESULT_SUCCESS) {
        state.running.store(false);
        shutdown(); return false;
    }
    state.enqueueNext();
    state.enqueueNext();
    return true;
#else
    return false;
#endif
}

void AndroidAudioOutput::shutdown() {
#ifdef __ANDROID__
    if (!impl_) return;
    Impl& state = *impl_;
    state.running.store(false);
    if (state.playInterface)
        (*state.playInterface)->SetPlayState(state.playInterface, SL_PLAYSTATE_STOPPED);
    if (state.queueInterface)
        (*state.queueInterface)->Clear(state.queueInterface);
    if (state.playerObject) {
        (*state.playerObject)->Destroy(state.playerObject);
        state.playerObject = nullptr;
    }
    state.playInterface = nullptr;
    state.queueInterface = nullptr;
    if (state.outputMixObject) {
        (*state.outputMixObject)->Destroy(state.outputMixObject);
        state.outputMixObject = nullptr;
    }
    if (state.engineObject) {
        (*state.engineObject)->Destroy(state.engineObject);
        state.engineObject = nullptr;
    }
    state.engineInterface = nullptr;
    state.engine = nullptr;
#endif
}

bool AndroidAudioOutput::isRunning() const {
#ifdef __ANDROID__
    return impl_ && impl_->running.load();
#else
    return false;
#endif
}

} // namespace meshy
