// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <grains/GrainSnapshot.h>
#include <grains/GranularEngine.h>
#include <grains/HostTransport.h>
#include <grains/ParamSpec.h>
#include <grains/SampleBuffer.h>
#include <grains/SourceExchange.h>
#include <grains/TripleBuffer.h>

#include "SampleLoader.h"

#include <juce_audio_processors/juce_audio_processors.h>

#include <array>
#include <atomic>

// Parameters, state and an editor around GranularEngine. The engine renders exact zeros until a
// sample is loaded (SampleLoader decodes in the background and publishes through exchange_).
// MIDI is accepted and ignored.
class GrainsAudioProcessor final : public juce::AudioProcessor {
public:
    GrainsAudioProcessor();
    ~GrainsAudioProcessor() override { loader_.stop(); }

    void prepareToPlay(double sampleRate, int maxBlockSize) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported(const BusesLayout& layouts) const override;
    void processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi) override;
    using juce::AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram(int) override {}
    const juce::String getProgramName(int) override { return {}; }
    void changeProgramName(int, const juce::String&) override {}

    void getStateInformation(juce::MemoryBlock& destData) override;
    void setStateInformation(const void* data, int sizeInBytes) override;

    // Message thread.
    void loadFile(const juce::File& file);
    const juce::String& status() const noexcept { return status_; }
    juce::ChangeBroadcaster& statusBroadcaster() noexcept { return broadcaster_; }
    const grains::WaveformState& waveform() const noexcept { return waveform_; }
    // Play/Stop request from the message thread. Not persisted: every load, restore and prepare starts Stopped.
    // The audio thread adopts it once per block, so a toggle is block-quantised. It is the user's request only:
    // in Host mode with host info the host decides instead, and this value is kept for a return to Manual.
    void setPlaying(bool play) noexcept { playing_.store(play, std::memory_order_relaxed); }
    // True while the host's transport, not the Play/Stop buttons, drives playback: Host mode, and the audio thread
    // has seen a playhead. The mode is read from the parameter too, so a switch to Manual frees the buttons at once,
    // even when the host has stopped calling processBlock and hostControl_ is stale.
    bool isHostControlled() const noexcept
    {
        return hostControl_.load(std::memory_order_relaxed)
               && grains::params::toTransportMode(
                      raw_[static_cast<std::size_t>(grains::params::Id::TransportMode)]->load(std::memory_order_relaxed))
                      == grains::TransportMode::Host;
    }
    // What the buttons mirror: the host's request under host control, the user's request otherwise. Manual keeps
    // reading playing_ because the published value lags a block and would make a fresh click flicker.
    bool isPlaying() const noexcept
    {
        return isHostControlled() ? effectivePlaying_.load(std::memory_order_relaxed)
                                  : playing_.load(std::memory_order_relaxed);
    }
    // The host-visible parameter for a ParamSpec id (nullptr if unknown), for editor attachments.
    juce::RangedAudioParameter* parameter(const juce::String& id) { return apvts_.getParameter(id); }
    // Latest grain snapshot published by the audio thread, or nullptr when nothing newer arrived since the
    // last call. The pointer stays valid until the next call. Single consumer: message thread only.
    const grains::GrainSnapshot* pollGrains() noexcept
    {
        return grainMailbox_.update() ? &grainMailbox_.front() : nullptr;
    }

private:
    void onLoadResult(const SampleLoader::Result& r);
    // Audio thread (and prepareToPlay, which the host serialises against it): copy the pool into the mailbox.
    void publishGrains() noexcept
    {
        engine_.snapshotGrains(grainMailbox_.back());
        grainMailbox_.publish();
    }

    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();

    static constexpr std::uint64_t kSeed = 1;

    juce::AudioProcessorValueTreeState apvts_;
    std::array<std::atomic<float>*, grains::params::kCount> raw_{};
    // Declaration order matters: loader_ and engine_ are destroyed before exchange_.
    grains::SourceExchange<grains::SampleBuffer> exchange_;
    grains::GranularEngine engine_;
    juce::HeapBlock<float> scratch_; // right channel when the host output is mono
    int scratchSize_ = 0;
    grains::TripleBuffer<grains::GrainSnapshot> grainMailbox_; // audio thread produces, message thread polls
    // The user's Play/Stop request; message thread writes, audio thread reads once per block. The host never writes
    // it, and a load, prepare or restore clears it in every mode.
    std::atomic<bool> playing_{false};
    // Published by the audio thread (and prepareToPlay) for the editor's 10 Hz poll. Relaxed is enough: neither
    // flag guards other data, and a poll that sees one new and one old value is wrong for at most one poll.
    std::atomic<bool> effectivePlaying_{false}; // the request the gate received in the last block
    std::atomic<bool> hostControl_{false};      // the host decided it in the last block
    std::atomic<std::uint64_t> restoreGeneration_{0}; // generation of the last setStateInformation request
    juce::String status_{"No sample"};
    grains::WaveformState waveform_; // message thread only
    juce::ChangeBroadcaster broadcaster_;
    SampleLoader loader_;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(GrainsAudioProcessor)
};
