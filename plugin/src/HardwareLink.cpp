// HardwareLink.cpp
#include "HardwareLink.h"
#include "Params.h"

using juce::uint8;
using juce::uint32;

HardwareLink::HardwareLink(juce::AudioProcessorValueTreeState& state)
	: state_(state), dirty_(std::size(a01::kToneMap))
{
	for (const auto& f : a01::kToneMap)
	{
		fieldParam_.push_back(state_.getParameter(f.id));
		state_.addParameterListener(f.id, this);
	}
	for (auto& d : dirty_) d = false;
	outBuf_.ensureSize(8192);   // filled on the audio thread: no allocation there
	startTimer(10);
}

HardwareLink::~HardwareLink()
{
	stopTimer();
	{ const juce::ScopedLock sl(deviceLock_); if (in_) in_->stop(); in_.reset(); }
	for (const auto& f : a01::kToneMap) state_.removeParameterListener(f.id, this);
}

// ------------------------------------------------------------------ SysEx helpers
uint8 HardwareLink::checksum(const uint8* p, int n)
{
	int sum = 0;
	for (int i = 0; i < n; ++i) sum += p[i];
	return (uint8)((128 - (sum % 128)) & 0x7F);
}

juce::MemoryBlock HardwareLink::makeDt1(uint8 dev, uint32 addr, const uint8* data, int n)
{
	juce::MemoryBlock b;
	const uint8 head[] = { 0xF0, 0x41, dev, a01::kModelId[0], a01::kModelId[1], a01::kModelId[2], a01::kModelId[3], 0x12 };
	b.append(head, sizeof(head));
	uint8 body[4 + 256];
	body[0] = (uint8)(addr >> 24); body[1] = (uint8)(addr >> 16); body[2] = (uint8)(addr >> 8); body[3] = (uint8)addr;
	n = juce::jmin(n, 256);
	for (int i = 0; i < n; ++i) body[4 + i] = data[i] & 0x7F;
	b.append(body, (size_t)(4 + n));
	const uint8 tail[] = { checksum(body, 4 + n), 0xF7 };
	b.append(tail, 2);
	return b;
}

juce::MemoryBlock HardwareLink::makeRq1(uint8 dev, uint32 addr, uint32 size)
{
	juce::MemoryBlock b;
	const uint8 head[] = { 0xF0, 0x41, dev, a01::kModelId[0], a01::kModelId[1], a01::kModelId[2], a01::kModelId[3], 0x11 };
	b.append(head, sizeof(head));
	const uint8 body[8] = { (uint8)(addr >> 24), (uint8)(addr >> 16), (uint8)(addr >> 8), (uint8)addr,
	                        (uint8)(size >> 24), (uint8)(size >> 16), (uint8)(size >> 8), (uint8)size };
	b.append(body, 8);
	const uint8 tail[] = { checksum(body, 8), 0xF7 };
	b.append(tail, 2);
	return b;
}

// ------------------------------------------------------------------ device
void HardwareLink::setDevice(const juce::String& identifier)
{
	const juce::ScopedLock sl(deviceLock_);
	if (identifier == deviceId_ && (out_ != nullptr || identifier.isEmpty())) return;
	out_.reset();
	if (in_) { in_->stop(); in_.reset(); }
	deviceId_ = identifier;
	if (identifier.isEmpty()) return;
	out_ = juce::MidiOutput::openDevice(identifier);
	juce::String name;
	for (auto& d : juce::MidiOutput::getAvailableDevices()) if (d.identifier == identifier) name = d.name;
	for (auto& d : juce::MidiInput::getAvailableDevices())
		if (d.name == name) { in_ = juce::MidiInput::openDevice(d.identifier, this); if (in_) in_->start(); break; }
}

bool HardwareLink::isOpen() const { const juce::ScopedLock sl(deviceLock_); return out_ != nullptr; }
bool HardwareLink::hasInput() const { const juce::ScopedLock sl(deviceLock_); return in_ != nullptr; }

void HardwareLink::send(const juce::MidiMessage& m)
{
	const juce::ScopedLock sl(deviceLock_);
	if (out_) out_->sendMessageNow(m);
}

void HardwareLink::sendSysex(const juce::MemoryBlock& b)
{
	send(juce::MidiMessage(b.getData(), (int)b.getSize()));
}

// ------------------------------------------------------------------ tone
int HardwareLink::storedValue(int i) const
{
	auto* p = fieldParam_[(size_t)i];
	if (p == nullptr) return 0;
	const int v = juce::roundToInt(p->convertFrom0to1(p->getValue()));
	return juce::jlimit(0, 127, v + a01::kToneMap[i].bias);
}

void HardwareLink::parameterChanged(const juce::String& id, float)
{
	if (!sendChanges_ || applying_) return;
	for (size_t i = 0; i < std::size(a01::kToneMap); ++i)
		if (id == a01::kToneMap[i].id) dirty_[i] = true;   // sent by the timer, latest value wins
}

void HardwareLink::sendWholeTone()
{
	std::array<uint8, 0x28> raw = toneRawValid_ ? toneRaw_ : std::array<uint8, 0x28>{};
	if (!toneRawValid_) { const char* nm = "A-01 Plugin     "; for (int i = 0; i < 16; ++i) raw[(size_t)i] = (uint8)nm[i]; }
	for (int i = 0; i < (int)std::size(a01::kToneMap); ++i)
		raw[(size_t)a01::kToneMap[i].offset] = (uint8)storedValue(i);
	sendSysex(makeDt1(devId_, a01::kTempTone, raw.data(), (int)raw.size()));
}

void HardwareLink::requestTone()
{
	sendSysex(makeRq1(devId_, a01::kTempTone, a01::kToneSize));
	if (onStatus) onStatus(hasInput() ? "tone requested..." : "no MIDI input from the unit");
}

void HardwareLink::applyToneBytes(uint32 offset, const uint8* d, int n)
{
	for (int k = 0; k < n; ++k)
		if (offset + (uint32)k < toneRaw_.size()) toneRaw_[offset + (size_t)k] = d[k];
	if (offset == 0 && n >= (int)a01::kToneSize) toneRawValid_ = true;
	applying_ = true;
	for (int i = 0; i < (int)std::size(a01::kToneMap); ++i)
	{
		const auto& f = a01::kToneMap[i];
		if (f.offset < (int)offset || f.offset >= (int)offset + n) continue;
		if (auto* p = fieldParam_[(size_t)i])
		{
			const float v = (float)(d[f.offset - (int)offset] - f.bias);
			p->setValueNotifyingHost(p->convertTo0to1(juce::jlimit(p->getNormalisableRange().start, p->getNormalisableRange().end, v)));
		}
	}
	applying_ = false;
}

void HardwareLink::handleIncomingMidiMessage(juce::MidiInput*, const juce::MidiMessage& m)
{
	if (!m.isSysEx()) return;
	const juce::ScopedLock sl(rxLock_);
	if (rx_.size() < 64) rx_.emplace_back(m.getRawData(), (size_t)m.getRawDataSize());
}

// ------------------------------------------------------------------ notes / transport
void HardwareLink::forwardMessage(const juce::MidiMessage& m)
{
	if (!playNotes_) return;
	if (!(m.isNoteOnOrOff() || m.isPitchWheel() || m.isController())) return;
	const auto* d = m.getRawData();
	const uint32_t packed = (uint32_t)d[0] | ((uint32_t)d[1] << 8) | ((uint32_t)(m.getRawDataSize() > 2 ? d[2] : 0) << 16);
	int s1, n1, s2, n2;
	fifo_.prepareToWrite(1, s1, n1, s2, n2);
	if (n1 > 0) fifoBuf_[(size_t)s1] = packed;
	else if (n2 > 0) fifoBuf_[(size_t)s2] = packed;
	fifo_.finishedWrite(n1 + n2);
}

void HardwareLink::addSeqEvent(int pos, bool on, int note, int velocity, int cutOfs, int resOfs)
{
	if (!playNotes_) return;
	const int ch = channel_;
	if (on)
	{
		// the unit's own sequencer sends per-step cutoff/resonance as relative CC 74 / 71 (64 = no change)
		outBuf_.addEvent(juce::MidiMessage::controllerEvent(ch, 74, juce::jlimit(0, 127, 64 + cutOfs)), pos);
		outBuf_.addEvent(juce::MidiMessage::controllerEvent(ch, 71, juce::jlimit(0, 127, 64 + resOfs)), pos);
		outBuf_.addEvent(juce::MidiMessage::noteOn(ch, note, (uint8)juce::jlimit(1, 127, velocity)), pos);
	}
	else
		outBuf_.addEvent(juce::MidiMessage::noteOff(ch, note), pos);
}

void HardwareLink::processTransport(bool playing, double ppq, double bpm, int numSamples, double sampleRate)
{
	if (sampleRate <= 0) return;
	if (syncClock_)
	{
		if (playing && !wasPlaying_) { outBuf_.addEvent(juce::MidiMessage::midiStart(), 0); lastTick_ = std::floor(ppq * 24.0) - 1; }
		else if (!playing && wasPlaying_) outBuf_.addEvent(juce::MidiMessage::midiStop(), 0);
		if (playing && bpm > 0)
		{
			const double ppqPerSample = bpm / 60.0 / sampleRate;
			const double endTick = (ppq + ppqPerSample * numSamples) * 24.0;
			for (double t = std::floor(ppq * 24.0); t < endTick; t += 1.0)
			{
				if (t <= lastTick_) continue;
				const int pos = juce::jlimit(0, numSamples - 1, (int)std::lround((t / 24.0 - ppq) / ppqPerSample));
				outBuf_.addEvent(juce::MidiMessage::midiClock(), pos);
				lastTick_ = t;
			}
		}
	}
	wasPlaying_ = playing;
	flushBlock(sampleRate);
}

void HardwareLink::flushBlock(double sampleRate)
{
	if (!outBuf_.isEmpty())
	{
		const juce::ScopedTryLock sl(deviceLock_);
		if (sl.isLocked() && out_)
			out_->sendBlockOfMessages(outBuf_, juce::Time::getMillisecondCounterHiRes() + 1.0, sampleRate);
	}
	outBuf_.clear();
}

// ------------------------------------------------------------------ timer (message thread)
void HardwareLink::timerCallback()
{
	// SysEx from the unit
	std::vector<juce::MemoryBlock> rx;
	{ const juce::ScopedLock sl(rxLock_); rx.swap(rx_); }
	for (auto& b : rx)
	{
		const auto* d = (const uint8*)b.getData();
		const int n = (int)b.getSize();
		// F0 41 dev 00 00 00 1B 12 a a a a data... sum F7
		if (n < 15 || d[1] != 0x41 || d[3] != 0 || d[4] != 0 || d[5] != 0 || d[6] != 0x1B || d[7] != 0x12) continue;
		const uint32 addr = ((uint32)d[8] << 24) | ((uint32)d[9] << 16) | ((uint32)d[10] << 8) | d[11];
		const int len = n - 14;
		if (checksum(d + 8, 4 + len) != d[12 + len]) { if (onStatus) onStatus("SysEx checksum error"); continue; }
		if (addr >= a01::kTempTone && addr < a01::kTempTone + a01::kToneSize)
		{
			applyToneBytes(addr - a01::kTempTone, d + 12, len);
			if (onStatus) onStatus("tone received from unit");
		}
	}

	const int ch = channel_;
	int s1, n1, s2, n2;
	fifo_.prepareToRead(fifo_.getNumReady(), s1, n1, s2, n2);
	auto sendPacked = [&](uint32_t v) {
		const uint8 st = (uint8)((v & 0xF0) | ((ch - 1) & 0x0F));
		send(juce::MidiMessage(st, (int)((v >> 8) & 0x7F), (int)((v >> 16) & 0x7F)));
	};
	for (int i = 0; i < n1; ++i) sendPacked(fifoBuf_[(size_t)(s1 + i)]);
	for (int i = 0; i < n2; ++i) sendPacked(fifoBuf_[(size_t)(s2 + i)]);
	fifo_.finishedRead(n1 + n2);

	for (size_t i = 0; i < dirty_.size(); ++i)
		if (dirty_[i].exchange(false))
		{
			const uint8 v = (uint8)storedValue((int)i);
			sendSysex(makeDt1(devId_, a01::kTempTone + (uint32)a01::kToneMap[i].offset, &v, 1));
		}
}

void HardwareLink::saveTo(juce::ValueTree& v) const
{
	v.setProperty("hwDevice", deviceId_, nullptr);
	v.setProperty("hwChannel", channel_.load(), nullptr);
	v.setProperty("hwDevId", (int)devId_.load(), nullptr);
	v.setProperty("hwSend", sendChanges_.load(), nullptr);
	v.setProperty("hwNotes", playNotes_.load(), nullptr);
	v.setProperty("hwClock", syncClock_.load(), nullptr);
}

void HardwareLink::loadFrom(const juce::ValueTree& v)
{
	setChannel(v.getProperty("hwChannel", 1));
	setDeviceIdByte(v.getProperty("hwDevId", (int)a01::kDefaultDevice));
	setSendChanges(v.getProperty("hwSend", true));
	setPlayNotes(v.getProperty("hwNotes", false));
	setSyncClock(v.getProperty("hwClock", false));
	setDevice(v.getProperty("hwDevice", juce::String()).toString());
}
