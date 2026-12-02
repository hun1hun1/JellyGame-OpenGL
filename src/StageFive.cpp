#include "StageFive.h"

#include "StageFiveAudio.h"
#include "StageTwoGame.h"
#include "UnitySpace.h"

#include <glm/gtc/matrix_transform.hpp>

#include <array>
#include <cmath>
#include <cstdio>
#include <iostream>
#include <map>
#include <random>

namespace StageFive {
namespace {
using namespace StageRender;

constexpr std::array<std::string_view, 4> cardNames{"StartBtn", "HelpBtn", "OptionBtn", "ExitBtn"};
constexpr std::array<std::string_view, 3> effectNames{"effect-absorb", "effect-growth", "effect-milk"};
constexpr std::array<std::string_view, 14> screenNames{"title", "first-loading", "menu", "title-help",
    "title-audio", "title-exit", "prologue", "game-loading", "game", "settings", "audio", "help", "result", "game-menu"};
constexpr float referenceAspect = 1280.0f / 720;

struct Rect {
    glm::vec2 origin, size;

    bool Contains(glm::vec2 point) const
    {
        const auto local = point - origin;
        return local.x >= 0 && local.x <= size.x && local.y >= 0 && local.y <= size.y;
    }

    glm::vec2 Center() const { return origin + size * 0.5f; }
};

Rect ReadRect(const Json& source)
{
    return {{source.at("x"), source.at("y")}, {source.at("width"), source.at("height")}};
}

struct Flow {
    Screen screen = Screen::Title;
    Screen menuParent = Screen::Game;
    double elapsed = 0;
    int page = 0, stars = 0;
    float firstLoadingSeconds = 3.2f, gameLoadingSeconds = 0.15f, resultSeconds = 1.0f;
    std::array<float, 3> slides{};

    void Set(Screen next)
    {
        screen = next;
        elapsed = 0;
    }

    Command Update(double seconds, bool any, bool back, bool menu, std::string_view button)
    {
        elapsed += seconds;
        switch (screen) {
        case Screen::Title:
            if (any) {
                Set(Screen::FirstLoading);
            }
            break;
        case Screen::FirstLoading:
            if (elapsed >= firstLoadingSeconds) {
                Set(Screen::Menu);
            }
            break;
        case Screen::Menu:
            if (button == "StartBtn") {
                page = 0;
                Set(Screen::Prologue);
            } else if (button == "HelpBtn") {
                Set(Screen::TitleHelp);
            } else if (button == "OptionBtn") {
                Set(Screen::TitleAudio);
            } else if (button == "ExitBtn" || back) {
                Set(Screen::TitleExit);
            }
            break;
        case Screen::TitleHelp:
        case Screen::TitleAudio:
        case Screen::TitleExit:
            if (button == "exit") {
                return Command::Exit;
            }
            if (back || button == "close") {
                Set(Screen::Menu);
            }
            break;
        case Screen::Prologue:
            if (elapsed >= slides.at(page) && any) {
                if (page + 1 < static_cast<int>(slides.size())) {
                    ++page;
                    elapsed = 0;
                } else {
                    Set(Screen::GameLoading);
                }
            }
            break;
        case Screen::GameLoading:
            if (elapsed >= gameLoadingSeconds) {
                Set(Screen::Game);
                return Command::Restart;
            }
            break;
        case Screen::Game:
            if (back || button == "settings") {
                Set(Screen::Settings);
            } else if (button == "help") {
                Set(Screen::Help);
            } else if (menu) {
                menuParent = screen;
                Set(Screen::GameMenu);
            }
            break;
        case Screen::Settings:
            if (back || button == "close" || button == "continue") {
                Set(Screen::Game);
            } else if (button == "audio") {
                Set(Screen::GameAudio);
            } else if (button == "retry") {
                Set(Screen::GameLoading);
            } else if (button == "exit") {
                return Command::Exit;
            } else if (menu) {
                menuParent = screen;
                Set(Screen::GameMenu);
            }
            break;
        case Screen::GameAudio:
            if (back || button == "close") {
                Set(Screen::Settings);
            }
            break;
        case Screen::Help:
            if (back || button == "close") {
                Set(Screen::Game);
            }
            break;
        case Screen::Result:
            if (button == "retry" && elapsed >= resultSeconds) {
                Set(Screen::GameLoading);
            } else if (button == "exit" && elapsed >= resultSeconds) {
                return Command::Exit;
            } else if (menu) {
                menuParent = screen;
                Set(Screen::GameMenu);
            }
            break;
        case Screen::GameMenu:
            if (button == "title") {
                Set(Screen::Title);
                return Command::Title;
            }
            if (button == "exit") {
                return Command::Exit;
            }
            if (back || menu || button == "close") {
                Set(menuParent);
            }
            break;
        }
        return Command::None;
    }
};

Geometry MakeQuad()
{
    return {{{{0, 0, 0}, {0, 0}}, {{1, 0, 0}, {1, 0}}, {{1, 1, 0}, {1, 1}}, {{0, 1, 0}, {0, 1}}},
        {0, 1, 2, 0, 2, 3}, {{0, 6}}};
}

float OutCubic(float time)
{
    const float remaining = 1 - std::clamp(time, 0.0f, 1.0f);
    return 1 - remaining * remaining * remaining;
}

float OutBack(float time)
{
    const float remaining = std::clamp(time, 0.0f, 1.0f) - 1;
    return 1 + remaining * remaining * (2.70158f * remaining + 1.70158f);
}

float OutBounce(float time)
{
    const float value = std::clamp(time, 0.0f, 1.0f);
    const auto segment = [](float distance, float base) { return 7.5625f * distance * distance + base; };
    if (value < 1.0f / 2.75f) {
        return segment(value, 0);
    }
    if (value < 2.0f / 2.75f) {
        return segment(value - 1.5f / 2.75f, 0.75f);
    }
    if (value < 2.5f / 2.75f) {
        return segment(value - 2.25f / 2.75f, 0.9375f);
    }
    return segment(value - 2.625f / 2.75f, 0.984375f);
}

float Curve(const std::vector<float>& samples, float progress)
{
    const float time = std::clamp(progress, 0.0f, 1.0f) * (samples.size() - 1);
    const auto first = static_cast<std::size_t>(time);
    return glm::mix(samples.at(first), samples.at(std::min(first + 1, samples.size() - 1)), time - first);
}

struct Layer {
    Rect rect;
    std::filesystem::path file;
    std::shared_ptr<Texture> texture;
    std::map<std::string, Rect, std::less<>> hits;
    glm::vec2 slide{};
    glm::vec3 worldOffset{};
    float seconds = 0;
    int order = 0;
    std::size_t poolSize = 0;
    std::vector<float> alpha, scale;
};

std::string ResultName(int stars)
{
    return "result-" + std::to_string(stars);
}
}

class Presentation::State {
public:
    State(const std::filesystem::path& root, IWICImagingFactory* images, const Json& manifest, bool silent,
        StageTwo::EventSink report)
        : images(images), audio(root, manifest.at("clips"), silent), quad(MakeQuad()), report(std::move(report)),
          showScore(manifest.at("showScore"))
    {
        for (const auto& source : manifest.at("layers")) {
            auto& layer = layers[source.at("name").get<std::string>()];
            layer.rect = ReadRect(source.at("rect"));
            layer.file = root / fs::u8path(source.at("file").get<std::string>());
            layer.seconds = source.at("seconds");
            layer.order = source.at("order");
            layer.poolSize = source.at("poolSize");
            layer.slide = Vec2(source.at("slide"));
            if (source.contains("worldOffset")) {
                layer.worldOffset = UnitySpace::ConvertVector(Vec3(source.at("worldOffset")));
                layer.alpha = source.at("alpha").get<std::vector<float>>();
                layer.scale = source.at("scale").get<std::vector<float>>();
            }
            for (const auto& hit : source.at("hits")) {
                layer.hits.emplace(hit.at("name").get<std::string>(), ReadRect(hit.at("rect")));
            }
        }
        for (int page = 0; page < 3; ++page) {
            flow.slides[page] = Get("prologue-" + std::to_string(page)).seconds;
        }
        flow.firstLoadingSeconds = Get("loading").seconds;
        flow.resultSeconds = Get("result-0").seconds;
        for (std::size_t index = 0; index < effects.size(); ++index) {
            effects[index].resize(Get(effectNames[index]).poolSize, -1);
        }
        for (const auto& [name, layer] : layers) {
            if (name == "title" || name == "title-prompt" || name == "loading" || name == "menu" ||
                name.rfind("prologue-", 0) == 0 || name.rfind("loading-item-", 0) == 0 || !layer.hits.empty()) {
                GetTexture(name);
            }
            if (name.rfind("loading-item-", 0) == 0) {
                loadingItems.emplace_back(name);
            }
        }
        std::sort(loadingItems.begin(), loadingItems.end(), [&](auto first, auto second) { return Get(first).order < Get(second).order; });
        audio.RestartMusic();
        Report("title");
    }

    const Layer& Get(std::string_view name) const
    {
        const auto found = layers.find(name);
        if (found == layers.end()) {
            throw std::runtime_error("Missing Stage 5 UI layer: " + std::string(name));
        }
        return found->second;
    }

    const std::shared_ptr<Texture>& GetTexture(std::string_view name)
    {
        auto& layer = layers.at(std::string(name));
        if (!layer.texture) {
            layer.texture = LoadTexture(images, layer.file, true, false, GL_CLAMP_TO_EDGE, GL_CLAMP_TO_EDGE);
        }
        return layer.texture;
    }

    void Report(std::string_view screen)
    {
        if (report) {
            report(std::string("Ui.") + std::string(screen), 0);
        }
    }

    std::string_view Hit(glm::vec2 point) const
    {
        std::string layer(screenNames.at(static_cast<std::size_t>(flow.screen)));
        if (flow.screen == Screen::Menu) {
            for (const auto name : cardNames) {
                if (Get(name).rect.Contains(point)) {
                    return name;
                }
            }
            return {};
        }
        if (flow.screen == Screen::Game) {
            layer = "hud-buttons";
        }
        if (flow.screen == Screen::Result) {
            if (flow.elapsed < flow.resultSeconds) {
                return {};
            }
            layer = ResultName(flow.stars);
        }
        const auto found = layers.find(layer);
        if (found != layers.end()) {
            for (const auto& [button, box] : found->second.hits) {
                if (box.Contains(point)) {
                    return button;
                }
            }
        }
        return {};
    }

    void ApplyVolume(bool music, float value)
    {
        volumes[music ? 0 : 1] = value;
        audio.SetVolume(music, value);
    }

    void SpawnEffect(std::size_t index)
    {
        auto& pool = effects.at(index);
        const auto free = std::find(pool.begin(), pool.end(), -1.0f);
        if (free == pool.end()) {
            pool.push_back(0);
        } else {
            *free = 0;
        }
    }

    void AdvanceEffects(float seconds)
    {
        for (std::size_t index = 0; index < effects.size(); ++index) {
            const auto duration = Get(effectNames[index]).seconds;
            for (auto& elapsed : effects[index]) {
                if (elapsed >= 0) {
                    elapsed = elapsed + seconds >= duration ? -1 : elapsed + seconds;
                }
            }
        }
    }

    void DrawQuad(const SampleProgram& program, std::string_view name, Rect rect, glm::vec4 tint = glm::vec4(1))
    {
        auto model = glm::translate(projection, glm::vec3(rect.origin, 0));
        model = glm::scale(model, glm::vec3(rect.size, 1));
        Material material;
        material.color = tint;
        if (!name.empty()) {
            material.texture = GetTexture(name);
        }
        program.Apply(model, material, material.texture ? 1 : 0);
        quad.Draw(0);
    }

    void DrawLayer(const SampleProgram& program, std::string_view name, glm::vec2 offset = glm::vec2(0),
        float scale = 1, glm::vec4 tint = glm::vec4(1))
    {
        auto rect = Get(name).rect;
        rect.origin += offset + rect.size * (1 - scale) * 0.5f;
        rect.size *= scale;
        DrawQuad(program, name, rect, tint);
    }

    void DrawNumbers(const SampleProgram& program, std::string_view numbers, glm::vec2 position, float scale)
    {
        constexpr float digitAdvance = 22.0f / 1280;
        constexpr float colonAdvance = 12.0f / 1280;
        const auto advance = [&](char digit) { return (digit == ':' ? colonAdvance : digitAdvance) * scale; };
        for (const char digit : numbers) {
            position.x -= advance(digit) * 0.5f;
        }
        for (const char digit : numbers) {
            const auto name = "clock-" + std::to_string(digit);
            const auto& original = Get(name).rect;
            const auto size = original.size * scale;
            // The source timer digits share a baseline at this Y in the exported canvas.
            const auto baselineOffset = (original.origin.y - 0.943f) * scale;
            DrawQuad(program, name, {{position.x + (advance(digit) - size.x) * 0.5f,
                position.y + baselineOffset}, size});
            position.x += advance(digit);
        }
    }

    void DrawVolumes(const SampleProgram& program, const std::string& name)
    {
        const auto& panel = Get(name);
        const auto fillName = name + "-fill";
        const auto handleName = name + "-handle";
        for (std::size_t index = 0; index < volumes.size(); ++index) {
            const std::string key = index == 0 ? "bgm" : "sfx";
            const auto bar = panel.hits.at(key);
            auto fill = Get(fillName).rect;
            auto handle = Get(handleName).rect;
            const float left = bar.origin.x + (bar.size.x - fill.size.x) * 0.5f;
            const float x = left + fill.size.x * volumes[index];
            fill.origin = {left, bar.Center().y - fill.size.y * 0.5f};
            fill.size.x *= volumes[index];
            if (fill.size.x > 0) {
                DrawQuad(program, fillName, fill);
            }
            handle.origin = {x - handle.size.x * 0.5f, bar.Center().y - handle.size.y * 0.5f};
            DrawQuad(program, handleName, handle);
        }
    }

    void DrawMenu(const SampleProgram& program)
    {
        DrawLayer(program, "menu");
        for (std::size_t index = 0; index < cardNames.size(); ++index) {
            const float progress = hoverProgress[index];
            DrawLayer(program, cardNames[index], {}, 1 + 0.2f * OutBack(progress),
                {1 + 0.12f * progress, 1 + 0.12f * progress, 1 + 0.12f * progress, 1});
        }
    }

    void DrawLoading(const SampleProgram& program, float elapsed)
    {
        DrawMenu(program);
        const auto& background = Get("loading");
        const float inSeconds = background.scale.at(0), holdSeconds = background.scale.at(1);
        const float outSeconds = background.scale.at(2);
        const float exit = std::clamp((elapsed - inSeconds - holdSeconds) / outSeconds, 0.0f, 1.0f);
        const float offset = background.slide.x * (1 - OutCubic(elapsed / inSeconds)) + background.slide.y * exit * exit * exit;
        DrawLayer(program, "loading", {offset, 0});
        for (const auto name : loadingItems) {
            const auto& item = Get(name);
            const float time = std::max(0.0f, elapsed - item.seconds);
            const float inDuration = item.scale.at(3), holdDuration = item.scale.at(4), outDuration = item.scale.at(5);
            const float enter = OutCubic(time / inDuration);
            const float leave = std::clamp((time - inDuration - holdDuration) / outDuration, 0.0f, 1.0f);
            const float shake = std::clamp((time - inDuration) / holdDuration, 0.0f, 1.0f);
            const float wobble = item.scale.at(6) * (1 - shake) * std::sin(shake * item.scale.at(7) * glm::two_pi<float>());
            const float scale = glm::mix(glm::mix(item.scale.at(0), item.scale.at(1), enter), item.scale.at(2), leave * leave * leave) + wobble;
            DrawLayer(program, name, {}, scale, {1, 1, 1, enter * (1 - leave * leave * leave)});
        }
    }

    void DrawHud(const SampleProgram& program, const StageTwo::Status& status, bool goalReached)
    {
        const int remaining = static_cast<int>(std::floor(std::max(0.0, status.remaining)));
        char time[16]{};
        std::snprintf(time, sizeof(time), "%02d:%02d", remaining / 60, remaining % 60);
        DrawLayer(program, "hud-timer");
        DrawNumbers(program, time, {0.5f, 0.943f}, 1);
        if (showScore) {
            DrawNumbers(program, std::to_string(status.score), {0.5f, 0.899f}, 0.6f);
        }
        const auto color = std::to_string(static_cast<int>(status.targetType));
        DrawLayer(program, "goal-" + color + "-" + std::to_string(status.targetLevel));
        const auto linear = glm::pow(glm::vec3(status.systemColor) / 255.0f, glm::vec3(2.2f));
        DrawLayer(program, "hud-current", {}, 1, glm::vec4(linear, 1));
        DrawLayer(program, "current-level-" + std::to_string(status.level));
        if (goalReached) {
            DrawLayer(program, "hud-check");
        }
        DrawLayer(program, "hud-buttons");
    }

    IWICImagingFactory* images;
    Audio audio;
    MeshBuffer quad;
    StageTwo::EventSink report;
    bool showScore;
    Flow flow;
    float entryFade = 0;
    std::mt19937 soundRandom{std::random_device{}()};
    std::array<float, 2> volumes{0.5f, 0.5f};
    std::array<float, cardNames.size()> hoverProgress{};
    std::map<std::string, Layer, std::less<>> layers;
    std::vector<std::string_view> loadingItems;
    std::array<bool, GLFW_KEY_LAST + 1> keys{};
    bool mouse = false, extraMouse = false;
    std::string slider;
    std::string pressed;
    glm::mat4 projection{1};
    std::array<std::vector<float>, effectNames.size()> effects;
};

Presentation::Presentation(const fs::path& root, IWICImagingFactory* images, bool silent, StageTwo::EventSink report)
    : state(std::make_unique<State>(root, images, ReadJson(root / "presentation.json"), silent, std::move(report)))
{
}

Presentation::~Presentation() = default;

Screen Presentation::GetScreen() const
{
    return state->flow.screen;
}

bool Presentation::HasWorld() const
{
    return GetScreen() >= Screen::Game;
}

bool Presentation::AcceptsGameInput() const
{
    return PlaysGame() && state->entryFade <= 0;
}

Command Presentation::Update(GLFWwindow* window, double seconds, bool blockGameActions)
{
    auto& ui = *state;
    const auto before = GetScreen();
    bool any = false, back = false, menu = false;
    for (int key = GLFW_KEY_SPACE; key <= GLFW_KEY_LAST; ++key) {
        const bool down = glfwGetKey(window, key) == GLFW_PRESS;
        const bool edge = down && !ui.keys[key];
        ui.keys[key] = down;
        any |= edge;
        back |= edge && key == GLFW_KEY_ESCAPE;
        menu |= edge && key == GLFW_KEY_TAB;
    }
    const bool click = glfwGetMouseButton(window, GLFW_MOUSE_BUTTON_LEFT) == GLFW_PRESS;
    const bool extra = glfwGetMouseButton(window, GLFW_MOUSE_BUTTON_RIGHT) == GLFW_PRESS ||
        glfwGetMouseButton(window, GLFW_MOUSE_BUTTON_MIDDLE) == GLFW_PRESS;
    any |= (click && !ui.mouse) || (extra && !ui.extraMouse);
    ui.extraMouse = extra;
    double x = 0, y = 0;
    int width = 0, height = 0;
    glfwGetCursorPos(window, &x, &y);
    glfwGetWindowSize(window, &width, &height);
    const float fittedWidth = std::max(1.0f, std::min(static_cast<float>(width), height * referenceAspect));
    const float fittedHeight = fittedWidth / referenceAspect;
    const glm::vec2 point{(x - (width - fittedWidth) * 0.5f) / fittedWidth,
        1 - (y - (height - fittedHeight) * 0.5f) / fittedHeight};
    const auto hit = ui.Hit(point);
    if (before == Screen::Menu) {
        for (std::size_t index = 0; index < cardNames.size(); ++index) {
            const float delta = static_cast<float>(seconds) / 0.2f;
            ui.hoverProgress[index] = std::clamp(ui.hoverProgress[index] + (hit == cardNames[index] ? delta : -delta), 0.0f, 1.0f);
        }
    }
    if (click && !ui.mouse) {
        ui.pressed = hit;
        if (hit == "bgm" || hit == "sfx") {
            ui.slider = hit;
        }
    }
    if (click && !ui.slider.empty()) {
        const auto& layer = ui.Get(screenNames.at(static_cast<std::size_t>(before)));
        const auto bar = layer.hits.at(ui.slider);
        ui.ApplyVolume(ui.slider == "bgm", std::clamp((point.x - bar.origin.x) / bar.size.x, 0.0f, 1.0f));
    }
    const auto button = !click && ui.mouse && hit == ui.pressed && ui.slider.empty() &&
        glfwGetWindowAttrib(window, GLFW_FOCUSED) ? hit : std::string_view{};
    if (!click) {
        ui.slider.clear();
        ui.pressed.clear();
    }
    ui.mouse = click;
    ui.entryFade = std::max(0.0f, ui.entryFade - static_cast<float>(seconds));
    const auto command = before == Screen::Game && (blockGameActions || ui.entryFade > 0) ?
        Command::None : ui.flow.Update(seconds, any, back, menu, button);
    if (before != GetScreen()) {
        ui.pressed.clear();
        ui.slider.clear();
        ui.Report(screenNames.at(static_cast<std::size_t>(GetScreen())));
        if (before != Screen::FirstLoading && before != Screen::GameLoading) {
            ui.audio.Play(button.empty() ? "button" : "click");
        }
    }
    if (command == Command::Restart || command == Command::Title) {
        for (auto& pool : ui.effects) {
            std::fill(pool.begin(), pool.end(), -1.0f);
        }
        ui.audio.RestartMusic();
    }
    if (command == Command::Title) {
        ui.hoverProgress.fill(0);
    }
    if (command == Command::Restart) {
        ui.entryFade = 1;
    }
    if (PlaysGame() || GetScreen() == Screen::Help) {
        ui.AdvanceEffects(static_cast<float>(std::min(seconds, 1.0 / 3)));
    }
    return command;
}

void Presentation::ShowResult(int stars)
{
    state->flow.stars = stars;
    state->flow.Set(Screen::Result);
    state->Report("result");
}

void Presentation::HandleEvent(std::string_view event, std::size_t)
{
    auto& ui = *state;
    if (event == "JellyAbsorbed") {
        ui.SpawnEffect(0);
        ui.audio.Play(std::uniform_int_distribution<int>(0, 1)(ui.soundRandom) == 0 ? "mix" : "mix2");
    } else if (event == "GrowthStarted") {
        ui.SpawnEffect(1);
        ui.audio.Play("growth");
    } else if (event == "ShrinkStarted") {
        ui.SpawnEffect(2);
    } else if (event == "Jump") {
        ui.audio.Play("jump");
    } else if (event == "SuccessResult") {
        ui.audio.Play("clear");
    } else if (event == "FailureAnimationStarted") {
        ui.audio.Play("fail");
    }
}

void Presentation::SetFootsteps(bool moving, bool milk)
{
    state->audio.SetFootsteps(moving, milk);
}

void Presentation::Draw(const SampleProgram& program, const StageTwo::Status& status, int width, int height,
    const glm::mat4& viewProjection, const glm::vec3& player, bool goalReached)
{
    auto& ui = *state;
    const auto aspect = static_cast<float>(width) / height;
    const glm::vec2 scale{std::min(referenceAspect / aspect, 1.0f), std::min(aspect / referenceAspect, 1.0f)};
    ui.projection = glm::translate(glm::scale(glm::mat4(1), glm::vec3(scale, 1)), glm::vec3(-1, -1, 0));
    ui.projection = glm::scale(ui.projection, glm::vec3(2, 2, 1));
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_CULL_FACE);
    glEnable(GL_FRAMEBUFFER_SRGB);
    glEnable(GL_BLEND);
    glBlendEquation(GL_FUNC_ADD);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    if (!HasWorld()) {
        glViewport(0, 0, width, height);
        glClearColor(0, 0, 0, 1);
        glClear(GL_COLOR_BUFFER_BIT);
    }
    const auto screen = GetScreen();
    const float elapsed = static_cast<float>(ui.flow.elapsed);
    switch (screen) {
    case Screen::Title:
        ui.DrawLayer(program, "title");
        ui.DrawLayer(program, "title-prompt", {}, 1, {1, 1, 1, 0.75f + 0.25f * std::cos(elapsed * 4)});
        break;
    case Screen::FirstLoading:
        ui.DrawLoading(program, elapsed);
        break;
    case Screen::GameLoading:
        break;
    case Screen::Menu:
    case Screen::TitleHelp:
    case Screen::TitleAudio:
    case Screen::TitleExit:
        ui.DrawMenu(program);
        if (screen != Screen::Menu) {
            const std::string name(screenNames.at(static_cast<std::size_t>(screen)));
            ui.DrawLayer(program, name);
            if (screen == Screen::TitleAudio) {
                ui.DrawVolumes(program, name);
            }
        }
        break;
    case Screen::Prologue:
        if (ui.flow.page == 0) {
            ui.DrawMenu(program);
        } else {
            ui.DrawLayer(program, "prologue-" + std::to_string(ui.flow.page - 1));
        }
        {
            const auto page = "prologue-" + std::to_string(ui.flow.page);
            const auto& layer = ui.Get(page);
            ui.DrawLayer(program, page, layer.slide * (1 - OutCubic(elapsed / layer.seconds)));
        }
        break;
    case Screen::Game:
        ui.DrawHud(program, status, goalReached);
        for (std::size_t index = 0; index < ui.effects.size(); ++index) {
            const auto name = effectNames[index];
            const auto& layer = ui.Get(name);
            const auto clip = viewProjection * glm::vec4(player + layer.worldOffset, 1);
            if (clip.w > 0) {
                const auto position = (glm::vec2(clip) / clip.w / scale + 1.0f) * 0.5f;
                for (const float effectTime : ui.effects[index]) {
                    if (effectTime >= 0) {
                        const float progress = effectTime / layer.seconds;
                        ui.DrawLayer(program, name, position - layer.rect.Center(), Curve(layer.scale, progress),
                            {1, 1, 1, Curve(layer.alpha, progress)});
                    }
                }
            }
        }
        if (ui.entryFade > 0) {
            ui.DrawQuad(program, {}, {{0, 0}, {1, 1}}, {0, 0, 0, ui.entryFade});
        }
        break;
    case Screen::Settings:
    case Screen::Help:
    case Screen::GameMenu:
        ui.DrawLayer(program, screenNames.at(static_cast<std::size_t>(screen)));
        break;
    case Screen::GameAudio:
        ui.DrawLayer(program, "settings");
        ui.DrawLayer(program, "audio");
        ui.DrawVolumes(program, "audio");
        break;
    case Screen::Result: {
        const auto panel = ResultName(ui.flow.stars);
        const auto& layer = ui.Get(panel);
        const auto offset = layer.slide * (1 - OutBounce(elapsed / layer.seconds));
        ui.DrawLayer(program, panel, offset);
        ui.DrawLayer(program, "result-color-" + std::to_string(static_cast<int>(status.targetType)), offset);
        ui.DrawLayer(program, "result-level-" + std::to_string(status.targetLevel), offset);
        ui.DrawLayer(program, "result-time", offset);
        for (int index = 0; index < ui.flow.stars; ++index) {
            const float time = (elapsed - 0.08f * index) / 0.35f;
            if (time >= 0) {
                ui.DrawLayer(program, "result-star-" + std::to_string(index),
                    offset + glm::vec2(0, (220.0f / 1080) * (1 - OutCubic(time))), glm::mix(0.35f, 1.0f, OutBack(time)));
            }
        }
        break;
    }
    }
}

void Presentation::SetCaptureView(std::wstring_view view)
{
    auto& flow = state->flow;
    const auto name = fs::path(view).u8string();
    if (name == "fail" || name == "clear" || name == "clear2") {
        flow.stars = name == "clear" ? 3 : name == "clear2" ? 2 : 0;
        flow.Set(Screen::Result);
    } else if (name == "prologue-2" || name == "prologue-3") {
        flow.page = name == "prologue-2" ? 1 : 2;
        flow.Set(Screen::Prologue);
    } else if (name == "absorb" || name == "growth" || name == "milk") {
        const std::size_t index = name == "absorb" ? 0 : name == "growth" ? 1 : 2;
        state->SpawnEffect(index);
        state->AdvanceEffects(0.3f);
        flow.Set(Screen::Game);
    } else {
        const auto screen = std::find(screenNames.begin(), screenNames.end(), name);
        if (screen == screenNames.end()) {
            throw std::runtime_error("Unknown Stage 5 capture view: " + name);
        }
        flow.Set(static_cast<Screen>(std::distance(screenNames.begin(), screen)));
    }
    flow.elapsed = flow.screen == Screen::Result ? 2.0 : 1.0;
    state->Report(screenNames.at(static_cast<std::size_t>(flow.screen)));
}

void Presentation::Verify(const fs::path& root, const Json& scene, const StageTwo::EventSink& report)
{
    const auto manifest = ReadJson(root / "presentation.json");
    for (const auto& layer : manifest.at("layers")) {
        const auto size = ReadRect(layer.at("rect")).size;
        if (size.x <= 0 || size.y <= 0 || layer.at("id").get<std::string>().empty() ||
            !fs::is_regular_file(root / fs::u8path(layer.at("file").get<std::string>()))) {
            throw std::runtime_error("Missing or invalid exported Stage 5 UI layer.");
        }
    }
    const auto require = [](bool success, const char* message) {
        if (!success) {
            throw std::runtime_error(message);
        }
    };
    Flow flow;
    flow.slides.fill(0.5f);
    flow.Update(0, true, false, false, {});
    require(flow.screen == Screen::FirstLoading, "Title startup did not launch loading.");
    flow.Update(1, true, false, false, "StartBtn");
    require(flow.screen == Screen::FirstLoading, "Loading accepted repeated input.");
    flow.Update(3, false, false, false, {});
    flow.Update(0, false, false, false, "StartBtn");
    flow.Update(0.1, true, false, false, {});
    require(flow.screen == Screen::Prologue && flow.page == 0, "Prologue accepted input during a slide.");
    for (int page = 0; page < 3; ++page) {
        flow.Update(0.55, true, false, false, {});
    }
    require(flow.screen == Screen::GameLoading, "Third prologue page did not start game loading.");
    require(flow.Update(1, false, false, false, "retry") == Command::Restart &&
        flow.screen == Screen::Game, "Game did not start once.");
    flow.Update(0, false, true, false, {});
    flow.Update(0, false, false, false, "audio");
    require(flow.screen == Screen::GameAudio, "In-game sound settings did not open.");
    flow.Update(0, false, true, false, {});
    require(flow.screen == Screen::Settings, "Closing sound settings resumed the game prematurely.");
    flow.Update(0, false, false, false, "continue");
    flow.Update(0, false, false, false, "help");
    require(flow.screen == Screen::Help, "Help did not open from the gameplay HUD.");
    flow.Update(0, false, false, false, "close");
    flow.Set(Screen::Result);
    flow.Update(0.1, false, false, false, "retry");
    require(flow.screen == Screen::Result, "Result accepted a click during the entrance animation.");
    flow.Update(1, false, false, false, "retry");
    require(flow.Update(1, false, false, false, {}) == Command::Restart, "Retry failed to commit a new game.");
    flow.Update(0, false, false, true, {});
    require(flow.Update(0, false, false, false, "title") == Command::Title &&
        flow.screen == Screen::Title, "Title return did not reset the title flow.");
    Audio::Verify(root, manifest.at("clips"));
    bool machineSpawned = false;
    StageTwo::Game game(root, scene, 47, [&](std::string_view event, std::size_t value) {
        machineSpawned |= event == "MachineSpawn";
        if (report) {
            report(event, value);
        }
    });
    const auto remaining = [&]() { return game.GetSession().GetState().remaining; };
    const auto outcome = [&]() { return game.GetSession().GetState().outcome; };
    const auto tick = [&](int count, bool freezeTimer = false) {
        for (int frame = 0; frame < count; ++frame) {
            game.Advance(1.0 / 15.0, {}, freezeTimer);
        }
    };
    flow.Set(Screen::Game);
    game.SetPaused(false);
    tick(15);
    const double before = remaining();
    flow.Update(0, false, true, false, {});
    game.SetPaused(true);
    tick(75);
    require(flow.screen == Screen::Settings && remaining() == before && !machineSpawned,
        "Opening settings advanced the game clock or machines.");
    flow.Update(0, false, false, false, "continue");
    flow.Update(0, false, false, false, "help");
    game.SetPaused(false);
    tick(75, flow.screen == Screen::Help);
    require(remaining() == before && machineSpawned, "Help did not preserve the countdown while the world advanced.");
    flow.Update(0, false, false, false, "close");
    tick(15);
    require(remaining() < before, "Closing help did not resume the timer.");
    tick(2265);
    require(outcome() == StageTwo::Outcome::Failure && game.GetSession().GetState().stars == 0,
        "Stage 5 full-session timeout failed.");
    flow.stars = game.GetSession().GetState().stars;
    flow.Set(Screen::Result);
    flow.Update(2, false, false, false, "retry");
    if (flow.Update(1, false, false, false, {}) == Command::Restart) {
        game.Restart(48);
    }
    require(outcome() == StageTwo::Outcome::Playing && remaining() == game.GetSession().GetRules().limitSeconds &&
        game.GetSession().GetState().level == 1 && game.GetSession().GetState().score == 0,
        "Stage 5 retry did not reset the real game state.");
    game.PlaceAtScale();
    StageTwo::Input targetInput;
    targetInput.commands.setTarget = true;
    for (int frame = 0; frame < 120 && outcome() == StageTwo::Outcome::Playing; ++frame) {
        game.Advance(1.0 / 60.0, targetInput);
    }
    require(outcome() == StageTwo::Outcome::Success && game.GetSession().GetState().stars == 3,
        "Stage 5 retry could not clear on the physical scale.");
    flow.stars = game.GetSession().GetState().stars;
    flow.Set(Screen::Result);
    flow.Update(2, false, false, true, {});
    require(flow.Update(0, false, false, false, "title") == Command::Title,
        "Stage 5 success result did not support returning to the title.");
    if (report) {
        report("StageFiveUiLayersVerified", manifest.at("layers").size());
        report("StageFiveAudioClipsVerified", manifest.at("clips").size());
        report("StageFiveGameFlowVerified", 1);
    }
    std::cout << "Verified " << manifest.at("layers").size() << " exported UI layers and Stage 5 screen transitions.\n";
    std::cout << "Verified settings pause, Help countdown, machine activity, 150-second timeout, retry and scale success in the full game.\n";
}
}
