#pragma once

#if JELLYGAME_PROFILE_DETAILS
#include <android/trace.h>

#include <array>
#include <chrono>
#include <cstddef>
#endif

enum class ProfilePhase {
    WorldRelease,
    WorldCreate,
    SessionReset,
    LoadColliders,
    ReadCollisionMesh,
    CookCollisionMesh,
    CreateBody,
    LoadMap,
    BuildNavigation,
    SpawnJellies,
    OptimizeBroadPhase,
    GraphicsDevice,
    CreateShader,
    CreatePipeline,
    ReadVisualMesh,
    ReadTexture,
    UploadPrepare,
    UploadSubmit,
    PhysicsPrepare,
    PhysicsStep,
    PhysicsContacts,
    GameMap,
    UiPrepare,
    RenderPrepare,
    RenderShadow,
    RenderWorld,
    RenderMinimap,
    RenderComposite,
    RenderSprites,
    RenderSubmit,
    Count
};

#if JELLYGAME_PROFILE_DETAILS
inline constexpr const char* profileNames[]{
    "world_release", "world_create", "session_reset", "load_colliders", "read_collision_mesh",
    "cook_collision_mesh", "create_body", "load_map", "build_navigation", "spawn_jellies",
    "optimize_broad_phase", "graphics_device", "create_shader", "create_pipeline", "read_visual_mesh",
    "read_texture", "upload_prepare", "upload_submit", "physics_prepare", "physics_step", "physics_contacts",
    "game_map", "ui_prepare", "render_prepare", "render_shadow", "render_world",
    "render_minimap", "render_composite", "render_sprites", "render_submit"
};
static_assert(sizeof(profileNames) / sizeof(profileNames[0]) == static_cast<std::size_t>(ProfilePhase::Count));

struct ProfileMeasurement {
    double milliseconds = 0;
    std::size_t calls = 0;
};

using ProfileMeasurements = std::array<ProfileMeasurement, static_cast<std::size_t>(ProfilePhase::Count)>;
inline thread_local ProfileMeasurements* activeProfile = nullptr;
inline thread_local bool traceProfile = false;

class ProfileCapture {
public:
    explicit ProfileCapture(bool enabled = true, ProfileMeasurements* destination = nullptr)
        : previous(activeProfile), previousTrace(traceProfile)
    {
        activeProfile = destination ? destination : &measurements;
        if (!enabled) {
            activeProfile = nullptr;
        }
        traceProfile = enabled && ATrace_isEnabled();
    }

    ~ProfileCapture()
    {
        activeProfile = previous;
        traceProfile = previousTrace;
    }

    ProfileCapture(const ProfileCapture&) = delete;
    ProfileCapture& operator=(const ProfileCapture&) = delete;
    ProfileMeasurements measurements{};

private:
    ProfileMeasurements* previous;
    bool previousTrace;
};

class ProfileScope {
public:
    explicit ProfileScope(ProfilePhase phase)
    {
        if (activeProfile) {
            const auto index = static_cast<std::size_t>(phase);
            measurement = &(*activeProfile)[index];
            trace = traceProfile;
            if (trace) {
                ATrace_beginSection(profileNames[index]);
            }
            start = Clock::now();
        }
    }

    ~ProfileScope()
    {
        if (measurement) {
            measurement->milliseconds += std::chrono::duration<double, std::milli>(Clock::now() - start).count();
            ++measurement->calls;
            if (trace) {
                ATrace_endSection();
            }
        }
    }

    ProfileScope(const ProfileScope&) = delete;
    ProfileScope& operator=(const ProfileScope&) = delete;

private:
    using Clock = std::chrono::steady_clock;
    Clock::time_point start{};
    ProfileMeasurement* measurement = nullptr;
    bool trace = false;
};
#else
struct ProfileMeasurements {};

struct ProfileCapture {
    explicit ProfileCapture(bool = true, ProfileMeasurements* = nullptr) {}
    ProfileMeasurements measurements;
};

struct ProfileScope {
    explicit ProfileScope(ProfilePhase) {}
};
#endif
