// PluginProcessor.h  A-01 Generator emulation: JUCE wrapper around a01::Engine.
#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_audio_basics/juce_audio_basics.h>
#include "A01Engine.h"
#include "Params.h"
#include "HardwareLink.h"

class A01Processor : public juce::AudioProcessor, private juce::AsyncUpdater
{
public:
	A01Processor();

	void prepareToPlay(double sampleRate, int samplesPerBlock) override;
	void releaseResources() override {}
	bool isBusesLayoutSupported(const BusesLayout& layouts) const override;
	void processBlock(juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

	juce::AudioProcessorEditor* createEditor() override;
	bool hasEditor() const override { return true; }

	const juce::String getName() const override { return "A-01 Generator"; }
	bool acceptsMidi() const override { return true; }
	bool producesMidi() const override { return false; }
	double getTailLengthSeconds() const override { return 1.0; }

	int getNumPrograms() override { return (int)a01::factoryPresets().size(); }
	int getCurrentProgram() override { return currentProgram_; }
	void setCurrentProgram(int index) override;
	const juce::String getProgramName(int index) override;
	void changeProgramName(int, const juce::String&) override {}

	void getStateInformation(juce::MemoryBlock& destData) override;
	void setStateInformation(const void* data, int sizeInBytes) override;

	juce::AudioProcessorValueTreeState state;
	juce::MidiKeyboardState keyboardState;
	std::atomic<int> currentStepUi{ -1 };
	HardwareLink hardware{ state };

	void loadDefaultPattern();
	void copyScope(int8_t* dst, int n) { const juce::SpinLock::ScopedLockType sl(scopeLock_); std::memcpy(dst, scope_.data(), (size_t)juce::jmin(n, 256)); }

private:
	void handleAsyncUpdate() override;
	void handleMidi(const juce::MidiMessage&);

	a01::Engine engine_;
	a01::ParamReader reader_{ state };
	a01::Params params_;
	int currentProgram_ = 0;
	std::atomic<int> pendingProgram_{ -1 };
	juce::RangedAudioParameter* portaTime_ = nullptr;
	juce::SpinLock scopeLock_;
	std::array<int8_t, 256> scope_{};

	JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(A01Processor)
};
