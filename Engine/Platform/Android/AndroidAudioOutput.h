#pragma once

#include <memory>

#include "Engine/Runtime/RuntimeSystems.h"

namespace meshy {

class AndroidAudioOutput {
public:
    explicit AndroidAudioOutput(AudioEngine& engine);
    ~AndroidAudioOutput();
    AndroidAudioOutput(const AndroidAudioOutput&) = delete;
    AndroidAudioOutput& operator=(const AndroidAudioOutput&) = delete;

    bool initialize();
    void shutdown();
    bool isRunning() const;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
    AudioEngine& engine_;
};

} // namespace meshy
