// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <cstdint>

namespace grains {

// Who decides Play and Stop. Saved as a choice index in host state: never reorder.
enum class TransportMode : std::uint8_t { Manual, Host };

namespace transport {

// True when the host, not the Play and Stop buttons, decides.
constexpr bool hostControls(TransportMode mode, bool hostInfoAvailable) noexcept
{
    return mode == TransportMode::Host && hostInfoAvailable;
}

// The Play/Stop request for the transport gate, evaluated once per block. Host mode without host info
// falls back to the buttons, so a host that supplies no playhead never leaves the plugin silent and stuck.
constexpr bool effectivePlaying(TransportMode mode, bool hostInfoAvailable, bool hostPlaying, bool userPlaying) noexcept
{
    return hostControls(mode, hostInfoAvailable) ? hostPlaying : userPlaying;
}

} // namespace transport
} // namespace grains
