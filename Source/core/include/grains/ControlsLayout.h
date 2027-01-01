// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <grains/ParamSpec.h>

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <string>
#include <string_view>

namespace grains::controls {

// The controls panel as data (R-CP-1..3): which row shows which parameter, in which group and column. JUCE-free,
// so the table, its geometry and its text are tested without a UI. The predicates take the table as an argument
// so tests can pass deliberately broken tables; the real one is checked by the static_asserts below.

enum class RowKind : std::uint8_t { Fader, Segmented };
enum class Column : std::uint8_t { Left, Right };
enum class Group : std::uint8_t { Grain, Pitch, Scan, Space, Filter, Count };

inline constexpr std::size_t kGroupCount = static_cast<std::size_t>(Group::Count);

struct GroupInfo {
    const char* title;
    Column column;
};

// Indexed by Group.
inline constexpr std::array<GroupInfo, kGroupCount> kGroups{{
    {"Grain", Column::Left},
    {"Pitch", Column::Left},
    {"Scan", Column::Right},
    {"Space and out", Column::Right},
    {"Filter", Column::Right},
}};

struct Row {
    params::Id id = params::Id::GrainSize;
    Group group = Group::Grain;
    RowKind kind = RowKind::Fader;
    const char* label = "";
    const char* const* segments = nullptr; // Segmented rows: one short label per ParamSpec choice
    int segmentCount = 0;
};

namespace detail {
// Unsized, so the count follows the initialiser; kindsMatch then catches a choice added to ParamSpec.
inline constexpr const char* kScanEdgeSegments[] = {"Wrap", "Ping-pong"};
inline constexpr const char* kFilterTypeSegments[] = {"Off", "Low", "High", "Band"};
inline constexpr const char* kInterpolationSegments[] = {"Linear", "Hermite"};
inline constexpr int kInterpolationSegmentCount = static_cast<int>(std::size(kInterpolationSegments));
inline constexpr const char* kTransportModeSegments[] = {"Manual", "Host"};
inline constexpr int kTransportModeSegmentCount = static_cast<int>(std::size(kTransportModeSegments));
inline constexpr int kScanEdgeSegmentCount = static_cast<int>(std::size(kScanEdgeSegments));
inline constexpr int kFilterTypeSegmentCount = static_cast<int>(std::size(kFilterTypeSegments));
} // namespace detail

using params::Id;

// Table order is layout order: the left column's groups, then the right column's (R-CP-2).
inline constexpr std::array<Row, params::kCount> kRows{{
    {Id::GrainSize, Group::Grain, RowKind::Fader, "Grain Size"},
    {Id::Density, Group::Grain, RowKind::Fader, "Density"},
    {Id::Position, Group::Grain, RowKind::Fader, "Position"},
    {Id::PositionJitter, Group::Grain, RowKind::Fader, "Position Jitter"},
    {Id::TimingJitter, Group::Grain, RowKind::Fader, "Timing Jitter"},
    {Id::TransportMode, Group::Grain, RowKind::Segmented, "Transport", detail::kTransportModeSegments,
     detail::kTransportModeSegmentCount},
    {Id::Pitch, Group::Pitch, RowKind::Fader, "Pitch"},
    {Id::PitchJitter, Group::Pitch, RowKind::Fader, "Pitch Jitter"},
    {Id::Interpolation, Group::Pitch, RowKind::Segmented, "Interpolation", detail::kInterpolationSegments,
     detail::kInterpolationSegmentCount},
    {Id::Scan, Group::Scan, RowKind::Fader, "Scan"},
    {Id::ScanEdge, Group::Scan, RowKind::Segmented, "Scan Edge", detail::kScanEdgeSegments,
     detail::kScanEdgeSegmentCount},
    {Id::PanSpread, Group::Space, RowKind::Fader, "Pan Spread"},
    {Id::Gain, Group::Space, RowKind::Fader, "Gain"},
    {Id::FilterType, Group::Filter, RowKind::Segmented, "Type", detail::kFilterTypeSegments,
     detail::kFilterTypeSegmentCount},
    {Id::FilterCutoff, Group::Filter, RowKind::Fader, "Cutoff"},
    {Id::FilterResonance, Group::Filter, RowKind::Fader, "Resonance"},
}};

// Every params::Id exactly once and no other row.
template <std::size_t N>
constexpr bool isComplete(const std::array<Row, N>& rows) noexcept
{
    if (N != static_cast<std::size_t>(params::kCount)) return false;
    std::array<int, params::kCount> seen{};
    for (const auto& r : rows) {
        const int i = static_cast<int>(r.id);
        if (i < 0 || i >= params::kCount) return false;
        ++seen[static_cast<std::size_t>(i)];
    }
    for (const int n : seen)
        if (n != 1) return false;
    return true;
}

// Segmented exactly for the choice parameters, with one non-null label per ParamSpec choice; no segments on a Fader.
template <std::size_t N>
constexpr bool kindsMatch(const std::array<Row, N>& rows) noexcept
{
    for (const auto& r : rows) {
        const int i = static_cast<int>(r.id);
        if (i < 0 || i >= params::kCount) return false;
        const int choices = params::kSpecs[static_cast<std::size_t>(i)].choices;
        if (r.kind == RowKind::Fader) {
            if (choices != 0 || r.segmentCount != 0) return false;
        } else {
            if (choices <= 0 || r.segmentCount != choices || r.segments == nullptr) return false;
            for (int s = 0; s < r.segmentCount; ++s)
                if (r.segments[s] == nullptr) return false;
        }
    }
    return true;
}

// The group index never decreases (so each group is contiguous) and neither does the column (the left
// column's groups come first).
template <std::size_t N>
constexpr bool groupsOrdered(const std::array<Row, N>& rows) noexcept
{
    for (std::size_t i = 0; i < N; ++i) {
        const auto g = static_cast<std::size_t>(rows[i].group);
        if (g >= kGroupCount) return false;
        if (i == 0) continue;
        const auto prev = static_cast<std::size_t>(rows[i - 1].group);
        if (g < prev) return false;
        if (kGroups[g].column < kGroups[prev].column) return false;
    }
    return true;
}

// ---- Value text (R-CP-5): display only, never wired into the host-visible parameter strings ----

namespace detail {

// `v` rounded to `decimals` places as text. Digits come from llround and integer output, not snprintf: a host
// may switch the C locale (decimal comma). The sign is written only when the rounded integer is non-zero, so a
// value that rounds to zero never shows "-0.00".
inline std::string fixed(double v, int decimals)
{
    long long scale = 1;
    for (int i = 0; i < decimals; ++i) scale *= 10;
    const long long n = std::llround(std::fabs(v) * static_cast<double>(scale));
    std::string out = (v < 0.0 && n != 0) ? "-" : "";
    out += std::to_string(n / scale);
    if (decimals > 0) {
        const std::string frac = std::to_string(n % scale);
        out += '.';
        out.append(static_cast<std::size_t>(decimals) - frac.size(), '0');
        out += frac;
    }
    return out;
}

inline bool isUnit(const params::Spec& s, const char* unit) noexcept
{
    return std::string_view(s.unit) == unit;
}

} // namespace detail

// A continuous parameter's value as text. Non-finite input reads as the default, anything else is clamped to the
// range first. Decimals are fixed per unit (ms and gr/s one, st, len/s and unitless two), so the text never
// jumps. Hz is whole below 1 kHz; the unit is chosen after rounding, so 999.6 reads "1.00 kHz", never "1000 Hz".
inline std::string formatValue(const params::Spec& s, float value)
{
    float v = std::isfinite(value) ? value : s.def;
    v = v < s.min ? s.min : (v > s.max ? s.max : v);
    const double d = static_cast<double>(v);
    if (detail::isUnit(s, "Hz")) {
        if (std::llround(d) >= 1000) return detail::fixed(d / 1000.0, 2) + " kHz";
        return detail::fixed(d, 0) + " Hz";
    }
    const int decimals = (detail::isUnit(s, "ms") || detail::isUnit(s, "gr/s")) ? 1 : 2;
    std::string text = detail::fixed(d, decimals);
    if (s.unit[0] != '\0') text += std::string(" ") + s.unit;
    return text;
}

// ---- Choice rows (R-CP-3, R-CP-5, R-CP-6) ----

// The segment a choice value selects: the nearest index, clamped to the last segment; a non-finite value
// selects the default's. 0 for a parameter that is not a choice.
inline int segmentIndex(const params::Spec& s, float value) noexcept
{
    if (s.choices <= 0) return 0;
    const float v = std::isfinite(value) ? value : s.def;
    const long index = std::lround(v);
    if (index < 0) return 0;
    return index >= s.choices ? s.choices - 1 : static_cast<int>(index);
}

// The text beside a control: a choice's short label ("Low", not "Lowpass") or the formatted value.
inline std::string valueText(params::Id id, float value)
{
    const auto& spec = params::kSpecs[static_cast<std::size_t>(id)];
    if (spec.choices > 0)
        for (const auto& row : kRows)
            if (row.id == id && row.segments != nullptr) return row.segments[segmentIndex(spec, value)];
    return formatValue(spec, value);
}

static_assert(isComplete(kRows), "every params::Id needs exactly one row in kRows");
static_assert(kindsMatch(kRows), "kRows kinds and segment counts must follow ParamSpec choices");
static_assert(groupsOrdered(kRows), "kRows must list each group contiguously, left column first");

// ---- Geometry (R-CP-4): integer pixels, every rectangle from the table ----

struct Rect {
    int x = 0, y = 0, w = 0, h = 0;
    constexpr bool operator==(const Rect& o) const noexcept { return x == o.x && y == o.y && w == o.w && h == o.h; }
};

// The one place to tune sizes; font metrics differ per platform.
struct Metrics {
    int rowHeight = 24;
    int rowGap = 4; // between two rows of a group; a header sits directly above its first row
    int headerHeight = 24;
    int groupGap = 12; // between two groups of a column
    int paddingX = 16;
    int paddingY = 12;
    int columnGap = 24;
    int labelWidth = 92;
    int valueWidth = 62;
    int innerGap = 8; // between label, control and value
};

template <std::size_t N>
struct Layout {
    std::array<Rect, N> rows{};                 // indexed like the table
    std::array<Rect, kGroupCount> headers{};    // indexed by Group; a group with no rows stays empty
    int height = 0;                             // the taller column plus the vertical padding
};

namespace detail {
constexpr int nonNegative(int v) noexcept { return v < 0 ? 0 : v; }
} // namespace detail

// Two equal columns inside the padding; each column is a stack of groups (header, then its rows) in table order.
// Widths never go below 0.
template <std::size_t N>
constexpr Layout<N> computeLayout(const std::array<Row, N>& rows, int panelWidth, const Metrics& m = {}) noexcept
{
    Layout<N> out{};
    const int colWidth = detail::nonNegative((panelWidth - 2 * m.paddingX - m.columnGap) / 2);
    const int colX[2] = {m.paddingX, m.paddingX + colWidth + m.columnGap};
    int cursor[2] = {m.paddingY, m.paddingY};
    bool started[2] = {false, false};

    for (std::size_t g = 0; g < kGroupCount; ++g) {
        const auto col = static_cast<std::size_t>(kGroups[g].column);
        bool any = false;
        int placed = 0;
        for (std::size_t i = 0; i < N; ++i) {
            if (static_cast<std::size_t>(rows[i].group) != g) continue;
            if (!any) {
                any = true;
                if (started[col]) cursor[col] += m.groupGap;
                started[col] = true;
                out.headers[g] = {colX[col], cursor[col], colWidth, m.headerHeight};
                cursor[col] += m.headerHeight;
            }
            if (placed > 0) cursor[col] += m.rowGap;
            out.rows[i] = {colX[col], cursor[col], colWidth, m.rowHeight};
            cursor[col] += m.rowHeight;
            ++placed;
        }
    }
    const int tallest = cursor[0] > cursor[1] ? cursor[0] : cursor[1];
    out.height = tallest + m.paddingY;
    return out;
}

// Label, control and value of one row, relative to the row's own origin. A Segmented row has no value column:
// its control takes the space.
struct RowParts {
    Rect label, control, value;
};

constexpr RowParts splitRow(int rowWidth, RowKind kind, const Metrics& m = {}) noexcept
{
    RowParts p;
    p.label = {0, 0, m.labelWidth, m.rowHeight};
    const int controlX = m.labelWidth + m.innerGap;
    if (kind == RowKind::Fader) {
        const int controlW = detail::nonNegative(rowWidth - controlX - m.innerGap - m.valueWidth);
        p.control = {controlX, 0, controlW, m.rowHeight};
        p.value = {controlX + controlW + m.innerGap, 0, m.valueWidth, m.rowHeight};
    } else {
        p.control = {controlX, 0, detail::nonNegative(rowWidth - controlX), m.rowHeight};
    }
    return p;
}

// Segment `index` of `count` across `control`. Edges sit at w * i / count, so the segments tile the control
// with no gap or overlap, whatever the width.
constexpr Rect segmentRect(Rect control, int index, int count) noexcept
{
    if (count <= 0 || index < 0 || index >= count) return {};
    const int left = control.x + control.w * index / count;
    const int right = control.x + control.w * (index + 1) / count;
    return {left, control.y, right - left, control.h};
}

inline constexpr int kPanelWidth = 760;
inline constexpr auto kLayout = computeLayout(kRows, kPanelWidth);

} // namespace grains::controls
