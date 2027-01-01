// SPDX-License-Identifier: AGPL-3.0-or-later
#include "ControlsPanel.h"

#include <cstddef>
#include <vector>

namespace gc = grains::controls;

namespace {

// Panel palette (R-CP-8).
const juce::Colour kBackground{0xff12151a};
const juce::Colour kSurface{0xff1a1f26};
const juce::Colour kLine{0xff2a313b};
const juce::Colour kAccent{0xff4fd1c5};
const juce::Colour kText{0xffe8ebf0};
const juce::Colour kMuted{0xffa3acba};

constexpr float kLabelSize = 12.0f; // row labels and segment text
constexpr float kSmallSize = 11.0f; // value text and group headers: the minimum
constexpr int kThumbRadius = 6;
constexpr float kTrackThickness = 4.0f;
constexpr int kSegmentGroupId = 1; // radio groups are scoped to the parent component

juce::Font fontOfSize(float height) { return juce::Font(juce::FontOptions(height)); }

juce::Rectangle<int> toJuce(const gc::Rect& r) { return {r.x, r.y, r.w, r.h}; }

void styleLabel(juce::Label& l, float size, juce::Colour colour, juce::Justification justification)
{
    l.setFont(fontOfSize(size));
    l.setColour(juce::Label::textColourId, colour);
    l.setJustificationType(justification);
    l.setBorderSize(juce::BorderSize<int>(0)); // "Position Jitter" has to fit the 92 px label column
    l.setInterceptsMouseClicks(false, false);  // the value is read-only text
    l.setAccessible(false);                    // the control itself carries the name and the value
}

// Dark theme, set on the panel only. Children inherit it.
class DarkLookAndFeel final : public juce::LookAndFeel_V4 {
public:
    DarkLookAndFeel()
    {
        setColour(juce::TextButton::textColourOffId, kText);
        setColour(juce::TextButton::textColourOnId, kBackground);
    }

    int getSliderThumbRadius(juce::Slider&) override { return kThumbRadius; }

    void drawLinearSlider(juce::Graphics& g, int x, int y, int width, int height, float sliderPos, float, float,
                          juce::Slider::SliderStyle, juce::Slider& slider) override
    {
        const auto centreY = static_cast<float>(y) + static_cast<float>(height) * 0.5f;
        const auto left = static_cast<float>(x);
        g.setColour(kLine);
        g.fillRoundedRectangle(left, centreY - kTrackThickness * 0.5f, static_cast<float>(width), kTrackThickness, 2.0f);
        g.setColour(kAccent);
        g.fillRoundedRectangle(left, centreY - kTrackThickness * 0.5f, juce::jmax(0.0f, sliderPos - left), kTrackThickness,
                               2.0f);
        const auto d = static_cast<float>(kThumbRadius * 2);
        g.setColour(kText);
        g.fillEllipse(juce::Rectangle<float>(d, d).withCentre({sliderPos, centreY}));
        if (slider.hasKeyboardFocus(false)) {
            g.setColour(kAccent);
            g.drawRoundedRectangle(slider.getLocalBounds().toFloat().reduced(0.5f), 3.0f, 1.0f);
        }
    }

    juce::Font getTextButtonFont(juce::TextButton&, int) override { return fontOfSize(kLabelSize); }

    void drawButtonBackground(juce::Graphics& g, juce::Button& button, const juce::Colour&, bool highlighted,
                              bool down) override
    {
        const auto bounds = button.getLocalBounds().toFloat().reduced(0.5f);
        const bool on = button.getToggleState();
        const bool left = ! button.isConnectedOnLeft();
        const bool right = ! button.isConnectedOnRight();
        juce::Path shape;
        shape.addRoundedRectangle(bounds.getX(), bounds.getY(), bounds.getWidth(), bounds.getHeight(), 4.0f, 4.0f, left,
                                  right, left, right);
        g.setColour(on ? kAccent : (down || highlighted ? kLine : kSurface));
        g.fillPath(shape);
        g.setColour(button.hasKeyboardFocus(false) ? kAccent : kLine);
        g.strokePath(shape, juce::PathStrokeType(1.0f));
    }
};

// A slider that can be reached with Tab and moved with the arrow keys, each key press as one gesture.
class Fader final : public juce::Slider {
public:
    Fader() : juce::Slider(juce::Slider::LinearHorizontal, juce::Slider::NoTextBox)
    {
        setWantsKeyboardFocus(true);              // Slider::init turns it off
        setMouseClickGrabsKeyboardFocus(false);   // a click must not take the host's Space shortcut
    }

    bool keyPressed(const juce::KeyPress& key) override
    {
        const bool arrow = key.isKeyCode(juce::KeyPress::leftKey) || key.isKeyCode(juce::KeyPress::rightKey)
                           || key.isKeyCode(juce::KeyPress::upKey) || key.isKeyCode(juce::KeyPress::downKey);
        if (! arrow || key.getModifiers().isAnyModifierKeyDown()) return false;
        const ScopedDragNotification gesture(*this); // arrow keys send no begin/end of their own
        return juce::Slider::keyPressed(key);
    }

    void focusGained(FocusChangeType) override { repaint(); } // a Slider does not repaint on focus changes
    void focusLost(FocusChangeType) override { repaint(); }
};

class FaderRow final : public juce::Component {
public:
    FaderRow(const gc::Row& row, juce::RangedAudioParameter& parameter)
        : id_(row.id), attachment_(parameter, fader_)
    {
        // The attachment overwrote the slider's text functions: set ours only now.
        fader_.textFromValueFunction = [id = id_](double v) {
            return juce::String(gc::valueText(id, static_cast<float>(v)));
        };
        fader_.onValueChange = [this] { refreshValue(); };

        label_.setText(row.label, juce::dontSendNotification);
        styleLabel(label_, kLabelSize, kText, juce::Justification::centredLeft);
        styleLabel(value_, kSmallSize, kMuted, juce::Justification::centredRight);
        const char* name = grains::params::kSpecs[static_cast<std::size_t>(id_)].name;
        fader_.setTitle(name);
        fader_.setName(name);
        addAndMakeVisible(label_);
        addAndMakeVisible(fader_);
        addAndMakeVisible(value_);
        refreshValue(); // onValueChange does not fire when the initial value equals the slider's current one
    }

    void resized() override
    {
        const auto parts = gc::splitRow(getWidth(), gc::RowKind::Fader);
        label_.setBounds(toJuce(parts.label));
        fader_.setBounds(toJuce(parts.control));
        value_.setBounds(toJuce(parts.value));
    }

private:
    void refreshValue()
    {
        value_.setText(juce::String(gc::valueText(id_, static_cast<float>(fader_.getValue()))), juce::dontSendNotification);
    }

    // Declaration order: the attachment is last, so it is destroyed before the slider it listens to.
    const grains::params::Id id_;
    juce::Label label_;
    juce::Label value_;
    Fader fader_;
    juce::SliderParameterAttachment attachment_;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(FaderRow)
};

// One toggle button of a segmented row. JUCE's Button handles Enter but not Space.
class SegmentButton final : public juce::TextButton {
public:
    explicit SegmentButton(const juce::String& text) : juce::TextButton(text)
    {
        setMouseClickGrabsKeyboardFocus(false);
    }

    bool keyPressed(const juce::KeyPress& key) override
    {
        if (isEnabled() && key.isKeyCode(juce::KeyPress::spaceKey) && ! key.getModifiers().isAnyModifierKeyDown()) {
            triggerClick();
            return true;
        }
        return juce::TextButton::keyPressed(key);
    }
};

class SegmentedRow final : public juce::Component {
public:
    SegmentedRow(const gc::Row& row, juce::RangedAudioParameter& parameter)
        : spec_(grains::params::kSpecs[static_cast<std::size_t>(row.id)]),
          attachment_(parameter, [this](float plain) { select(plain); })
    {
        label_.setText(row.label, juce::dontSendNotification);
        styleLabel(label_, kLabelSize, kText, juce::Justification::centredLeft);
        addAndMakeVisible(label_);

        const int count = row.segmentCount;
        for (int i = 0; i < count; ++i) {
            auto button = std::make_unique<SegmentButton>(row.segments[i]);
            button->setClickingTogglesState(true);
            button->setRadioGroupId(kSegmentGroupId);
            button->setConnectedEdges((i > 0 ? juce::Button::ConnectedOnLeft : 0)
                                      | (i < count - 1 ? juce::Button::ConnectedOnRight : 0));
            button->setTitle(juce::String(spec_.name) + ": " + spec_.choiceNames[i]); // the host's own choice name
            button->onClick = [this, i] { choose(i); };
            addAndMakeVisible(*button);
            buttons_.push_back(std::move(button));
        }
        attachment_.sendInitialUpdate();
    }

    void resized() override
    {
        const auto parts = gc::splitRow(getWidth(), gc::RowKind::Segmented);
        label_.setBounds(toJuce(parts.label));
        const auto count = static_cast<int>(buttons_.size());
        for (int i = 0; i < count; ++i)
            buttons_[static_cast<std::size_t>(i)]->setBounds(toJuce(gc::segmentRect(parts.control, i, count)));
    }

private:
    // JUCE also fires onClick on the segment that a click switched off: only the one now on writes.
    void choose(int index)
    {
        if (! buttons_[static_cast<std::size_t>(index)]->getToggleState()) return;
        attachment_.setValueAsCompleteGesture(static_cast<float>(index));
    }

    // From the parameter (automation, host edit): follow it without echoing a write back.
    void select(float plain)
    {
        const auto index = static_cast<std::size_t>(gc::segmentIndex(spec_, plain));
        if (index < buttons_.size()) buttons_[index]->setToggleState(true, juce::dontSendNotification);
    }

    const grains::params::Spec& spec_;
    juce::Label label_;
    std::vector<std::unique_ptr<SegmentButton>> buttons_;
    juce::ParameterAttachment attachment_; // last: destroyed first, so no callback finds the buttons gone

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(SegmentedRow)
};

} // namespace

ControlsPanel::ControlsPanel(const ParameterLookup& lookup) : lookAndFeel_(std::make_unique<DarkLookAndFeel>())
{
    setLookAndFeel(lookAndFeel_.get()); // the panel only, never the editor
    setOpaque(true);

    for (std::size_t i = 0; i < gc::kRows.size(); ++i) {
        const auto& row = gc::kRows[i];
        auto* parameter = lookup(grains::params::kSpecs[static_cast<std::size_t>(row.id)].id);
        jassert(parameter != nullptr);
        if (parameter == nullptr) continue;

        if (row.kind == gc::RowKind::Fader)
            rows_[i] = std::make_unique<FaderRow>(row, *parameter);
        else
            rows_[i] = std::make_unique<SegmentedRow>(row, *parameter);
        rows_[i]->setExplicitFocusOrder(static_cast<int>(i) + 1); // Tab follows the table, not the y order
        addAndMakeVisible(*rows_[i]);
    }
    setSize(gc::kPanelWidth, gc::kLayout.height);
}

ControlsPanel::~ControlsPanel()
{
    for (auto& row : rows_) row.reset();
    setLookAndFeel(nullptr); // before lookAndFeel_ is destroyed
}

void ControlsPanel::paint(juce::Graphics& g)
{
    g.fillAll(kBackground);
    g.setFont(fontOfSize(kSmallSize));
    for (std::size_t group = 0; group < gc::kGroupCount; ++group) {
        const auto header = toJuce(layout_.headers[group]);
        if (header.isEmpty()) continue;
        g.setColour(kMuted);
        g.drawText(gc::kGroups[group].title, header.withTrimmedBottom(1), juce::Justification::centredLeft);
        g.setColour(kLine);
        g.fillRect(header.getX(), header.getBottom() - 1, header.getWidth(), 1);
    }
}

void ControlsPanel::resized()
{
    layout_ = gc::computeLayout(gc::kRows, getWidth());
    for (std::size_t i = 0; i < rows_.size(); ++i)
        if (rows_[i] != nullptr) rows_[i]->setBounds(toJuce(layout_.rows[i]));
}
