#include "StageFourMotion.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <map>
#include <set>
#include <stdexcept>

namespace StageFour {
Cloth::Cloth(const StageAsset::Geometry& rest, const std::vector<float>& limits, float damping,
    float stretching, float bending, int rebuildFrames)
    : indices(rest.indices), damping(std::clamp(damping, 0.0f, 1.0f)), rebuild(rebuildFrames)
{
    if (rest.vertices.size() != limits.size()) {
        throw std::runtime_error("Cloth coefficient count does not match the player mesh.");
    }
    std::map<std::array<long, 3>, std::size_t> welded;
    for (std::size_t index = 0; index < limits.size(); ++index) {
        const auto position = rest.vertices[index].position;
        const std::array<long, 3> key{std::lround(position.x * 100000), std::lround(position.y * 100000),
            std::lround(position.z * 100000)};
        const auto result = welded.emplace(key, points.size());
        if (result.second) {
            points.push_back({index, limits[index]});
        } else {
            auto& point = points[result.first->second];
            point.limit = std::min(point.limit, limits[index]);
        }
        groups.push_back(result.first->second);
    }
    std::map<std::pair<std::size_t, std::size_t>, std::size_t> triangleEdges;
    std::set<std::pair<std::size_t, std::size_t>> bendEdges;
    for (std::size_t index = 0; index + 2 < indices.size(); index += 3) {
        for (std::size_t corner = 0; corner < 3; ++corner) {
            const auto a = groups.at(indices.at(index + corner));
            const auto b = groups.at(indices.at(index + (corner + 1) % 3));
            const auto other = groups.at(indices.at(index + (corner + 2) % 3));
            if (a == b) {
                continue;
            }
            const auto inserted = triangleEdges.emplace(std::make_pair(std::min(a, b), std::max(a, b)), other);
            if (inserted.second) {
                edges.push_back({a, b, stretching});
            } else {
                const auto opposite = inserted.first->second;
                if (opposite != other && bendEdges.emplace(std::min(opposite, other), std::max(opposite, other)).second) {
                    edges.push_back({opposite, other, bending});
                }
            }
        }
    }
}

void Cloth::ClearMotion()
{
    for (auto& point : points) {
        point.offset = point.previous = glm::vec3(0);
    }
}

void Cloth::Reset()
{
    wasScaling = wasFailed = false;
    remaining = 0;
    ClearMotion();
}

std::vector<StageAsset::Vertex> Cloth::Update(const std::vector<StageAsset::Vertex>& pose,
    float seconds, glm::vec3 acceleration, bool scaling, bool failed)
{
    if (scaling || failed) {
        wasScaling = scaling;
        wasFailed = failed;
        remaining = 0;
        ClearMotion();
        return pose;
    }
    if (wasScaling) {
        wasScaling = false;
        remaining = rebuild;
        ClearMotion();
        return pose;
    }
    if (remaining > 0) {
        --remaining;
        if (remaining > 0) {
            return pose;
        }
    }
    const float delta = std::clamp(seconds, 0.0f, 1.0f / 30);
    for (auto& point : points) {
        point.target = pose.at(point.vertex).position;
        if (point.limit > 0 && delta > 0) {
            const auto velocity = (point.offset - point.previous) * (1 - damping);
            point.previous = point.offset;
            point.offset += velocity + acceleration * delta * delta;
        }
    }
    for (int iteration = 0; iteration < 3; ++iteration) {
        for (const auto& edge : edges) {
            auto& first = points[edge.first];
            auto& second = points[edge.second];
            const float weight = static_cast<float>(first.limit > 0) + static_cast<float>(second.limit > 0);
            const auto difference = (second.target + second.offset) - (first.target + first.offset);
            const float current = glm::length(difference);
            if (weight <= 0 || current <= 1e-7f) {
                continue;
            }
            const float target = glm::distance(second.target, first.target);
            const auto correction = difference * ((current - target) / (current * weight) * edge.stiffness);
            if (first.limit > 0) {
                first.offset += correction;
            }
            if (second.limit > 0) {
                second.offset -= correction;
            }
        }
        for (auto& point : points) {
            const float distance = glm::length(point.offset);
            if (distance > point.limit) {
                point.offset *= point.limit / distance;
            }
        }
    }
    auto result = pose;
    for (std::size_t index = 0; index < result.size(); ++index) {
        result[index].position += points[groups[index]].offset;
    }
    std::vector<glm::vec3> normalSums(points.size(), glm::vec3(0));
    for (std::size_t index = 0; index + 2 < indices.size(); index += 3) {
        const auto a = indices[index], b = indices[index + 1], c = indices[index + 2];
        const auto normal = glm::cross(result[b].position - result[a].position, result[c].position - result[a].position);
        normalSums[groups[a]] += normal;
        normalSums[groups[b]] += normal;
        normalSums[groups[c]] += normal;
    }
    for (std::size_t index = 0; index < result.size(); ++index) {
        const auto normal = normalSums[groups[index]];
        if (glm::dot(normal, normal) > 1e-10f) {
            result[index].normal = glm::normalize(glm::dot(normal, pose[index].normal) < 0 ? -normal : normal);
        }
    }
    return result;
}
}
