// A01Engine.cpp
#include "A01Engine.h"
#include <algorithm>
#include <cmath>

namespace a01 {

// ------------------------------------------------------------------ voiced constants (check on the unit)
namespace v {
constexpr double kAttackMin = 0.0015, kAttackMax = 9.0;      // s, ENV attack 0 / 126 (linear ramp)
constexpr double kDecayMin = 0.003, kDecayMax = 15.0;        // s to -40 dB, decay/release 0 / 126 (exponential)
constexpr double kPortaMin = 0.002, kPortaMax = 3.0;         // s time constant, porta time 1 / 126
constexpr double kLfoMin = 0.05, kLfoMax = 30.0;             // Hz, LFO rate 0 / 127
constexpr double kLfoPitchMax = 12.0;                        // semitones at LFO Mod 127 (square law)
constexpr double kLfoCutoffMax = 64.0;                       // cutoff units at FIL LFO Mod 127
constexpr double kLfoPwmMax = 64.0;                          // PW units at LFO PWM 127
constexpr double kCutLo = 30.0, kCutOctaves = 9.0;           // cutoff 0 = 30 Hz, 127 = 30 * 2^9 = 15.4 kHz
constexpr double kEnvModMax = 127.0;                         // cutoff units added at env = 1, env mod 127
constexpr double kMaxDuty = 0.47;                            // PWM: duty = 0.5 - kMaxDuty * pw/127
constexpr double kNoiseClock = 32.0;                         // noise LFSR clocked at 32 x note frequency
constexpr double kCoefSteps = 512.0;                         // filter coefficient resolution (9-bit)
constexpr double kOutRc = 9000.0;                            // Hz, output stage low-pass
constexpr double kVibRate = 5.5, kVibDepth = 0.6;            // mod wheel: Hz, semitones at 127
}

static inline float clampf(float x, float lo, float hi) { return x < lo ? lo : (x > hi ? hi : x); }
static inline int clampi(int x, int lo, int hi) { return x < lo ? lo : (x > hi ? hi : x); }
static inline int8_t to8(float x) { return (int8_t)clampi((int)std::lround(x * 127.f), -128, 127); }

Engine::Engine() { held_.reserve(16); sustained_.reserve(16); seqEvents_.reserve(64); prepare(48000); }

void Engine::prepare(double hostRate)
{
	hostRate_ = hostRate;
	engStep_ = kEngineRate / hostRate;
	rcCoef_ = (float)(1.0 - std::exp(-2.0 * M_PI * v::kOutRc / hostRate));
	dcCoef_ = (float)std::exp(-2.0 * M_PI * 8.0 / hostRate);
	reset();
}

void Engine::reset()
{
	held_.clear(); sustained_.clear(); gate_ = false; stage_ = kIdle; env_ = 0;
	lp1_ = bp1_ = lp2_ = bp2_ = 0; dac_ = 0; zoh_ = rc_ = dcX_ = dcY_ = 0; engAcc_ = 1.0;
	seqRunning_ = prevRun_ = false; seqNote_ = -1; gateOffBeat_ = -1;
	for (auto& o : ccOfs_) o = 0;
}

// ------------------------------------------------------------------ MIDI
void Engine::noteOn(int note, int vel)
{
	held_.erase(std::remove(held_.begin(), held_.end(), note), held_.end());
	sustained_.erase(std::remove(sustained_.begin(), sustained_.end(), note), sustained_.end());
	held_.push_back(note);
	startNote(note, vel, true);
}

void Engine::noteOff(int note)
{
	auto it = std::find(held_.begin(), held_.end(), note);
	if (it == held_.end()) return;
	const bool wasTop = (note == held_.back());
	held_.erase(it);
	if (holdPedal_) { sustained_.push_back(note); return; }
	if (!wasTop) return;
	if (!held_.empty()) startNote(held_.back(), velocity_, false);   // last-note priority, legato back
	else gateOff();
}

void Engine::hold(bool on)
{
	holdPedal_ = on;
	if (!on && !sustained_.empty())
	{
		sustained_.clear();
		if (held_.empty()) gateOff();
	}
}

void Engine::pitchBend(int v14) { bend_ = (float)(v14 - 8192) / 8192.f * (float)p_.bendRange; }

void Engine::controlOffset(int cc, int value)
{
	if (cc >= 71 && cc <= 77) ccOfs_[cc - 71] = clampi(value, 0, 127) - 64;
}

void Engine::resetControllers()   // CC 121: bend centre, modulation 0, hold off (as documented)
{
	bend_ = 0; modWheel_ = 0; hold(false);
}

void Engine::allNotesOff() { held_.clear(); sustained_.clear(); gateOff(); }

void Engine::startNote(int note, int vel, bool retrigger)
{
	const bool glide = p_.tone.portaSw != 0 && (gate_ || stage_ != kIdle);
	targetPitch_ = (float)note;
	if (!glide) pitch_ = targetPitch_;
	if (retrigger) velocity_ = vel;
	if (retrigger || !gate_) stage_ = kAttack;   // retrigger from the current level (no click to zero)
	gate_ = true;
}

void Engine::gateOff()
{
	gate_ = false;
	if (stage_ != kIdle) stage_ = kRelease;
}

// ------------------------------------------------------------------ engine tick (31.25 kHz)
void Engine::tickEngine()
{
	const double fs = kEngineRate;
	const Tone& t = p_.tone;

	// --- LFO
	const double lfoHz = v::kLfoMin * std::pow(v::kLfoMax / v::kLfoMin, clampi(t.lfoRate, 0, 127) / 127.0);
	lfoPh_ += lfoHz / fs;
	if (lfoPh_ >= 1.0)
	{
		lfoPh_ -= 1.0;
		rng_ = rng_ * 1664525u + 1013904223u;
		rnd_ = (float)((rng_ >> 24) & 0xFF) / 127.5f - 1.f;
	}
	switch (t.lfoWave)
	{
		case kSine:      lfoOut_ = (float)std::sin(2.0 * M_PI * lfoPh_); break;
		case kLfoSquare: lfoOut_ = lfoPh_ < 0.5 ? 1.f : -1.f; break;
		case kLfoSaw:    lfoOut_ = 1.f - 2.f * (float)lfoPh_; break;    // voiced: falling ramp
		default:         lfoOut_ = rnd_; break;
	}
	// mod-wheel vibrato (CC 1; CC 76/77 = relative vibrato rate/depth)
	float vib = 0;
	if (modWheel_ > 0)
	{
		const double vr = v::kVibRate * std::pow(2.0, ccOfs_[76 - 71] / 32.0);
		vibPh_ += vr / fs; if (vibPh_ >= 1.0) vibPh_ -= 1.0;
		const double vd = v::kVibDepth * (1.0 + ccOfs_[77 - 71] / 64.0);
		vib = (float)(std::sin(2.0 * M_PI * vibPh_) * vd * modWheel_ / 127.0);
	}

	// --- envelope
	const int att = clampi(t.attack + ccOfs_[73 - 71], 0, 126);
	const int dec = clampi(t.decay + ccOfs_[75 - 71], 0, 126);
	const int rel = clampi(t.release + ccOfs_[72 - 71], 0, 126);
	auto expCoef = [&](int val) {
		const double secs = v::kDecayMin * std::pow(v::kDecayMax / v::kDecayMin, val / 126.0);
		return (float)(1.0 - std::exp(-4.6 / (secs * fs)));
	};
	const float sus = clampi(t.sustain, 0, 127) / 127.f;
	switch (stage_)
	{
		case kAttack:
		{
			const double secs = v::kAttackMin * std::pow(v::kAttackMax / v::kAttackMin, att / 126.0);
			env_ += (float)(1.0 / (secs * fs));
			if (env_ >= 1.f) { env_ = 1.f; stage_ = kDecay; }
			break;
		}
		case kDecay:
			env_ += (sus - env_) * expCoef(dec);
			if (std::abs(env_ - sus) < 1e-4f) { env_ = sus; stage_ = kSustain; }
			break;
		case kSustain: env_ = sus; break;
		case kRelease:
			env_ -= env_ * expCoef(rel);
			if (env_ < 1.f / 512.f) { env_ = 0; stage_ = kIdle; }
			break;
		default: env_ = 0; break;
	}
	const int env8 = (int)(env_ * 255.f);                 // 8-bit envelope value
	const int amp8 = t.envMode == kGate ? (gate_ ? 255 : 0) : env8;

	// --- pitch
	if (t.portaSw)
	{
		const int pt = clampi(t.portaTime, 1, 126);
		const double tau = v::kPortaMin * std::pow(v::kPortaMax / v::kPortaMin, (pt - 1) / 125.0);
		pitch_ += (targetPitch_ - pitch_) * (float)(1.0 - std::exp(-1.0 / (tau * fs)));
	}
	else pitch_ = targetPitch_;
	const double lfoSemis = v::kLfoPitchMax * std::pow(clampi(t.lfoPitch, 0, 127) / 127.0, 2.0) * lfoOut_;
	const double semis = pitch_ - 69 + 12 * clampi(t.octave, -3, 3) + bend_ + lfoSemis + vib + p_.masterTune / 100.0;
	const double hz = std::min(440.0 * std::pow(2.0, semis / 12.0), fs * 0.45);
	const uint32_t inc = (uint32_t)(hz / fs * 4294967296.0);

	// --- oscillator (8-bit values)
	phase_ += inc;
	int8_t osc;
	switch (t.wave)
	{
		case kSaw: osc = (int8_t)((int)(phase_ >> 24) - 128); break;
		case kSquare: osc = (phase_ < 0x80000000u) ? 127 : -128; break;
		case kPwm:
		{
			const double pw = clampf((float)(t.pw + v::kLfoPwmMax * (t.lfoPwm / 127.0) * lfoOut_), 0.f, 127.f);
			const double duty = 0.5 - v::kMaxDuty * pw / 127.0;
			osc = (phase_ < (uint32_t)(duty * 4294967295.0)) ? 127 : -128;
			break;
		}
		default:
		{
			const uint32_t before = noisePh_;
			noisePh_ += (uint32_t)std::min(4294967295.0, (double)inc * v::kNoiseClock);
			if (noisePh_ < before || inc * v::kNoiseClock >= 4294967295.0)
				for (int k = 0; k < 8; ++k) { const uint16_t bit = (uint16_t)((lfsr_ ^ (lfsr_ >> 1)) & 1u); lfsr_ = (uint16_t)((lfsr_ >> 1) | (bit << 14)); }
			noise_ = (int8_t)((lfsr_ & 0xFF) - 128);
			osc = noise_;
		}
	}

	// --- filter
	float x = osc / 128.f, y = x;
	if (t.filterType != kFilterOff)
	{
		const double c = t.cutoff + ccOfs_[74 - 71] + stepCutOfs_ + v::kEnvModMax * (t.envMod / 127.0) * env_
		               + v::kLfoCutoffMax * (t.filterLfo / 127.0) * lfoOut_;
		const double fc = v::kCutLo * std::pow(2.0, clampf((float)c, 0.f, 127.f) / 127.0 * v::kCutOctaves);
		// Chamberlin SVF, run twice per tick (stable up to ~fs/3); 9-bit coefficient
		double f = 2.0 * std::sin(M_PI * std::min(fc, fs * 0.3) / (2.0 * fs));
		f = std::max(1.0, std::round(f * v::kCoefSteps)) / v::kCoefSteps;
		const float r = clampi(t.reso + ccOfs_[71 - 71] + stepResOfs_, 0, 127) / 127.f;
		const float ff = (float)f;
		auto section = [&](float in, float& lp, float& bp, float q, bool hard) {
			for (int k = 0; k < 2; ++k)
			{
				lp += ff * bp;
				const float hp = in - lp - q * bp;
				bp += ff * hp;
				if (hard) bp = clampf(bp, -1.f, 1.f);       // Type3: 8-bit saturating band state
				else bp = clampf(bp, -4.f, 4.f);
				lp = clampf(lp, -4.f, 4.f);
			}
			return lp;
		};
		if (t.filterType == kType1) y = section(x, lp1_, bp1_, 2.f - 1.96f * r, false);
		else if (t.filterType == kType2) y = section(section(x, lp1_, bp1_, 1.4f, false), lp2_, bp2_, 2.f - 1.9f * r, false);
		else y = section(x * 1.5f, lp1_, bp1_, 2.f - 1.99f * r, true);
	}
	const int filt8 = to8(clampf(y, -1.f, 1.f));

	// --- VCA (8 x 8 bit), velocity
	const float velScale = 1.f - (p_.velSens / 127.f) * (1.f - velocity_ / 127.f);
	dac_ = (int8_t)clampi((int)std::lround(((filt8 * amp8) >> 8) * velScale), -128, 127);

	if (++scopeDiv_ >= 2) { scopeDiv_ = 0; scope_[(size_t)scopePos_] = dac_; scopePos_ = (scopePos_ + 1) & 511; }
}

void Engine::copyScope(int8_t* dst, int n) const
{
	for (int i = 0; i < n && i < 512; ++i) dst[i] = scope_[(size_t)((scopePos_ + 512 - n + i) & 511)];
}

// ------------------------------------------------------------------ sequencer
static double stepBeats(int scale)
{
	switch (scale) { case kScale32: return 0.125; case kScale16T: return 1.0 / 6.0; case kScale8T: return 1.0 / 3.0; default: return 0.25; }
}

void Engine::setHostTransport(bool valid, bool playing, double ppq, double bpm)
{
	hostValid_ = valid && p_.seqHostSync; hostPlaying_ = playing; hostPpq_ = ppq; hostBpm_ = bpm > 0 ? bpm : 120;
}

bool Engine::stepPlays(int idx) const { return p_.pat.steps[(size_t)idx].sw != kStepOff; }

// Step counter k -> step index, per Step Order (and Off Step = Skip).
int Engine::orderedStep(long long k)
{
	const auto& pat = p_.pat;
	const int n = clampi(pat.lastStep, 1, 16);
	int list[32]; int len = 0;
	auto add = [&](int i) { if (pat.offStep == kSkip && !stepPlays(i)) return; list[len++] = i; };
	switch (pat.order)
	{
		case kEvenOdd:      for (int i = 0; i < n; ++i) add((i ^ 1) < n ? (i ^ 1) : i); break;
		case kOddOnly:      for (int i = 0; i < n; i += 2) add(i); break;
		case kEvenOnly:     for (int i = 1; i < n; i += 2) add(i); break;
		case kOddThenEven:  for (int i = 0; i < n; i += 2) add(i); for (int i = 1; i < n; i += 2) add(i); break;
		case kEvenThenOdd:  for (int i = 1; i < n; i += 2) add(i); for (int i = 0; i < n; i += 2) add(i); break;
		default:            for (int i = 0; i < n; ++i) add(i); break;
	}
	if (len == 0) return -1;
	if (pat.order == kRandomOrder)
	{
		uint32_t h = (uint32_t)(k * 2654435761u) ^ seqRng_;   // deterministic per k, so look-ahead agrees
		h ^= h >> 15; h *= 2246822519u; h ^= h >> 13;
		return list[h % (uint32_t)len];
	}
	return list[(int)(((k % len) + len) % len)];
}

void Engine::seqTrigger(long long k)
{
	const int idx = orderedStep(k);
	if (idx < 0) return;
	curStep_ = idx;
	const Step& s = p_.pat.steps[(size_t)idx];
	if (s.sw == kStepOff) return;   // rest: previous note already released by its gate
	const double L = stepBeats(p_.pat.scale);
	const int nxt = orderedStep(k + 1);
	const bool nextTie = nxt >= 0 && p_.pat.steps[(size_t)nxt].sw == kStepTie;
	const bool legato = s.sw == kStepTie && seqNote_ >= 0;
	stepCutOfs_ = clampi(s.cutoff, -64, 63); stepResOfs_ = clampi(s.reso, -64, 63);
	const int prev = seqNote_;
	seqNote_ = clampi(s.note, 0, 127);
	if (legato) { targetPitch_ = (float)seqNote_; if (!p_.tone.portaSw) pitch_ = targetPitch_; }
	else startNote(seqNote_, clampi(s.velocity, 1, 127), true);
	gate_ = true;
	gateOffBeat_ = nextTie ? -1 : beat_ + L * clampi(s.gate, 10, 90) / 100.0;
	const int at = evOffset_ + evSample_;
	if (prev >= 0 && (!legato || prev != seqNote_)) seqEvents_.push_back({ at, false, prev, 0, 0, 0, legato });
	if (!legato || prev != seqNote_) seqEvents_.push_back({ at, true, seqNote_, s.velocity, stepCutOfs_, stepResOfs_, legato });
}

void Engine::seqProcessSample()
{
	const double L = stepBeats(p_.pat.scale);
	const double swing = (p_.pat.shuffle / 100.0) * 0.5 * L;   // voiced: shuffle 100 = odd counts delayed half a step
	auto due = [&](long long k) { return k * L + ((k & 1) ? swing : 0.0); };

	if (gateOffBeat_ >= 0 && beat_ >= gateOffBeat_)
	{
		gateOffBeat_ = -1;
		if (seqNote_ >= 0) { seqEvents_.push_back({ evOffset_ + evSample_, false, seqNote_, 0, 0, 0, false }); seqNote_ = -1; }
		if (held_.empty()) gateOff();
	}
	int guard = 0;
	while (beat_ >= due(nextK_) && guard++ < 4) { seqTrigger(nextK_); ++nextK_; }
	beat_ += beatInc_;
}

// ------------------------------------------------------------------ render
void Engine::render(float* left, float* right, int numSamples)
{
	const bool run = p_.seqRun && (!hostValid_ || hostPlaying_);
	const double bpm = hostValid_ ? hostBpm_ : (double)std::clamp(p_.tempo, 40.f, 240.f);
	beatInc_ = bpm / 60.0 / hostRate_;
	if (run && !prevRun_)
	{
		seqRunning_ = true;
		beat_ = hostValid_ ? hostPpq_ : 0.0;
		const double L = stepBeats(p_.pat.scale);
		nextK_ = (long long)std::ceil(beat_ / L - 1e-9);
		seqRng_ = rng_;
	}
	else if (run && hostValid_ && std::abs(hostPpq_ - beat_) > 0.01)   // host jumped (loop / locate)
	{
		beat_ = hostPpq_;
		nextK_ = (long long)std::ceil(beat_ / stepBeats(p_.pat.scale) - 1e-9);
	}
	if (!run && prevRun_)
	{
		seqRunning_ = false; gateOffBeat_ = -1;
		if (seqNote_ >= 0) { seqEvents_.push_back({ evOffset_, false, seqNote_, 0, 0, 0, false }); seqNote_ = -1; }
		stepCutOfs_ = stepResOfs_ = 0;
		if (held_.empty()) gateOff();
	}
	prevRun_ = run;
	hostPpq_ += beatInc_ * numSamples;   // expected position for the next sub-block of this host block

	const float gain = std::pow(10.f, p_.outGainDb / 20.f);
	for (int i = 0; i < numSamples; ++i)
	{
		evSample_ = i;
		if (seqRunning_) seqProcessSample();
		// box-filtered zero-order hold: average the DAC value over this host sample
		double remaining = engStep_, acc = 0;
		while (remaining > 1e-12)
		{
			const double take = std::min(remaining, engAcc_);
			acc += dac_ * take; engAcc_ -= take; remaining -= take;
			if (engAcc_ <= 1e-12) { tickEngine(); engAcc_ += 1.0; }
		}
		zoh_ = (float)(acc / engStep_) / 128.f;
		rc_ += (zoh_ - rc_) * rcCoef_;                       // output RC
		const float y = rc_ - dcX_ + dcCoef_ * dcY_;         // DC block
		dcX_ = rc_; dcY_ = y;
		left[i] = right[i] = y * gain;
	}
}

} // namespace a01
