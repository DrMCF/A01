// PluginEditor.cpp
#include "PluginEditor.h"
#include "StarskySurface.h"
#include "BinaryData.h"

namespace {
const juce::Colour kBg(0xff292926), kPanel(0xff22221f), kInk(0xff202019), kAccent(0xffa3cd48), kDim(0xff555346),
                   kLcd(0xff121610), kLcdInk(0xffc9db9c), kBlue(0xffe7c442), kIvory(0xffe3d8b7);
// Shared drum sequencer normal/accent colours.
const juce::Colour kStepGreen(0xff91ad58), kStepYellow(0xffd0ae55);
constexpr int kW = 1280, kH = 850;
const char* kStepRows[5] = { "KEY", "GATE", "CUT", "RES", "VEL" };
const char* kStepIds[5] = { "note", "gate", "cut", "res", "vel" };
}

A01Look::A01Look()
{
    regular_ = juce::Typeface::createSystemTypefaceFor(BinaryData::BarlowCondensedMedium_ttf, BinaryData::BarlowCondensedMedium_ttfSize);
    bold_ = juce::Typeface::createSystemTypefaceFor(BinaryData::BarlowCondensedSemiBold_ttf, BinaryData::BarlowCondensedSemiBold_ttfSize);
    setDefaultSansSerifTypeface(regular_);
    setColour(juce::Label::textColourId, kInk);
    setColour(juce::Slider::textBoxTextColourId, kIvory);
    setColour(juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
    setColour(juce::Slider::textBoxBackgroundColourId, juce::Colours::transparentBlack);
    setColour(juce::ComboBox::textColourId, kIvory);
    setColour(juce::PopupMenu::backgroundColourId, kPanel);
    setColour(juce::PopupMenu::textColourId, kIvory);
    setColour(juce::PopupMenu::highlightedBackgroundColourId, juce::Colour(0xff3e5934));
    setColour(juce::PopupMenu::highlightedTextColourId, juce::Colours::white);
}
juce::Font A01Look::font(float h, bool bold) const { return juce::Font(juce::FontOptions(bold ? bold_ : regular_).withHeight(h)); }
juce::Font A01Look::getLabelFont(juce::Label& l) { return font(l.getFont().getHeight()); }
juce::Font A01Look::getComboBoxFont(juce::ComboBox&) { return font(15); }
juce::Font A01Look::getTextButtonFont(juce::TextButton&, int) { return font(15, true); }
juce::Font A01Look::getPopupMenuFont() { return font(17); }
void A01Look::drawRotarySlider(juce::Graphics& g, int x, int y, int w, int h, float p, float a0, float a1, juce::Slider&)
{
    yg8surface::knob(g, {(float)x, (float)y, (float)w, (float)h}, a0 + p * (a1 - a0));
}
void A01Look::drawComboBox(juce::Graphics& g, int w, int h, bool, int, int, int, int, juce::ComboBox&)
{
    yg8surface::well(g, {0, 0, (float)w, (float)h}, 5);
    g.setColour(kBlue); juce::Path p;
    p.addTriangle((float)w-16, (float)h*.43f, (float)w-8, (float)h*.43f, (float)w-12, (float)h*.65f); g.fillPath(p);
}
void A01Look::positionComboBoxText(juce::ComboBox& b, juce::Label& l)
{
    l.setBounds(6, 1, b.getWidth()-25, b.getHeight()-2); l.setFont(font(15));
    l.setColour(juce::Label::textColourId, kIvory); l.setJustificationType(juce::Justification::centredLeft);
}
void A01Look::drawButtonBackground(juce::Graphics& g, juce::Button& b, const juce::Colour&, bool over, bool down)
{
    yg8surface::key(g, b.getLocalBounds().toFloat(), b.getToggleState() ? kAccent : kIvory, b.getToggleState(), down);
    if (over) { g.setColour(juce::Colours::white.withAlpha(.06f)); g.fillRoundedRectangle(b.getLocalBounds().toFloat().reduced(5), 3); }
}
void A01Look::drawButtonText(juce::Graphics& g, juce::TextButton& b, bool, bool)
{
    g.setFont(font(15,true)); g.setColour(kInk); g.drawFittedText(b.getButtonText(), b.getLocalBounds().reduced(6,2), juce::Justification::centred,1);
}
void A01Look::drawToggleButton(juce::Graphics& g, juce::ToggleButton& b, bool over, bool)
{
    const bool on=b.getToggleState();
    yg8surface::lamp(g, {12, (float)b.getHeight()*.5f}, 21, on ? kAccent : kIvory, on);
    g.setFont(font(15,true)); g.setColour((bool)b.getProperties()["dark"] ? kIvory : kInk);
    if(over)g.setOpacity(.8f);
    g.drawFittedText(b.getButtonText(), 28, 0, b.getWidth()-29, b.getHeight(), juce::Justification::centredLeft, 1);
}
void A01Look::drawLinearSlider(juce::Graphics& g,int x,int y,int w,int h,float p,float,float,juce::Slider::SliderStyle,juce::Slider& s)
{
    auto r=juce::Rectangle<float>((float)x,(float)y,(float)w,(float)h);
    yg8surface::well(g,r,3);
    const float amount=juce::jlimit(0.f,1.f,(p-(float)x)/(float)juce::jmax(1,w));
    auto bar=r.reduced(3); bar.setWidth(bar.getWidth()*amount);
    const auto colour=s.getProperties()["note"].isVoid()?kStepGreen:kStepYellow;
    // Match the shared drum-step green/gold colours and fill/rim treatment.
    g.setColour(colour.withAlpha(.64f));g.fillRoundedRectangle(bar,2);
    if(bar.getWidth()>1.f){g.setColour(colour.withAlpha(.85f));g.drawRoundedRectangle(bar.reduced(.5f),2,1.2f);}
}

A01Editor::A01Editor(A01Processor& p)
	: AudioProcessorEditor(p), proc_(p), keyboard_(p.keyboardState, juce::MidiKeyboardComponent::horizontalKeyboard)
{
    setLookAndFeel(&look_);
    addAndMakeVisible(root_);
    root_.draw = [this](juce::Graphics& g) { paintPanel(g); };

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
		s.sw.setComponentID(a01::ids::step(i, "sw"));
		s.sw.addItemList(a01::ids::stepSw, 1);
		s.sw.setJustificationType(juce::Justification::centred);
		s.swA = std::make_unique<CA>(proc_.state, a01::ids::step(i, "sw"), s.sw);
		root_.addAndMakeVisible(s.sw);
		for (int r = 0; r < 5; ++r)
		{
			auto& sl = s.v[(size_t)r];
			sl.setSliderStyle(juce::Slider::LinearBar);
            sl.setColour(juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
            sl.setColour(juce::Slider::textBoxTextColourId, kIvory);
            sl.setColour(juce::Slider::textBoxBackgroundColourId, juce::Colours::transparentBlack);
            sl.setTextBoxStyle(juce::Slider::TextBoxBelow, false, 50, 20);
            sl.setComponentID(a01::ids::step(i, kStepIds[r]));
            sl.setName("Step " + juce::String(i+1) + " " + kStepRows[r]);
            if(r==0)sl.getProperties().set("note",true);
			sl.setVelocityBasedMode(true);
			sl.setColour(juce::Slider::trackColourId, (r == 0 ? kAccent : kBlue).withAlpha(0.55f));
			s.a[(size_t)r] = std::make_unique<SA>(proc_.state, a01::ids::step(i, kStepIds[r]), sl);
			root_.addAndMakeVisible(sl);
		}
	}

	for (int i = 0; i < proc_.getNumPrograms(); ++i) preset_.addItem(proc_.getProgramName(i), i + 1);
	preset_.setSelectedId(proc_.getCurrentProgram() + 1, juce::dontSendNotification);
	preset_.onChange = [this] { proc_.setCurrentProgram(preset_.getSelectedId() - 1); };
	root_.addAndMakeVisible(preset_);
	defaultPat_.onClick = [this] { proc_.loadDefaultPattern(); };
	root_.addAndMakeVisible(defaultPat_);
	keyboard_.setAvailableRange(24, 96);
	root_.addAndMakeVisible(keyboard_);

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
    hwStatus_.setFont(look_.font(13));
    for(auto* b : {&hwSend_, &hwNotes_, &hwClock_}) b->getProperties().set("dark",true);
	proc_.hardware.onStatus = [this](const juce::String& s) { statusText_ = s; statusAge_ = 0; };
	for (auto* comp : std::initializer_list<juce::Component*>{ &hwDevice_, &hwChannel_, &hwDevId_, &hwSend_, &hwNotes_, &hwClock_, &hwTones_, &hwPatterns_, &hwPut_, &hwPutPat_, &hwStatus_ })
		root_.addAndMakeVisible(comp);

    keyboard_.setColour(juce::MidiKeyboardComponent::whiteNoteColourId, kIvory);
    keyboard_.setColour(juce::MidiKeyboardComponent::blackNoteColourId, juce::Colour(0xff171814));
    keyboard_.setColour(juce::MidiKeyboardComponent::keyDownOverlayColourId, kAccent.withAlpha(.6f));
    keyboard_.setColour(juce::MidiKeyboardComponent::mouseOverKeyOverlayColourId, kBlue.withAlpha(.35f));
    keyboard_.setColour(juce::MidiKeyboardComponent::textLabelColourId, kDim);
    sequenceView_.setComponentID("view-sequencer");
    sequenceView_.setTooltip("Show or hide the sequencer editor. Playback continues while hidden.");
    sequenceView_.onClick=[this]{setSequencerVisible(!sequencerVisible_);};
    root_.addAndMakeVisible(sequenceView_);
    setResizable(true,true);
    setSequencerVisible((bool)proc_.state.state.getProperty("uiSequencerVisible",true));
    proc_.copyScope(scope_.data(), (int)scope_.size());
	startTimerHz(30);
}

A01Editor::~A01Editor() { stopTimer(); proc_.hardware.onStatus = nullptr; proc_.hardware.onLibraryChanged = nullptr; setLookAndFeel(nullptr); }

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
	k->s.setTextBoxStyle(juce::Slider::NoTextBox, false, 0, 0);
    k->s.setComponentID(id); k->s.setName(label);
    auto* par=proc_.state.getParameter(id);
    k->s.setDoubleClickReturnValue(true,par->convertFrom0to1(par->getDefaultValue()));
    k->s.onValueChange=[ptr=k.get(),par] {
        auto text=par->getText(par->convertTo0to1((float)ptr->s.getValue()),32);
        ptr->value.setText(text,juce::dontSendNotification);
        ptr->s.setTooltip(ptr->s.getName()+": "+text+" (double-click to reset)");
    };
    k->value.setFont(look_.font(13)); k->value.setColour(juce::Label::textColourId,kDim);
    k->value.setJustificationType(juce::Justification::centred);
	k->s.setRotaryParameters(juce::MathConstants<float>::pi * 1.2f, juce::MathConstants<float>::pi * 2.8f, true);
	k->a = std::make_unique<SA>(proc_.state, id, k->s);
	k->l.setText(label.toUpperCase(), juce::dontSendNotification);
	k->l.setJustificationType(juce::Justification::centred);
	k->l.setFont(look_.font(15,true));
	root_.addAndMakeVisible(k->s); root_.addAndMakeVisible(k->l); root_.addAndMakeVisible(k->value);
    k->s.onValueChange();
	auto& ref = *k; knobs_[id] = std::move(k); return ref;
}

A01Editor::Choice& A01Editor::choice(const juce::String& id, const juce::String& label)
{
	auto c = std::make_unique<Choice>();
	if (auto* par = dynamic_cast<juce::AudioParameterChoice*>(proc_.state.getParameter(id)))
		c->c.addItemList(par->choices, 1);
	c->a = std::make_unique<CA>(proc_.state, id, c->c);
	c->c.setComponentID(id); c->c.setName(label);
	c->l.setText(label.toUpperCase(), juce::dontSendNotification);
	c->l.setFont(look_.font(14,true));
	root_.addAndMakeVisible(c->c); root_.addAndMakeVisible(c->l);
	auto& ref = *c; choices_[id] = std::move(c); return ref;
}

A01Editor::Toggle& A01Editor::toggle(const juce::String& id, const juce::String& label)
{
	auto t = std::make_unique<Toggle>();
	t->b.setButtonText(label.toUpperCase()); t->b.setComponentID(id);
	t->a = std::make_unique<BA>(proc_.state, id, t->b);
	root_.addAndMakeVisible(t->b);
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
	if (s != shownStep_) { shownStep_ = s; if(sequencerVisible_)root_.repaint(30,440,kW-60,30); }
	proc_.copyScope(scope_.data(), (int)scope_.size());
	root_.repaint(scopeArea_);
	if (preset_.getSelectedId() != proc_.getCurrentProgram() + 1)
		preset_.setSelectedId(proc_.getCurrentProgram() + 1, juce::dontSendNotification);
}

void A01Editor::setSequencerVisible(bool visible)
{
    float scale=getWidth()>0?(float)getWidth()/kW:.9f;
    sequencerVisible_=visible;
    logicalHeight_=visible?kH:566;
    if(getWidth()==0)if(auto* d=juce::Desktop::getInstance().getDisplays().getPrimaryDisplay())
        scale=juce::jmin(scale,(float)(d->userArea.getWidth()-80)/kW,(float)(d->userArea.getHeight()-100)/logicalHeight_);
    scale=juce::jlimit(.6f,1.5f,scale);
    sequenceView_.setButtonText(visible?"Hide sequencer":"Show sequencer");
    sequenceView_.setToggleState(visible,juce::dontSendNotification);
    proc_.state.state.setProperty("uiSequencerVisible",visible,nullptr);
    getConstrainer()->setFixedAspectRatio((double)kW/logicalHeight_);
    setResizeLimits(768,juce::roundToInt(logicalHeight_*.6f),1920,juce::roundToInt(logicalHeight_*1.5f));
    setSize(juce::roundToInt(kW*scale),juce::roundToInt(logicalHeight_*scale));
    resized();root_.repaint();
}

void A01Editor::paint(juce::Graphics& g) { g.fillAll(kBg); }

void A01Editor::paintPanel(juce::Graphics& g)
{
    yg8surface::panel(g,{10,8,(float)kW-20,(float)logicalHeight_-16});
    for(auto p:{juce::Point<float>(32,30),{(float)kW-32,30},{32,(float)logicalHeight_-30},{(float)kW-32,(float)logicalHeight_-30}})
        yg8surface::screw(g,p.x,p.y);
    g.setColour(kInk); g.setFont(juce::FontOptions("Arial",43.f,juce::Font::bold|juce::Font::italic));
    g.drawText("OCTET",58,18,174,49,juce::Justification::centredLeft);
    g.setColour(juce::Colour(0xffb69530)); g.fillRect(60,67,158,3);
    g.setColour(kInk); g.setFont(juce::FontOptions("Arial",12.f,juce::Font::bold|juce::Font::italic));
    g.drawText("by Starsky Carr",60,73,150,17,juce::Justification::centredLeft);
    g.setFont(look_.font(16,true)); g.drawText("8-BIT GENERATOR",242,24,180,22,juce::Justification::centredLeft);
    g.setFont(look_.font(13)); g.setColour(kDim);
    g.drawText("SYNTHESIZER + 16-STEP SEQUENCER",242,49,190,20,juce::Justification::centredLeft);
    g.setFont(look_.font(13,true)); g.drawText("PRESET",946,27,56,30,juce::Justification::centredLeft);

    for(auto& [r,name]:sections_) {
        g.setColour(kInk);g.setFont(look_.font(19,true));
        g.drawText(name,r.getX(),r.getY(),r.getWidth(),23,juce::Justification::centredLeft);
        g.setColour(kInk.withAlpha(.28f));g.drawHorizontalLine(r.getY()+25,(float)r.getX(),(float)r.getRight());
    }
    g.setColour(kInk.withAlpha(.24f));
    for(int x:{376,812})g.drawVerticalLine(x,105.f,236.f);
    if(sequencerVisible_){for(int x:{376,812})g.drawVerticalLine(x,249.f,348.f);}
    else g.drawVerticalLine(624,249.f,376.f);

    // Recessed phosphor scope, using the same warm palette as the other instruments.
    yg8surface::well(g,scopeArea_.toFloat(),7);
    auto inner=scopeArea_.reduced(7).toFloat();
    {juce::Graphics::ScopedSaveState save(g);g.reduceClipRegion(inner.toNearestInt());
        g.setColour(kLcdInk.withAlpha(.07f));
        for(float x=inner.getX();x<inner.getRight();x+=24)g.drawVerticalLine((int)x,inner.getY(),inner.getBottom());
        for(float y=inner.getY();y<inner.getBottom();y+=10)g.drawHorizontalLine((int)y,inner.getX(),inner.getRight());
        juce::Path trace;float cy=inner.getCentreY();
        for(int i=0;i<256;++i){float x=inner.getX()+inner.getWidth()*i/255.f,y=cy-scope_[(size_t)i]/128.f*inner.getHeight()*.42f;
            if(i==0)trace.startNewSubPath(x,y);else trace.lineTo(x,y);}
        g.setColour(kLcdInk.withAlpha(.08f));g.strokePath(trace,juce::PathStrokeType(5));
        g.setColour(kLcdInk);g.strokePath(trace,juce::PathStrokeType(1.25f));
    }
    if(sequencerVisible_) {
    // All step values sit in a single dark strip, with live green/gold bar fills.
    yg8surface::well(g,{34,438,1212,222},10);
    g.setFont(look_.font(13,true));g.setColour(kIvory);
    g.drawText("STEP",46,446,43,20,juce::Justification::centredLeft);
    g.drawText("STATE",46,471,43,20,juce::Justification::centredLeft);
    for(int r=0;r<5;++r)g.drawText(kStepRows[r],46,steps_[0].v[(size_t)r].getY(),43,28,juce::Justification::centredLeft);
    for(int i=0;i<16;++i){auto r=stepLeds_[(size_t)i].toFloat();const bool on=i==shownStep_;
        yg8surface::lamp(g,{r.getX()+10,r.getCentreY()},14,on?kStepGreen:kIvory,on);
        g.setColour(on?kStepGreen:kIvory);g.setFont(look_.font(14,true));
        g.drawText(juce::String(i+1),r.translated(12,0),juce::Justification::centred);
    }
    }
    const float shift=sequencerVisible_?0.f:-284.f;
    yg8surface::well(g,{34,671+shift,1212,57},7);
    yg8surface::well(g,{34,741+shift,1212,78},9);
    g.setColour(kIvory);g.setFont(look_.font(15,true));
    g.drawText("HARDWARE",48,750+(int)shift,77,24,juce::Justification::centredLeft);
    g.setFont(look_.font(12));g.setColour(kIvory.withAlpha(.65f));
    g.drawText("MIDI / SYSEX",48,783+(int)shift,77,22,juce::Justification::centredLeft);
}

void A01Editor::resized()
{
    const float scale=juce::jmin((float)getWidth()/kW,(float)getHeight()/logicalHeight_);
    root_.setBounds(0,0,kW,logicalHeight_);root_.setTransform(juce::AffineTransform::scale(scale));
    sections_.clear();preset_.setBounds(1004,29,210,28);
    sequenceView_.setBounds(1050,65,164,27);
    scopeArea_={454,23,444,59};
    auto section=[&](int x,int y,int w,const char* text){sections_.push_back({{x,y,w,116},text});};
    auto placeKnob=[&](const char* id,int x,int y,int w=72){auto& k=*knobs_[id];
        k.l.setBounds(x,y,w,18);k.s.setBounds(x,y+19,w,65);k.value.setBounds(x,y+84,w,17);};
    auto placeChoice=[&](const char* id,int x,int y,int w){auto& c=*choices_[id];c.l.setBounds(x,y,w,18);c.c.setBounds(x,y+22,w,27);};

    section(48,101,311,"OSCILLATOR");
    placeChoice("wave",48,137,91);toggles_["portaSw"]->b.setBounds(48,197,105,26);
    placeKnob("pw",144,137,68);placeKnob("portaTime",214,137,72);placeKnob("octave",290,137,68);
    section(394,101,400,"FILTER");
    placeChoice("filterType",394,137,103);
    placeKnob("cutoff",503,137);placeKnob("reso",577,137);placeKnob("envMod",651,137,68);placeKnob("filterLfo",721,137,72);
    section(830,101,402,"ENVELOPE");
    placeChoice("envMode",830,137,93);
    placeKnob("attack",930,137);placeKnob("decay",1004,137);placeKnob("sustain",1078,137);placeKnob("release",1152,137);

    for(const char* id:{"tempo","lastStep","shuffle"}){auto& k=*knobs_[id];k.s.setVisible(sequencerVisible_);k.l.setVisible(sequencerVisible_);k.value.setVisible(sequencerVisible_);}
    for(const char* id:{"order","scale","offStep"}){choices_[id]->c.setVisible(sequencerVisible_);choices_[id]->l.setVisible(sequencerVisible_);}
    for(const char* id:{"seqRun","seqHost"})toggles_[id]->b.setVisible(sequencerVisible_);
    defaultPat_.setVisible(sequencerVisible_);
    for(auto& step:steps_){step.sw.setVisible(sequencerVisible_);for(auto& value:step.v)value.setVisible(sequencerVisible_);}
    if(sequencerVisible_) {
    section(48,249,311,"LFO");
    placeChoice("lfoWave",48,283,91);
    placeKnob("lfoRate",144,283,68);placeKnob("lfoPitch",214,283,72);placeKnob("lfoPwm",290,283,68);
    section(394,249,400,"SYSTEM / OUTPUT");
    placeKnob("velSens",394,283);placeKnob("bend",474,283);placeKnob("masterTune",554,283);placeKnob("srReduce",634,283);placeKnob("outGain",714,283,80);
    section(830,249,402,"PATTERN SETTINGS");
    placeKnob("tempo",830,283);placeKnob("lastStep",916,283);placeKnob("shuffle",1002,283);
    placeChoice("scale",1090,283,66);placeChoice("offStep",1166,283,66);

    } else {
        section(48,249,558,"LFO");
        placeChoice("lfoWave",48,283,114);
        placeKnob("lfoRate",206,283,80);placeKnob("lfoPitch",358,283,80);placeKnob("lfoPwm",510,283,80);
        section(644,249,588,"SYSTEM / OUTPUT");
        placeKnob("velSens",654,283,80);placeKnob("bend",774,283,80);placeKnob("masterTune",894,283,80);placeKnob("srReduce",1014,283,80);placeKnob("outGain",1134,283,80);
    }

    // Transport controls remain on metal, immediately above the pattern grid.
    toggles_["seqRun"]->b.setBounds(48,401,80,28);
    toggles_["seqHost"]->b.setBounds(136,401,138,28);
    choices_["order"]->l.setBounds(306,404,75,22);choices_["order"]->c.setBounds(384,401,140,28);
    defaultPat_.setBounds(1090,399,142,32);

    const int gx=96,cw=71;
    for(int i=0;i<16;++i){int x=gx+i*cw;auto& s=steps_[(size_t)i];
        stepLeds_[(size_t)i]={x,445,64,20};
        s.sw.setBounds(x,470,65,25);
        for(int r=0;r<5;++r)s.v[(size_t)r].setBounds(x,502+r*30,65,26);
    }
    const int shift=sequencerVisible_?0:-284;
    keyboard_.setBounds(39,676+shift,1202,46);keyboard_.setKeyWidth(28.f);
    hwDevice_.setBounds(135,751+shift,198,25);hwChannel_.setBounds(343,751+shift,70,25);hwDevId_.setBounds(423,751+shift,76,25);
    hwSend_.setBounds(516,750+shift,102,26);hwNotes_.setBounds(628,750+shift,102,26);hwClock_.setBounds(740,750+shift,107,26);
    hwStatus_.setBounds(862,751+shift,366,25);hwStatus_.setColour(juce::Label::textColourId,kAccent);
    hwTones_.setBounds(135,785+shift,198,25);hwPatterns_.setBounds(343,785+shift,198,25);
    hwPut_.setBounds(560,782+shift,116,32);hwPutPat_.setBounds(686,782+shift,124,32);
}
