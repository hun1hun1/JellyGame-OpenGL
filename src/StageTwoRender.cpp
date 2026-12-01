#include "StageTwoRender.h"

#include "StageRenderer.h"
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
    bool scale;
    std::string id, bodyId;
};

struct JellyDraw {
    Draw draw;
    glm::vec3 start;
    const Json* motion;
};

JellyDraw LoadJellyDraw(PlayGraphics& graphics, const Json& source)
{
    const auto agent = source.find("agent");
    const Json* motion = agent != source.end() && !agent->is_null() && agent->contains("motion") ?
        &agent->at("motion") : nullptr;
    return {graphics.LoadDraw(source.at("draw")), UnitySpace::ConvertVector(Vec3(source.at("position"))), motion};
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

int RenderPlay(const fs::path& root, const Json& scene, const fs::path& capture, bool checkpoint, EventSink report)
{
    const bool wholeMap = scene.value("wholeMap", false);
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
        glfwCreateWindow(1280, 720, wholeMap ? "JellyGame OpenGL - Full Map" : "JellyGame OpenGL - Stage 2",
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
    PlayGraphics graphics{images.Get(), root};
    const SampleProgram program;
    Hud hud(graphics, scene.at("font"));
    std::vector<WorldDraw> terrain;
    for (const auto& item : scene.at("world")) {
        terrain.push_back({graphics.LoadDraw(item.at("draw")), item.at("scale"), item.at("draw").at("id"), item.at("bodyId")});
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

    auto seed = static_cast<std::uint32_t>(std::chrono::steady_clock::now().time_since_epoch().count());
    Game game(root, scene, seed, std::move(report));
    if (checkpoint) {
        game.PlaceAtScale();
    }
    if (!capture.empty()) {
        for (int frame = 0; frame < 120; ++frame) {
            game.Advance(1.0 / 60, {});
        }
    }
    Keyboard keyboard;
    double previous = glfwGetTime();
    while (!glfwWindowShouldClose(window.get())) {
        glfwPollEvents();
        if (glfwGetKey(window.get(), GLFW_KEY_ESCAPE) == GLFW_PRESS) {
            break;
        }
        const bool enter = keyboard.Press(window.get(), GLFW_KEY_ENTER);
        const bool restart = keyboard.Press(window.get(), GLFW_KEY_F5);
        const auto state = game.GetSession().GetState().outcome;
        if (restart || (enter && (state == Outcome::Success || state == Outcome::Failure))) {
            game.Restart(++seed);
            if (checkpoint) {
                game.PlaceAtScale();
            }
        }
        const double now = glfwGetTime();
        const auto input = keyboard.Read(window.get());
        if (capture.empty()) {
            game.Advance(now - previous, input);
        }
        previous = now;
        int width = 0, height = 0;
        glfwGetFramebufferSize(window.get(), &width, &height);
        if (width <= 0 || height <= 0) {
            glfwWaitEvents();
            continue;
        }
        const auto& status = game.GetSession().GetState();
        const float aspect = static_cast<float>(width) / height;
        const float size = status.cameraSize;
        const auto view = glm::inverse(UnitySpace::MakeTransform(game.GetCameraPosition(),
            UnitySpace::ConvertRotation(game.GetCameraRotation()), glm::vec3(1)));
        const auto viewProjection = glm::ortho(-size * aspect, size * aspect, -size, size,
            scene.at("cameraNear").get<float>(), scene.at("cameraFar").get<float>()) * view;
        glViewport(0, 0, width, height);
        glEnable(GL_FRAMEBUFFER_SRGB);
        glEnable(GL_DEPTH_TEST);
        glEnable(GL_CULL_FACE);
        glDisable(GL_BLEND);
        glClearColor(0.11f, 0.055f, 0.055f, 1);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
        for (const auto& item : terrain) {
            if (game.GetPhysics().RendererHidden(item.id)) {
                continue;
            }
            auto model = item.draw.model;
            if (!item.bodyId.empty()) {
                model[3] += glm::vec4(game.GetPhysics().BodyOffset(item.bodyId), 0);
            }
            if (item.scale) {
                model[3].y -= status.scaleDepth;
            }
            auto mesh = item.draw.mesh;
            const auto elapsed = game.GetPhysics().PuddingTime(item.id);
            if (elapsed) {
                const auto animated = AnimatedMesh(graphics, *pudding.at(item.id), *elapsed, false);
                if (animated) {
                    mesh = animated;
                }
            }
            RenderDraw(program, item.draw, *mesh, viewProjection, game.GetPhysics().RotorTransform(item.id) * model);
        }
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
                    const auto animated = AnimatedMesh(graphics, *visual.motion, jelly.walkTime, true);
                    if (animated) {
                        mesh = animated;
                    }
                }
                const auto color = static_cast<std::size_t>(jelly.type);
                const auto tint = color < 6 ? glm::vec3(game.GetSession().GetRules().goalColors.at(color)) / 255.0f : glm::vec3(1);
                RenderDraw(program, visual.draw, *mesh, viewProjection, model, glm::mix(glm::vec3(1), tint, 0.72f));
            }
        }
        auto playerMesh = player.mesh;
        if (status.outcome == Outcome::Failing || status.outcome == Outcome::Failure) {
            const auto& frames = fail.at("frames");
            const auto index = std::min(frames.size() - 1,
                static_cast<std::size_t>(status.failAnimationTime * fail.at("samplesPerSecond").get<double>()));
            playerMesh = graphics.GetMesh(frames.at(index), fail.at("clipId"));
        }
        const auto model = UnitySpace::MakeTransform(game.GetPlayer().GetPosition(), game.GetPlayer().GetRotation(),
            glm::vec3(status.modelScale)) * childModel;
        RenderDraw(program, player, *playerMesh, viewProjection, model, glm::vec3(status.renderedColor) / 255.0f);

        glDisable(GL_DEPTH_TEST);
        glDisable(GL_CULL_FACE);
        glEnable(GL_BLEND);
        glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
        hud.DrawHud(program, status, game.IsPaused(), game.GetPhysics().IsSteppingMilk(), width, height);
        if (const auto error = glGetError(); error != GL_NO_ERROR) {
            throw std::runtime_error("Stage 2 OpenGL error " + std::to_string(error));
        }
        if (!capture.empty()) {
            Capture(capture, width, height);
            return 0;
        }
        glfwSwapBuffers(window.get());
    }
    return 0;
}
}

int RunPlayScene(const fs::path& root, const fs::path& trace, const fs::path& capture,
    bool scaleCheckpoint, bool verify, bool wholeMap)
{
    try {
        const auto scene = ReadJson(root / "play.json");
        if (scene.value("wholeMap", false) != wholeMap) {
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
            } else {
                VerifyPlay(root, scene, report);
            }
            return 0;
        }
        return RenderPlay(root, scene, capture, scaleCheckpoint, report);
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
