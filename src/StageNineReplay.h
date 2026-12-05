#pragma once

#include "StageAsset.h"

namespace StageNine {
void RunReplay(const StageAsset::ContentSource& content, const StageAsset::Json& scene, std::ostream& trace);
}
