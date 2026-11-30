// A01Engine.h  Behavioural model of the 8-bit CPU synth ("Generator") and 16-step sequencer in the Roland A-01.
// Written from the A-01 Owner's Manual and the Supplementary Manual (MIDI implementation / address map).
// The synth firmware is closed; the constants in A01Engine.cpp were MEASURED on Starsky's unit on 29 Nov 2026
// (capture/a01_capture.py run, analysed in analysis/).
//
// Signal path (as measured): band-limited oscillator (rising Saw / Square / Pulse duty (PW+1)/128 / white Noise)
//   -> one 2-pole state-variable filter whose output is LP (Type 1), BP (Type 2) or HP (Type 3), or bypass (Off)
//   -> VCA (linear-attack / exponential-decay ADSR, or gate) x velocity -> DC block.
// Most time/rate/depth controls double every 16 steps.
// Plus: LFO (sine / square / saw / random) to pitch, cutoff and pulse width; portamento; octave -3..+3;
// mod-wheel vibrato; 16-step sequencer (scale, shuffle, step order, per-step note/gate/cutoff/reso/velocity).
// All tone values are in the hardware's own units (0-127 etc.) so they map 1:1 onto SysEx.
// No JUCE dependency.
#pragma once
#include <array>
#include <cstdint>
#include <vector>

namespace a01 {

enum Wave { kSaw = 0, kSquare, kPwm, kNoise };                       // OSC S1-S4
enum FilterType { kType1 = 0, kType2, kType3, kFilterOff };          // FIL S1-S4
enum EnvMode { kEnv = 0, kGate };                                    // ENV S1-S2
enum LfoWave { kSine = 0, kLfoSquare, kLfoSaw, kRandom };            // LFO S1-S4
enum StepSwitch { kStepOff = 0, kStepOn, kStepTie };
constexpr int kStepNone = -65;   // step cutoff/resonance: no value on this step (stored FF on the unit) - the previous step's value holds
enum Scale { kScale32 = 0, kScale16, kScale16T, kScale8T };           // panel order [32] [16] [16T] [8T]
enum StepOrder { kNormal = 0, kEvenOdd, kOddOnly, kEvenOnly, kOddThenEven, kEvenThenOdd, kRandomOrder };
enum OffStep { kRest = 0, kSkip };

// One tone (SYNTH mode). Ranges as in the address map.
struct Tone
{
	int wave = kSaw;
	int pw = 64;            // OSC R1, 0-127
	int portaSw = 0;        // OSC R2, 0/1
	int portaTime = 40;     // OSC R3, 1-126
	int octave = 0;         // OSC R4, -3..+3
	int filterType = kType1;
	int cutoff = 90;        // FIL R1, 0-127
	int reso = 30;          // FIL R2, 0-127
	int envMod = 40;        // FIL R3, 0-127
	int filterLfo = 0;      // FIL R4, 0-127
	int envMode = kEnv;
	int attack = 0;         // ENV R1, 0-126
	int decay = 60;         // ENV R2, 0-126
	int sustain = 90;       // ENV R3, 0-127
	int release = 30;       // ENV R4, 0-126
	int lfoWave = kSine;
	int lfoPitch = 0;       // LFO R1 "LFO Mod", 0-127
	int lfoRate = 64;       // LFO R2, 0-127
	int lfoPwm = 0;         // LFO R3, 0-127
};

struct Step
{
	int sw = kStepOn;
	int note = 48;          // 0-127
	int gate = 50;          // 1-100 % (as stored on the unit)
	int cutoff = kStepNone; // -64..+63 (stored 0-127, 64 = the tone's value; sent as CC 74), or kStepNone
	int reso = kStepNone;   // -64..+63 (CC 71), or kStepNone
	int velocity = 100;     // 1-127
};

struct Pattern
{
	int lastStep = 16;      // 1-16
	int shuffle = 0;        // 0-100 (voiced range)
	int order = kNormal;
	int scale = kScale16;
	int offStep = kRest;
	std::array<Step, 16> steps{};
};

struct Params
{
	Tone tone;
	Pattern pat;
	// sequencer transport / plugin
	bool seqRun = false;
	bool seqHostSync = true;
	float tempo = 120.f;    // System Tempo, 40-240
	int masterTune = 0;     // -64..+63 (0.1 cent? voiced: cents)
	int bendRange = 2;      // semitones
	int velSens = 127;      // 0-127; the unit is fully velocity-sensitive (measured: level = velocity/127)
	float outGainDb = -6.f;
	float srReduceHz = 48000.f;   // sample-rate reducer (plugin only): >= 47900 = off, down to 250 Hz
};

class Engine
{
public:
	Engine();
	void prepare(double hostRate);
	void reset();
	void setParams(const Params& p) { p_ = p; }
	const Params& params() const { return p_; }

	// MIDI
	void noteOn(int note, int velocity);
	void noteOff(int note);
	void pitchBend(int value14);          // 0..16383
	void modWheel(int v) { modWheel_ = v; }
	void hold(bool on);
	void controlOffset(int cc, int value); // CC 71/74: offsets (64 = none); CC 72, 73, 75, 76, 77: absolute values
	void resetControllers();
	void allNotesOff();

	void setHostTransport(bool valid, bool playing, double ppq, double bpm);
	void render(float* left, float* right, int numSamples);

	int currentStep() const { return seqRunning_ ? curStep_ : -1; }

	// Sequencer events, so the plugin's sequencer can play the real unit.
	struct SeqEvent { int sample; bool on; int note; int velocity; int cutoffOfs; int resoOfs; bool legato; };
	void setEventOffset(int o) { evOffset_ = o; }
	std::vector<SeqEvent>& seqEvents() { return seqEvents_; }

	// for the editor's scope: the last 512 output values (like the unit's LFO "Zoom" waveform display)
	void copyScope(int8_t* dst, int n) const;

private:
	float processSample();
	void startNote(int note, int vel, bool retrigger);
	void gateOff();
	// sequencer
	void seqProcessSample();
	int  orderedStep(long long k);
	void seqTrigger(long long k);
	bool stepPlays(int idx) const;

	Params p_;
	double hostRate_ = 48000;

	// voice
	std::vector<int> held_, sustained_;
	bool holdPedal_ = false;
	bool gate_ = false;
	int velocity_ = 100;
	float targetPitch_ = 60, pitch_ = 60;
	bool havePitch_ = false;
	float bend_ = 0;
	int modWheel_ = 0;
	int ccAbs_[7] = { -1, -1, -1, -1, -1, -1, -1 };   // CC 72, 73, 75, 76, 77 absolute values (-1 = use the tone)
	int cc71_ = 64, cc74_ = 64;   // resonance / cutoff register (CC 71 / 74 and step values; 64 = the tone's own value)
	int ccBase_[7] = {};                              // tone value when the CC arrived; editing the parameter drops the CC
	int ccVal(int cc, int toneVal) const { const int i = cc - 71; return (ccAbs_[i] >= 0 && ccBase_[i] == toneVal) ? ccAbs_[i] : toneVal; }
	double phase_ = 0;           // oscillator phase 0..1
	uint32_t noiseRng_ = 0x1234567u;
	double noiseRate_ = 0; float nHpB_ = 0, nHpA_ = 0, nLpB_ = 0, nLpA_ = 0, nX1_ = 0, nH1_ = 0, nH2_ = 0, nL1_ = 0;

	// envelope 0..1 (+ gate)
	enum Stage { kIdle, kAttack, kDecay, kSustain, kRelease } stage_ = kIdle;
	float env_ = 0, gateAmp_ = 0;
	float cutGate_ = 1.f;   // mutes the output while the cutoff is below step 1
	double srPhase_ = 1.0; float srHeld_ = 0.f;   // sample-rate reducer state
	double dcRate_ = 0; float cplR_[3] = {}, cplX_[3] = {}, cplY_[3] = {};   // output coupling (2, 4, 2 Hz)

	// LFO
	double lfoPh_ = 0; float lfoOut_ = 0, rnd_ = 0; uint32_t rng_ = 22222;

	// state-variable filter (TPT form)
	float svLp_ = 0, svBp_ = 0;                   // Chamberlin SVF state
	float filtAcc_ = 0, filtOut_ = 0, filtPrev_ = 0, filtF_ = 0, filtF48_ = -1.f;
	int filtCnt_ = 0, filtDiv_ = 1;
	double filtRate_ = 48000.0, fltRate_ = -1.0;
	int ctrlDiv_ = 0;
	float fcSmooth_ = 0;

	// output
	std::array<int8_t, 512> scope_{}; int scopePos_ = 0; int scopeDiv_ = 0;

	// sequencer
	bool seqRunning_ = false, prevRun_ = false;
	bool hostValid_ = false, hostPlaying_ = false;
	double hostPpq_ = 0, hostBpm_ = 120, beat_ = 0, beatInc_ = 0;
	long long nextK_ = 0;        // next step counter to trigger
	int curStep_ = 0, seqNote_ = -1;
	double gateOffBeat_ = -1;
	bool tieHold_ = false;   // the last step was a tie and its note is still held
	bool gateHeld_ = false;
	uint32_t seqRng_ = 12345;
	std::vector<SeqEvent> seqEvents_;
	int evOffset_ = 0, evSample_ = 0;
};

} // namespace a01
