#pragma once

#include <glm/vec2.hpp>
#include <glm/vec4.hpp>

#include <string>

namespace StageTen {
enum class Primitive { Rectangle, Circle, Ring, Arrow };

struct Sprite {
    std::string file;
    glm::vec2 origin{}, size{1, 1};
    glm::vec4 tint{1};
    Primitive primitive = Primitive::Rectangle;
};

inline constexpr glm::vec2 moveCenter{0.115f, 0.18f}, jumpCenter{0.885f, 0.18f};
inline constexpr glm::vec2 moveRadius{0.069f, 0.1226667f}, jumpRadius{0.060f, 0.1066667f};
}
