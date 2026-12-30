// SPDX-License-Identifier: AGPL-3.0-or-later
#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <grains/ControlsLayout.h>

#include <algorithm>
#include <array>
#include <clocale>
#include <cstddef>
#include <limits>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace c = grains::controls;
namespace p = grains::params;

namespace {

constexpr float kNaN = std::numeric_limits<float>::quiet_NaN();
constexpr float kInf = std::numeric_limits<float>::infinity();

constexpr std::size_t idx(p::Id id) { return static_cast<std::size_t>(id); }

// The real table resized to N rows: the first min(N, kCount) rows, then copies of row 0.
template <std::size_t N>
std::array<c::Row, N> resized()
{
    std::array<c::Row, N> a{};
    for (std::size_t i = 0; i < N; ++i) a[i] = c::kRows[i < c::kRows.size() ? i : 0];
    return a;
}

std::string label(const c::Row& r) { return r.label; }

// Row ids of one group, in table order.
std::vector<p::Id> idsOf(c::Group g)
{
    std::vector<p::Id> out;
    for (const auto& r : c::kRows)
        if (r.group == g) out.push_back(r.id);
    return out;
}

int rowsInColumn(c::Column col)
{
    int n = 0;
    for (const auto& r : c::kRows)
        if (c::kGroups[static_cast<std::size_t>(r.group)].column == col) ++n;
    return n;
}

} // namespace

// R-CP-1
TEST_CASE("every params::Id appears exactly once in kRows", "[controls_layout]")
{
    CHECK(c::kRows.size() == 16);
    CHECK(c::kRows.size() == static_cast<std::size_t>(p::kCount));
    std::array<int, p::kCount> seen{};
    for (const auto& r : c::kRows) ++seen[idx(r.id)];
    for (int i = 0; i < p::kCount; ++i) {
        INFO("id " << i);
        CHECK(seen[static_cast<std::size_t>(i)] == 1);
    }
    CHECK(c::isComplete(c::kRows));
}

TEST_CASE("isComplete fails on a duplicate, a missing id and an extra row", "[controls_layout]")
{
    auto dup = c::kRows; // one id repeated, and so another one missing
    dup[1].id = dup[0].id;
    CHECK_FALSE(c::isComplete(dup));

    CHECK_FALSE(c::isComplete(resized<15>())); // a row removed: the last id is missing
    CHECK_FALSE(c::isComplete(resized<17>())); // an extra row: the id of row 0 twice
    CHECK(c::isComplete(resized<16>()));       // control: the unmodified table passes
}

// R-CP-2
TEST_CASE("kRows order, group and column match Layout B", "[controls_layout]")
{
    using I = p::Id;
    using G = c::Group;
    CHECK(idsOf(G::Grain) ==
          std::vector<I>{I::GrainSize, I::Density, I::Position, I::PositionJitter, I::TimingJitter, I::TransportMode});
    CHECK(c::kRows[5].id == I::TransportMode); // last in Grain, directly after Timing Jitter
    CHECK(idsOf(G::Pitch) == std::vector<I>{I::Pitch, I::PitchJitter, I::Interpolation});
    CHECK(c::kRows[8].id == I::Interpolation); // directly after Pitch Jitter
    CHECK(c::kRows[7].id == I::PitchJitter);
    CHECK(idsOf(G::Scan) == std::vector<I>{I::Scan, I::ScanEdge});
    CHECK(idsOf(G::Space) == std::vector<I>{I::PanSpread, I::Gain});
    CHECK(idsOf(G::Filter) == std::vector<I>{I::FilterType, I::FilterCutoff, I::FilterResonance});

    CHECK(c::kGroups[static_cast<std::size_t>(G::Grain)].column == c::Column::Left);
    CHECK(c::kGroups[static_cast<std::size_t>(G::Pitch)].column == c::Column::Left);
    CHECK(c::kGroups[static_cast<std::size_t>(G::Scan)].column == c::Column::Right);
    CHECK(c::kGroups[static_cast<std::size_t>(G::Space)].column == c::Column::Right);
    CHECK(c::kGroups[static_cast<std::size_t>(G::Filter)].column == c::Column::Right);

    CHECK(rowsInColumn(c::Column::Left) == 9);
    CHECK(rowsInColumn(c::Column::Right) == 7);
    CHECK(c::groupsOrdered(c::kRows));
    CHECK(std::string(c::kGroups[static_cast<std::size_t>(G::Space)].title) == "Space and out");
}

TEST_CASE("groupsOrdered fails when a group's rows are not contiguous or sit in another column", "[controls_layout]")
{
    auto split = c::kRows; // Grain, Grain, Pitch, Grain...: Grain is no longer contiguous
    split[2].group = c::Group::Pitch;
    CHECK_FALSE(c::groupsOrdered(split));

    auto swapped = c::kRows; // a Right-column row before the Left column rows
    std::swap(swapped[0], swapped[15]);
    CHECK_FALSE(c::groupsOrdered(swapped));

    auto reversed = c::kRows; // groups out of order: Pitch rows before the Grain rows (row 6 is the first Pitch row)
    std::swap(reversed[0], reversed[6]);
    CHECK_FALSE(c::groupsOrdered(reversed));
    CHECK(c::groupsOrdered(c::kRows)); // control
}

// R-CP-3
TEST_CASE("transportMode, interpolation, scanEdge and filterType are Segmented, the other 12 are Fader",
          "[controls_layout]")
{
    int segmented = 0;
    int faders = 0;
    for (const auto& r : c::kRows) {
        const bool choice = r.id == p::Id::TransportMode || r.id == p::Id::Interpolation ||
                            r.id == p::Id::ScanEdge || r.id == p::Id::FilterType;
        CHECK((r.kind == c::RowKind::Segmented) == choice);
        (r.kind == c::RowKind::Segmented ? segmented : faders)++;
    }
    CHECK(segmented == 4);
    CHECK(faders == 12);
    CHECK(c::kindsMatch(c::kRows));
}

TEST_CASE("kindsMatch fails when a choice spec is a Fader or a continuous spec is Segmented", "[controls_layout]")
{
    auto choiceAsFader = c::kRows;
    for (auto& r : choiceAsFader)
        if (r.id == p::Id::FilterType) r.kind = c::RowKind::Fader;
    CHECK_FALSE(c::kindsMatch(choiceAsFader));

    auto continuousAsSegmented = c::kRows;
    for (auto& r : continuousAsSegmented)
        if (r.id == p::Id::Gain) r.kind = c::RowKind::Segmented;
    CHECK_FALSE(c::kindsMatch(continuousAsSegmented));

    auto wrongCount = c::kRows; // one segment fewer than ParamSpec has choices
    for (auto& r : wrongCount)
        if (r.id == p::Id::FilterType) --r.segmentCount;
    CHECK_FALSE(c::kindsMatch(wrongCount));
    CHECK(c::kindsMatch(c::kRows)); // control
}

TEST_CASE("row labels are present, short and in the specified order", "[controls_layout]")
{
    const std::array<std::string_view, 16> expected{"Grain Size", "Density",   "Position", "Position Jitter", "Timing Jitter",
                                                    "Transport",  "Pitch",     "Pitch Jitter", "Interpolation", "Scan",
                                                    "Scan Edge",  "Pan Spread", "Gain",      "Type",     "Cutoff",
                                                    "Resonance"};
    for (std::size_t i = 0; i < expected.size(); ++i) {
        INFO("row " << i);
        CHECK(label(c::kRows[i]) == expected[i]);
        CHECK(!label(c::kRows[i]).empty());
        CHECK(label(c::kRows[i]).size() <= 16);
    }
}

TEST_CASE("segment labels are Wrap/Ping-pong, Off/Low/High/Band, Linear/Hermite and Manual/Host; segmentCount equals "
          "Spec::choices",
          "[controls_layout]")
{
    const c::Row* scanEdge = nullptr;
    const c::Row* filterType = nullptr;
    const c::Row* interpolation = nullptr;
    const c::Row* transport = nullptr;
    for (const auto& r : c::kRows) {
        if (r.id == p::Id::ScanEdge) scanEdge = &r;
        if (r.id == p::Id::FilterType) filterType = &r;
        if (r.id == p::Id::Interpolation) interpolation = &r;
        if (r.id == p::Id::TransportMode) transport = &r;
    }
    REQUIRE(scanEdge != nullptr);
    REQUIRE(filterType != nullptr);
    REQUIRE(interpolation != nullptr);
    REQUIRE(transport != nullptr);
    CHECK(transport->segmentCount == p::kSpecs[idx(p::Id::TransportMode)].choices);
    REQUIRE(transport->segmentCount == 2);
    CHECK(std::string(transport->segments[0]) == "Manual");
    CHECK(std::string(transport->segments[1]) == "Host");
    CHECK(interpolation->segmentCount == p::kSpecs[idx(p::Id::Interpolation)].choices);
    REQUIRE(interpolation->segmentCount == 2);
    CHECK(std::string(interpolation->segments[0]) == "Linear");
    CHECK(std::string(interpolation->segments[1]) == "Hermite");
    CHECK(scanEdge->segmentCount == p::kSpecs[idx(p::Id::ScanEdge)].choices);
    CHECK(filterType->segmentCount == p::kSpecs[idx(p::Id::FilterType)].choices);
    REQUIRE(scanEdge->segmentCount == 2);
    REQUIRE(filterType->segmentCount == 4);
    CHECK(std::string(scanEdge->segments[0]) == "Wrap");
    CHECK(std::string(scanEdge->segments[1]) == "Ping-pong");
    CHECK(std::string(filterType->segments[0]) == "Off");
    CHECK(std::string(filterType->segments[1]) == "Low");
    CHECK(std::string(filterType->segments[2]) == "High");
    CHECK(std::string(filterType->segments[3]) == "Band");
}

// ---- R-CP-4 row geometry ----

namespace {

bool intersects(const c::Rect& a, const c::Rect& b)
{
    return a.x < b.x + b.w && b.x < a.x + a.w && a.y < b.y + b.h && b.y < a.y + a.h;
}

bool inside(const c::Rect& r, int w, int h)
{
    return r.x >= 0 && r.y >= 0 && r.w > 0 && r.h > 0 && r.x + r.w <= w && r.y + r.h <= h;
}

// Headers and rows of one column, top to bottom in table order.
std::vector<c::Rect> columnRects(const c::Layout<p::kCount>& l, c::Column col)
{
    std::vector<c::Rect> out;
    bool first = true;
    c::Group prev = c::Group::Grain;
    for (std::size_t i = 0; i < c::kRows.size(); ++i) {
        const auto g = c::kRows[i].group;
        if (c::kGroups[static_cast<std::size_t>(g)].column != col) continue;
        if (first || g != prev) out.push_back(l.headers[static_cast<std::size_t>(g)]);
        out.push_back(l.rows[i]);
        prev = g;
        first = false;
    }
    return out;
}

// A table with one extra row (a copy of row 0) inserted at `at`, in group `g`.
template <std::size_t N>
std::array<c::Row, N + 1> withExtraRow(const std::array<c::Row, N>& source, std::size_t at, c::Group g)
{
    std::array<c::Row, N + 1> a{};
    for (std::size_t i = 0, src = 0; i < a.size(); ++i) {
        if (i == at) {
            a[i] = source[0];
            a[i].group = g;
        } else {
            a[i] = source[src++];
        }
    }
    return a;
}

} // namespace

TEST_CASE("kLayout: columns are equal width 352 at x 16 and 392, panel width 760", "[controls_layout]")
{
    CHECK(c::kPanelWidth == 760);
    const auto& l = c::kLayout;
    const auto& grainHeader = l.headers[static_cast<std::size_t>(c::Group::Grain)];
    const auto& scanHeader = l.headers[static_cast<std::size_t>(c::Group::Scan)];
    CHECK(grainHeader == c::Rect{16, 12, 352, 24});
    CHECK(scanHeader == c::Rect{392, 12, 352, 24});
    CHECK(grainHeader.w == scanHeader.w);
    CHECK(scanHeader.x - (grainHeader.x + grainHeader.w) == 24); // the column gap
    CHECK(760 - (scanHeader.x + scanHeader.w) == 16);            // the right padding

    // Triangulate at another width: the columns follow the panel width and stay equal.
    const auto narrow = c::computeLayout(c::kRows, 600);
    const auto& a = narrow.headers[static_cast<std::size_t>(c::Group::Grain)];
    const auto& b = narrow.headers[static_cast<std::size_t>(c::Group::Scan)];
    CHECK(a.w == 272);
    CHECK(b.w == 272);
    CHECK(b.x == 312);
}

TEST_CASE("computeLayout is deterministic: the same input twice gives identical integer geometry", "[controls_layout]")
{
    for (const int width : {760, 600, 1000}) {
        INFO("width=" << width);
        const auto first = c::computeLayout(c::kRows, width);
        const auto second = c::computeLayout(c::kRows, width);
        CHECK(first.height == second.height);
        CHECK(first.headers == second.headers);
        CHECK(first.rows == second.rows);
    }
    CHECK(c::computeLayout(c::kRows, 760).rows == c::kLayout.rows); // the compile-time layout is the same result
}

TEST_CASE("stack heights: left 304, right 280, panel height 328", "[controls_layout]")
{
    const auto& l = c::kLayout;
    const auto bottom = [&](c::Column col) {
        int b = 0;
        for (const auto& r : columnRects(l, col)) b = std::max(b, r.y + r.h);
        return b;
    };
    CHECK(bottom(c::Column::Left) == 12 + 304);
    CHECK(bottom(c::Column::Right) == 12 + 280);
    CHECK(l.height == 328);

    CHECK(l.rows[0] == c::Rect{16, 36, 352, 24});                                         // Grain Size, under its header
    CHECK(l.rows[4] == c::Rect{16, 148, 352, 24});                                        // Timing Jitter, 4 rows of 28
    CHECK(l.rows[5] == c::Rect{16, 176, 352, 24});                                        // Transport, the last Grain row
    CHECK(l.headers[static_cast<std::size_t>(c::Group::Pitch)] == c::Rect{16, 212, 352, 24}); // 12 + 188 + 12
    CHECK(l.headers[static_cast<std::size_t>(c::Group::Filter)] == c::Rect{392, 188, 352, 24});
    CHECK(l.rows[8] == c::Rect{16, 292, 352, 24});  // Interpolation, under Pitch Jitter: 212 + 24 + 2 * 28
    CHECK(l.rows[15] == c::Rect{392, 268, 352, 24}); // Resonance, the last row: 188 + 24 + 2 * 28
}

TEST_CASE("no two rows or headers overlap and all rects stay inside the panel", "[controls_layout]")
{
    const auto& l = c::kLayout;
    std::vector<c::Rect> all(l.headers.begin(), l.headers.end());
    all.insert(all.end(), l.rows.begin(), l.rows.end());
    REQUIRE(all.size() == 5 + 16);
    int overlaps = 0;
    int outside = 0;
    for (std::size_t i = 0; i < all.size(); ++i) {
        if (!inside(all[i], c::kPanelWidth, l.height)) ++outside;
        for (std::size_t j = i + 1; j < all.size(); ++j)
            if (intersects(all[i], all[j])) ++overlaps;
    }
    CHECK(overlaps == 0);
    CHECK(outside == 0);

    for (const auto col : {c::Column::Left, c::Column::Right}) {
        const auto rects = columnRects(l, col);
        REQUIRE(rects.size() == (col == c::Column::Left ? 9u + 2u : 7u + 3u)); // the rows plus the group headers
        for (std::size_t i = 1; i < rects.size(); ++i) CHECK(rects[i].y >= rects[i - 1].y + rects[i - 1].h);
    }
}

// The taller column drives the height; a row added to the shorter column adds nothing until it overtakes.
TEST_CASE("the taller column drives the panel height", "[controls_layout]")
{
    const auto stackBottoms = [](const auto& rows) {
        const auto layout = c::computeLayout(rows, c::kPanelWidth);
        int left = 0;
        int right = 0;
        for (std::size_t i = 0; i < rows.size(); ++i) {
            const bool isLeft = c::kGroups[static_cast<std::size_t>(rows[i].group)].column == c::Column::Left;
            (isLeft ? left : right) = std::max(isLeft ? left : right, layout.rows[i].y + layout.rows[i].h);
        }
        return std::array<int, 3>{left, right, layout.height};
    };

    // The left column (304) is the taller of the two, so it drives the height; the right one (280) has slack.
    CHECK(stackBottoms(c::kRows) == std::array<int, 3>{12 + 304, 12 + 280, 328});

    const auto filterRow = withExtraRow(c::kRows, p::kCount, c::Group::Filter); // right grows by 28 and overtakes (+4)
    CHECK(stackBottoms(filterRow) == std::array<int, 3>{12 + 304, 12 + 308, 332});

    const auto pitchRow = withExtraRow(c::kRows, 9, c::Group::Pitch); // left grows by 28 and drives the height
    CHECK(stackBottoms(pitchRow) == std::array<int, 3>{12 + 332, 12 + 280, 356});

    const auto both = withExtraRow(filterRow, 9, c::Group::Pitch); // the Filter row adds nothing: left is still taller
    CHECK(stackBottoms(both) == std::array<int, 3>{12 + 332, 12 + 308, 356});

    c::Metrics roomy;
    roomy.paddingY = 20; // the padding comes from Metrics, not from a constant
    CHECK(c::computeLayout(c::kRows, c::kPanelWidth, roomy).height == 304 + 40);
}

TEST_CASE("splitRow: fader 182 control, label 92, value 62, gaps 8; segmented 252 control, no value column",
          "[controls_layout]")
{
    const auto f = c::splitRow(352, c::RowKind::Fader);
    CHECK(f.label == c::Rect{0, 0, 92, 24});
    CHECK(f.control == c::Rect{100, 0, 182, 24});
    CHECK(f.value == c::Rect{290, 0, 62, 24});
    CHECK(f.value.x + f.value.w == 352);

    const auto s = c::splitRow(352, c::RowKind::Segmented);
    CHECK(s.label == c::Rect{0, 0, 92, 24});
    CHECK(s.control == c::Rect{100, 0, 252, 24});
    CHECK(s.value.w == 0);

    const auto tiny = c::splitRow(40, c::RowKind::Fader); // never negative
    CHECK(tiny.control.w == 0);
    CHECK(tiny.value.w == 62);
}

TEST_CASE("segmentRect: edges at w*i/count, 63 or 126 px, tiles the control with no gap or overlap", "[controls_layout]")
{
    const c::Rect control{100, 5, 252, 24};
    CHECK(c::segmentRect(control, 0, 4) == c::Rect{100, 5, 63, 24});
    CHECK(c::segmentRect(control, 3, 4) == c::Rect{289, 5, 63, 24});
    CHECK(c::segmentRect(control, 0, 2) == c::Rect{100, 5, 126, 24});
    CHECK(c::segmentRect(control, 1, 2) == c::Rect{226, 5, 126, 24});

    for (const int count : {2, 4}) {
        for (const int width : {252, 251, 250, 13}) {
            INFO("count " << count << " width " << width);
            const c::Rect ctl{7, 3, width, 24};
            int expectedX = ctl.x;
            for (int i = 0; i < count; ++i) {
                const auto seg = c::segmentRect(ctl, i, count);
                CHECK(seg.x == expectedX); // no gap and no overlap with the previous segment
                CHECK(seg.w > 0);
                expectedX = seg.x + seg.w;
            }
            CHECK(expectedX == ctl.x + ctl.w); // tiles the control exactly
        }
    }
}

// ---- R-CP-5 value text ----

namespace {

std::string fmt(p::Id id, float v) { return c::formatValue(p::kSpecs[idx(id)], v); }

struct Expect {
    p::Id id;
    const char* min;
    const char* def;
    const char* max;
};

} // namespace

TEST_CASE("formatValue at min, default and max for all 12 continuous parameters", "[controls_layout][value_text]")
{
    using I = p::Id;
    const std::array<Expect, 12> table{{
        {I::GrainSize, "1.0 ms", "80.0 ms", "1000.0 ms"},
        {I::Density, "0.0 gr/s", "20.0 gr/s", "1000.0 gr/s"},
        {I::Position, "0.00", "0.50", "1.00"},
        {I::PositionJitter, "0.00", "0.00", "1.00"},
        {I::Pitch, "-24.00 st", "0.00 st", "24.00 st"},
        {I::PitchJitter, "0.00 st", "0.00 st", "12.00 st"},
        {I::TimingJitter, "0.00", "0.00", "1.00"},
        {I::PanSpread, "0.00", "0.00", "1.00"},
        {I::Gain, "0.00", "1.00", "2.00"}, // plain linear: no unit, no dB
        {I::Scan, "-1.00 len/s", "0.00 len/s", "1.00 len/s"},
        {I::FilterCutoff, "20 Hz", "1.00 kHz", "20.00 kHz"},
        {I::FilterResonance, "0.00", "0.00", "1.00"},
    }};
    for (const auto& e : table) {
        const auto& s = p::kSpecs[idx(e.id)];
        INFO(s.id);
        CHECK(fmt(e.id, s.min) == e.min);
        CHECK(fmt(e.id, s.def) == e.def);
        CHECK(fmt(e.id, s.max) == e.max);
        CHECK(fmt(e.id, s.min) != fmt(e.id, s.max));
    }
}

TEST_CASE("formatValue cutoff: unit chosen after rounding", "[controls_layout][value_text]")
{
    CHECK(fmt(p::Id::FilterCutoff, 999.4f) == "999 Hz");
    CHECK(fmt(p::Id::FilterCutoff, 999.6f) == "1.00 kHz"); // never "1000 Hz"
    CHECK(fmt(p::Id::FilterCutoff, 1000.0f) == "1.00 kHz");
    CHECK(fmt(p::Id::FilterCutoff, 1500.0f) == "1.50 kHz");
    CHECK(fmt(p::Id::FilterCutoff, 20000.0f) == "20.00 kHz");
    CHECK(fmt(p::Id::FilterCutoff, 20.0f) == "20 Hz");
}

TEST_CASE("formatValue keeps the sign of negatives and never prints a negative zero", "[controls_layout][value_text]")
{
    CHECK(fmt(p::Id::Pitch, -12.5f) == "-12.50 st");
    CHECK(fmt(p::Id::Scan, -0.25f) == "-0.25 len/s");
    CHECK(fmt(p::Id::Scan, -0.001f) == "0.00 len/s");   // rounds to zero at two decimals
    CHECK(fmt(p::Id::Scan, -0.004f) == "0.00 len/s");
    CHECK(fmt(p::Id::Scan, -0.006f) == "-0.01 len/s");  // the first value that rounds away from zero
    CHECK(fmt(p::Id::Pitch, -0.0f) == "0.00 st");
    CHECK(fmt(p::Id::GrainSize, 1.04f) == "1.0 ms");
}

TEST_CASE("formatValue clamps first: below min and above max read as the bounds", "[controls_layout][value_text]")
{
    CHECK(fmt(p::Id::GrainSize, -50.0f) == fmt(p::Id::GrainSize, 1.0f));
    CHECK(fmt(p::Id::GrainSize, 5000.0f) == fmt(p::Id::GrainSize, 1000.0f));
    CHECK(fmt(p::Id::Position, -1.0f) == "0.00");
    CHECK(fmt(p::Id::Position, 2.0f) == "1.00");
    CHECK(fmt(p::Id::FilterCutoff, 1.0f) == "20 Hz");
}

TEST_CASE("formatValue of a non-finite value is the default's text", "[controls_layout][value_text]")
{
    for (int i = 0; i < p::kCount; ++i) {
        const auto id = static_cast<p::Id>(i);
        const auto& s = p::kSpecs[idx(id)];
        if (s.choices > 0) continue;
        INFO(s.id);
        for (const float bad : {kNaN, kInf, -kInf}) {
            const auto text = fmt(id, bad);
            CHECK(text == fmt(id, s.def));
            CHECK(!text.empty());
            CHECK(text.find("nan") == std::string::npos);
            CHECK(text.find("inf") == std::string::npos);
        }
    }
    CHECK(fmt(p::Id::GrainSize, kNaN) == "80.0 ms");
    CHECK(fmt(p::Id::FilterCutoff, -kInf) == "1.00 kHz");
}

TEST_CASE("formatValue digits are locale-independent", "[controls_layout][value_text]")
{
    const std::string saved = std::setlocale(LC_NUMERIC, nullptr);
    bool changed = false;
    for (const char* name : {"de_DE.UTF-8", "de_DE", "de-DE", "German_Germany.1252", "fr_FR.UTF-8", "fr-FR"})
        if (std::setlocale(LC_NUMERIC, name) != nullptr) {
            changed = true;
            break;
        }
    // With a decimal-comma locale active, snprintf("%.2f") would print a comma; the formatter must not.
    const auto text = fmt(p::Id::Pitch, -12.5f);
    const auto cutoff = fmt(p::Id::FilterCutoff, 1500.0f);
    std::setlocale(LC_NUMERIC, saved.c_str());
    CHECK(text == "-12.50 st");
    CHECK(cutoff == "1.50 kHz");
    if (!changed) WARN("no decimal-comma locale installed: the locale check ran under the C locale");
}

// ---- R-CP-3, R-CP-5, R-CP-6 choice text and segment index ----

namespace {

int seg(p::Id id, float v) { return c::segmentIndex(p::kSpecs[idx(id)], v); }

} // namespace

TEST_CASE("segmentIndex rounds and clamps and non-finite gives the default", "[controls_layout][segments]")
{
    CHECK(seg(p::Id::ScanEdge, 0.4f) == 0);
    CHECK(seg(p::Id::ScanEdge, 0.6f) == 1);
    CHECK(seg(p::Id::FilterType, 2.0f) == 2);
    CHECK(seg(p::Id::FilterType, 9.0f) == 3);  // the last segment
    CHECK(seg(p::Id::FilterType, -3.0f) == 0); // the first
    CHECK(seg(p::Id::ScanEdge, 9.0f) == 1);
    CHECK(seg(p::Id::FilterType, 1.4f) == 1);
    CHECK(seg(p::Id::FilterType, 2.6f) == 3);

    CHECK(seg(p::Id::Interpolation, 0.4f) == 0);
    CHECK(seg(p::Id::Interpolation, 0.6f) == 1);
    CHECK(seg(p::Id::Interpolation, -1.0f) == 0);
    CHECK(seg(p::Id::Interpolation, 9.0f) == 1); // the last segment

    CHECK(seg(p::Id::TransportMode, 0.4f) == 0);
    CHECK(seg(p::Id::TransportMode, 0.6f) == 1);
    CHECK(seg(p::Id::TransportMode, 9.0f) == 1); // the last segment

    for (const auto id : {p::Id::ScanEdge, p::Id::FilterType, p::Id::Interpolation, p::Id::TransportMode}) {
        const auto& s = p::kSpecs[idx(id)];
        for (const float bad : {kNaN, kInf, -kInf}) CHECK(c::segmentIndex(s, bad) == static_cast<int>(s.def));
    }
    CHECK(seg(p::Id::Gain, 1.0f) == 0); // not a choice parameter: no segments
}

TEST_CASE("valueText gives the short label for choice rows and formatValue otherwise", "[controls_layout][segments]")
{
    CHECK(c::valueText(p::Id::FilterType, 0.0f) == "Off");
    CHECK(c::valueText(p::Id::FilterType, 1.0f) == "Low"); // the host keeps "Lowpass"
    CHECK(c::valueText(p::Id::FilterType, 2.0f) == "High");
    CHECK(c::valueText(p::Id::FilterType, 3.0f) == "Band");
    CHECK(c::valueText(p::Id::FilterType, -1.0f) == "Off");
    CHECK(c::valueText(p::Id::FilterType, 9.0f) == "Band");
    CHECK(c::valueText(p::Id::ScanEdge, 0.4f) == "Wrap");
    CHECK(c::valueText(p::Id::ScanEdge, 0.6f) == "Ping-pong");
    CHECK(c::valueText(p::Id::ScanEdge, kNaN) == "Wrap");
    CHECK(c::valueText(p::Id::FilterType, kNaN) == "Off");
    CHECK(c::valueText(p::Id::Interpolation, 0.4f) == "Linear");
    CHECK(c::valueText(p::Id::Interpolation, 0.6f) == "Hermite");
    CHECK(c::valueText(p::Id::Interpolation, -1.0f) == "Linear");
    CHECK(c::valueText(p::Id::Interpolation, 9.0f) == "Hermite");
    for (const float bad : {kNaN, kInf, -kInf}) CHECK(c::valueText(p::Id::Interpolation, bad) == "Linear");
    CHECK(c::valueText(p::Id::TransportMode, 0.4f) == "Manual");
    CHECK(c::valueText(p::Id::TransportMode, 0.6f) == "Host");
    CHECK(c::valueText(p::Id::TransportMode, 9.0f) == "Host");
    for (const float bad : {kNaN, kInf, -kInf}) CHECK(c::valueText(p::Id::TransportMode, bad) == "Manual");

    CHECK(c::valueText(p::Id::FilterCutoff, 999.6f) == "1.00 kHz");
    CHECK(c::valueText(p::Id::Pitch, -12.5f) == "-12.50 st");
    for (int i = 0; i < p::kCount; ++i) {
        const auto id = static_cast<p::Id>(i);
        const auto& s = p::kSpecs[idx(id)];
        for (const float v : {s.min, s.def, s.max}) {
            INFO(s.id);
            CHECK(!c::valueText(id, v).empty());
            if (s.choices == 0) CHECK(c::valueText(id, v) == c::formatValue(s, v));
        }
        if (s.choices == 0) CHECK(c::valueText(id, s.min) != c::valueText(id, s.max));
    }
}
