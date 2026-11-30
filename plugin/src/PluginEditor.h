// PluginEditor.h  Panel for the A-01 Generator emulation: OSC / FIL / ENV / LFO sections laid out like the
// unit's four pages, a waveform display (like the LCD), the 16-step pattern editor, hardware link bar and keyboard.
// Starsky brushed-metal panel, sharing the YG-8 production assets.
#pragma once
#include <juce_audio_utils/juce_audio_utils.h>
#include "PluginProcessor.h"

class A01Look : public juce::LookAndFeel_V4
{
public:
    A01Look();
    juce::Font font(float height, bool bold = false) const;
    juce::Font getLabelFont(juce::Label&) override;
    juce::Font getComboBoxFont(juce::ComboBox&) override;
    juce::Font getTextButtonFont(juce::TextButton&, int) override;
    juce::Font getPopupMenuFont() override;
    void drawComboBox(juce::Graphics&, int, int, bool, int, int, int, int, juce::ComboBox&) override;
    void positionComboBoxText(juce::ComboBox&, juce::Label&) override;
    void drawButtonBackground(juce::Graphics&, juce::Button&, const juce::Colour&, bool, bool) override;
    void drawButtonText(juce::Graphics&, juce::TextButton&, bool, bool) override;
    void drawToggleButton(juce::Graphics&, juce::ToggleButton&, bool, bool) override;
    void drawLinearSlider(juce::Graphics&, int, int, int, int, float, float, float, juce::Slider::SliderStyle, juce::Slider&) override;
private:
    juce::Typeface::Ptr regular_, bold_;
public:
	void drawRotarySlider(juce::Graphics&, int x, int y, int w, int h, float pos, float a0, float a1, juce::Slider&) override;
};

class A01Editor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
	explicit A01Editor(A01Processor&);
	~A01Editor() override;
	void paint(juce::Graphics&) override;
	void resized() override;

private:
	using SA = juce::AudioProcessorValueTreeState::SliderAttachment;
	using CA = juce::AudioProcessorValueTreeState::ComboBoxAttachment;
	using BA = juce::AudioProcessorValueTreeState::ButtonAttachment;

	struct Knob { juce::Slider s; juce::Label l, value; std::unique_ptr<SA> a; };
	struct Choice { juce::ComboBox c; juce::Label l; std::unique_ptr<CA> a; };
	struct Toggle { juce::ToggleButton b; std::unique_ptr<BA> a; };
	struct StepUi { juce::ComboBox sw; std::unique_ptr<CA> swA; std::array<juce::Slider, 5> v; std::array<std::unique_ptr<SA>, 5> a; };

	Knob& knob(const juce::String& id, const juce::String& label);
	Choice& choice(const juce::String& id, const juce::String& label);
	Toggle& toggle(const juce::String& id, const juce::String& label);
	void timerCallback() override;
	void refreshHardwareDevices();

    struct Canvas : juce::Component {
        std::function<void(juce::Graphics&)> draw;
        void paint(juce::Graphics& g) override { if (draw) draw(g); }
    };
    void paintPanel(juce::Graphics&);
    void setSequencerVisible(bool);
    bool sequencerVisible_ = true;
    int logicalHeight_ = 850;
    A01Processor& proc_;
	A01Look look_;
    Canvas root_;
	std::map<juce::String, std::unique_ptr<Knob>> knobs_;
	std::map<juce::String, std::unique_ptr<Choice>> choices_;
	std::map<juce::String, std::unique_ptr<Toggle>> toggles_;
	std::array<StepUi, 16> steps_;
	juce::ComboBox preset_;
	juce::TextButton defaultPat_{ "Default pattern" };
    juce::TextButton sequenceView_{ "Hide sequencer" };
	juce::MidiKeyboardComponent keyboard_;

	juce::ComboBox hwDevice_, hwChannel_, hwDevId_;
	juce::ToggleButton hwSend_{ "Send edits" }, hwNotes_{ "Play notes" }, hwClock_{ "Send clock" };
	juce::TextButton hwPut_{ "Send tone" }, hwPutPat_{ "Send pattern" };
	juce::ComboBox hwTones_, hwPatterns_;
	void refreshLibrary();
	juce::Label hwStatus_;
	juce::Array<juce::MidiDeviceInfo> hwDevices_;
	juce::String statusText_;
	int hwTick_ = 0, statusAge_ = 0;

	std::vector<std::pair<juce::Rectangle<int>, juce::String>> sections_;
	std::array<juce::Rectangle<int>, 16> stepLeds_;
	juce::Rectangle<int> scopeArea_;
	std::array<int8_t, 256> scope_{};
	int shownStep_ = -2;

	JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(A01Editor)
};
