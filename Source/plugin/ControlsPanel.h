// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <grains/ControlsLayout.h>

#include <juce_audio_processors/juce_audio_processors.h>

#include <array>
#include <functional>
#include <memory>

// The parameter controls as two columns of fader and segmented rows (R-CP-1..9). What each row shows, and where,
// comes from grains::controls::kRows and its geometry; this class only turns the table into components. The dark
// theme is set on the panel alone, so the top bar and the waveform keep the default look. Message thread only.
class ControlsPanel final : public juce::Component {
public:
    // Finds the host-visible parameter of a ParamSpec id (nullptr if unknown). Used during construction only.
    using ParameterLookup = std::function<juce::RangedAudioParameter*(const juce::String&)>;

    explicit ControlsPanel(const ParameterLookup& lookup);
    ~ControlsPanel() override;

    void paint(juce::Graphics& g) override;
    void resized() override;

private:
    // Declared before the rows: the rows are destroyed first, and the look and feel is cleared in the destructor
    // before it is destroyed.
    std::unique_ptr<juce::LookAndFeel> lookAndFeel_;
    std::array<std::unique_ptr<juce::Component>, grains::params::kCount> rows_; // indexed like kRows
    grains::controls::Layout<grains::params::kCount> layout_;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(ControlsPanel)
};
