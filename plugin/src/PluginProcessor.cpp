// PluginProcessor.cpp
#include "PluginProcessor.h"
#include "PluginEditor.h"

A01Processor::A01Processor()
	: AudioProcessor(BusesProperties().withOutput("Output", juce::AudioChannelSet::stereo(), true)),
	  state(*this, nullptr, "A01", a01::createLayout())
{
	portaTime_ = state.getParameter("portaTime");
}

bool A01Processor::isBusesLayoutSupported(const BusesLayout& layouts) const
{
	const auto& out = layouts.getMainOutputChannelSet();
	return out == juce::AudioChannelSet::stereo() || out == juce::AudioChannelSet::mono();
}

void A01Processor::prepareToPlay(double sampleRate, int)
{
	engine_.prepare(sampleRate);
	keyboardState.reset();
}

void A01Processor::handleMidi(const juce::MidiMessage& m)
{
	hardware.forwardMessage(m);
	if (m.isNoteOn()) engine_.noteOn(m.getNoteNumber(), m.getVelocity());
	else if (m.isNoteOff()) engine_.noteOff(m.getNoteNumber());
	else if (m.isPitchWheel()) engine_.pitchBend(m.getPitchWheelValue());
	else if (m.isAllNotesOff() || m.isAllSoundOff()) engine_.allNotesOff();
	else if (m.isResetAllControllers()) engine_.resetControllers();
	else if (m.isController())
	{
		const int cc = m.getControllerNumber(), v = m.getControllerValue();
		if (cc == 1) engine_.modWheel(v);
		else if (cc == a01::kCcHold) engine_.hold(v >= 64);
		else if (cc == a01::kCcPortaTime && portaTime_ != nullptr)
		{
			const float n = portaTime_->convertTo0to1((float)juce::jlimit(1, 126, v));
			if (std::abs(portaTime_->getValue() - n) > 1e-4f) portaTime_->setValueNotifyingHost(n);
		}
		else if (cc >= 71 && cc <= 77) engine_.controlOffset(cc, v);
	}
	else if (m.isProgramChange())
	{
		pendingProgram_ = m.getProgramChangeNumber() % getNumPrograms();
		triggerAsyncUpdate();
	}
}

void A01Processor::processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
	juce::ScopedNoDenormals noDenormals;
	const int n = buffer.getNumSamples();
	keyboardState.processNextMidiBuffer(midi, 0, n, true);

	reader_.read(params_);
	engine_.setParams(params_);

	bool valid = false, playing = false; double ppq = 0, bpm = 120;
	if (auto* ph = getPlayHead())
		if (auto pos = ph->getPosition())
		{
			playing = pos->getIsPlaying();
			if (auto q = pos->getPpqPosition()) { ppq = *q; valid = true; }
			if (auto b = pos->getBpm()) bpm = *b;
			if (juce::JUCEApplicationBase::isStandaloneApp()) valid = false;   // standalone: internal tempo
		}
	engine_.setHostTransport(valid, playing, ppq, bpm);

	float* L = buffer.getWritePointer(0);
	float* R = buffer.getNumChannels() > 1 ? buffer.getWritePointer(1) : nullptr;
	juce::HeapBlock<float> scratch;
	if (R == nullptr) { scratch.malloc((size_t)n); R = scratch.get(); }

	int pos = 0;
	engine_.seqEvents().clear();
	for (const auto meta : midi)
	{
		const int at = juce::jlimit(0, n, meta.samplePosition);
		if (at > pos) { engine_.setEventOffset(pos); engine_.render(L + pos, R + pos, at - pos); pos = at; }
		handleMidi(meta.getMessage());
	}
	if (pos < n) { engine_.setEventOffset(pos); engine_.render(L + pos, R + pos, n - pos); }

	for (const auto& e : engine_.seqEvents())
		hardware.addSeqEvent(juce::jlimit(0, n - 1, e.sample), e.on, e.note, e.velocity, e.cutoffOfs, e.resoOfs);
	engine_.seqEvents().clear();
	for (int ch = 2; ch < buffer.getNumChannels(); ++ch) buffer.clear(ch, 0, n);

	hardware.processTransport(valid && playing, ppq, bpm, n, getSampleRate());
	currentStepUi = engine_.currentStep();
	{
		const juce::SpinLock::ScopedTryLockType sl(scopeLock_);
		if (sl.isLocked()) engine_.copyScope(scope_.data(), (int)scope_.size());
	}
}

void A01Processor::handleAsyncUpdate()
{
	const int p = pendingProgram_.exchange(-1);
	if (p >= 0) setCurrentProgram(p);
}

void A01Processor::loadDefaultPattern()
{
	for (auto* p : getParameters())
		if (auto* r = dynamic_cast<juce::RangedAudioParameter*>(p))
		{
			const auto id = r->getParameterID();
			if (id.startsWithChar('s') && juce::CharacterFunctions::isDigit(id[1])) r->setValueNotifyingHost(r->getDefaultValue());
		}
	for (auto id : { "lastStep", "shuffle", "order", "scale", "offStep" })
		if (auto* r = state.getParameter(id)) r->setValueNotifyingHost(r->getDefaultValue());
}

void A01Processor::setCurrentProgram(int index)
{
	const auto& presets = a01::factoryPresets();
	if (index < 0 || index >= (int)presets.size()) return;
	currentProgram_ = index;
	// a tone only touches the tone parameters (as on the unit: tones and patterns are stored separately)
	for (const auto& f : a01::kToneMap)
		if (auto* r = state.getParameter(f.id)) r->setValueNotifyingHost(r->getDefaultValue());
	for (const auto& [id, v] : presets[(size_t)index].values)
		if (auto* r = state.getParameter(id)) r->setValueNotifyingHost(r->convertTo0to1(v));
	if (hardware.isOpen() && hardware.getSendChanges()) hardware.sendWholeTone();
}

const juce::String A01Processor::getProgramName(int index)
{
	const auto& presets = a01::factoryPresets();
	return index >= 0 && index < (int)presets.size() ? juce::String(presets[(size_t)index].name) : juce::String();
}

void A01Processor::getStateInformation(juce::MemoryBlock& destData)
{
	auto st = state.copyState();
	st.setProperty("program", currentProgram_, nullptr);
	hardware.saveTo(st);
	if (auto xml = st.createXml()) copyXmlToBinary(*xml, destData);
}

void A01Processor::setStateInformation(const void* data, int sizeInBytes)
{
	if (auto xml = getXmlFromBinary(data, sizeInBytes))
		if (xml->hasTagName(state.state.getType()))
		{
			auto vt = juce::ValueTree::fromXml(*xml);
			currentProgram_ = vt.getProperty("program", 0);
			state.replaceState(vt);
			hardware.loadFrom(vt);
		}
}

juce::AudioProcessorEditor* A01Processor::createEditor() { return new A01Editor(*this); }
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new A01Processor(); }
