#include "StageFourMotion.h"

#include <cmath>
#include <stdexcept>

namespace {
void Require(bool result)
{
    if (!result) {
        throw std::runtime_error("Cloth state timing, authored pins or range constraint failed.");
    }
}
}

int main()
{
    StageAsset::Geometry geometry;
    geometry.vertices = {{{0, 0, 0}, {}}, {{1, 0, 0}, {}}, {{0, 1, 0}, {}}};
    geometry.indices = {0, 1, 2};
    StageFour::Cloth cloth(geometry, {0, 0.1f, 0.2f}, 0.01f, 1, 0.1f, 2);
    cloth.Update(geometry.vertices, 1.0f / 60, {0, -100, 0}, true, false);
    Require(!cloth.Enabled() && cloth.RebuildFrames() == 0);
    cloth.Update(geometry.vertices, 1.0f / 60, {0, -100, 0}, false, false);
    Require(!cloth.Enabled() && cloth.RebuildFrames() == 2);
    cloth.Update(geometry.vertices, 1.0f / 60, {0, -100, 0}, false, false);
    Require(!cloth.Enabled() && cloth.RebuildFrames() == 1);
    for (int frame = 0; frame < 30; ++frame) {
        const auto deformed = cloth.Update(geometry.vertices, 1.0f / 60, {0, -100, 0}, false, false);
        Require(glm::distance(deformed[0].position, geometry.vertices[0].position) < 1e-6f);
        Require(glm::distance(deformed[1].position, geometry.vertices[1].position) <= 0.10001f);
    }
    Require(cloth.Enabled());
    cloth.Update(geometry.vertices, 1.0f / 60, {0, -100, 0}, false, true);
    Require(!cloth.Enabled());
}
