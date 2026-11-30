// HardwareLink.cpp
#include "HardwareLink.h"
#include "Params.h"

using juce::uint8;
using juce::uint32;

namespace {
// pattern sub-blocks (offset from the pattern base, e.g. 00 40 00 00)
constexpr uint32 kPatCommon = 0x0000, kPatSw = 0x1000, kPatNote = 0x1100, kPatVel = 0x1200, kPatGate = 0x1300,
                 kPatCut = 0x1400, kPatRes = 0x1500, kPatName = 0x2000;
constexpr uint32 kUserTone = 0x01200000, kUserPattern = 0x01400000;   // + n * 0x10000

const char* kStepFields[] = { "sw", "note", "gate", "cut", "res", "vel" };
const char* kPatternFields[] = { "lastStep", "scale", "offStep" };

bool isPatternParam(const juce::String& id)
{
	if (id.startsWithChar('s') && juce::CharacterFunctions::isDigit(id[1])) return true;
	for (auto* f : kPatternFields) if (id == f) return true;
	return false;
}

juce::String nameOf(const uint8* p, int n)
{
	juce::String s;
	for (int i = 0; i < n; ++i) s += (p[i] >= 32 && p[i] < 127) ? (juce::juce_wchar)p[i] : (juce::juce_wchar)' ';
	return s.trimEnd();
}
}

HardwareLink::HardwareLink(juce::AudioProcessorValueTreeState& state)
	: state_(state), dirty_(std::size(a01::kToneMap))
{
	for (const auto& f : a01::kToneMap) fieldParam_.push_back(state_.getParameter(f.id));
	for (auto* p : state_.processor.getParameters())
		if (auto* r = dynamic_cast<juce::RangedAudioParameter*>(p)) state_.addParameterListener(r->getParameterID(), this);
	for (auto& d : dirty_) d = false;
	outBuf_.ensureSize(8192);   // filled on the audio thread: no allocation there
	rx_.reserve(1024);
	loadLibrary();
	startTimer(10);
}

HardwareLink::~HardwareLink()
{
	stopTimer();
	{ const juce::ScopedLock sl(deviceLock_); if (in_) in_->stop(); in_.reset(); }
	for (auto* p : state_.processor.getParameters())
		if (auto* r = dynamic_cast<juce::RangedAudioParameter*>(p)) state_.removeParameterListener(r->getParameterID(), this);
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

void HardwareLink::queueSysex(const juce::MemoryBlock& b) { tx_.push_back(b); }

// ------------------------------------------------------------------ parameters
int HardwareLink::storedValue(int i) const
{
	auto* p = fieldParam_[(size_t)i];
	if (p == nullptr) return 0;
	const int v = juce::roundToInt(p->convertFrom0to1(p->getValue()));
	return juce::jlimit(0, 127, v + a01::kToneMap[i].bias);
}

void HardwareLink::setParam(const juce::String& id, float v)
{
	if (auto* p = state_.getParameter(id))
	{
		const auto& r = p->getNormalisableRange();
		p->setValueNotifyingHost(p->convertTo0to1(juce::jlimit(r.start, r.end, v)));
	}
}

int HardwareLink::paramInt(const juce::String& id) const
{
	auto* p = state_.getParameter(id);
	return p ? juce::roundToInt(p->convertFrom0to1(p->getValue())) : 0;
}

void HardwareLink::parameterChanged(const juce::String& id, float)
{
	if (!sendChanges_ || applying_) return;
	for (size_t i = 0; i < std::size(a01::kToneMap); ++i)
		if (id == a01::kToneMap[i].id) { dirty_[i] = true; return; }   // sent by the timer, latest value wins
	if (isPatternParam(id)) patternDirty_ = true;
}

// ------------------------------------------------------------------ tone
void HardwareLink::sendWholeTone()
{
	std::array<uint8, 0x28> raw = toneRaw_;
	if (!toneRawValid_) { raw.fill(0); const char* nm = "A-01 Plugin     "; for (int i = 0; i < 16; ++i) raw[(size_t)i] = (uint8)nm[i]; }
	for (int i = 0; i < (int)std::size(a01::kToneMap); ++i)
		raw[(size_t)a01::kToneMap[i].offset] = (uint8)storedValue(i);
	for (auto& d : dirty_) d = false;
	queueSysex(makeDt1(devId_, a01::kTempTone, raw.data(), (int)raw.size()));
}

void HardwareLink::applyToneBytes(uint32 offset, const uint8* d, int n)
{
	for (int k = 0; k < n; ++k)
		if (offset + (uint32)k < toneRaw_.size()) toneRaw_[offset + (size_t)k] = d[k];
	if (offset == 0 && n >= 0x20) toneRawValid_ = true;
	applying_ = true;
	for (int i = 0; i < (int)std::size(a01::kToneMap); ++i)
	{
		const auto& f = a01::kToneMap[i];
		if (f.offset >= (int)offset && f.offset < (int)offset + n)
			setParam(f.id, (float)(d[f.offset - (int)offset] - f.bias));
	}
	applying_ = false;
}

juce::StringArray HardwareLink::unitToneNames() const
{
	juce::StringArray s;
	for (int i = 0; i < 16; ++i) s.add(unitToneValid_[(size_t)i] ? nameOf(unitTones_[(size_t)i].data(), 16) : juce::String());
	return s;
}

void HardwareLink::loadUnitTone(int slot)
{
	if (slot < 0 || slot > 15 || !unitToneValid_[(size_t)slot]) return;
	const auto& t = unitTones_[(size_t)slot];
	applyToneBytes(0, t.data(), (int)t.size());
	if (isOpen()) queueSysex(makeDt1(devId_, a01::kTempTone, t.data(), (int)t.size()));
}

// ------------------------------------------------------------------ pattern
bool HardwareLink::storePatternBlock(PatternRaw& p, uint32 sub, const uint8* d, int n)
{
	auto put = [&](auto& arr, int bit) {
		if (n < (int)arr.size()) return false;            // incomplete block: ignore it
		for (int i = 0; i < (int)arr.size(); ++i) arr[(size_t)i] = d[i];
		p.got = (juce::uint16)(p.got | (1 << bit)); p.any = true;
		return true;
	};
	switch (sub)
	{
		case kPatCommon: return put(p.common, 0);
		case kPatSw: return put(p.sw, 1);
		case kPatNote: return put(p.note, 2);
		case kPatVel: return put(p.vel, 3);
		case kPatGate: return put(p.gate, 4);
		case kPatCut: return put(p.cut, 5);
		case kPatRes: return put(p.res, 6);
		case kPatName: return put(p.name, 7);
		default: return false;
	}
}

void HardwareLink::applyPattern(const PatternRaw& p)
{
	using a01::ids::step;
	applying_ = true;
	auto has = [&](int bit) { return (p.got >> bit) & 1; };
	if (has(0))
	{
		setParam("scale", (float)(3 - juce::jlimit(0, 3, (int)p.common[0])));   // unit 0 8T..3 32 -> plugin 0 32..3 8T
		setParam("lastStep", (float)(p.common[1] + 1));
		setParam("offStep", (float)juce::jlimit(0, 1, (int)p.common[2]));
	}
	for (int s = 0; s < 16; ++s)
	{
		const size_t i = (size_t)s, j = (size_t)(2 * s);
		if (has(1)) setParam(step(s, "sw"), (float)juce::jlimit(0, 2, (int)p.sw[i]));
		const int note = (p.note[j] << 4) | p.note[j + 1];
		if (has(2) && note < 128) setParam(step(s, "note"), (float)note);
		if (has(3)) setParam(step(s, "vel"), (float)juce::jlimit(1, 127, (int)p.vel[i]));
		if (has(4)) setParam(step(s, "gate"), (float)p.gate[i]);
		const int cut = (p.cut[j] << 4) | p.cut[j + 1], res = (p.res[j] << 4) | p.res[j + 1];
		if (has(5)) setParam(step(s, "cut"), cut > 127 ? -65.f : (float)(cut - 64));   // FF = no value (--)
		if (has(6)) setParam(step(s, "res"), res > 127 ? -65.f : (float)(res - 64));
	}
	applying_ = false;
}

HardwareLink::PatternRaw HardwareLink::patternFromParams() const
{
	using a01::ids::step;
	PatternRaw p = patRaw_;
	if (!p.any) { const char* nm = "A-01 Plugin     "; for (int i = 0; i < 16; ++i) p.name[(size_t)i] = (uint8)nm[i]; }
	p.common[0] = (uint8)(3 - juce::jlimit(0, 3, paramInt("scale")));
	p.common[1] = (uint8)(juce::jlimit(1, 16, paramInt("lastStep")) - 1);
	p.common[2] = (uint8)juce::jlimit(0, 1, paramInt("offStep"));
	for (int s = 0; s < 16; ++s)
	{
		const size_t i = (size_t)s, j = (size_t)(2 * s);
		p.sw[i] = (uint8)juce::jlimit(0, 2, paramInt(step(s, "sw")));
		const int note = juce::jlimit(0, 127, paramInt(step(s, "note")));
		p.note[j] = (uint8)(note >> 4); p.note[j + 1] = (uint8)(note & 15);
		p.vel[i] = (uint8)juce::jlimit(1, 127, paramInt(step(s, "vel")));
		p.gate[i] = (uint8)juce::jlimit(1, 100, paramInt(step(s, "gate")));
		auto ofs = [&](const char* f, std::array<uint8, 32>& a) {
			const int v = paramInt(step(s, f));
			const int stored = v < -64 ? 0xFF : juce::jlimit(0, 127, v + 64);   // -- = no step value (FF); 0 = explicit 64
			a[j] = (uint8)(stored >> 4); a[j + 1] = (uint8)(stored & 15);
		};
		ofs("cut", p.cut); ofs("res", p.res);
	}
	p.any = true;
	return p;
}

HardwareLink::PatternRaw HardwareLink::patternImageFromParams() const { return patternFromParams(); }
HardwareLink::PatternRaw HardwareLink::receivedPattern() const { return patRaw_; }

void HardwareLink::sendWholePattern()
{
	const PatternRaw p = patternFromParams();
	const uint32 base = a01::kTempPattern;
	queueSysex(makeDt1(devId_, base + kPatCommon, p.common.data(), 4));
	queueSysex(makeDt1(devId_, base + kPatSw, p.sw.data(), 16));
	queueSysex(makeDt1(devId_, base + kPatNote, p.note.data(), 32));
	queueSysex(makeDt1(devId_, base + kPatVel, p.vel.data(), 16));
	queueSysex(makeDt1(devId_, base + kPatGate, p.gate.data(), 16));
	queueSysex(makeDt1(devId_, base + kPatCut, p.cut.data(), 32));
	queueSysex(makeDt1(devId_, base + kPatRes, p.res.data(), 32));
	queueSysex(makeDt1(devId_, base + kPatName, p.name.data(), 16));
	patternDirty_ = false;
}

juce::StringArray HardwareLink::unitPatternNames() const
{
	juce::StringArray s;
	for (int i = 0; i < 16; ++i) s.add(unitPatterns_[(size_t)i].any ? nameOf(unitPatterns_[(size_t)i].name.data(), 16) : juce::String());
	return s;
}

void HardwareLink::loadUnitPattern(int slot)
{
	if (slot < 0 || slot > 15 || !unitPatterns_[(size_t)slot].any) return;
	patRaw_ = unitPatterns_[(size_t)slot];
	applyPattern(patRaw_);
	if (isOpen()) sendWholePattern();
}


juce::File HardwareLink::libraryFile()
{
	return juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory)
		.getChildFile("Starsky Carr").getChildFile("A-01 Generator").getChildFile("unit_library.syx");
}

// Reload the 16 unit tones / patterns from the last bulk dump (only the user areas: the plugin's own tone and
// pattern come from its saved state, not from here).
void HardwareLink::loadLibrary()
{
	juce::MemoryBlock mb;
	if (!libraryFile().loadFileAsData(mb)) return;
	const auto* d = (const uint8*)mb.getData();
	loadingLibrary_ = true;
	for (size_t i = 0; i < mb.getSize();)
	{
		size_t j = i; while (j < mb.getSize() && d[j] != 0xF7) ++j;
		if (j < mb.getSize()) injectSysex(d + i, (int)(j - i + 1));
		i = j + 1;
	}
	handleReceived();
	rxTotal_ = 0; rxTone_ = rxPattern_ = false; rxUserTones_ = rxUserPatterns_ = 0; rxDump_.reset();
	loadingLibrary_ = false;
}

// ------------------------------------------------------------------ receive
void HardwareLink::handleIncomingMidiMessage(juce::MidiInput*, const juce::MidiMessage& m)
{
	if (m.isSysEx()) injectSysex(m.getRawData(), m.getRawDataSize());
}

void HardwareLink::injectSysex(const uint8* data, int size)
{
	const juce::ScopedLock sl(rxLock_);
	if (rx_.size() < 2048) rx_.emplace_back(data, (size_t)size);
}

void HardwareLink::handleReceived()
{
	std::vector<juce::MemoryBlock> rx;
	{ const juce::ScopedLock sl(rxLock_); rx.swap(rx_); }
	if (rx.empty())
	{
		// a bulk dump has finished (nothing new for 300 ms): apply the pattern once, report
		if (rxTotal_ > 0 && ++rxQuiet_ >= 30)
		{
			if (rxPattern_) applyPattern(patRaw_);
			juce::String s;
			if (rxTone_) s << "tone";
			if (rxPattern_) s << (s.isEmpty() ? "" : " + ") << "pattern";
			if (rxUserTones_ || rxUserPatterns_)
			{
				int nt = 0, np = 0;
				for (bool v : unitToneValid_) nt += v ? 1 : 0;
				for (auto& p : unitPatterns_) np += p.any ? 1 : 0;
				s << (s.isEmpty() ? "" : " + ") << nt << " unit tones + " << np << " unit patterns";
			}
			if (onStatus) onStatus("received " + (s.isEmpty() ? juce::String(rxTotal_) + " blocks" : s));
			if (rxUserTones_ || rxUserPatterns_)
			{
				if (rxDump_.getSize() > 0)
				{
					libraryFile().getParentDirectory().createDirectory();
					libraryFile().replaceWithData(rxDump_.getData(), rxDump_.getSize());
				}
				if (onLibraryChanged) onLibraryChanged();
			}
			rxDump_.reset();
			rxTotal_ = 0; rxTone_ = rxPattern_ = false; rxUserTones_ = rxUserPatterns_ = 0;
		}
		return;
	}
	rxQuiet_ = 0;
	for (auto& b : rx)
	{
		const auto* d = (const uint8*)b.getData();
		const int n = (int)b.getSize();
		// F0 41 dev 00 00 00 1B 12 a a a a data... sum F7
		if (n < 15 || d[0] != 0xF0 || d[1] != 0x41 || d[3] != 0 || d[4] != 0 || d[5] != 0 || d[6] != 0x1B || d[7] != 0x12) continue;
		const uint32 addr = ((uint32)d[8] << 24) | ((uint32)d[9] << 16) | ((uint32)d[10] << 8) | d[11];
		const int len = n - 14;
		if (checksum(d + 8, 4 + len) != d[12 + len]) continue;
		const uint8* data = d + 12;
		++rxTotal_;
		if (addr >= a01::kTempTone && addr < a01::kTempTone + a01::kToneSize)
		{
			applyToneBytes(addr - a01::kTempTone, data, len);
			rxTone_ = true;
		}
		else if ((addr & 0xFFFF0000u) == a01::kTempPattern)
		{
			storePatternBlock(patRaw_, addr & 0xFFFF, data, len);
			rxPattern_ = true;
		}
		else if ((addr & 0xFFF0FFFFu) == kUserTone)
		{
			if (!loadingLibrary_) rxDump_.append(d, (size_t)n);
			const int slot = (int)((addr >> 16) & 0x0F);
			auto& t = unitTones_[(size_t)slot];
			for (int k = 0; k < len && k < (int)t.size(); ++k) t[(size_t)k] = data[k];
			unitToneValid_[(size_t)slot] = true;
			++rxUserTones_;
		}
		else if ((addr & 0xFFF00000u) == kUserPattern)
		{
			if (!loadingLibrary_) rxDump_.append(d, (size_t)n);
			const int slot = (int)((addr >> 16) & 0x0F);
			storePatternBlock(unitPatterns_[(size_t)slot], addr & 0xFFFF, data, len);
			rxUserPatterns_ = 1;
		}
	}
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
		if (cutOfs >= -64) outBuf_.addEvent(juce::MidiMessage::controllerEvent(ch, 74, juce::jlimit(0, 127, 64 + cutOfs)), pos);   // no value: send nothing, the unit keeps the last
		if (resOfs >= -64) outBuf_.addEvent(juce::MidiMessage::controllerEvent(ch, 71, juce::jlimit(0, 127, 64 + resOfs)), pos);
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
	handleReceived();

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

	if (!isOpen()) { tx_.clear(); for (auto& d : dirty_) d = false; patternDirty_ = false; return; }

	// tone edits: one byte each (tested: the unit applies single-byte DT1 immediately)
	for (size_t i = 0; i < dirty_.size(); ++i)
		if (dirty_[i].exchange(false))
		{
			const uint8 v = (uint8)storedValue((int)i);
			toneRaw_[(size_t)a01::kToneMap[i].offset] = v;
			const auto m = makeDt1(devId_, a01::kTempTone + (uint32)a01::kToneMap[i].offset, &v, 1);
			send(juce::MidiMessage(m.getData(), (int)m.getSize()));
		}
	// pattern edits: resend the pattern once the knob has been still for 50 ms
	if (patternDirty_) { if (++patternQuiet_ >= 5) { patternQuiet_ = 0; sendWholePattern(); } }
	else patternQuiet_ = 0;

	// paced SysEx: the A-01 bulk dump itself spaces its packets, so do the same
	if (!tx_.empty())
	{
		const auto& b = tx_.front();
		send(juce::MidiMessage(b.getData(), (int)b.getSize()));
		tx_.pop_front();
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
