#include "StageTwoRender.h"

#include "StageRenderer.h"
#include "StageFourMotion.h"
#include "StageFourRender.h"
#include "StageFive.h"
#include "StageTwoGame.h"
#include "StageThreeVerify.h"
#include "UnitySpace.h"

#include <array>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <iostream>
#include <map>
#include <string_view>

namespace {
using namespace StageRender;
using namespace StageTwo;

struct PlayGraphics {
    IWICImagingFactory* images;
    fs::path root;
    bool simpleMaterials;
    std::map<std::string, std::shared_ptr<MeshBuffer>> meshes;
    std::map<std::string, std::shared_ptr<Texture>> textures;

    std::shared_ptr<MeshBuffer> GetMesh(const std::string& file, const std::string& id)
    {
        auto& entry = meshes[file];
        if (!entry) {
            entry = std::make_shared<MeshBuffer>(LoadGeometry(root / fs::u8path(file), id));
        }
        return entry;
    }

    Draw LoadDraw(const Json& source)
    {
        Draw result;
        result.model = ModelMatrix(source.at("localToWorld"));
        const std::string id = source.at("id");
        result.mesh = GetMesh(source.at("meshFile"), id);
        if (!simpleMaterials) {
            return result;
        }
        for (const auto& item : source.at("materials")) {
            auto& material = result.materials.emplace_back();
            material.color = Color(item.at("color"));
            material.scale = Vec2(item.at("scale"));
            material.offset = Vec2(item.at("offset"));
            const std::string file = item.at("textureFile");
            if (!file.empty()) {
                auto& entry = textures[file];
                if (!entry) {
                    try {
                        entry = LoadTexture(images, root / fs::u8path(file), item.at("srgb"),
                            item.at("filter") == "Point", WrapMode(item.at("wrapU")), WrapMode(item.at("wrapV")));
                    } catch (const std::exception& error) {
                        throw std::runtime_error(id + ": " + error.what());
                    }
                }
                material.texture = entry;
            }
        }
        result.materials.resize(std::max(result.materials.size(), result.mesh->submeshes.size()));
        return result;
    }
};

struct WorldDraw {
    Draw draw;
    const Json* source;
    bool scale;
    std::string id, bodyId;
};

struct JellyDraw {
    Draw draw;
    glm::vec3 start;
    const Json* motion;
    const Json* source;
};

JellyDraw LoadJellyDraw(PlayGraphics& graphics, const Json& source)
{
    const auto agent = source.find("agent");
    const Json* motion = agent != source.end() && !agent->is_null() && agent->contains("motion") ?
        &agent->at("motion") : nullptr;
    return {graphics.LoadDraw(source.at("draw")), UnitySpace::ConvertVector(Vec3(source.at("position"))),
        motion, &source.at("draw")};
}

std::shared_ptr<MeshBuffer> AnimatedMesh(PlayGraphics& graphics, const Json& source, float time, bool loop)
{
    const float seconds = source.at("seconds");
    const auto& frames = source.at("frames");
    if (frames.empty() || seconds <= 0) {
        return nullptr;
    }
    const float elapsed = loop ? std::fmod(time, seconds) : time;
    const auto index = std::min(frames.size() - 1, static_cast<std::size_t>(elapsed * source.at("frequency").get<float>()));
    return graphics.GetMesh(frames.at(index), source.at("clipId"));
}

class PlayerVisual {
public:
    PlayerVisual(const fs::path& root, const Json& player, const Json& visual)
        : root(root), visual(visual), rest(LoadGeometry(root / fs::u8path(player.at("meshFile").get<std::string>()), "player")),
          mesh(rest, true), cloth(rest, visual.at("cloth").at("distances").get<std::vector<float>>(),
              visual.at("cloth").at("damping"), visual.at("cloth").at("stretching"), visual.at("cloth").at("bending"),
              visual.at("cloth").at("rebuildFrames"))
    {
    }

    const MeshBuffer& Update(MoveMode next, float delta, const glm::mat4& model, glm::vec3 gravity,
        bool scaling, bool paused, const Json* comparison)
    {
        if (comparison != nullptr) {
            const std::string clip = comparison->at("clip");
            const auto& animation = visual.at(clip.find("Jump") != std::string::npos ? "jump" : "idle");
            mesh.UpdateVertices(Sample(animation, comparison->at("time"), false));
            return mesh;
        }
        if (paused) {
            return mesh;
        }
        const bool jumpTriggered = next == MoveMode::Jump && motorMode != MoveMode::Jump;
        motorMode = next;
        if (!jumpTriggered) {
            if (mode == MoveMode::Jump && time + delta < ExitTime(mode)) {
                next = MoveMode::Jump;
            } else if (next == MoveMode::Jump) {
                next = MoveMode::Idle;
            }
            if (mode == MoveMode::Move && next == MoveMode::Idle && !AtWalkExit(delta)) {
                next = MoveMode::Move;
            }
        }
        if (next != mode) {
            // Cross-fade the previous sampled pose when the controller changes clips.
            blendFrom = pose;
            transition = visual.contains("playerTransitions") ?
                visual.at("playerTransitions").at(static_cast<std::size_t>(mode)).at("blendSeconds").get<float>() : 0.25f;
            mode = next;
            time = 0;
        } else {
            time += delta;
        }
        const bool startingRebuild = wasScaling && !scaling;
        if (startingRebuild) {
            time = 0;
            blendFrom.clear();
        }
        wasScaling = scaling;
        const bool rebinding = startingRebuild || cloth.RebuildFrames() > 1;
        const auto& animation = visual.at(rebinding || mode == MoveMode::Idle ? "idle" :
            mode == MoveMode::Move ? "walk" : "jump");
        const bool loop = visual.contains("playerTransitions") ?
            visual.at("playerTransitions").at(static_cast<std::size_t>(mode)).at("looping").get<bool>() : mode != MoveMode::Jump;
        pose = Sample(animation, rebinding ? 0 : time, loop);
        if (!rebinding && time < transition && blendFrom.size() == pose.size()) {
            const float mix = time / transition;
            for (std::size_t index = 0; index < pose.size(); ++index) {
                Interpolate(pose[index], blendFrom[index], pose[index], mix);
            }
        }
        mesh.UpdateVertices(cloth.Update(pose, delta, glm::inverse(glm::mat3(model)) * gravity, scaling, false));
        return mesh;
    }

    void Reset()
    {
        cloth.Reset();
        pose.clear();
        blendFrom.clear();
        mesh.UpdateVertices(rest.vertices);
        mode = motorMode = MoveMode::Idle;
        wasScaling = false;
        time = 0;
        transition = 0;
        failed = false;
    }

    void DisableCloth()
    {
        if (!failed) {
            cloth.Update(pose, 0, glm::vec3(0), false, true);
            failed = true;
        }
    }

private:
    float ExitTime(MoveMode selected) const
    {
        return visual.contains("playerTransitions") ?
            visual.at("playerTransitions").at(static_cast<std::size_t>(selected)).at("exitSeconds").get<float>() : 0.0f;
    }

    bool AtWalkExit(float delta) const
    {
        const float exit = ExitTime(MoveMode::Move);
        if (exit <= 0) {
            return true;
        }
        const float duration = visual.at("walk").at("seconds");
        return std::floor((time - exit) / duration) != std::floor((time + delta - exit) / duration);
    }

    static void Interpolate(Vertex& result, const Vertex& from, const Vertex& to, float mix)
    {
        result.position = glm::mix(from.position, to.position, mix);
        const auto normal = glm::mix(from.normal, to.normal, mix);
        if (glm::dot(normal, normal) > 1e-9f) {
            result.normal = glm::normalize(normal);
        }
        const glm::vec3 tangent = glm::mix(glm::vec3(from.tangent), glm::vec3(to.tangent), mix);
        if (glm::dot(tangent, tangent) > 1e-9f) {
            result.tangent = glm::vec4(glm::normalize(tangent), to.tangent.w);
        }
    }

    const Geometry& Pose(const Json& frame, const std::string& id)
    {
        const std::string file = frame;
        const auto found = frames.find(file);
        if (found != frames.end()) {
            return found->second;
        }
        return frames.emplace(file, LoadGeometry(root / fs::u8path(file), id)).first->second;
    }

    std::vector<Vertex> Sample(const Json& animation, float seconds, bool loop)
    {
        const auto& sequence = animation.at("frames");
        const float duration = animation.at("seconds"), samples = animation.at("frequency");
        const float frame = (loop ? std::fmod(seconds, duration) : std::clamp(seconds, 0.0f, duration)) * samples;
        const auto firstIndex = std::min(sequence.size() - 1, static_cast<std::size_t>(frame));
        const auto secondIndex = std::min(sequence.size() - 1, firstIndex + 1);
        const auto& first = Pose(sequence.at(firstIndex), animation.at("clipId"));
        const auto& second = Pose(sequence.at(secondIndex), animation.at("clipId"));
        if (first.vertices.size() != rest.vertices.size() || second.vertices.size() != rest.vertices.size()) {
            throw std::runtime_error("Stage 4 player poses have inconsistent topology.");
        }
        auto result = first.vertices;
        if (secondIndex != firstIndex) {
            for (std::size_t index = 0; index < result.size(); ++index) {
                Interpolate(result[index], first.vertices[index], second.vertices[index], frame - firstIndex);
            }
        }
        return result;
    }

    fs::path root;
    const Json& visual;
    Geometry rest;
    MeshBuffer mesh;
    StageFour::Cloth cloth;
    std::map<std::string, Geometry> frames;
    std::vector<Vertex> pose, blendFrom;
    MoveMode mode = MoveMode::Idle, motorMode = MoveMode::Idle;
    float time = 0, transition = 0;
    bool wasScaling = false, failed = false;
};

void RenderDraw(const SampleProgram& program, const Draw& draw, const MeshBuffer& mesh, const glm::mat4& viewProjection,
    const glm::mat4& model, glm::vec3 color = glm::vec3(1))
{
    glFrontFace(UnitySpace::ReversesWinding(model) ? GL_CW : GL_CCW);
    for (std::size_t slot = 0; slot < mesh.submeshes.size(); ++slot) {
        auto material = draw.materials.at(slot);
        material.color *= glm::vec4(color, 1);
        program.Apply(viewProjection * model, material, material.texture ? 1 : 0);
        mesh.Draw(slot);
    }
}

struct Glyph {
    glm::vec2 uvMin, uvMax, bearing, size;
    float advance;
};

void AddQuad(Geometry& geometry, glm::vec2 lower, glm::vec2 upper, glm::vec2 uvMin, glm::vec2 uvMax)
{
    const auto index = static_cast<unsigned int>(geometry.vertices.size());
    geometry.vertices.insert(geometry.vertices.end(), {{{lower, 0}, uvMin},
        {{upper.x, lower.y, 0}, {uvMax.x, uvMin.y}}, {{upper, 0}, uvMax},
        {{lower.x, upper.y, 0}, {uvMin.x, uvMax.y}}});
    geometry.indices.insert(geometry.indices.end(), {index, index + 1, index + 2, index, index + 2, index + 3});
}

class Hud {
public:
    Hud(PlayGraphics& graphics, const Json& source)
    {
        text.texture = LoadTexture(graphics.images, graphics.root / fs::u8path(source.at("atlas").get<std::string>()),
            false, false, GL_CLAMP_TO_EDGE, GL_CLAMP_TO_EDGE);
        for (const auto& item : source.at("glyphs")) {
            const std::string name = item.at("text");
            glyphs.emplace(name.at(0), Glyph{Vec2(item.at("uvMin")), Vec2(item.at("uvMax")),
                Vec2(item.at("bearing")), Vec2(item.at("size")), item.at("advance")});
        }
    }

    void DrawHud(const SampleProgram& program, const Status& state, bool paused, bool steppingMilk, int width, int height)
    {
        const float half = 360.0f * width / height;
        const auto projection = glm::ortho(-half, half, -360.0f, 360.0f);
        Geometry backdrop;
        AddQuad(backdrop, {-half, 300}, {half, 360}, {}, {});
        Geometry words;
        const int remaining = static_cast<int>(std::floor(state.remaining));
        char timer[20]{};
        std::snprintf(timer, sizeof(timer), "%02d:%02d", remaining / 60, remaining % 60);
        AddText(words, timer, {0, 321}, 27, true);
        const auto goal = std::string("TARGET ") + std::string(ColorName(state.targetType)) + " LV." + std::to_string(state.targetLevel);
        AddText(words, goal, {-half + 16, 322}, 18);
        const auto score = std::string("LV.") + std::to_string(state.level) + "  SCORE " + std::to_string(state.score);
        AddText(words, score, {half - 105, 322}, 18, true);
        if (steppingMilk) {
            AddText(words, "MILK", {-half + 16, 277}, 17);
        }
        const bool result = state.outcome == Outcome::Success || state.outcome == Outcome::Failure;
        if (result || paused) {
            AddQuad(backdrop, {-246, -116}, {246, 116}, {}, {});
            AddText(words, paused ? "PAUSED" : state.outcome == Outcome::Success ? "CLEAR" : "TIME OUT",
                {0, 46}, 45, true);
            if (result) {
                AddText(words, "STARS " + std::to_string(state.stars), {0, -15}, 31, true);
                AddText(words, "ENTER - RESTART", {0, -72}, 18, true);
            } else {
                AddText(words, "P - RESUME", {0, -42}, 21, true);
            }
        }
        Material panel;
        panel.color = {0.03f, 0.035f, 0.06f, 0.78f};
        DrawGeometry(program, projection, panel, backdrop, 0);
        DrawGeometry(program, projection, text, words, 2);
    }

private:
    float Advance(char character) const
    {
        const auto glyph = glyphs.find(character);
        return glyph == glyphs.end() ? glyphs.at('A').advance * 0.5f : glyph->second.advance;
    }

    void AddText(Geometry& geometry, std::string_view words, glm::vec2 position, float height, bool centered = false) const
    {
        const float scale = height / glyphs.at('A').size.y;
        if (centered) {
            for (const auto character : words) {
                position.x -= Advance(character) * scale * 0.5f;
            }
        }
        for (const auto character : words) {
            const auto found = glyphs.find(character);
            if (found != glyphs.end()) {
                const auto& glyph = found->second;
                const glm::vec2 lower = position + glm::vec2(glyph.bearing.x, glyph.bearing.y - glyph.size.y) * scale;
                AddQuad(geometry, lower, lower + glyph.size * scale, glyph.uvMin, glyph.uvMax);
            }
            position.x += Advance(character) * scale;
        }
    }

    static void DrawGeometry(const SampleProgram& program, const glm::mat4& projection,
        const Material& material, Geometry& geometry, int mode)
    {
        geometry.submeshes.push_back({0, static_cast<unsigned int>(geometry.indices.size())});
        const MeshBuffer mesh(geometry);
        program.Apply(projection, material, mode);
        mesh.Draw(0);
    }

    std::map<char, Glyph> glyphs;
    Material text;
};

struct Keyboard {
    std::array<bool, GLFW_KEY_LAST + 1> previous{};

    bool Press(GLFWwindow* window, int key)
    {
        const bool current = glfwGetKey(window, key) == GLFW_PRESS;
        const bool pressed = current && !previous.at(key);
        previous.at(key) = current;
        return pressed;
    }

    Input Read(GLFWwindow* window)
    {
        const auto held = [&](int first, int second) {
            return glfwGetKey(window, first) == GLFW_PRESS || glfwGetKey(window, second) == GLFW_PRESS;
        };
        Input input;
        input.axes.x = static_cast<float>(held(GLFW_KEY_D, GLFW_KEY_RIGHT) - held(GLFW_KEY_A, GLFW_KEY_LEFT));
        input.axes.y = static_cast<float>(held(GLFW_KEY_W, GLFW_KEY_UP) - held(GLFW_KEY_S, GLFW_KEY_DOWN));
        input.jump = Press(window, GLFW_KEY_SPACE);
        input.togglePause = Press(window, GLFW_KEY_P);
        input.commands.setTarget = Press(window, GLFW_KEY_O);
        input.commands.reset = Press(window, GLFW_KEY_R);
        for (int level = 1; level <= 5; ++level) {
            if (Press(window, GLFW_KEY_0 + level)) {
                input.commands.directLevel = level;
            }
        }
        return input;
    }
};

int RenderPlay(const fs::path& root, const Json& scene, const fs::path& capture, bool checkpoint, EventSink report,
    const std::wstring_view viewName, bool stageFive)
{
    const bool wholeMap = scene.value("wholeMap", false);
    const bool stageFour = scene.contains("visual") && scene.at("visual").is_object();
    const Json* comparison = nullptr;
    if (!stageFive && !viewName.empty()) {
        const auto requested = fs::path(viewName).u8string();
        const auto& cases = scene.at("visual").at("cases");
        const auto found = std::find_if(cases.begin(), cases.end(), [&](const Json& sample) {
            return sample.at("name") == requested;
        });
        if (found != cases.end()) {
            comparison = &*found;
        } else if (viewName == L"lens" || viewName == L"perspective" || viewName == L"map-turn") {
            comparison = &cases.front();
        } else {
            throw std::runtime_error("Unknown Stage 4 comparison view.");
        }
    }
    glfwSetErrorCallback([](int code, const char* message) { std::cerr << "GLFW " << code << ": " << message << '\n'; });
    if (!glfwInit()) {
        throw std::runtime_error("GLFW initialization failed.");
    }
    const GlfwLifetime glfw;
    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
    glfwWindowHint(GLFW_SRGB_CAPABLE, GLFW_TRUE);
    glfwWindowHint(GLFW_VISIBLE, capture.empty() ? GLFW_TRUE : GLFW_FALSE);
    std::unique_ptr<GLFWwindow, decltype(&glfwDestroyWindow)> window(
        glfwCreateWindow(1280, 720, stageFive ? "JellyGame OpenGL" : stageFour ? "JellyGame OpenGL - Stage 4" :
            wholeMap ? "JellyGame OpenGL - Full Map" : "JellyGame OpenGL - Stage 2",
            nullptr, nullptr), glfwDestroyWindow);
    if (!window) {
        throw std::runtime_error("OpenGL play window creation failed.");
    }
    glfwMakeContextCurrent(window.get());
    if (!gladLoadGLLoader(reinterpret_cast<GLADloadproc>(glfwGetProcAddress))) {
        throw std::runtime_error("OpenGL function loading failed.");
    }
    glfwSwapInterval(1);
    CheckImageResult(CoInitializeEx(nullptr, COINIT_MULTITHREADED), root);
    const ComLifetime com;
    ComPtr<IWICImagingFactory> images;
    CheckImageResult(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER,
        IID_PPV_ARGS(&images)), root);
    PlayGraphics graphics{images.Get(), root, !stageFour};
    const SampleProgram program;
    Hud hud(graphics, scene.at("font"));
    std::unique_ptr<StageFive::Presentation> presentation;
    if (stageFive) {
        presentation = std::make_unique<StageFive::Presentation>(root, images.Get(), !capture.empty(), report);
        if (!viewName.empty()) {
            presentation->SetCaptureView(viewName);
        }
    }
    std::unique_ptr<StageFour::Passes> passes;
    std::unique_ptr<PlayerVisual> playerVisual;
    Draw water;
    if (stageFour) {
        const auto& visual = scene.at("visual");
        passes = std::make_unique<StageFour::Passes>(root, visual, images.Get());
        playerVisual = std::make_unique<PlayerVisual>(root, scene.at("player"), visual);
        if (viewName == L"water") {
            water = graphics.LoadDraw(visual.at("waterProbe"));
        }
    }
    std::vector<WorldDraw> terrain;
    for (const auto& item : scene.at("world")) {
        terrain.push_back({graphics.LoadDraw(item.at("draw")), &item.at("draw"), item.at("scale"),
            item.at("draw").at("id"), item.at("bodyId")});
    }
    std::vector<JellyDraw> jellyDraws, spawnedDraws;
    std::map<std::string, const Json*> pudding;
    for (const auto& item : scene.at("jellies")) {
        jellyDraws.push_back(LoadJellyDraw(graphics, item));
    }
    if (wholeMap) {
        const auto& map = scene.at("map");
        for (const auto& item : map.at("templates")) {
            spawnedDraws.push_back(LoadJellyDraw(graphics, item));
        }
        for (const auto& item : map.at("pudding")) {
            pudding.emplace(item.at("rendererId"), &item.at("motion"));
        }
    }
    const auto player = graphics.LoadDraw(scene.at("player"));
    const auto spawn = UnitySpace::ConvertVector(Vec3(scene.at("spawn")));
    const float spawnScale = scene.at("playerScale");
    const auto spawnRotation = UnitySpace::ConvertRotation(Rotation(scene.at("playerRotation")));
    const auto childModel = glm::inverse(UnitySpace::MakeTransform(spawn, spawnRotation, glm::vec3(spawnScale))) * player.model;
    const auto& fail = scene.at("failure");
    const auto gravity = UnitySpace::ConvertVector(Vec3(scene.at("gravity")));

    auto seed = capture.empty() ? static_cast<std::uint32_t>(std::chrono::steady_clock::now().time_since_epoch().count()) : 47u;
    Game game(root, scene, seed, [&](std::string_view event, std::size_t value) {
        if (report) {
            report(event, value);
        }
        if (presentation) {
            presentation->HandleEvent(event, value);
        }
    });
    if (checkpoint) {
        game.PlaceAtScale();
    }
    if (!capture.empty() && comparison == nullptr && (!presentation || presentation->HasWorld())) {
        constexpr float sampleSeconds = 1.0f / 60;
        for (int frame = 0; frame < 120; ++frame) {
            game.Advance(sampleSeconds, {});
            if (passes) {
                const auto& motor = game.GetPlayer();
                const auto pose = UnitySpace::MakeTransform(motor.GetPosition(), motor.GetRotation(),
                    glm::vec3(game.GetSession().GetState().modelScale)) * childModel;
                passes->AdvanceMinimap(motor.GetPosition(), sampleSeconds);
                playerVisual->Update(motor.GetMode(), sampleSeconds, pose, gravity,
                    game.GetSession().IsScaleBlending(), false, nullptr);
            }
        }
    }
    Keyboard keyboard;
    double previous = glfwGetTime();
    float sceneTime = capture.empty() ? 0.0f : 2.0f;
    const bool defaultProjection = !stageFour || scene.at("visual").value("orthographic", true);
    bool orthographic = defaultProjection && viewName != L"perspective", previewLens = viewName == L"lens";
    while (!glfwWindowShouldClose(window.get())) {
        glfwPollEvents();
        if (!presentation && glfwGetKey(window.get(), GLFW_KEY_ESCAPE) == GLFW_PRESS) {
            break;
        }
        const double now = glfwGetTime();
        const double seconds = now - previous;
        const bool enter = keyboard.Press(window.get(), GLFW_KEY_ENTER);
        const bool forceRestart = keyboard.Press(window.get(), GLFW_KEY_F5);
        const auto state = game.GetSession().GetState().outcome;
        const auto command = presentation && capture.empty() ?
            presentation->Update(window.get(), seconds, state == Outcome::Failing) : StageFive::Command::None;
        if (command == StageFive::Command::Exit) {
            break;
        }
        if (command == StageFive::Command::Restart ||
            (!presentation && (forceRestart || (enter && (state == Outcome::Success || state == Outcome::Failure))))) {
            game.Restart(++seed);
            if (passes) {
                passes->ResetCamera();
                playerVisual->Reset();
                sceneTime = 0;
                orthographic = defaultProjection;
                previewLens = false;
            }
            if (checkpoint) {
                game.PlaceAtScale();
            }
        }
        auto input = keyboard.Read(window.get());
        const bool helpOpen = presentation && presentation->GetScreen() == StageFive::Screen::Help;
        if (presentation) {
            input.togglePause = false;
            if (!presentation->AcceptsGameInput()) {
                input = {};
            }
            // The original timer lives with the HUD. The world keeps updating behind Help.
            game.SetPaused(!presentation->PlaysGame() && !helpOpen);
        }
        if (!presentation && passes && keyboard.Press(window.get(), GLFW_KEY_F6)) {
            orthographic = !orthographic;
        }
        if (!presentation && passes && keyboard.Press(window.get(), GLFW_KEY_F8)) {
            previewLens = !previewLens;
        }
        if (capture.empty() && (!presentation || presentation->HasWorld())) {
            game.Advance(command == StageFive::Command::Restart ? 0 : seconds, input, helpOpen);
        }
        const auto& status = game.GetSession().GetState();
        if (presentation) {
            if ((presentation->PlaysGame() || helpOpen) && (status.outcome == Outcome::Success || status.outcome == Outcome::Failure)) {
                presentation->ShowResult(status.stars);
            }
            presentation->SetFootsteps(presentation->PlaysGame() && status.outcome == Outcome::Playing &&
                game.GetPlayer().GetMode() == MoveMode::Move, game.GetPhysics().IsSteppingMilk());
        }
        const float delta = game.IsPaused() || game.GetSession().GetState().outcome != Outcome::Playing ? 0.0f :
            capture.empty() ? static_cast<float>(std::clamp(seconds, 0.0, 1.0 / 15)) : 1.0f / 60;
        sceneTime += delta;
        previous = now;
        int width = 0, height = 0;
        glfwGetFramebufferSize(window.get(), &width, &height);
        if (width <= 0 || height <= 0) {
            glfwWaitEvents();
            continue;
        }
        if (presentation && !presentation->HasWorld()) {
            presentation->Draw(program, status, width, height, glm::mat4(1), glm::vec3(0), false);
            if (!capture.empty()) {
                CaptureImage(images.Get(), capture, width, height);
                return 0;
            }
            glfwSwapBuffers(window.get());
            continue;
        }
        const float aspect = static_cast<float>(width) / height;
        const float size = comparison != nullptr ? comparison->at("size").get<float>() : status.cameraSize;
        const auto playerPosition = comparison != nullptr ? UnitySpace::ConvertVector(Vec3(comparison->at("position"))) :
            game.GetPlayer().GetPosition();
        const auto cameraPosition = comparison != nullptr ? playerPosition + UnitySpace::ConvertVector(Vec3(scene.at("cameraOffset"))) :
            game.GetCameraPosition();
        auto playerRotation = comparison != nullptr ? spawnRotation : game.GetPlayer().GetRotation();
        if (viewName == L"map-turn") {
            playerRotation = glm::angleAxis(-glm::half_pi<float>(), glm::vec3(0, 1, 0)) * playerRotation;
        }
        const auto view = glm::inverse(UnitySpace::MakeTransform(cameraPosition,
            UnitySpace::ConvertRotation(game.GetCameraRotation()), glm::vec3(1)));
        const float nearPlane = scene.at("cameraNear"), farPlane = scene.at("cameraFar");
        const auto projection = orthographic ? glm::ortho(-size * aspect, size * aspect, -size, size, nearPlane, farPlane) :
            glm::perspective(glm::radians(scene.at("visual").at("perspectiveFov").get<float>()), aspect, nearPlane, farPlane);
        const auto viewProjection = projection * view;
        std::vector<StageFour::Item> items;
        if (passes) {
            items.reserve(terrain.size() + jellyDraws.size() + 2);
        } else {
            glViewport(0, 0, width, height);
            glEnable(GL_FRAMEBUFFER_SRGB);
            glEnable(GL_DEPTH_TEST);
            glEnable(GL_CULL_FACE);
            glDisable(GL_BLEND);
            glClearColor(0.11f, 0.055f, 0.055f, 1);
            glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
        }
        const auto submit = [&](const Draw& draw, const Json& source, const MeshBuffer& mesh,
            const glm::mat4& model, bool isPlayer = false, glm::vec3 legacyColor = glm::vec3(1)) {
            if (passes) {
                items.push_back({&source, &mesh, model, isPlayer});
            } else {
                RenderDraw(program, draw, mesh, viewProjection, model, legacyColor);
            }
        };
        for (const auto& item : terrain) {
            if (comparison == nullptr && game.GetPhysics().RendererHidden(item.id)) {
                continue;
            }
            auto model = item.draw.model;
            auto mesh = item.draw.mesh;
            if (comparison == nullptr) {
                if (!item.bodyId.empty()) {
                    model[3] += glm::vec4(game.GetPhysics().BodyOffset(item.bodyId), 0);
                }
                if (item.scale) {
                    model[3].y -= status.scaleDepth;
                }
                if (const auto elapsed = game.GetPhysics().PuddingTime(item.id)) {
                    if (auto animated = AnimatedMesh(graphics, *pudding.at(item.id), *elapsed, false)) {
                        mesh = animated;
                    }
                }
                model = game.GetPhysics().RotorTransform(item.id) * model;
            }
            submit(item.draw, *item.source, *mesh, model);
        }
        if (comparison != nullptr) {
            for (const auto& jelly : jellyDraws) {
                submit(jelly.draw, *jelly.source, *jelly.draw.mesh, jelly.draw.model);
            }
        } else {
            const auto& jellies = game.GetPhysics().GetJellies();
            for (std::size_t index = 0; index < jellies.size(); ++index) {
                const auto& jelly = jellies[index];
                if (!jelly.IsConsumed()) {
                    const auto& visual = jelly.visualTemplate >= 0 ? spawnedDraws.at(jelly.visualTemplate) : jellyDraws.at(index);
                    const auto rotation = wholeMap ? jelly.rotation : glm::quat(1, 0, 0, 0);
                    const auto model = UnitySpace::MakeTransform(jelly.position, rotation, glm::vec3(1)) *
                        glm::translate(glm::mat4(1), -visual.start) * visual.draw.model;
                    auto mesh = visual.draw.mesh;
                    if (jelly.walking && visual.motion != nullptr && !visual.motion->is_null()) {
                        if (auto animated = AnimatedMesh(graphics, *visual.motion, jelly.walkTime, true)) {
                            mesh = animated;
                        }
                    }
                    const auto color = static_cast<std::size_t>(jelly.type);
                    const auto tint = color < 6 ? glm::vec3(game.GetSession().GetRules().goalColors.at(color)) / 255.0f : glm::vec3(1);
                    submit(visual.draw, *visual.source, *mesh, model, false, glm::mix(glm::vec3(1), tint, 0.72f));
                }
            }
        }
        const float modelScale = comparison != nullptr ? comparison->at("meshScale").get<float>() : status.modelScale;
        const auto model = UnitySpace::MakeTransform(playerPosition, playerRotation, glm::vec3(modelScale)) * childModel;
        const MeshBuffer* playerMesh = player.mesh.get();
        if (comparison == nullptr && (status.outcome == Outcome::Failing || status.outcome == Outcome::Failure)) {
            const auto& frames = fail.at("frames");
            const auto index = std::min(frames.size() - 1,
                static_cast<std::size_t>(status.failAnimationTime * fail.at("samplesPerSecond").get<double>()));
            playerMesh = graphics.GetMesh(frames.at(index), fail.at("clipId")).get();
            if (playerVisual) {
                playerVisual->DisableCloth();
            }
        } else if (playerVisual) {
            playerMesh = &playerVisual->Update(game.GetPlayer().GetMode(), delta, model, gravity,
                game.GetSession().IsScaleBlending(), game.IsPaused(), comparison);
        }
        const auto playerColor = glm::vec3(status.renderedColor) / 255.0f;
        submit(player, scene.at("player"), *playerMesh, model, true, playerColor);
        if (water.mesh) {
            submit(water, scene.at("visual").at("waterProbe"), *water.mesh, water.model);
        }
        if (passes) {
            const float time = comparison != nullptr ? comparison->value("shaderTime", 0.0f) : sceneTime;
            passes->Render(items, {view, projection, cameraPosition, playerPosition, playerRotation, playerColor, time, delta,
                orthographic, comparison != nullptr, comparison != nullptr && viewName != L"start", previewLens,
                presentation && !presentation->ShowsMinimap()}, width, height);
        }

        if (presentation) {
            const bool goalReached = game.GetSession().Classify(status.systemColor) == status.targetType && status.level == status.targetLevel;
            presentation->Draw(program, status, width, height, viewProjection, playerPosition, goalReached);
        } else if (comparison == nullptr) {
            glDisable(GL_DEPTH_TEST);
            glDisable(GL_CULL_FACE);
            glEnable(GL_BLEND);
            glBlendEquation(GL_FUNC_ADD);
            glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
            hud.DrawHud(program, status, game.IsPaused(), game.GetPhysics().IsSteppingMilk(), width, height);
        }
        if (const auto error = glGetError(); error != GL_NO_ERROR) {
            throw std::runtime_error("Play scene OpenGL error " + std::to_string(error));
        }
        if (!capture.empty()) {
            CaptureImage(images.Get(), capture, width, height);
            if (passes && !presentation) {
                auto mapCapture = capture;
                mapCapture.replace_extension(std::wstring(L".minimap") + capture.extension().wstring());
                passes->CaptureMinimap(mapCapture);
            }
            return 0;
        }
        glfwSwapBuffers(window.get());
    }
    return 0;
}

void VerifyWalkingCloth(const Geometry& rest, const std::vector<Geometry>& frames, const Json& scene, const EventSink& report)
{
    const auto& visual = scene.at("visual");
    const auto& settings = visual.at("cloth");
    StageFour::Cloth cloth(rest, settings.at("distances").get<std::vector<float>>(), settings.at("damping"),
        settings.at("stretching"), settings.at("bending"), settings.at("rebuildFrames"));
    const auto model = glm::mat3(ModelMatrix(scene.at("player").at("localToWorld")));
    const auto gravity = glm::inverse(model) * UnitySpace::ConvertVector(Vec3(scene.at("gravity")));
    const float duration = visual.at("walk").at("seconds"), frequency = visual.at("walk").at("frequency");
    const float clearance = scene.at("playerCollider").at("skin").get<float>() * scene.at("playerScale").get<float>();
    constexpr float frameSeconds = 1.0f / 60;
    constexpr std::size_t framesToCheck = 20 * 60;
    float extraDrop = 0;
    for (std::size_t tick = 0; tick < framesToCheck; ++tick) {
        const float sample = std::fmod(tick * frameSeconds, duration) * frequency;
        const auto first = std::min(static_cast<std::size_t>(sample), frames.size() - 1);
        const auto& firstPose = frames[first].vertices;
        const auto& secondPose = frames[std::min(first + 1, frames.size() - 1)].vertices;
        auto pose = firstPose;
        for (std::size_t vertex = 0; vertex < pose.size(); ++vertex) {
            pose[vertex].position = glm::mix(firstPose[vertex].position, secondPose[vertex].position, sample - first);
        }
        const auto deformed = cloth.Update(pose, frameSeconds, gravity, false, false);
        float posedFloor = (model * pose.front().position).y;
        float deformedFloor = (model * deformed.front().position).y;
        for (std::size_t vertex = 1; vertex < pose.size(); ++vertex) {
            posedFloor = std::min(posedFloor, (model * pose[vertex].position).y);
            deformedFloor = std::min(deformedFloor, (model * deformed[vertex].position).y);
        }
        extraDrop = std::max(extraDrop, posedFloor - deformedFloor);
    }
    if (extraDrop > clearance) {
        throw std::runtime_error("Stage 4 walk Cloth dropped below its skinned pose by " + std::to_string(extraDrop));
    }
    if (report) {
        report("StageFourWalkClothFramesVerified", framesToCheck);
    }
    std::cout << "Verified 20 seconds of looped walk Cloth. Max downward offset below the pose: " << extraDrop << " m.\n";
}

void VerifyVisualData(const fs::path& root, const Json& scene, const EventSink& report)
{
    const auto require = [](bool condition, const char* error) {
        if (!condition) {
            throw std::runtime_error(error);
        }
    };
    const auto& visual = scene.at("visual");
    const auto& map = visual.at("minimap");
    require(map.at("width") == 256 && map.at("height") == 256 &&
        map.at("mask") != visual.at("cameraMask") && !map.at("arrowIds").empty(), "Invalid Stage 4 minimap data.");
    const auto& environment = visual.at("sky");
    const auto dimension = environment.at("size").get<std::uintmax_t>();
    require(fs::file_size(root / fs::u8path(environment.at("file").get<std::string>())) ==
        6 * dimension * dimension * sizeof(float) * 4, "Invalid Stage 4 cubemap size.");
    const auto& player = scene.at("player");
    const auto initial = LoadGeometry(root / fs::u8path(player.at("meshFile").get<std::string>()), "Stage 4 player");
    const auto& cloth = visual.at("cloth");
    require(initial.vertices.size() == cloth.at("distances").size() &&
        cloth.at("maximumVertexDifference").get<float>() < 0.0001f,
        "Stage 4 cloth pin mapping no longer matches the sampled player.");
    std::size_t poses = 0;
    std::vector<Geometry> walkFrames;
    for (const std::string_view name : {"idle", "walk", "jump"}) {
        const auto& motion = visual.at(std::string(name));
        require(motion.at("seconds").get<float>() > 0 && motion.at("frequency").get<float>() > 0 &&
            !motion.at("frames").empty(), "Stage 4 animation has an empty or invalid timeline.");
        for (const std::string path : motion.at("frames")) {
            auto frame = LoadGeometry(root / fs::u8path(path), std::string(name));
            require(frame.vertices.size() == initial.vertices.size() && frame.indices == initial.indices,
                "Stage 4 animated mesh topology differs from its rest pose.");
            if (name == "walk") {
                walkFrames.push_back(std::move(frame));
            }
            ++poses;
        }
    }
    if (report) {
        report("StageFourVisualPosesVerified", poses);
    }
    std::cout << "Verified " << poses << " Stage 4 poses, cubemap byte layout, cloth vertex count and minimap settings.\n";
    VerifyWalkingCloth(initial, walkFrames, scene, report);
}
}

int RunPlayScene(const fs::path& root, const fs::path& trace, const fs::path& capture,
    bool scaleCheckpoint, bool verify, int stage, const std::wstring_view view)
{
    try {
        const auto scene = ReadJson(root / "play.json");
        const bool wholeMap = stage >= 3;
        const bool visuals = scene.contains("visual") && scene.at("visual").is_object();
        if (scene.value("wholeMap", false) != wholeMap || visuals != (stage >= 4)) {
            throw std::runtime_error("The play.json export does not match the requested stage.");
        }
        std::ofstream log;
        if (!trace.empty()) {
            log.open(trace);
            log.exceptions(std::ios::badbit | std::ios::failbit);
            log << "sequence,event,value\n";
        }
        std::size_t sequence = 0;
        const auto report = [&](std::string_view event, std::size_t value) {
            if (log.is_open()) {
                log << ++sequence << ',' << event << ',' << value << '\n';
                log.flush();
            }
        };
        if (verify) {
            if (wholeMap) {
                StageThree::VerifyMap(root, scene, report);
                if (visuals) {
                    VerifyVisualData(root, scene, report);
                    VerifyGrownScale(root, scene, report);
                }
                if (stage == 5) {
                    StageFive::Presentation::Verify(root, scene, report);
                }
            } else {
                VerifyPlay(root, scene, report);
            }
            return 0;
        }
        return RenderPlay(root, scene, capture, scaleCheckpoint, report, view, stage == 5);
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
