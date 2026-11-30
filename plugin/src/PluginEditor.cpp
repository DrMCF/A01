// PluginEditor.cpp
#include "PluginEditor.h"

namespace {
const juce::Colour kBg(0xff17181a), kPanel(0xff26282b), kInk(0xffe9e7e1), kAccent(0xffe8582c), kDim(0xff8a8a86),
                   kLcd(0xff0e1a14), kLcdInk(0xff7fe0a0), kBlue(0xff5aa9e6);
constexpr int kW = 1180, kH = 790;
const char* kStepRows[5] = { "Key", "Gate", "Cut", "Res", "Vel" };
const char* kStepIds[5] = { "note", "gate", "cut", "res", "vel" };
}

A01Look::A01Look()
{
	setColour(juce::Slider::textBoxTextColourId, kInk);
	setColour(juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
	setColour(juce::Slider::trackColourId, kAccent.withAlpha(0.8f));
	setColour(juce::Slider::backgroundColourId, juce::Colour(0xff3a3c40));
	setColour(juce::Label::textColourId, kInk);
	setColour(juce::ComboBox::backgroundColourId, juce::Colour(0xff34363a));
	setColour(juce::ComboBox::textColourId, kInk);
	setColour(juce::ComboBox::outlineColourId, juce::Colour(0xff4c4e53));
	setColour(juce::ComboBox::arrowColourId, kDim);
	setColour(juce::PopupMenu::backgroundColourId, kPanel);
	setColour(juce::ToggleButton::textColourId, kInk);
	setColour(juce::ToggleButton::tickColourId, kAccent);
	setColour(juce::TextButton::buttonColourId, juce::Colour(0xff34363a));
}

void A01Look::drawRotarySlider(juce::Graphics& g, int x, int y, int w, int h, float pos, float a0, float a1, juce::Slider&)
{
	const auto r = juce::Rectangle<float>((float)x, (float)y, (float)w, (float)h).reduced(4);
	const float rad = std::min(r.getWidth(), r.getHeight()) * 0.5f;
	const auto c = r.getCentre();
	const float ang = a0 + pos * (a1 - a0);
	juce::Path track; track.addCentredArc(c.x, c.y, rad, rad, 0, a0, a1, true);
	g.setColour(juce::Colour(0xff3a3c40)); g.strokePath(track, juce::PathStrokeType(3.f));
	juce::Path val; val.addCentredArc(c.x, c.y, rad, rad, 0, a0, ang, true);
	g.setColour(kAccent); g.strokePath(val, juce::PathStrokeType(3.f));
	g.setColour(juce::Colour(0xff9a9c9f)); g.fillEllipse(juce::Rectangle<float>(rad * 1.4f, rad * 1.4f).withCentre(c));
	g.setColour(kBg);
	g.drawLine(c.x, c.y, c.x + std::sin(ang) * rad * 0.65f, c.y - std::cos(ang) * rad * 0.65f, 2.5f);
}

A01Editor::A01Editor(A01Processor& p)
	: AudioProcessorEditor(p), proc_(p), keyboard_(p.keyboardState, juce::MidiKeyboardComponent::horizontalKeyboard)
{
	setLookAndFeel(&look_);

	choice("wave", "Wave"); knob("pw", "PW"); toggle("portaSw", "Portamento"); knob("portaTime", "Porta Time"); knob("octave", "Octave");
	choice("filterType", "Type"); knob("cutoff", "Cutoff"); knob("reso", "Resonance"); knob("envMod", "Env Mod"); knob("filterLfo", "LFO Mod");
	choice("envMode", "Mode"); knob("attack", "Attack"); knob("decay", "Decay"); knob("sustain", "Sustain"); knob("release", "Release");
	choice("lfoWave", "Wave"); knob("lfoPitch", "LFO Mod"); knob("lfoRate", "LFO Rate"); knob("lfoPwm", "LFO PWM");
	toggle("seqRun", "Run"); toggle("seqHost", "Sync to host"); knob("tempo", "Tempo"); knob("lastStep", "Steps"); knob("shuffle", "Shuffle");
	choice("order", "Step Order"); choice("scale", "Scale"); choice("offStep", "Off Step");
	knob("outGain", "Output"); knob("bend", "Bend"); knob("velSens", "Vel Sens"); knob("masterTune", "Tune"); knob("srReduce", "Rate");

	for (int i = 0; i < 16; ++i)
	{
		auto& s = steps_[(size_t)i];
		s.sw.addItemList(a01::ids::stepSw, 1);
		s.sw.setJustificationType(juce::Justification::centred);
		s.swA = std::make_unique<CA>(proc_.state, a01::ids::step(i, "sw"), s.sw);
		addAndMakeVisible(s.sw);
		for (int r = 0; r < 5; ++r)
		{
			auto& sl = s.v[(size_t)r];
			sl.setSliderStyle(juce::Slider::LinearBar);
			sl.setTextBoxStyle(juce::Slider::TextBoxBelow, false, 50, 20);
			sl.setVelocityBasedMode(true);
			sl.setColour(juce::Slider::trackColourId, (r == 0 ? kAccent : kBlue).withAlpha(0.55f));
			s.a[(size_t)r] = std::make_unique<SA>(proc_.state, a01::ids::step(i, kStepIds[r]), sl);
			addAndMakeVisible(sl);
		}
	}

	for (int i = 0; i < proc_.getNumPrograms(); ++i) preset_.addItem(proc_.getProgramName(i), i + 1);
	preset_.setSelectedId(proc_.getCurrentProgram() + 1, juce::dontSendNotification);
	preset_.onChange = [this] { proc_.setCurrentProgram(preset_.getSelectedId() - 1); };
	addAndMakeVisible(preset_);
	defaultPat_.onClick = [this] { proc_.loadDefaultPattern(); };
	addAndMakeVisible(defaultPat_);
	keyboard_.setAvailableRange(24, 96);
	addAndMakeVisible(keyboard_);

	// hardware link
	auto& hw = proc_.hardware;
	refreshHardwareDevices();
	hwDevice_.onChange = [this] {
		const int i = hwDevice_.getSelectedId() - 2;
		proc_.hardware.setDevice(i >= 0 && i < hwDevices_.size() ? hwDevices_[i].identifier : juce::String());
	};
	for (int ch = 1; ch <= 16; ++ch) hwChannel_.addItem("Ch " + juce::String(ch), ch);
	hwChannel_.setSelectedId(hw.getChannel(), juce::dontSendNotification);
	hwChannel_.setTooltip("MIDI channel the A-01 synth listens on (SYSTEM: Synth Ctrl Src = MIDI ch, or ALL)");
	hwChannel_.onChange = [this] { proc_.hardware.setChannel(hwChannel_.getSelectedId()); };
	for (int d = 0x10; d <= 0x1F; ++d) hwDevId_.addItem("Dev " + juce::String(d - 15), d);
	hwDevId_.setSelectedId(hw.getDeviceIdByte(), juce::dontSendNotification);
	hwDevId_.setTooltip("SysEx device ID (Dev 1 = 10H, the Roland default)");
	hwDevId_.onChange = [this] { proc_.hardware.setDeviceIdByte(hwDevId_.getSelectedId()); };
	hwSend_.setToggleState(hw.getSendChanges(), juce::dontSendNotification);
	hwSend_.setTooltip(a01::kToneMapVerified ? "Send every tone edit to the unit's temporary tone (SysEx)"
	                                         : "Send every tone edit to the unit's temporary tone (SysEx). The byte map is not verified on the hardware yet.");
	hwSend_.onClick = [this] { proc_.hardware.setSendChanges(hwSend_.getToggleState()); };
	hwNotes_.setToggleState(hw.getPlayNotes(), juce::dontSendNotification);
	hwNotes_.setTooltip("Forward notes, bend and controllers, and let the plugin's pattern play the unit");
	hwNotes_.onClick = [this] { proc_.hardware.setPlayNotes(hwNotes_.getToggleState()); };
	hwClock_.setToggleState(hw.getSyncClock(), juce::dontSendNotification);
	hwClock_.setTooltip("Send MIDI clock and Start/Stop with the DAW transport (A-01: SYSTEM MIDI Clock = Auto)");
	hwClock_.onClick = [this] { proc_.hardware.setSyncClock(hwClock_.getToggleState()); };
	hwPut_.setTooltip("Send the whole tone to the unit's temporary tone. Long-press a tone button on the unit to save it.");
	hwPut_.onClick = [this] { proc_.hardware.sendWholeTone(); };
	hwPutPat_.setTooltip("Send the whole pattern to the unit's temporary pattern");
	hwPutPat_.onClick = [this] { proc_.hardware.sendWholePattern(); };
	const juce::String dumpHelp = "To read from the A-01: MENU > Bulk Dump > [4] on the unit. Its current tone and pattern load "
	                              "into the plugin and its 16 tones / patterns appear in these lists.";
	hwTones_.setTooltip(dumpHelp); hwPatterns_.setTooltip(dumpHelp);
	hwTones_.onChange = [this] { const int i = hwTones_.getSelectedId() - 1; if (i >= 0) proc_.hardware.loadUnitTone(i); };
	hwPatterns_.onChange = [this] { const int i = hwPatterns_.getSelectedId() - 1; if (i >= 0) proc_.hardware.loadUnitPattern(i); };
	proc_.hardware.onLibraryChanged = [this] { refreshLibrary(); };
	refreshLibrary();
	hwStatus_.setFont(juce::FontOptions(12.f));
	proc_.hardware.onStatus = [this](const juce::String& s) { statusText_ = s; statusAge_ = 0; };
	for (auto* comp : std::initializer_list<juce::Component*>{ &hwDevice_, &hwChannel_, &hwDevId_, &hwSend_, &hwNotes_, &hwClock_, &hwTones_, &hwPatterns_, &hwPut_, &hwPutPat_, &hwStatus_ })
		addAndMakeVisible(comp);

	setSize(kW, kH);
	startTimerHz(30);
}

A01Editor::~A01Editor() { proc_.hardware.onStatus = nullptr; proc_.hardware.onLibraryChanged = nullptr; setLookAndFeel(nullptr); }

void A01Editor::refreshLibrary()
{
	auto fill = [](juce::ComboBox& c, const juce::StringArray& names, const juce::String& what) {
		c.clear(juce::dontSendNotification);
		bool any = false;
		for (int i = 0; i < 16; ++i)
			if (names[i].isNotEmpty()) { c.addItem(juce::String(i + 1) + ": " + names[i], i + 1); any = true; }
		c.setTextWhenNothingSelected(any ? "Unit " + what + "..." : "Unit " + what + " (bulk dump)");
		c.setTextWhenNoChoicesAvailable("Bulk Dump on the A-01 first");
	};
	fill(hwTones_, proc_.hardware.unitToneNames(), "tones");
	fill(hwPatterns_, proc_.hardware.unitPatternNames(), "patterns");
}

A01Editor::Knob& A01Editor::knob(const juce::String& id, const juce::String& label)
{
	auto k = std::make_unique<Knob>();
	k->s.setSliderStyle(juce::Slider::RotaryHorizontalVerticalDrag);
	k->s.setTextBoxStyle(juce::Slider::TextBoxBelow, false, 64, 16);
	k->s.setRotaryParameters(juce::MathConstants<float>::pi * 1.2f, juce::MathConstants<float>::pi * 2.8f, true);
	k->a = std::make_unique<SA>(proc_.state, id, k->s);
	k->l.setText(label, juce::dontSendNotification);
	k->l.setJustificationType(juce::Justification::centred);
	k->l.setFont(juce::FontOptions(12.f));
	addAndMakeVisible(k->s); addAndMakeVisible(k->l);
	auto& ref = *k; knobs_[id] = std::move(k); return ref;
}

A01Editor::Choice& A01Editor::choice(const juce::String& id, const juce::String& label)
{
	auto c = std::make_unique<Choice>();
	if (auto* par = dynamic_cast<juce::AudioParameterChoice*>(proc_.state.getParameter(id)))
		c->c.addItemList(par->choices, 1);
	c->a = std::make_unique<CA>(proc_.state, id, c->c);
	c->l.setText(label, juce::dontSendNotification);
	c->l.setFont(juce::FontOptions(12.f));
	addAndMakeVisible(c->c); addAndMakeVisible(c->l);
	auto& ref = *c; choices_[id] = std::move(c); return ref;
}

A01Editor::Toggle& A01Editor::toggle(const juce::String& id, const juce::String& label)
{
	auto t = std::make_unique<Toggle>();
	t->b.setButtonText(label);
	t->a = std::make_unique<BA>(proc_.state, id, t->b);
	addAndMakeVisible(t->b);
	auto& ref = *t; toggles_[id] = std::move(t); return ref;
}

void A01Editor::refreshHardwareDevices()
{
	auto now = juce::MidiOutput::getAvailableDevices();
	if (now == hwDevices_ && hwDevice_.getNumItems() > 0) return;
	hwDevices_ = now;
	hwDevice_.clear(juce::dontSendNotification);
	hwDevice_.addItem("Off (no hardware)", 1);
	int sel = 1;
	for (int i = 0; i < hwDevices_.size(); ++i)
	{
		hwDevice_.addItem(hwDevices_[i].name, i + 2);
		if (hwDevices_[i].identifier == proc_.hardware.getDeviceId()) sel = i + 2;
	}
	hwDevice_.setSelectedId(sel, juce::dontSendNotification);
}

void A01Editor::timerCallback()
{
	if (++hwTick_ % 60 == 0) refreshHardwareDevices();
	const bool open = proc_.hardware.isOpen();
	juce::String st = open ? (proc_.hardware.hasInput() ? "connected" : "connected (no input)")
	                       : (proc_.hardware.getDeviceId().isNotEmpty() ? "port not available" : "");
	if (statusText_.isNotEmpty() && ++statusAge_ < 90) st = statusText_;
	if (hwStatus_.getText() != st) { hwStatus_.setText(st, juce::dontSendNotification); hwStatus_.setColour(juce::Label::textColourId, open ? kBlue : kAccent); }
	const int s = proc_.currentStepUi.load();
	if (s != shownStep_) { shownStep_ = s; repaint(); }
	proc_.copyScope(scope_.data(), (int)scope_.size());
	repaint(scopeArea_);
	if (preset_.getSelectedId() != proc_.getCurrentProgram() + 1)
		preset_.setSelectedId(proc_.getCurrentProgram() + 1, juce::dontSendNotification);
}

void A01Editor::paint(juce::Graphics& g)
{
	g.fillAll(kBg);
	g.setColour(kInk);
	g.setFont(juce::FontOptions(26.f, juce::Font::bold));
	g.drawText("A-01", 20, 10, 80, 34, juce::Justification::centredLeft);
	g.setColour(kDim);
	g.setFont(juce::FontOptions(12.f));
	g.drawText("8-bit CPU synth + step sequencer emulation  |  Starsky Carr", 90, 10, 400, 34, juce::Justification::centredLeft);

	for (auto& [r, name] : sections_)
	{
		g.setColour(kPanel); g.fillRoundedRectangle(r.toFloat(), 6.f);
		g.setColour(kAccent); g.setFont(juce::FontOptions(12.f, juce::Font::bold));
		g.drawText(name, r.getX() + 10, r.getY() + 4, r.getWidth() - 20, 16, juce::Justification::centredLeft);
	}

	// LCD-style waveform display
	g.setColour(kLcd); g.fillRoundedRectangle(scopeArea_.toFloat(), 4.f);
	{
		juce::Path p;
		const float w = (float)scopeArea_.getWidth() - 12, h = (float)scopeArea_.getHeight() - 12;
		const float x0 = (float)scopeArea_.getX() + 6, yc = (float)scopeArea_.getCentreY();
		for (int i = 0; i < 256; ++i)
		{
			const float x = x0 + w * i / 255.f, y = yc - scope_[(size_t)i] / 128.f * h * 0.5f;
			if (i == 0) p.startNewSubPath(x, y); else p.lineTo(x, y);
		}
		g.setColour(kLcdInk); g.strokePath(p, juce::PathStrokeType(1.5f));
	}

	g.setFont(juce::FontOptions(11.f));
	for (int r = 0; r < 5; ++r)
	{
		g.setColour(kDim);
		g.drawText(kStepRows[r], 20, steps_[0].v[(size_t)r].getY(), 50, 22, juce::Justification::centredLeft);
	}
	g.drawText("Switch", 20, steps_[0].sw.getY(), 50, 22, juce::Justification::centredLeft);
	for (int i = 0; i < 16; ++i)
	{
		const auto r = stepLeds_[(size_t)i].toFloat();
		const bool on = i == shownStep_;
		g.setColour(on ? kAccent : juce::Colour(0xff3a3c40));
		g.fillRoundedRectangle(r, 3.f);
		g.setColour(on ? kBg : kInk);
		g.setFont(juce::FontOptions(12.f, juce::Font::bold));
		g.drawText(juce::String(i + 1), r, juce::Justification::centred);
	}
}

void A01Editor::resized()
{
	sections_.clear();
	preset_.setBounds(kW - 232, 14, 220, 26);

	auto placeKnob = [&](const juce::String& id, int x, int y, int w = 72) {
		auto& k = *knobs_[id];
		k.l.setBounds(x, y, w, 16);
		k.s.setBounds(x, y + 16, w, 74);
	};
	auto placeChoice = [&](const juce::String& id, int x, int y, int w = 100) {
		auto& c = *choices_[id];
		c.l.setBounds(x, y, w, 16);
		c.c.setBounds(x, y + 16, w, 24);
	};
	auto section = [&](int x, int y, int w, int h, const char* name) { sections_.push_back({ { x, y, w, h }, name }); };

	// hardware bar
	{
		const int y = 50;
		section(12, y, kW - 24, 64, "HARDWARE");
		hwDevice_.setBounds(100, y + 5, 210, 24);
		hwChannel_.setBounds(316, y + 5, 70, 24);
		hwDevId_.setBounds(392, y + 5, 80, 24);
		hwSend_.setBounds(480, y + 5, 104, 24);
		hwNotes_.setBounds(586, y + 5, 100, 24);
		hwClock_.setBounds(688, y + 5, 100, 24);
		hwStatus_.setBounds(796, y + 5, 370, 24);
		hwTones_.setBounds(100, y + 35, 210, 24);
		hwPatterns_.setBounds(316, y + 35, 210, 24);
		hwPut_.setBounds(536, y + 35, 100, 24);
		hwPutPat_.setBounds(642, y + 35, 110, 24);
	}

	// four pages, as on the unit
	const int top = 124, h1 = 176;
	section(12, top, 330, h1, "OSC");
	placeChoice("wave", 22, top + 24, 96); toggles_["portaSw"]->b.setBounds(22, top + 70, 110, 24);
	placeKnob("pw", 124, top + 24, 68); placeKnob("portaTime", 194, top + 24, 68); placeKnob("octave", 264, top + 24, 68);
	section(350, top, 400, h1, "FIL");
	placeChoice("filterType", 358, top + 24, 110);   // wide enough for "Type 1 (LP)"
	placeKnob("cutoff", 472, top + 24, 68); placeKnob("reso", 540, top + 24, 68); placeKnob("envMod", 608, top + 24, 68); placeKnob("filterLfo", 676, top + 24, 68);
	section(758, top, 410, h1, "ENV");
	placeChoice("envMode", 768, top + 24, 96);
	placeKnob("attack", 872, top + 24); placeKnob("decay", 944, top + 24); placeKnob("sustain", 1016, top + 24); placeKnob("release", 1088, top + 24);

	const int top2 = top + h1 + 8, h2 = 130;
	section(12, top2, 330, h2, "LFO");
	placeChoice("lfoWave", 22, top2 + 24, 96);
	placeKnob("lfoPitch", 124, top2 + 24, 68); placeKnob("lfoRate", 194, top2 + 24, 68); placeKnob("lfoPwm", 264, top2 + 24, 68);
	section(350, top2, 400, h2, "DISPLAY");
	scopeArea_ = { 362, top2 + 24, 376, h2 - 34 };
	section(758, top2, 410, h2, "SYSTEM / OUTPUT");
	placeKnob("outGain", 772, top2 + 24); placeKnob("velSens", 848, top2 + 24); placeKnob("bend", 924, top2 + 24); placeKnob("masterTune", 1000, top2 + 24); placeKnob("srReduce", 1076, top2 + 24);

	// SEQ
	const int sy = top2 + h2 + 8, sh = 250;
	section(12, sy, kW - 24, sh, "SEQ");
	toggles_["seqRun"]->b.setBounds(70, sy + 2, 70, 22);
	toggles_["seqHost"]->b.setBounds(140, sy + 2, 120, 22);
	defaultPat_.setBounds(kW - 160, sy + 2, 136, 22);
	// pattern settings in one row: small knobs with the value beside them, then the choices
	const std::pair<const char*, int> small[] = { { "tempo", 270 }, { "lastStep", 350 }, { "shuffle", 430 } };
	for (const auto& [id, x] : small)
	{
		auto& k = *knobs_[id];
		k.s.setTextBoxStyle(juce::Slider::TextBoxRight, false, 34, 16);
		k.l.setBounds(x, sy + 2, 76, 14); k.s.setBounds(x, sy + 16, 76, 28);
	}
	placeChoice("order", 520, sy + 2, 110); placeChoice("scale", 640, sy + 2, 70); placeChoice("offStep", 720, sy + 2, 80);
	const int gx = 74, cw = (kW - 24 - gx - 8) / 16, gy = sy + 50;
	for (int i = 0; i < 16; ++i)
	{
		const int x = gx + i * cw;
		auto& s = steps_[(size_t)i];
		stepLeds_[(size_t)i] = { x + 2, gy, cw - 6, 18 };
		s.sw.setBounds(x, gy + 22, cw - 4, 22);
		for (int r = 0; r < 5; ++r) s.v[(size_t)r].setBounds(x, gy + 48 + r * 30, cw - 4, 26);
	}

	const int ky = sy + sh + 8;
	keyboard_.setBounds(12, ky, kW - 24, kH - ky - 10);
	keyboard_.setKeyWidth((float)(kW - 24) / 43.f);
}
