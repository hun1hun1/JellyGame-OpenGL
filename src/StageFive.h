#pragma once

#include "StageRenderer.h"
#include "StageTwoRules.h"

namespace StageFive {
enum class Screen {
    Title, FirstLoading, Menu, TitleHelp, TitleAudio, TitleExit, Prologue, GameLoading,
    Game, Settings, GameAudio, Help, Result, GameMenu
};
enum class Command { None, Restart, Exit, Title };

class Presentation {
public:
    Presentation(const std::filesystem::path& root, IWICImagingFactory* images, bool silent,
        StageTwo::EventSink report);
    ~Presentation();
    Command Update(GLFWwindow* window, double seconds, bool blockGameActions);
    void ShowResult(int stars);
    void HandleEvent(std::string_view event, std::size_t value);
    void SetFootsteps(bool moving, bool milk);
    void Draw(const StageRender::SampleProgram& program, const StageTwo::Status& status, int width, int height,
        const glm::mat4& viewProjection, const glm::vec3& player, bool goalReached);
    Screen GetScreen() const;
    bool HasWorld() const;
    bool PlaysGame() const { return GetScreen() == Screen::Game; }
    bool AcceptsGameInput() const;
    bool ShowsMinimap() const { return PlaysGame(); }
    void SetCaptureView(std::wstring_view view);
    static void Verify(const std::filesystem::path& root, const StageAsset::Json& scene,
        const StageTwo::EventSink& report);

private:
    class State;
    std::unique_ptr<State> state;
};
}
