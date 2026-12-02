#include "StageFiveAudio.h"

#define MINIAUDIO_IMPLEMENTATION
#define MA_NO_ENCODING
#define MA_NO_GENERATION
#include <miniaudio.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <iostream>
#include <list>
#include <map>
#include <stdexcept>

namespace StageFive {
namespace {
float Gain(float slider)
{
    const float decibels = slider <= 0.001f ? -80.0f : -40.0f + 40.0f * slider;
    return std::pow(10.0f, decibels / 20.0f);
}

struct Clip {
    std::filesystem::path path;
    float seconds, gain, pitch;
    bool loop;
};

Clip ReadClip(const std::filesystem::path& root, const StageAsset::Json& source)
{
    return {root / std::filesystem::u8path(source.at("file").get<std::string>()),
        source.at("seconds"), source.at("gain"), source.at("pitch"), source.at("loop")};
}

class Voice {
public:
    ~Voice()
    {
        if (loaded) {
            ma_sound_uninit(&sound);
        }
    }

    ma_sound sound{};
    bool loaded = false;
};
}

struct Audio::State {
    explicit State(bool silent)
    {
        auto config = ma_engine_config_init();
        config.listenerCount = 1;
        config.channels = 2;
        config.sampleRate = 48000;
        config.noDevice = silent;
        if (ma_engine_init(&config, &engine) != MA_SUCCESS) {
            std::cerr << "No audio output available. Gameplay will continue without sound.\n";
            return;
        }
        ready = true;
        musicReady = ma_sound_group_init(&engine, 0, nullptr, &musicGroup) == MA_SUCCESS;
        effectsReady = ma_sound_group_init(&engine, 0, nullptr, &effectsGroup) == MA_SUCCESS;
    }

    ~State()
    {
        music.reset();
        footsteps.reset();
        voices.clear();
        if (effectsReady) {
            ma_sound_group_uninit(&effectsGroup);
        }
        if (musicReady) {
            ma_sound_group_uninit(&musicGroup);
        }
        if (ready) {
            ma_engine_uninit(&engine);
        }
    }

    std::unique_ptr<Voice> Start(std::string_view name, bool bgm)
    {
        const auto entry = clips.find(name);
        if (entry == clips.end() || !(bgm ? musicReady : effectsReady)) {
            return {};
        }
        const auto& clip = entry->second;
        auto voice = std::make_unique<Voice>();
        const auto flags = MA_SOUND_FLAG_NO_SPATIALIZATION | (bgm ? MA_SOUND_FLAG_STREAM : MA_SOUND_FLAG_DECODE);
        if (ma_sound_init_from_file_w(&engine, clip.path.c_str(), flags,
            bgm ? &musicGroup : &effectsGroup, nullptr, &voice->sound) != MA_SUCCESS) {
            std::cerr << "Unable to decode sound " << name << '\n';
            return {};
        }
        voice->loaded = true;
        ma_sound_set_looping(&voice->sound, clip.loop);
        ma_sound_set_volume(&voice->sound, clip.gain);
        ma_sound_set_pitch(&voice->sound, clip.pitch);
        ma_sound_start(&voice->sound);
        return voice;
    }

    ma_engine engine{};
    ma_sound_group musicGroup{}, effectsGroup{};
    bool ready = false, musicReady = false, effectsReady = false, onMilk = false;
    std::map<std::string, Clip, std::less<>> clips;
    std::unique_ptr<Voice> music, footsteps;
    std::list<std::unique_ptr<Voice>> voices;
};

Audio::Audio(const std::filesystem::path& root, const StageAsset::Json& clips, bool silent)
    : state(std::make_unique<State>(silent))
{
    for (const auto& source : clips) {
        state->clips.emplace(source.at("name").get<std::string>(), ReadClip(root, source));
    }
    SetVolume(true, 0.5f);
    SetVolume(false, 0.5f);
}

Audio::~Audio() = default;

void Audio::RestartMusic()
{
    state->music.reset();
    state->music = state->Start("bgm", true);
}

void Audio::Play(std::string_view name)
{
    constexpr std::size_t queueLimit = 48;
    state->voices.remove_if([](const auto& voice) { return ma_sound_at_end(&voice->sound) != 0; });
    if (auto voice = state->Start(name, false)) {
        if (state->voices.size() >= queueLimit) {
            state->voices.pop_front();
        }
        state->voices.push_back(std::move(voice));
    }
}

void Audio::SetFootsteps(bool moving, bool milk)
{
    if (!moving) {
        state->footsteps.reset();
        return;
    }
    if (state->footsteps && state->onMilk == milk) {
        return;
    }
    state->footsteps.reset();
    state->onMilk = milk;
    state->footsteps = state->Start(milk ? "milk" : "walk", false);
}

void Audio::SetVolume(bool music, float slider)
{
    if (music ? state->musicReady : state->effectsReady) {
        ma_sound_group_set_volume(music ? &state->musicGroup : &state->effectsGroup, Gain(slider));
    }
}

void Audio::Verify(const std::filesystem::path& root, const StageAsset::Json& clips)
{
    for (const auto& source : clips) {
        const auto clip = ReadClip(root, source);
        ma_decoder decoder{};
        if (ma_decoder_init_file_w(clip.path.c_str(), nullptr, &decoder) != MA_SUCCESS) {
            throw std::runtime_error("Could not decode original clip: " + clip.path.u8string());
        }
        ma_uint64 frames = 0;
        const auto length = ma_decoder_get_length_in_pcm_frames(&decoder, &frames);
        const auto seconds = static_cast<double>(frames) / decoder.outputSampleRate;
        ma_decoder_uninit(&decoder);
        if (length != MA_SUCCESS || frames == 0 || std::abs(seconds - clip.seconds) > 0.12) {
            throw std::runtime_error("Mismatched original clip duration: " + clip.path.u8string());
        }
    }
    Audio audio(root, clips, true);
    audio.RestartMusic();
    audio.Play("button");
    audio.Play("jump");
    audio.SetFootsteps(true, false);
    if (!audio.state->music || !audio.state->footsteps || audio.state->voices.size() != 2 ||
        !ma_sound_is_looping(&audio.state->music->sound) ||
        std::abs(Gain(0.5f) - 0.1f) > 0.0001f || std::abs(Gain(0) - 0.0001f) > 0.000001f) {
        throw std::runtime_error("Stage 5 audio channels, overlapping voices, or slider mapping failed.");
    }
    audio.SetFootsteps(true, true);
    if (!audio.state->footsteps || !audio.state->onMilk || !ma_sound_is_looping(&audio.state->footsteps->sound)) {
        throw std::runtime_error("Stage 5 milk loop did not replace walking footsteps.");
    }
    std::array<float, 8192> pcm{};
    if (ma_engine_read_pcm_frames(&audio.state->engine, pcm.data(), pcm.size() / 2, nullptr) != MA_SUCCESS ||
        std::none_of(pcm.begin(), pcm.end(), [](float sample) { return std::abs(sample) > 0.00001f; })) {
        throw std::runtime_error("Stage 5 audio mix produced no PCM output.");
    }
    auto& milk = audio.state->footsteps->sound;
    ma_uint64 length = 0, cursor = 0;
    if (ma_sound_get_length_in_pcm_frames(&milk, &length) != MA_SUCCESS || length <= 256 ||
        ma_sound_seek_to_pcm_frame(&milk, length - 256) != MA_SUCCESS ||
        ma_engine_read_pcm_frames(&audio.state->engine, pcm.data(), pcm.size() / 2, nullptr) != MA_SUCCESS ||
        ma_sound_get_cursor_in_pcm_frames(&milk, &cursor) != MA_SUCCESS || cursor >= length - 256 ||
        !ma_sound_is_playing(&milk)) {
        throw std::runtime_error("Stage 5 milk loop did not wrap at the clip boundary.");
    }
    audio.SetVolume(true, 0.25f);
    audio.SetVolume(false, 0.75f);
    audio.RestartMusic();
    if (std::abs(ma_sound_group_get_volume(&audio.state->musicGroup) - Gain(0.25f)) > 0.0001f ||
        std::abs(ma_sound_group_get_volume(&audio.state->effectsGroup) - Gain(0.75f)) > 0.0001f) {
        throw std::runtime_error("Stage 5 volume settings did not survive a scene change.");
    }
    std::cout << "Decoded " << clips.size() << " original audio clips and verified loop wrapping, SFX overlap and persistent mixer gains.\n";
}
}
