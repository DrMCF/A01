// Params.h  Plugin parameter layout, factory presets, MIDI CC map and the A-01 SysEx address map.
#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "A01Engine.h"

namespace a01::ids {
inline const juce::StringArray wave { "Saw", "Square", "PWM", "Noise" };
inline const juce::StringArray filt { "Type 1 (LP)", "Type 2 (BP)", "Type 3 (HP)", "Off" };
inline const juce::StringArray envMode { "Envelope", "Gate" };
inline const juce::StringArray lfoWave { "Sine", "Square", "Saw", "Random" };
inline const juce::StringArray stepSw { "Off", "On", "Tie" };
inline const juce::StringArray scale { "32", "16", "16T", "8T" };
inline const juce::StringArray order { "Normal", "Even/Odd", "Odd only", "Even only", "Odd > Even", "Even > Odd", "Random" };
inline const juce::StringArray offStep { "Rest", "Skip" };

inline juce::String step(int i, const char* what) { return "s" + juce::String(i + 1) + "_" + what; }
inline juce::String noteName(int n) { static const char* nn[] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" }; return juce::String(nn[n % 12]) + juce::String(n / 12 - 1); }
}

namespace a01 {

inline juce::AudioProcessorValueTreeState::ParameterLayout createLayout()
{
	using namespace juce;
	AudioProcessorValueTreeState::ParameterLayout l;
	auto n = [&](const String& id, const String& name, int lo, int hi, int def) {
		l.add(std::make_unique<AudioParameterInt>(ParameterID{ id, 1 }, name, lo, hi, def)); };
	auto c = [&](const String& id, const String& name, const StringArray& ch, int def) {
		l.add(std::make_unique<AudioParameterChoice>(ParameterID{ id, 1 }, name, ch, def)); };
	auto b = [&](const String& id, const String& name, bool def) {
		l.add(std::make_unique<AudioParameterBool>(ParameterID{ id, 1 }, name, def)); };

	const Tone t;
	// OSC
	c("wave", "Wave", ids::wave, t.wave);
	n("pw", "PW", 0, 127, t.pw);
	b("portaSw", "Portamento", false);
	n("portaTime", "Porta Time", 1, 126, t.portaTime);
	n("octave", "Octave", -3, 3, 0);
	// FIL
	c("filterType", "Filter Type", ids::filt, t.filterType);
	n("cutoff", "Cutoff", 0, 127, t.cutoff);
	n("reso", "Resonance", 0, 127, t.reso);
	n("envMod", "Env Mod", 0, 127, t.envMod);
	n("filterLfo", "Filter LFO Mod", 0, 127, t.filterLfo);
	// ENV
	c("envMode", "Env Mode", ids::envMode, t.envMode);
	n("attack", "Attack", 0, 126, t.attack);
	n("decay", "Decay", 0, 126, t.decay);
	n("sustain", "Sustain", 0, 127, t.sustain);
	n("release", "Release", 0, 126, t.release);
	// LFO
	c("lfoWave", "LFO Wave", ids::lfoWave, t.lfoWave);
	n("lfoPitch", "LFO Mod", 0, 127, t.lfoPitch);
	n("lfoRate", "LFO Rate", 0, 127, t.lfoRate);
	n("lfoPwm", "LFO PWM", 0, 127, t.lfoPwm);
	// SEQ (pattern)
	b("seqRun", "Seq Run", false);
	b("seqHost", "Seq Host Sync", true);
	l.add(std::make_unique<AudioParameterFloat>(ParameterID{ "tempo", 1 }, "Tempo", NormalisableRange<float>(40.f, 240.f, 1.f), 120.f));
	n("lastStep", "Steps", 1, 16, 16);
	n("shuffle", "Shuffle", 0, 100, 0);
	c("order", "Step Order", ids::order, 0);
	c("scale", "Scale", ids::scale, kScale16);
	c("offStep", "Off Step", ids::offStep, 0);
	// system / plugin
	n("masterTune", "Master Tune", -64, 63, 0);
	n("bend", "Bend Range", 0, 12, 2);
	n("velSens", "Velocity Sens", 0, 127, 127);
	{   // sample-rate reducer (plugin only, not on the unit): sample-and-hold, Off down to 250 Hz on a log scale
		NormalisableRange<float> r(250.f, 48000.f, [](float a, float b, float t) { return a * std::pow(b / a, t); },
		                           [](float a, float b, float v) { return std::log(v / a) / std::log(b / a); });
		l.add(std::make_unique<AudioParameterFloat>(ParameterID{ "srReduce", 1 }, "Sample Rate", r, 48000.f, AudioParameterFloatAttributes()
			.withStringFromValueFunction([](float v, int) { return v >= 47900.f ? String("Off") : v >= 1000.f ? String(v / 1000.f, 1) + " kHz" : String(juce::roundToInt(v)) + " Hz"; })
			.withValueFromStringFunction([](const String& s) { const auto t = s.trim().toLowerCase(); if (t.startsWith("off")) return 48000.f;
				const float v = t.getFloatValue(); return t.contains("k") ? v * 1000.f : v; })));
	}
	l.add(std::make_unique<AudioParameterFloat>(ParameterID{ "outGain", 1 }, "Output", NormalisableRange<float>(-24.f, 6.f), -6.f,
		AudioParameterFloatAttributes().withLabel("dB").withStringFromValueFunction([](float v, int) { return String(v, 1) + " dB"; })));

	static const int defNotes[16] = { 36, 48, 36, 46, 36, 48, 39, 41, 36, 48, 36, 46, 43, 48, 39, 41 };
	for (int i = 0; i < 16; ++i)
	{
		const String p = "Step " + String(i + 1) + " ";
		c(ids::step(i, "sw"), p + "Switch", ids::stepSw, kStepOn);
		l.add(std::make_unique<AudioParameterInt>(ParameterID{ ids::step(i, "note"), 1 }, p + "Key", 0, 127, defNotes[i], AudioParameterIntAttributes()
			.withStringFromValueFunction([](int v, int) { return ids::noteName(v); })));
		n(ids::step(i, "gate"), p + "Gate", 1, 100, 50);   // the unit stores 1-100 (factory pattern uses 30-98)
		for (auto f : { "cut", "res" })   // -65 = no value on this step (the unit's FF): the previous step's value holds
			l.add(std::make_unique<AudioParameterInt>(ParameterID{ ids::step(i, f), 1 }, p + (String(f) == "cut" ? "Cutoff" : "Resonance"), -65, 63, -65, AudioParameterIntAttributes()
				.withStringFromValueFunction([](int v, int) { return v < -64 ? String("--") : String(v); })
				.withValueFromStringFunction([](const String& s) { return s.trim().startsWith("-") && !s.trim().substring(1).containsAnyOf("0123456789") ? -65 : s.getIntValue(); })));
		n(ids::step(i, "vel"), p + "Velocity", 1, 127, 100);
	}
	return l;
}

struct ParamReader
{
	explicit ParamReader(juce::AudioProcessorValueTreeState& s) : st(s) {}
	float get(const juce::String& id) const { return st.getRawParameterValue(id)->load(); }
	int i(const juce::String& id) const { return (int)std::lround(get(id)); }
	void read(Params& p) const
	{
		auto& t = p.tone;
		t.wave = i("wave"); t.pw = i("pw"); t.portaSw = i("portaSw"); t.portaTime = i("portaTime"); t.octave = i("octave");
		t.filterType = i("filterType"); t.cutoff = i("cutoff"); t.reso = i("reso"); t.envMod = i("envMod"); t.filterLfo = i("filterLfo");
		t.envMode = i("envMode"); t.attack = i("attack"); t.decay = i("decay"); t.sustain = i("sustain"); t.release = i("release");
		t.lfoWave = i("lfoWave"); t.lfoPitch = i("lfoPitch"); t.lfoRate = i("lfoRate"); t.lfoPwm = i("lfoPwm");
		p.seqRun = get("seqRun") > 0.5f; p.seqHostSync = get("seqHost") > 0.5f; p.tempo = get("tempo");
		auto& pt = p.pat;
		pt.lastStep = i("lastStep"); pt.shuffle = i("shuffle"); pt.order = i("order"); pt.scale = i("scale"); pt.offStep = i("offStep");
		for (int s = 0; s < 16; ++s)
		{
			auto& x = pt.steps[(size_t)s];
			x.sw = i(ids::step(s, "sw")); x.note = i(ids::step(s, "note")); x.gate = i(ids::step(s, "gate"));
			x.cutoff = i(ids::step(s, "cut")); x.reso = i(ids::step(s, "res")); x.velocity = i(ids::step(s, "vel"));
		}
		p.masterTune = i("masterTune"); p.bendRange = i("bend"); p.velSens = i("velSens"); p.outGainDb = get("outGain"); p.srReduceHz = get("srReduce");
	}
	juce::AudioProcessorValueTreeState& st;
};

// ---------------------------------------------------------------- MIDI
// Received by the A-01's synth (Supplementary Manual, MIDI implementation). CC 71-77 are RELATIVE on the unit:
// 64 = the tone's stored value, 0..127 = -64..+63 on top of it. The plugin models them the same way (engine offsets).
// CC 1 = modulation (vibrato), CC 5 = portamento time (absolute), CC 64 = hold.
constexpr int kCcPortaTime = 5, kCcHold = 64;

// ---------------------------------------------------------------- SysEx (Roland, DT1 / RQ1)
// F0 41 <dev> 00 00 00 1B <12 DT1 | 11 RQ1> <addr 4> <data... | size 4> <checksum> F7
// Device ID 10H (default; 7FH = broadcast). Checksum: 128 - (sum of address + data) % 128 (0 -> 0).
// Address blocks: System 00 00 00 00, Temporary Tone 00 20 00 00 (size 28H), Temporary Pattern 00 40 00 00,
// User Tone 1-16 01 20 00 00 .. 01 2F 00 00, User Pattern 1-16 01 40 00 00 .. 01 4F 00 00.
constexpr uint8_t kModelId[4] = { 0x00, 0x00, 0x00, 0x1B };
constexpr uint8_t kDefaultDevice = 0x10;
constexpr uint32_t kTempTone = 0x00200000, kToneSize = 0x28, kTempPattern = 0x00400000;

// Tone parameter offsets inside the 28H-byte tone block (bytes 00-0F = name, 16 ASCII chars; 23-27 unused).
// Decoded 28 Nov 2026 from a bulk dump of Starsky's A-01 (the 16 factory tones: wave byte matches every tone name,
// LFO PWM is only set on PWM tones, A/D/R never exceed 126, octave sits at 62-66 = -2..+2).
// Confirmed 29 Nov 2026 by writing to the unit: single-byte DT1 to cutoff (15) and wave (10) and whole-block DT1
// changed the sound as expected (capture/a01_capture.py autotest).
struct ToneField { const char* id; int offset; int bias; };   // stored = value + bias
constexpr bool kToneMapVerified = true;   // pattern DT1 also confirmed 29 Nov (step key edit played on the unit)
inline constexpr ToneField kToneMap[] = {
	{ "wave", 0x10, 0 },      { "pw", 0x11, 0 },        { "lfoPitch", 0x12, 0 },  { "lfoPwm", 0x13, 0 },
	{ "filterType", 0x14, 0 },{ "cutoff", 0x15, 0 },    { "reso", 0x16, 0 },      { "filterLfo", 0x17, 0 }, { "envMod", 0x18, 0 },
	{ "attack", 0x19, 0 },    { "decay", 0x1A, 0 },     { "sustain", 0x1B, 0 },   { "release", 0x1C, 0 },   { "envMode", 0x1D, 0 },
	{ "lfoWave", 0x1E, 0 },   { "lfoRate", 0x1F, 0 },
	{ "portaSw", 0x20, 0 },   { "portaTime", 0x21, 0 }, { "octave", 0x22, 64 },
};

// Pattern block layout (Temporary Pattern 00 40 xx xx, User Pattern n 01 4n xx xx), from the bulk dump.
// Implemented in HardwareLink (send + receive); scale stored as 0 8T, 1 16T, 2 16, 3 32 (factory = 2).
//   +00 00 (4)  common: scale?, last step (0-15), off step?, ?
//   +10 00 (16) step switch, one byte per step (01 on, 02 seen: tie?)
//   +11 00 (32) step note, two nibbles per step (hi, lo)
//   +12 00 (16) step velocity
//   +13 00 (16) step gate
//   +14 00 (32) step cutoff, two nibbles per step (0F 0F = no change)
//   +15 00 (32) step resonance, two nibbles per step (0F 0F = no change)
//   +20 00 (16) pattern name
// Shuffle and step order are not in these blocks (plugin-only for now).

// Factory presets: original patches for this emulation (not Roland's factory tones).
struct Preset { const char* name; std::vector<std::pair<const char*, float>> values; };
inline const std::vector<Preset>& factoryPresets()
{
	static const std::vector<Preset> p = {
		{ "Init", {} },
		{ "Crunch Bass", { { "wave", 0 }, { "octave", -1 }, { "cutoff", 40 }, { "reso", 70 }, { "envMod", 70 }, { "decay", 50 }, { "sustain", 20 }, { "release", 20 } } },
		{ "Bit Acid", { { "wave", 1 }, { "octave", -1 }, { "filterType", 0 }, { "cutoff", 28 }, { "reso", 112 }, { "envMod", 85 }, { "decay", 45 }, { "sustain", 0 }, { "portaSw", 1 }, { "portaTime", 25 } } },
		{ "Wobble PWM", { { "wave", 2 }, { "pw", 40 }, { "lfoPwm", 90 }, { "lfoRate", 55 }, { "cutoff", 80 }, { "reso", 40 }, { "envMod", 20 } } },
		{ "Chip Lead", { { "wave", 1 }, { "octave", 1 }, { "filterType", 3 }, { "lfoPitch", 18 }, { "lfoRate", 78 }, { "portaSw", 1 }, { "portaTime", 15 }, { "release", 25 } } },
		{ "Slow Sweep Pad", { { "wave", 2 }, { "pw", 20 }, { "lfoPwm", 60 }, { "lfoRate", 35 }, { "filterType", 0 }, { "cutoff", 30 }, { "envMod", 70 }, { "attack", 85 }, { "decay", 95 }, { "sustain", 70 }, { "release", 85 } } },
		{ "Noise Hat", { { "wave", 3 }, { "octave", 3 }, { "filterType", 2 }, { "cutoff", 90 }, { "decay", 30 }, { "sustain", 0 }, { "release", 25 } } },
		{ "Random Bleeps", { { "wave", 1 }, { "lfoWave", 3 }, { "lfoRate", 85 }, { "filterLfo", 90 }, { "cutoff", 55 }, { "reso", 95 }, { "envMode", 1 } } },
		{ "Zap Perc", { { "wave", 0 }, { "lfoWave", 2 }, { "lfoRate", 100 }, { "lfoPitch", 70 }, { "decay", 35 }, { "sustain", 0 }, { "cutoff", 70 } } },
	};
	return p;
}

} // namespace a01
