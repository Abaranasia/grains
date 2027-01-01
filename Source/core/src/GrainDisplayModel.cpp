// SPDX-License-Identifier: AGPL-3.0-or-later
#include <grains/GrainDisplayModel.h>

namespace grains {

bool GrainDisplayModel::tick(const GrainSnapshot* fresh) noexcept
{
    scanChanged_ = false;
    if (fresh != nullptr) {
        const bool marks = shown_.count > 0 || fresh->count > 0;
        scanChanged_ = fresh->scanOffset != shown_.scanOffset || fresh->edgeMode != shown_.edgeMode
                       || fresh->scanActive != shown_.scanActive;
        shown_ = *fresh;
        idleTicks_ = 0;
        return marks || scanChanged_;
    }
    if (idleTicks_ < kStaleTicks) ++idleTicks_; // saturates: the count never overflows while idle
    if (idleTicks_ >= kStaleTicks) {
        const bool hadMarks = shown_.count > 0;
        const bool hadOffset = shown_.scanOffset != 0.0f || shown_.scanActive != 0;
        // Back to the anchor. The mode is cleared without a repaint of its own: at offset 0 every
        // fold leaves the position untouched.
        shown_.count = 0;
        shown_.scanOffset = 0.0f;
        shown_.edgeMode = ScanEdge::Wrap;
        shown_.scanActive = 0;
        scanChanged_ = hadOffset;
        return hadMarks || hadOffset;
    }
    return false;
}

void GrainDisplayModel::reset() noexcept
{
    shown_.count = 0;
    shown_.scanOffset = 0.0f;
    shown_.edgeMode = ScanEdge::Wrap;
    shown_.scanActive = 0;
    idleTicks_ = 0;
    scanChanged_ = false;
}

} // namespace grains
