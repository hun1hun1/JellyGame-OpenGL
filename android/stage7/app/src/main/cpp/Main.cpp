#include "MobilePresentation.h"
#include "ProbeAssets.h"
#include "ProbeRenderer.h"
#include "StageFiveAudio.h"
#include "StageNineReplay.h"
#include "StageTenTouch.h"
#include "StageTwoGame.h"
#include "UserFiles.h"

#include <SDL3/SDL_main.h>
#include <jni.h>

#include <atomic>
#include <exception>
#include <fstream>
#include <limits>
#include <memory>
#include <optional>
#include <stdexcept>
#include <vector>

namespace {
std::atomic_bool platformAudioFocus{false};
std::atomic_bool platformBack{false};

class AppLifecycle {
public:
    AppLifecycle()
    {
        if (!SDL_AddEventWatch(Observe, this)) {
            throw std::runtime_error(SDL_GetError());
        }
    }

    ~AppLifecycle() { SDL_RemoveEventWatch(Observe, this); }

    AppLifecycle(const AppLifecycle&) = delete;
    AppLifecycle& operator=(const AppLifecycle&) = delete;

    std::atomic_bool active{true};
    std::atomic_bool terminating{false};
    std::atomic_uint generation{0};
    std::atomic<Uint64> inputSince{0};

private:
    static bool SDLCALL Observe(void* userdata, SDL_Event* event)
    {
        auto& lifecycle = *static_cast<AppLifecycle*>(userdata);
        switch (event->type) {
        case SDL_EVENT_WILL_ENTER_BACKGROUND:
            lifecycle.active.store(false);
            lifecycle.generation.fetch_add(1);
            SDL_Log("STAGE7 background");
            break;
        case SDL_EVENT_DID_ENTER_FOREGROUND:
            lifecycle.inputSince.store(event->common.timestamp);
            lifecycle.active.store(true);
            lifecycle.generation.fetch_add(1);
            SDL_Log("STAGE7 foreground");
            break;
        case SDL_EVENT_TERMINATING:
            lifecycle.terminating.store(true);
            break;
        default:
            break;
        }
        return true;
    }
};

struct AndroidCanvas {
    CanvasViewport canvas;
    glm::vec2 logicalSize;

    glm::vec2 TouchPoint(const SDL_TouchFingerEvent& finger) const
    {
        return canvas.ToCanvas(glm::vec2(finger.x, finger.y) * logicalSize);
    }
};

AndroidCanvas ReadCanvas(SDL_Window* window)
{
    int width = 0, height = 0;
    SDL_GetWindowSize(window, &width, &height);
    const glm::vec2 logical(std::max(1, width), std::max(1, height));
    SDL_Rect safe{};
    if (!SDL_GetWindowSafeArea(window, &safe) || safe.w <= 0 || safe.h <= 0) {
        return {CanvasViewport::Fit({{}, logical}), logical};
    }
    return {CanvasViewport::Fit({{safe.x, safe.y}, {safe.w, safe.h}}), logical};
}

double Now()
{
    return static_cast<double>(SDL_GetTicksNS()) / 1'000'000'000;
}

void RunReplay(const StageAsset::ContentSource& content, const StageAsset::Json& play,
    const std::filesystem::path& userDirectory)
{
    SDL_Log("STAGE9 replay started");
    try {
        std::ofstream trace(userDirectory / "stage9-replay.csv", std::ios::binary | std::ios::trunc);
        if (!trace) {
            throw std::runtime_error("Could not open stage9-replay.csv");
        }
        StageNine::RunReplay(content, play, trace);
        trace.close();
        if (!trace) {
            throw std::runtime_error("Could not write stage9-replay.csv");
        }
        SDL_Log("STAGE9 replay complete file=stage9-replay.csv");
    } catch (const std::exception& error) {
        SDL_LogError(SDL_LOG_CATEGORY_APPLICATION, "STAGE9 replay failed: %s", error.what());
    }
}
}

extern "C" JNIEXPORT void JNICALL Java_com_jellygame_stage7_JellyGameActivity_updateAudioFocus(
    JNIEnv*, jclass, jboolean focused)
{
    platformAudioFocus.store(focused == JNI_TRUE);
}

extern "C" JNIEXPORT void JNICALL Java_com_jellygame_stage7_JellyGameActivity_enqueueBack(JNIEnv*, jclass)
{
    platformBack.store(true);
}

int main(int, char**)
{
    SDL_SetHint(SDL_HINT_ANDROID_TRAP_BACK_BUTTON, "1");
    SDL_SetHint(SDL_HINT_ANDROID_BLOCK_ON_PAUSE, "0");
    SDL_SetHint(SDL_HINT_TOUCH_MOUSE_EVENTS, "0");
    SDL_SetHint(SDL_HINT_MOUSE_TOUCH_EVENTS, "0");
    if (!SDL_Init(SDL_INIT_VIDEO)) {
        SDL_LogError(SDL_LOG_CATEGORY_APPLICATION, "STAGE10 SDL init failed: %s", SDL_GetError());
        return 1;
    }

    int exitCode = 0;
    try {
        AppLifecycle lifecycle;
        const std::unique_ptr<SDL_Window, decltype(&SDL_DestroyWindow)> window(
            SDL_CreateWindow("JellyGame Android", 1280, 720, SDL_WINDOW_FULLSCREEN), SDL_DestroyWindow);
        if (!window) {
            throw std::runtime_error(SDL_GetError());
        }

        const auto content = AndroidContent();
        const auto play = content.ReadJson("play.json");
        const auto presentation = content.ReadJson("presentation.json");
        const std::unique_ptr<char, decltype(&SDL_free)> prefPath(SDL_GetPrefPath("JellyGame", "OpenGL"), SDL_free);
        if (!prefPath) {
            throw std::runtime_error(SDL_GetError());
        }
        const auto userDirectory = std::filesystem::u8path(prefPath.get());
        const UserFiles userFiles(userDirectory);
        std::ofstream report(userFiles.RuntimeLog(), std::ios::trunc);
        report << "sequence,event,value\n";
        std::size_t sequence = 0;
        const auto reportEvent = [&](std::string_view event, std::size_t value) {
            if (report.is_open()) {
                report << ++sequence << ',' << event << ',' << value << '\n';
                report.flush();
                if (!report) {
                    SDL_LogWarn(SDL_LOG_CATEGORY_APPLICATION, "Could not write the game event log.");
                    report.close();
                }
            }
            if (event.substr(0, 3) == "Ui." || event == "SessionStarted" || event == "SuccessResult" ||
                event == "FailureResult" || event == "Jump" || event == "Paused" || event == "Resumed") {
                SDL_Log("STAGE10 event %.*s value=%zu", static_cast<int>(event.size()), event.data(), value);
            }
        };
        const bool muted = std::filesystem::exists(userDirectory / "mute-test-audio");
        StageFive::Audio audio(content, presentation.at("clips"), false, muted);
        bool audioSuspended = !platformAudioFocus.load();
        audio.SetSuspended(audioSuspended);
        MobilePresentation ui(presentation, play, audio, userFiles, reportEvent);
        const auto initialVolumes = userFiles.ReadVolumes();
        // The first test round uses the same seed as the Windows reference capture.
        std::uint32_t seed = muted ? 46u : static_cast<std::uint32_t>(SDL_GetTicksNS());
        StageTwo::Game game(content, play, seed, [&](std::string_view event, std::size_t value) {
            reportEvent(event, value);
            ui.HandleEvent(event, value);
        });
        SDL_Log("STAGE10 init sdk=%d layers=%zu clips=%zu testMuted=%d volume=%.3f/%.3f",
            SDL_GetAndroidSDKVersion(), presentation.at("layers").size(), presentation.at("clips").size(), muted,
            initialVolumes[0], initialVolumes[1]);
        ProbeRenderer renderer;
        renderer.Initialize(window.get(), content, play, presentation);

        StageTen::TouchControls controls;
        std::optional<std::uint64_t> uiFinger;
        glm::vec2 pointer{};
        PlatformFrame clock;
        bool running = true, focused = true, needsFrameLog = true;
        bool suspended = false;
        bool movingStick = false;
        unsigned int inputGeneration = lifecycle.generation.load();
        std::vector<SDL_Event> inputs;
        clock.Reset(Now());

        const auto synchronizeAudio = [&](bool inactive) {
            const bool pause = inactive || !platformAudioFocus.load();
            if (audioSuspended != pause) {
                audio.SetSuspended(pause);
                audioSuspended = pause;
            }
        };

        const auto clearInput = [&] {
            controls.Reset();
            uiFinger.reset();
            ui.ResetInput();
        };
        const auto processCommand = [&](StageFive::Command command) {
            if (command == StageFive::Command::Exit) {
                running = false;
            } else if (command == StageFive::Command::Restart) {
                game.Restart(++seed);
                clock.Reset(Now());
                needsFrameLog = true;
            } else if (command == StageFive::Command::Title) {
                clock.Reset(Now());
                needsFrameLog = true;
            }
        };
        const auto updateUi = [&](const ScreenInput& input, double seconds) {
            const auto before = ui.GetScreen();
            const bool failing = game.GetSession().GetState().outcome == StageTwo::Outcome::Failing;
            processCommand(ui.Update(input, seconds, failing));
            if (before != ui.GetScreen()) {
                clearInput();
                needsFrameLog = true;
            }
        };
        const auto press = [&](std::uint64_t finger, glm::vec2 point) {
            if (point.x < 0 || point.x > 1 || point.y < 0 || point.y > 1) {
                return;
            }
            if (ui.AcceptsGameInput() && controls.Press(finger, point)) {
                return;
            }
            if (!uiFinger) {
                uiFinger = finger;
                pointer = point;
                updateUi(ScreenInput{pointer, true, false, false, true, focused}, 0);
            }
        };
        const auto drag = [&](std::uint64_t finger, glm::vec2 point) {
            controls.Move(finger, point);
            if (uiFinger == finger) {
                pointer = point;
                updateUi(ScreenInput{pointer, false, false, false, true, focused}, 0);
            }
        };
        const auto release = [&](std::uint64_t finger, glm::vec2 point, bool cancelled) {
            controls.Release(finger, cancelled);
            if (uiFinger == finger) {
                uiFinger.reset();
                pointer = point;
                if (cancelled) {
                    ui.ResetInput();
                } else {
                    updateUi(ScreenInput{pointer, false, false, false, false, focused}, 0);
                }
            }
        };

        while (running && !lifecycle.terminating.load()) {
            inputs.clear();
            SDL_Event event;
            while (SDL_PollEvent(&event)) {
                switch (event.type) {
                case SDL_EVENT_QUIT:
                    running = false;
                    break;
                case SDL_EVENT_WINDOW_FOCUS_LOST:
                    focused = false;
                    inputs.clear();
                    clearInput();
                    break;
                case SDL_EVENT_WINDOW_FOCUS_GAINED:
                    focused = true;
                    inputs.clear();
                    clearInput();
                    clock.Reset(Now());
                    needsFrameLog = true;
                    break;
                case SDL_EVENT_WINDOW_RESIZED:
                case SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED:
                case SDL_EVENT_WINDOW_SAFE_AREA_CHANGED:
                    inputs.clear();
                    clearInput();
                    needsFrameLog = true;
                    break;
                case SDL_EVENT_FINGER_DOWN:
                case SDL_EVENT_FINGER_MOTION:
                case SDL_EVENT_FINGER_UP:
                case SDL_EVENT_FINGER_CANCELED:
                case SDL_EVENT_MOUSE_BUTTON_DOWN:
                case SDL_EVENT_MOUSE_BUTTON_UP:
                case SDL_EVENT_MOUSE_MOTION:
                case SDL_EVENT_KEY_DOWN:
                    inputs.push_back(event);
                    break;
                default:
                    break;
                }
            }

            const auto eventGeneration = lifecycle.generation.load();
            const bool active = lifecycle.active.load();
            const bool nowSuspended = !active || !focused;
            if (inputGeneration != eventGeneration) {
                // Android may replace the native window surface while the app is backgrounded.
                renderer.ReleasePresentationSurface();
            }
            if (inputGeneration != eventGeneration || suspended != nowSuspended) {
                inputGeneration = eventGeneration;
                clearInput();
                suspended = nowSuspended;
                clock.Reset(Now());
                needsFrameLog = true;
                SDL_Log("STAGE10 lifecycle active=%d fixed=%zu paused=%d timer=%.3f", !suspended,
                    game.GetFixedSteps(), game.IsPaused(), game.GetSession().GetState().remaining);
            }
            synchronizeAudio(suspended);
            if (!running) {
                break;
            }
            if (suspended) {
                platformBack.store(false);
                SDL_Delay(16);
                continue;
            }

            const auto viewport = ReadCanvas(window.get());
            const auto mousePoint = [&](float x, float y) { return viewport.canvas.ToCanvas({x, y}); };
            constexpr std::uint64_t mouseFinger = std::numeric_limits<std::uint64_t>::max();
            StageTwo::Input input;
            bool replay = false, verifyAudio = false, capture = false;
            if (platformBack.exchange(false)) {
                SDL_Log("STAGE10 system back");
                updateUi(ScreenInput{pointer, false, true, false, uiFinger.has_value(), focused}, 0);
            }
            for (const auto& change : inputs) {
                if (!running || change.common.timestamp < lifecycle.inputSince.load()) {
                    continue;
                }
                switch (change.type) {
                case SDL_EVENT_FINGER_DOWN:
                    press(change.tfinger.fingerID, viewport.TouchPoint(change.tfinger));
                    break;
                case SDL_EVENT_FINGER_MOTION:
                    drag(change.tfinger.fingerID, viewport.TouchPoint(change.tfinger));
                    break;
                case SDL_EVENT_FINGER_UP:
                case SDL_EVENT_FINGER_CANCELED:
                    release(change.tfinger.fingerID, viewport.TouchPoint(change.tfinger),
                        change.type == SDL_EVENT_FINGER_CANCELED);
                    break;
                case SDL_EVENT_MOUSE_BUTTON_DOWN:
                    if (change.button.button == SDL_BUTTON_LEFT) {
                        press(mouseFinger, mousePoint(change.button.x, change.button.y));
                    }
                    break;
                case SDL_EVENT_MOUSE_BUTTON_UP:
                    if (change.button.button == SDL_BUTTON_LEFT) {
                        release(mouseFinger, mousePoint(change.button.x, change.button.y), false);
                    }
                    break;
                case SDL_EVENT_MOUSE_MOTION:
                    drag(mouseFinger, mousePoint(change.motion.x, change.motion.y));
                    break;
                case SDL_EVENT_KEY_DOWN:
                    if (change.key.repeat) {
                        break;
                    }
                    if (change.key.key == SDLK_Y) {
                        replay = true;
                    } else if (change.key.key == SDLK_F6) {
                        verifyAudio = true;
                    } else if (change.key.key == SDLK_F9) {
                        capture = true;
                    } else if (change.key.key == SDLK_F7 && muted && ui.PlaysGame()) {
                        // Exercise the real failure callback and result screen without waiting for the full timer.
                        game.GetSession().Update(game.GetSession().GetState().remaining, {});
                    } else if (change.key.key == SDLK_F8 && muted && ui.PlaysGame()) {
                        // Use the same match override and physical scale as the Windows checkpoint.
                        game.PlaceAtScale();
                        input.commands.setTarget = true;
                    } else {
                        const bool back = change.key.key == SDLK_AC_BACK || change.key.key == SDLK_ESCAPE;
                        const bool menu = change.key.key == SDLK_TAB || change.key.key == SDLK_P;
                        updateUi(ScreenInput{pointer, !back && !menu, back, menu, uiFinger.has_value(), focused}, 0);
                        input.jump |= change.key.key == SDLK_SPACE;
                    }
                    break;
                default:
                    break;
                }
            }
            if (!running || !lifecycle.active.load() || inputGeneration != lifecycle.generation.load()) {
                continue;
            }
            if (capture) {
                renderer.RequestCapture(userDirectory / "stage10-capture.png");
            }
            if (replay || verifyAudio) {
                synchronizeAudio(true);
                if (replay) {
                    RunReplay(content, play, userDirectory);
                }
                if (verifyAudio) {
                    StageFive::Audio::Verify(content, presentation.at("clips"));
                    SDL_Log("STAGE10 audio verification complete clips=%zu", presentation.at("clips").size());
                }
                synchronizeAudio(!focused || !lifecycle.active.load());
                clearInput();
                clock.Reset(Now());
                continue;
            }

            const auto seconds = std::clamp(clock.Sample(Now()), 0.0, 0.25);
            updateUi(ScreenInput{pointer, false, false, false, uiFinger.has_value(), focused}, seconds);
            if (!running) {
                break;
            }
            const bool help = ui.GetScreen() == StageFive::Screen::Help;
            const bool accept = ui.AcceptsGameInput();
            const auto keys = SDL_GetKeyboardState(nullptr);
            input.axes = controls.Axes();
            const bool stick = input.axes != glm::vec2(0);
            if (movingStick != stick) {
                movingStick = stick;
                const auto player = game.GetPlayer().GetPosition();
                SDL_Log("STAGE10 stick active=%d player=%.4f,%.4f,%.4f", stick, player.x, player.y, player.z);
            }
            if (input.axes == glm::vec2(0) && accept) {
                input.axes = {static_cast<float>(static_cast<int>(keys[SDL_SCANCODE_D] || keys[SDL_SCANCODE_RIGHT]) -
                    static_cast<int>(keys[SDL_SCANCODE_A] || keys[SDL_SCANCODE_LEFT])),
                    static_cast<float>(static_cast<int>(keys[SDL_SCANCODE_W] || keys[SDL_SCANCODE_UP]) -
                    static_cast<int>(keys[SDL_SCANCODE_S] || keys[SDL_SCANCODE_DOWN]))};
            }
            if (controls.TakeJump()) {
                input.jump = true;
                SDL_Log("STAGE10 touch jump moving=%d axes=%.3f,%.3f", stick, input.axes.x, input.axes.y);
            }
            if (!accept) {
                input = {};
            }
            game.SetPaused(!ui.PlaysGame() && !help);
            if (ui.HasWorld()) {
                game.Advance(seconds, input, help);
            }

            const auto& status = game.GetSession().GetState();
            if ((ui.PlaysGame() || help) && (status.outcome == StageTwo::Outcome::Success ||
                    status.outcome == StageTwo::Outcome::Failure)) {
                clearInput();
                ui.ShowResult(status.stars);
                needsFrameLog = true;
            }
            audio.SetFootsteps(ui.PlaysGame() && status.outcome == StageTwo::Outcome::Playing &&
                game.GetPlayer().GetMode() == StageTwo::MoveMode::Move, game.GetPhysics().IsSteppingMilk());
            const auto player = game.GetPlayer().GetPosition();
            const bool goalReached = game.GetSession().Classify(status.systemColor) == status.targetType &&
                status.level == status.targetLevel;
            const auto sprites = ui.Draw(status, controls.Axes(), controls.JumpHeld(), goalReached,
                renderer.ViewProjection(game), player);
            if (renderer.Render(game, sprites, viewport.canvas, viewport.logicalSize, ui.HasWorld(),
                    ui.ShowsMinimap(), static_cast<float>(seconds)) && needsFrameLog) {
                SDL_Log("STAGE10 frame screen=%d world=%d minimap=%d sprites=%zu fixed=%zu "
                    "canvas=%.0fx%.0f:%.1f,%.1f,%.1f,%.1f player=%.4f,%.4f,%.4f",
                    static_cast<int>(ui.GetScreen()), ui.HasWorld(), ui.ShowsMinimap(), sprites.size(), game.GetFixedSteps(),
                    viewport.logicalSize.x, viewport.logicalSize.y, viewport.canvas.origin.x, viewport.canvas.origin.y,
                    viewport.canvas.size.x, viewport.canvas.size.y, player.x, player.y, player.z);
                needsFrameLog = false;
            }
        }
        SDL_Log("STAGE10 session released seed=%u", seed);
    } catch (const std::exception& error) {
        SDL_LogError(SDL_LOG_CATEGORY_APPLICATION, "STAGE10 failed: %s", error.what());
        exitCode = 1;
    }
    SDL_Quit();
    SDL_Log("STAGE10 exit code=%d", exitCode);
    return exitCode;
}
