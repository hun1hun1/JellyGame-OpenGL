#pragma once

#include "PlatformFrame.h"
#include "StageAsset.h"
#include "StageTenDraw.h"
#include "StageTwoRules.h"
#include "UserFiles.h"

namespace StageFive {
enum class Screen {
    Title, FirstLoading, Menu, TitleHelp, TitleAudio, TitleExit, Prologue, GameLoading,
    Game, Settings, GameAudio, Help, Result, GameMenu
};
enum class Command { None, Restart, Exit, Title };

struct Flow {
    Screen screen = Screen::Title;
    Screen menuParent = Screen::Game;
    double elapsed = 0;
    int page = 0, stars = 0;
    float firstLoadingSeconds = 3.2f, gameLoadingSeconds = 0.15f, resultSeconds = 1.0f;
    std::array<float, 3> slides{};

    void Set(Screen next);
    Command Update(double seconds, bool any, bool back, bool menu, std::string_view button);
};

class Audio;

class Ui {
public:
    Ui(const StageAsset::Json& manifest, Audio& audio, StageTwo::EventSink report, UserFiles userFiles,
        bool touch = false);
    ~Ui();
    Command Update(const ScreenInput& input, double seconds, bool blockGameActions);
    void ResetInput();
    void ShowResult(int stars);
    void HandleEvent(std::string_view event);
    Screen GetScreen() const;
    bool HasWorld() const;
    bool PlaysGame() const { return GetScreen() == Screen::Game; }
    bool AcceptsGameInput() const;
    void SetCaptureView(std::string_view view);
    std::vector<std::string> PreloadFiles() const;
    std::vector<StageTen::Sprite> Draw(const StageTwo::Status& status, bool goalReached,
        const glm::mat4& viewProjection, const glm::vec3& player, glm::vec2 canvasScale,
        const std::vector<StageTen::Sprite>& gameOverlay = {}) const;

private:
    class State;
    std::unique_ptr<State> state;
};
}
