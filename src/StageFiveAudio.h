#pragma once

#include "StageAsset.h"

#include <memory>
#include <string_view>

namespace StageFive {
class Audio {
public:
    Audio(const std::filesystem::path& root, const StageAsset::Json& clips, bool silent);
    ~Audio();
    void RestartMusic();
    void Play(std::string_view name);
    void SetFootsteps(bool moving, bool milk);
    void SetVolume(bool music, float slider);
    static void Verify(const std::filesystem::path& root, const StageAsset::Json& clips);

private:
    struct State;
    std::unique_ptr<State> state;
};
}
