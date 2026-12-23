#include "GameUi.h"

#include "GameAudio.h"
#include "UnitySpace.h"

#include <glm/gtc/constants.hpp>

#include <cmath>
#include <cstdio>
#include <map>
#include <random>
#include <stdexcept>
#include <utility>

namespace StageFive {
namespace {
using namespace StageAsset;

constexpr std::array<std::string_view, 4> cardNames{"StartBtn", "HelpBtn", "OptionBtn", "ExitBtn"};
constexpr std::array<std::string_view, 3> effectNames{"effect-absorb", "effect-growth", "effect-milk"};
constexpr std::array<std::string_view, 15> screenNames{"title", "first-loading", "menu", "title-help",
    "title-audio", "title-exit", "prologue", "game-loading", "game", "settings", "audio", "help", "result", "game-menu", "online"};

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

constexpr Rect onlineButton{{0.765f, 0.45f}, {0.19f, 0.10f}};
constexpr Rect leaveButton{{0.86f, 0.89f}, {0.12f, 0.08f}};

Rect PanelButton(std::size_t index, std::size_t count)
{
    if (index + 1 == count) {
        return {{0.06f, 0.835f}, {0.13f, 0.08f}};
    }
    const bool keypad = count > 7;
    const int columns = keypad ? 4 : 2;
    const float width = 0.72f / columns;
    return {{0.146f + (index % columns) * width, 0.53f - (index / columns) * 0.125f},
        {width - 0.012f, 0.10f}};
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
    std::string file;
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

class Ui::State {
public:
    State(const Json& manifest, Audio& audio, StageTwo::EventSink report, UserFiles userFiles, bool touch) try
        : audio(audio), report(std::move(report)), userFiles(std::move(userFiles)), showScore(manifest.at("showScore")),
          touch(touch)
    {
        for (const auto& source : manifest.at("layers")) {
            auto& layer = layers[source.at("name").get<std::string>()];
            layer.rect = ReadRect(source.at("rect"));
            layer.file = source.at("file").get<std::string>();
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
        for (const auto& entry : layers) {
            const auto& name = entry.first;
            if (name.rfind("loading-item-", 0) == 0) {
                loadingItems.emplace_back(name);
            }
        }
        std::sort(loadingItems.begin(), loadingItems.end(), [&](auto first, auto second) { return Get(first).order < Get(second).order; });
        volumes = this->userFiles.ReadVolumes();
        audio.SetVolume(true, volumes[0]);
        audio.SetVolume(false, volumes[1]);
        audio.RestartMusic();
        Report("title");
    }
    catch (const Json::exception& error) {
        throw std::runtime_error(std::string("presentation.json: ") + error.what());
    }

    const Layer& Get(std::string_view name) const
    {
        const auto found = layers.find(name);
        if (found == layers.end()) {
            throw std::runtime_error("presentation.json: missing Stage 5 UI layer: " + std::string(name));
        }
        return found->second;
    }

    void Report(std::string_view screen)
    {
        if (report) {
            report(std::string("Ui.") + std::string(screen), 0);
        }
    }

    glm::vec2 ResultOffset() const
    {
        const auto& panel = Get(ResultName(flow.stars));
        const auto centerOffset = touch ? glm::vec2(0.5f) - panel.rect.Center() : glm::vec2(0);
        return centerOffset + panel.slide * (1 - OutBounce(static_cast<float>(flow.elapsed) / panel.seconds));
    }

    std::string_view Hit(glm::vec2 point) const
    {
        if (online && flow.screen == Screen::Online) {
            for (std::size_t i = 0; i < online->buttons.size(); ++i) {
                if (PanelButton(i, online->buttons.size()).Contains(point)) {
                    return online->buttons[i].action;
                }
            }
            return {};
        }
        if (online && online->active && flow.screen == Screen::Game) {
            return leaveButton.Contains(point) ? "back" : "";
        }
        std::string layer(screenNames.at(static_cast<std::size_t>(flow.screen)));
        if (flow.screen == Screen::Menu) {
            if (online && onlineButton.Contains(point)) {
                return "online";
            }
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
            point -= ResultOffset();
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
        auto& volume = volumes[music ? 0 : 1];
        volumesDirty |= volume != value;
        volume = value;
        audio.SetVolume(music, value);
    }

    void SaveVolumes()
    {
        if (volumesDirty && userFiles.WriteVolumes(volumes)) {
            volumesDirty = false;
        }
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

    void DrawQuad(std::vector<StageTen::Sprite>& sprites, std::string_view name, Rect rect,
        glm::vec4 tint = glm::vec4(1)) const
    {
        auto backgroundFill = StageTen::BackgroundFill::None;
        if (touch && (name == "title" || name == "menu" || name == "loading")) {
            backgroundFill = StageTen::BackgroundFill::Cover;
        } else if (touch && (name.empty() || name == "settings" || name == "help" ||
            name == "title-help" || name == "game-menu")) {
            backgroundFill = StageTen::BackgroundFill::Extend;
        }
        sprites.push_back({name.empty() ? std::string{} : Get(name).file, rect.origin, rect.size, tint,
            StageTen::Primitive::Rectangle, backgroundFill});
    }

    void DrawLayer(std::vector<StageTen::Sprite>& sprites, std::string_view name, glm::vec2 offset = glm::vec2(0),
        float scale = 1, glm::vec4 tint = glm::vec4(1)) const
    {
        auto rect = Get(name).rect;
        rect.origin += offset + rect.size * (1 - scale) * 0.5f;
        rect.size *= scale;
        DrawQuad(sprites, name, rect, tint);
    }

    void DrawNumbers(std::vector<StageTen::Sprite>& sprites, std::string_view numbers, glm::vec2 position, float scale) const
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
            DrawQuad(sprites, name, {{position.x + (advance(digit) - size.x) * 0.5f,
                position.y + baselineOffset}, size});
            position.x += advance(digit);
        }
    }

    void DrawVolumes(std::vector<StageTen::Sprite>& sprites, const std::string& name) const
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
                DrawQuad(sprites, fillName, fill);
            }
            handle.origin = {x - handle.size.x * 0.5f, bar.Center().y - handle.size.y * 0.5f};
            DrawQuad(sprites, handleName, handle);
        }
    }

    void Label(std::vector<StageTen::Sprite>& sprites, std::string text, Rect box, float height) const
    {
        // Use the same exported distance-field atlas as the Windows world HUD.
        if (text.size() > 44 && (!online || !online->playing)) {
            text.resize(44);
        }
        float width = 0;
        for (auto& c : text) {
            if (c >= 'a' && c <= 'z') {
                c -= 'a' - 'A';
            } else if (c == '_') {
                c = ' ';
            } else if (c != ' ' && !glyphs.count(c)) {
                c = '?';
            }
            width += c == ' ' ? 7.0f : glyphs.at(c).advance;
        }
        const float scale = std::min(height / 16, box.size.x * 0.9f * 16 / 9 / std::max(width, 1.0f));
        const glm::vec2 unit{scale * 9 / 16, scale};
        auto position = box.Center() - glm::vec2(width * 0.5f, 7) * unit;
        for (const char c : text) {
            if (c == ' ') {
                position.x += 7 * unit.x;
                continue;
            }
            const auto& glyph = glyphs.at(c);
            const auto origin = position + (glyph.bearing - glm::vec2(0, glyph.size.y)) * unit;
            sprites.push_back({atlas, origin, glyph.size * unit, glm::vec4(1), StageTen::Primitive::Glyph,
                StageTen::BackgroundFill::None, StageTen::HudAnchor::None, glyph.uv});
            position.x += glyph.advance * unit.x;
        }
    }

    void Button(std::vector<StageTen::Sprite>& sprites, const std::string& text, Rect box, bool selected) const
    {
        const auto tint = selected ? glm::vec4(0.06f, 0.43f, 0.39f, 1) : glm::vec4(0.18f, 0.22f, 0.4f, 1);
        sprites.push_back({{}, box.origin, box.size, tint});
        Label(sprites, text, box, 0.035f);
    }

    void DrawPanel(std::vector<StageTen::Sprite>& sprites) const
    {
        DrawLayer(sprites, "menu");
        DrawQuad(sprites, {}, {{0, 0}, {1, 1}}, {0.025f, 0.03f, 0.08f, 0.94f});
        Label(sprites, online->title, {{0.21f, 0.82f}, {0.58f, 0.11f}}, 0.055f);
        Label(sprites, online->detail, {{0.14f, 0.68f}, {0.72f, 0.10f}}, 0.045f);
        Label(sprites, online->notice, {{0.1f, 0.04f}, {0.8f, 0.08f}}, 0.032f);
        for (std::size_t i = 0; i < online->buttons.size(); ++i) {
            const auto& item = online->buttons[i];
            Button(sprites, item.label, PanelButton(i, online->buttons.size()), item.selected || pressed == item.action);
        }
    }

    void DrawMenu(std::vector<StageTen::Sprite>& sprites) const
    {
        DrawLayer(sprites, "menu");
        for (std::size_t index = 0; index < cardNames.size(); ++index) {
            const float progress = hoverProgress[index];
            DrawLayer(sprites, cardNames[index], {}, 1 + 0.2f * OutBack(progress),
                {1 + 0.12f * progress, 1 + 0.12f * progress, 1 + 0.12f * progress, 1});
        }
    }

    void DrawLoading(std::vector<StageTen::Sprite>& sprites, float elapsed) const
    {
        DrawMenu(sprites);
        const auto& background = Get("loading");
        const float inSeconds = background.scale.at(0), holdSeconds = background.scale.at(1);
        const float outSeconds = background.scale.at(2);
        const float exit = std::clamp((elapsed - inSeconds - holdSeconds) / outSeconds, 0.0f, 1.0f);
        const float offset = background.slide.x * (1 - OutCubic(elapsed / inSeconds)) + background.slide.y * exit * exit * exit;
        DrawLayer(sprites, "loading", {offset, 0});
        for (const auto name : loadingItems) {
            const auto& item = Get(name);
            const float time = std::max(0.0f, elapsed - item.seconds);
            const float inDuration = item.scale.at(3), holdDuration = item.scale.at(4), outDuration = item.scale.at(5);
            const float enter = OutCubic(time / inDuration);
            const float leave = std::clamp((time - inDuration - holdDuration) / outDuration, 0.0f, 1.0f);
            const float shake = std::clamp((time - inDuration) / holdDuration, 0.0f, 1.0f);
            const float wobble = item.scale.at(6) * (1 - shake) * std::sin(shake * item.scale.at(7) * glm::two_pi<float>());
            const float scale = glm::mix(glm::mix(item.scale.at(0), item.scale.at(1), enter), item.scale.at(2), leave * leave * leave) + wobble;
            DrawLayer(sprites, name, {}, scale, {1, 1, 1, enter * (1 - leave * leave * leave)});
        }
    }

    void DrawHud(std::vector<StageTen::Sprite>& sprites, const StageTwo::Status& status, bool goalReached) const
    {
        using StageTen::HudAnchor;
        auto first = sprites.size();
        const auto anchorNewSprites = [&](HudAnchor anchor) {
            for (; first < sprites.size(); ++first) {
                sprites[first].hudAnchor = anchor;
            }
        };
        const int remaining = static_cast<int>(std::floor(std::max(0.0, status.remaining)));
        char time[16]{};
        std::snprintf(time, sizeof(time), "%02d:%02d", remaining / 60, remaining % 60);
        DrawLayer(sprites, "hud-timer");
        DrawNumbers(sprites, time, {0.5f, 0.943f}, 1);
        const auto* hud = online && online->active ? &online->hud : nullptr;
        if (showScore && !hud) {
            DrawNumbers(sprites, std::to_string(status.score), {0.5f, 0.899f}, 0.6f);
        }
        anchorNewSprites(HudAnchor::Top);
        constexpr glm::vec4 background{0.015f, 0.025f, 0.06f, 0.84f};
        constexpr glm::vec4 accent{0.025f, 0.24f, 0.25f, 0.95f};
        if (!hud || hud->showClassicGoal) {
            const auto color = std::to_string(static_cast<int>(status.targetType));
            DrawLayer(sprites, "goal-" + color + "-" + std::to_string(status.targetLevel));
            const auto linear = glm::pow(glm::vec3(status.systemColor) / 255.0f, glm::vec3(2.2f));
            DrawLayer(sprites, "hud-current", {}, 1, glm::vec4(linear, 1));
            DrawLayer(sprites, "current-level-" + std::to_string(status.level));
            if (goalReached) {
                DrawLayer(sprites, "hud-check");
            }
        } else if (!hud->heading.empty()) {
            const Rect heading{{0.02f, 0.91f}, {0.205f, 0.06f}};
            const Rect objective{{0.02f, 0.86f}, {0.205f, 0.05f}};
            DrawQuad(sprites, {}, heading, accent);
            Label(sprites, hud->heading, heading, 0.031f);
            DrawQuad(sprites, {}, objective, background);
            Label(sprites, hud->objective, objective, 0.024f);
        }
        anchorNewSprites(HudAnchor::TopLeft);
        if (hud) {
            Button(sprites, "LEAVE", leaveButton, false);
        } else {
            DrawLayer(sprites, "hud-buttons");
        }
        anchorNewSprites(HudAnchor::TopRight);
        if (hud) {
            const float rankWidth = hud->rank.empty() ? 0.0f : 0.12f;
            const Rect statusBar{{0.275f, 0.84f}, {0.45f - rankWidth, 0.055f}};
            DrawQuad(sprites, {}, statusBar, background);
            Label(sprites, hud->stats, statusBar, 0.026f);
            if (!hud->rank.empty()) {
                const Rect rank{{statusBar.origin.x + statusBar.size.x, statusBar.origin.y}, {rankWidth, statusBar.size.y}};
                DrawQuad(sprites, {}, rank, accent);
                Label(sprites, hud->rank, rank, 0.026f);
            }
            anchorNewSprites(HudAnchor::Top);
        }
    }

    Audio& audio;
    StageTwo::EventSink report;
    UserFiles userFiles;
    bool showScore, touch;
    Flow flow;
    OnlinePanel* online = nullptr;
    struct Glyph {
        glm::vec2 size, bearing;
        glm::vec4 uv;
        float advance;
    };
    std::map<char, Glyph> glyphs;
    std::string atlas;
    float entryFade = 0;
    std::mt19937 soundRandom{std::random_device{}()};
    std::array<float, 2> volumes{0.5f, 0.5f};
    bool volumesDirty = false;
    std::array<float, cardNames.size()> hoverProgress{};
    std::map<std::string, Layer, std::less<>> layers;
    std::vector<std::string_view> loadingItems;
    bool mouse = false;
    std::string slider;
    std::string pressed;
    std::array<std::vector<float>, effectNames.size()> effects;
};

Ui::Ui(const Json& manifest, Audio& audio, StageTwo::EventSink report, UserFiles userFiles, bool touch)
    : state(std::make_unique<State>(manifest, audio, std::move(report), std::move(userFiles), touch))
{
}

Ui::~Ui()
{
    state->SaveVolumes();
}

Screen Ui::GetScreen() const
{
    return state->flow.screen;
}

bool Ui::HasWorld() const
{
    return GetScreen() >= Screen::Game && GetScreen() != Screen::Online;
}

bool Ui::ShowsMinimap() const
{
    const auto* online = state->online;
    return PlaysGame() && (!online || !online->active || online->hud.showMinimap);
}

void Ui::SyncOnline(OnlinePanel& panel, const Json& font)
{
    auto& ui = *state;
    if (!ui.online) {
        ui.online = &panel;
        ui.atlas = font.at("atlas").get<std::string>();
        for (const auto& glyph : font.at("glyphs")) {
            const auto uv = Vec2(glyph.at("uvMin"));
            ui.glyphs.emplace(glyph.at("text").get<std::string>().at(0), State::Glyph{
                Vec2(glyph.at("size")), Vec2(glyph.at("bearing")), {uv, Vec2(glyph.at("uvMax")) - uv},
                glyph.at("advance").get<float>()});
        }
    }
    const auto screen = panel.active ? (panel.playing ? Screen::Game : Screen::Online) :
        GetScreen() == Screen::Online ? Screen::Menu : GetScreen();
    if (screen != GetScreen()) {
        ResetInput();
        ui.flow.Set(screen);
        ui.entryFade = 0;
        for (auto& pool : ui.effects) {
            std::fill(pool.begin(), pool.end(), -1.0f);
        }
        ui.Report(screenNames.at(static_cast<std::size_t>(screen)));
    }
}

bool Ui::AcceptsGameInput() const
{
    return PlaysGame() && state->entryFade <= 0;
}

bool Ui::HitsHudButton(glm::vec2 point) const
{
    return PlaysGame() && !state->Hit(point).empty();
}

Command Ui::Update(const ScreenInput& input, double seconds, bool blockGameActions)
{
    auto& ui = *state;
    const auto before = GetScreen();
    const bool click = input.pointerDown;
    const auto point = input.point;
    const auto hit = ui.Hit(point);
    if (before == Screen::Menu) {
        const auto hovered = !ui.touch || click ? hit : std::string_view{};
        for (std::size_t index = 0; index < cardNames.size(); ++index) {
            const float delta = static_cast<float>(seconds) / 0.2f;
            ui.hoverProgress[index] = std::clamp(ui.hoverProgress[index] + (hovered == cardNames[index] ? delta : -delta), 0.0f, 1.0f);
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
        input.focused ? hit : std::string_view{};
    if (!click) {
        if (!ui.slider.empty()) {
            ui.SaveVolumes();
        }
        ui.slider.clear();
        ui.pressed.clear();
    }
    ui.mouse = click;
    ui.entryFade = std::max(0.0f, ui.entryFade - static_cast<float>(seconds));
    if (ui.online && (before == Screen::Online || (before == Screen::Game && ui.online->active))) {
        if (input.backPressed || !button.empty()) {
            ui.online->action = input.backPressed ? "back" : std::string(button);
            ui.audio.Play("click");
        }
        ui.AdvanceEffects(static_cast<float>(std::min(seconds, 1.0 / 3)));
        return Command::None;
    }
    if (before == Screen::Menu && button == "online") {
        ui.online->action = "open";
    }
    const auto command = before == Screen::Game && (blockGameActions || ui.entryFade > 0) ?
        Command::None : ui.flow.Update(seconds, input.anyPressed, input.backPressed, input.menuPressed, button);
    if (before != GetScreen()) {
        if (!ui.slider.empty()) {
            ui.SaveVolumes();
        }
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

void Ui::ShowResult(int stars)
{
    state->flow.stars = stars;
    state->flow.Set(Screen::Result);
    state->Report("result");
}

void Ui::HandleEvent(std::string_view event)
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

void Ui::ResetInput()
{
    auto& ui = *state;
    if (!ui.slider.empty()) {
        ui.SaveVolumes();
    }
    ui.mouse = false;
    ui.pressed.clear();
    ui.slider.clear();
}

std::vector<std::string> Ui::PreloadFiles() const
{
    std::vector<std::string> files;
    for (const auto& [name, layer] : state->layers) {
        if (name == "title" || name == "title-prompt" || name == "loading" || name == "menu" ||
            name.rfind("prologue-", 0) == 0 || name.rfind("loading-item-", 0) == 0 || !layer.hits.empty()) {
            files.push_back(layer.file);
        }
    }
    return files;
}

std::vector<StageTen::Sprite> Ui::Draw(const StageTwo::Status& status, bool goalReached,
    const glm::mat4& viewProjection, const glm::vec3& player, glm::vec2 canvasScale,
    const std::vector<StageTen::Sprite>& gameOverlay) const
{
    const auto& ui = *state;
    std::vector<StageTen::Sprite> sprites;
    sprites.reserve(24);
    const auto screen = GetScreen();
    const float elapsed = static_cast<float>(ui.flow.elapsed);
    switch (screen) {
    case Screen::Title:
        ui.DrawLayer(sprites, "title");
        ui.DrawLayer(sprites, "title-prompt", {}, 1, {1, 1, 1, 0.75f + 0.25f * std::cos(elapsed * 4)});
        break;
    case Screen::FirstLoading:
        ui.DrawLoading(sprites, elapsed);
        break;
    case Screen::GameLoading:
        break;
    case Screen::Online:
        if (ui.online) {
            ui.DrawPanel(sprites);
        }
        break;
    case Screen::Menu:
    case Screen::TitleHelp:
    case Screen::TitleAudio:
    case Screen::TitleExit:
        ui.DrawMenu(sprites);
        if (screen == Screen::Menu && ui.online) {
            ui.Button(sprites, "ONLINE", onlineButton, true);
        }
        if (screen != Screen::Menu) {
            const std::string name(screenNames.at(static_cast<std::size_t>(screen)));
            ui.DrawLayer(sprites, name);
            if (screen == Screen::TitleAudio) {
                ui.DrawVolumes(sprites, name);
            }
        }
        break;
    case Screen::Prologue:
        if (ui.touch) {
            ui.DrawQuad(sprites, {}, {{0, 0}, {1, 1}}, {0.075f, 0.085f, 0.115f, 1});
        }
        if (ui.flow.page == 0) {
            if (!ui.touch) {
                ui.DrawMenu(sprites);
            }
        } else {
            ui.DrawLayer(sprites, "prologue-" + std::to_string(ui.flow.page - 1));
        }
        {
            const auto page = "prologue-" + std::to_string(ui.flow.page);
            const auto& layer = ui.Get(page);
            ui.DrawLayer(sprites, page, layer.slide * (1 - OutCubic(elapsed / layer.seconds)));
        }
        break;
    case Screen::Game:
        ui.DrawHud(sprites, status, goalReached);
        sprites.insert(sprites.end(), gameOverlay.begin(), gameOverlay.end());
        for (std::size_t index = 0; index < ui.effects.size(); ++index) {
            const auto name = effectNames[index];
            const auto& layer = ui.Get(name);
            const auto clip = viewProjection * glm::vec4(player + layer.worldOffset, 1);
            if (clip.w > 0) {
                const auto position = (glm::vec2(clip) / clip.w / canvasScale + 1.0f) * 0.5f;
                for (const float effectTime : ui.effects[index]) {
                    if (effectTime >= 0) {
                        const float progress = effectTime / layer.seconds;
                        ui.DrawLayer(sprites, name, position - layer.rect.Center(), Curve(layer.scale, progress),
                            {1, 1, 1, Curve(layer.alpha, progress)});
                    }
                }
            }
        }
        if (ui.entryFade > 0) {
            ui.DrawQuad(sprites, {}, {{0, 0}, {1, 1}}, {0, 0, 0, ui.entryFade});
        }
        break;
    case Screen::Settings:
    case Screen::Help:
    case Screen::GameMenu:
        ui.DrawLayer(sprites, screenNames.at(static_cast<std::size_t>(screen)));
        break;
    case Screen::GameAudio:
        ui.DrawLayer(sprites, "settings");
        ui.DrawLayer(sprites, "audio");
        ui.DrawVolumes(sprites, "audio");
        break;
    case Screen::Result: {
        const auto panel = ResultName(ui.flow.stars);
        const auto offset = ui.ResultOffset();
        ui.DrawLayer(sprites, panel, offset);
        ui.DrawLayer(sprites, "result-color-" + std::to_string(static_cast<int>(status.targetType)), offset);
        ui.DrawLayer(sprites, "result-level-" + std::to_string(status.targetLevel), offset);
        ui.DrawLayer(sprites, "result-time", offset);
        for (int index = 0; index < ui.flow.stars; ++index) {
            const float time = (elapsed - 0.08f * index) / 0.35f;
            if (time >= 0) {
                ui.DrawLayer(sprites, "result-star-" + std::to_string(index),
                    offset + glm::vec2(0, (220.0f / 1080) * (1 - OutCubic(time))), glm::mix(0.35f, 1.0f, OutBack(time)));
            }
        }
        break;
    }
    }
    return sprites;
}

void Ui::SetCaptureView(std::string_view name)
{
    auto& flow = state->flow;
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
            throw std::runtime_error("Unknown Stage 5 capture view: " + std::string(name));
        }
        flow.Set(static_cast<Screen>(std::distance(screenNames.begin(), screen)));
    }
    flow.elapsed = flow.screen == Screen::Result ? 2.0 : 1.0;
    state->Report(screenNames.at(static_cast<std::size_t>(flow.screen)));
}

}
