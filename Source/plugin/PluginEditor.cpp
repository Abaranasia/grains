// SPDX-License-Identifier: AGPL-3.0-or-later
#include "PluginEditor.h"

#include <algorithm>

namespace {
constexpr int kBarHeight = 40;
// The generic editor caps its own height at 400 px and scrolls past that. One 40 px row per
// parameter, plus a little slack, is the height that shows every row without a scroll bar.
constexpr int kParamRowHeight = 40;
constexpr int kParamListSlack = 8;
constexpr int kTransportPollHz = 10;
constexpr int kTransportButtonWidth = 64;
constexpr int kViewHeight = WaveformView::kViewHeight; // the waveform, with the grain dots drawn over it
constexpr const char* kPatterns = "*.wav;*.aiff;*.aif";
} // namespace

GrainsEditor::GrainsEditor(GrainsAudioProcessor& p)
    : juce::AudioProcessorEditor(p),
      proc_(p),
      view_(*p.parameter("position"), *p.parameter("positionJitter")),
      generic_(p)
{
    addAndMakeVisible(view_);
    addAndMakeVisible(generic_);
    addAndMakeVisible(load_);
    addAndMakeVisible(play_);
    addAndMakeVisible(stop_);
    addAndMakeVisible(status_);
    for (auto* b : {&play_, &stop_}) {
        b->setClickingTogglesState(true);
        b->setRadioGroupId(1);
        b->setEnabled(false);
    }
    play_.onClick = [this] { proc_.setPlaying(true); };
    stop_.onClick = [this] { proc_.setPlaying(false); };
    status_.setText(proc_.status(), juce::dontSendNotification);

    load_.onClick = [this] {
        const juce::Component::SafePointer<GrainsEditor> safe(this);
        chooser_ = std::make_unique<juce::FileChooser>("Load sample", juce::File{}, kPatterns);
        chooser_->launchAsync(juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                              [safe](const juce::FileChooser& fc) {
                                  const auto f = fc.getResult();
                                  if (safe != nullptr && f != juce::File{}) safe->proc_.loadFile(f);
                              });
    };

    view_.setPollGrains([this] { return proc_.pollGrains(); });
    view_.setWaveform(proc_.waveform()); // an editor opened after a load shows the current waveform
    proc_.statusBroadcaster().addChangeListener(this);
    syncTransport();
    startTimerHz(kTransportPollHz);
    setResizable(false, false);
    const int paramListHeight = p.getParameters().size() * kParamRowHeight + kParamListSlack;
    setSize(generic_.getWidth(), std::max(generic_.getHeight(), paramListHeight) + kBarHeight + kViewHeight);
}

GrainsEditor::~GrainsEditor()
{
    stopTimer();
    proc_.statusBroadcaster().removeChangeListener(this);
}

void GrainsEditor::syncTransport()
{
    const bool loaded = proc_.waveform().hasSample;
    const bool playing = loaded && proc_.isPlaying();
    if (play_.isEnabled() != loaded) play_.setEnabled(loaded);
    if (stop_.isEnabled() != loaded) stop_.setEnabled(loaded);
    if (play_.getToggleState() != playing) play_.setToggleState(playing, juce::dontSendNotification);
    if (stop_.getToggleState() == playing) stop_.setToggleState(!playing, juce::dontSendNotification);
}

void GrainsEditor::resized()
{
    auto area = getLocalBounds();
    auto bar = area.removeFromTop(kBarHeight).reduced(4);
    load_.setBounds(bar.removeFromLeft(100));
    play_.setBounds(bar.removeFromLeft(kTransportButtonWidth));
    stop_.setBounds(bar.removeFromLeft(kTransportButtonWidth));
    status_.setBounds(bar.reduced(8, 0));
    view_.setBounds(area.removeFromTop(kViewHeight));
    generic_.setBounds(area);
}

bool GrainsEditor::isSampleFile(const juce::String& path)
{
    return juce::File(path).hasFileExtension("wav;aiff;aif");
}

bool GrainsEditor::isInterestedInFileDrag(const juce::StringArray& files)
{
    return std::any_of(files.begin(), files.end(), [](const auto& f) { return isSampleFile(f); });
}

void GrainsEditor::filesDropped(const juce::StringArray& files, int, int)
{
    for (const auto& f : files)
        if (isSampleFile(f)) {
            proc_.loadFile(juce::File(f)); // the first matching file wins, others are ignored
            return;
        }
}
