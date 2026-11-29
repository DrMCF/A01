// A01Engine.cpp
#include "A01Engine.h"
#include <algorithm>
#include <cmath>

namespace a01 {

// ------------------------------------------------------------------ measured on Starsky's A-01 (29 Nov 2026)
namespace m {
// filter cutoff (Hz) at cutoff value 0,16,...,112,127, fitted per resonance 0 / 64 / 127 (resonance pulls the
// top of the range down, as in a digital SVF). Same scale for LP, BP and HP. 0 = fully closed.
constexpr float kCutHz[3][9] = {
	{ 0.f,  900.f, 1890.f, 3090.f, 4390.f, 5850.f, 7680.f, 9860.f, 11770.f },   // reso 0
	{ 0.f,  950.f, 1965.f, 3000.f, 4030.f, 5180.f, 6410.f, 7730.f,  9080.f },   // reso 64
	{ 0.f,  986.f, 1907.f, 2893.f, 3879.f, 4865.f, 5917.f, 6969.f,  7955.f },   // reso 127
};
// the high-pass (Type 3) runs lower at the top with no resonance, and has more Q (x1.5 at reso 0, x1.25 from 64)
constexpr float kCutHzHP0[9] = { 0.f, 925.f, 1998.f, 3079.f, 4116.f, 5140.f, 6335.f, 7442.f, 8080.f };
constexpr float kQ0 = 0.75f, kQa = 0.82f, kQp = 1.76f;     // Q = kQ0 / (1 - kQa*r/127)^kQp  (0.75 / 1.9 / ~16)
constexpr float kEnvModMax = 47.f, kEnvModCurve = 0.6f;   // cutoff steps at env = 1: 47 * (envMod/127)^0.6
constexpr float kFilterLfoMax = 22.f;                     // +- cutoff steps at filter LFO 127 (linear)
constexpr float kLfoPwmMax = 0.52f;                       // PW steps per LFO PWM step (127 sweeps the full range)
constexpr float kNoiseLevel = 0.37f;                      // white noise rms, relative to the square's level
constexpr float kGateLevel = 1.25f;                       // gate mode is ~2 dB above full sustain
// times (seconds) and rates at control value 0, 32, 64, 96 and the top of the range
constexpr double kAttackS[5] = { 0.001, 0.018, 0.072, 0.255, 8.9 };    // linear ramp; top = 126
constexpr double kTauS[5]    = { 0.008, 0.032, 0.127, 0.49, 1.0e9 };  // decay/release time constant; 126 = never
constexpr double kLfoHz[5]   = { 0.0, 1.952, 7.83, 31.4, 120.0 };     // 0 = stopped; top = 127
constexpr double kPortaTau32 = 0.058;                                 // porta time constant at 32, x2 per 16 steps
constexpr double kLfoPitch64 = 0.99;                                  // +- semitones at LFO Mod 64, x2 per 16 steps
}

static inline float clampf(float x, float lo, float hi) { return x < lo ? lo : (x > hi ? hi : x); }
static inline int clampi(int x, int lo, int hi) { return x < lo ? lo : (x > hi ? hi : x); }

// log-domain interpolation through 5 points at 0, 32, 64, 96, top
static double curve5(const double* pts, double v, double top, double shape = 1.0)
{
	const double xs[5] = { 0, 32, 64, 96, top };
	v = std::clamp(v, 0.0, top);
	int k = 0; while (k < 3 && v > xs[k + 1]) ++k;
	const double t = std::pow((v - xs[k]) / (xs[k + 1] - xs[k]), shape);
	const double a = std::max(pts[k], 1e-6), b = std::max(pts[k + 1], 1e-6);
	return std::exp(std::log(a) + t * (std::log(b) - std::log(a)));
}

static float cutoffTable(const float* T, float c)
{
	if (c >= 112.f) return T[7] + (c - 112.f) / 15.f * (T[8] - T[7]);
	const int k = (int)(c / 16.f); const float t = (c - 16.f * (float)k) / 16.f;
	return T[k] + t * (T[k + 1] - T[k]);
}

static float cutoffHz(float c, float reso, bool hp)   // reso 0..127
{
	c = clampf(c, 0.f, 127.f); reso = clampf(reso, 0.f, 127.f);
	const int k = reso < 64.f ? 0 : 1; const float t = (reso - 64.f * (float)k) / (k == 0 ? 64.f : 63.f);
	const float a = cutoffTable(k == 0 && hp ? m::kCutHzHP0 : m::kCutHz[k], c), b = cutoffTable(m::kCutHz[k + 1], c);
	return a + t * (b - a);
}

static inline float polyBlep(double t, double dt)
{
	if (t < dt) { t /= dt; return (float)(t + t - t * t - 1.0); }
	if (t > 1.0 - dt) { t = (t - 1.0) / dt; return (float)(t * t + t + t + 1.0); }
	return 0.f;
}

Engine::Engine() { held_.reserve(16); sustained_.reserve(16); seqEvents_.reserve(64); prepare(48000); }

void Engine::prepare(double hostRate)
{
	hostRate_ = hostRate;
	dcCoef_ = (float)std::exp(-2.0 * M_PI * 8.0 / hostRate);
	reset();
}

void Engine::reset()
{
	held_.clear(); sustained_.clear(); gate_ = false; stage_ = kIdle; env_ = 0; gateAmp_ = 0;
	ic1_ = ic2_ = 0; dcX_ = dcY_ = 0; phase_ = 0;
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

// ------------------------------------------------------------------ voice (one host sample)
float Engine::processSample()
{
	const double fs = hostRate_;
	const Tone& t = p_.tone;

	// --- LFO (rate and depth from the measured curves; CC 1 / 76 / 77 act on this same LFO, as on the unit)
	const int rateV = clampi(t.lfoRate + ccOfs_[76 - 71], 0, 127);
	const double lfoHz = rateV == 0 ? 0.0 : curve5(m::kLfoHz, rateV, 127.0, 0.9);   // 0.9: measured 2.94 Hz at 40, 4.42 Hz at 50
	lfoPh_ += lfoHz / fs;
	if (lfoPh_ >= 1.0)
	{
		lfoPh_ -= std::floor(lfoPh_);
		rng_ = rng_ * 1664525u + 1013904223u;
		rnd_ = (float)((rng_ >> 24) & 0xFF) / 127.5f - 1.f;
	}
	switch (t.lfoWave)
	{
		case kSine:      lfoOut_ = (float)std::sin(2.0 * M_PI * lfoPh_); break;
		case kLfoSquare: lfoOut_ = lfoPh_ < 0.5 ? 1.f : -1.f; break;
		case kLfoSaw:    lfoOut_ = 1.f - 2.f * (float)lfoPh_; break;   // falling (measured)
		default:         lfoOut_ = rnd_; break;
	}

	// --- envelope: linear attack, exponential decay/release, linear sustain level; gate mode = instant
	const int att = clampi(t.attack + ccOfs_[73 - 71], 0, 126);
	const int dec = clampi(t.decay + ccOfs_[75 - 71], 0, 126);
	const int rel = clampi(t.release + ccOfs_[72 - 71], 0, 126);
	const float sus = clampi(t.sustain, 0, 127) / 127.f;
	auto coef = [&](int v) { return v >= 126 ? 0.f : (float)(1.0 - std::exp(-1.0 / (curve5(m::kTauS, v, 126.0) * fs))); };
	switch (stage_)
	{
		case kAttack:
			env_ += (float)(1.0 / (curve5(m::kAttackS, att, 126.0) * fs));
			if (env_ >= 1.f) { env_ = 1.f; stage_ = kDecay; }
			break;
		case kDecay:
			env_ += (sus - env_) * coef(dec);
			if (std::abs(env_ - sus) < 1e-5f) { env_ = sus; stage_ = kSustain; }
			break;
		case kSustain: env_ = sus; break;
		case kRelease:
			env_ -= env_ * coef(rel);
			if (env_ < 1e-5f) { env_ = 0; stage_ = kIdle; }
			break;
		default: env_ = 0; break;
	}
	gateAmp_ += ((gate_ ? m::kGateLevel : 0.f) - gateAmp_) * 0.02f;   // ~1 ms, avoids clicks
	const float amp = t.envMode == kGate ? gateAmp_ : env_;

	// --- pitch
	if (t.portaSw)
	{
		const double tau = m::kPortaTau32 * std::pow(2.0, (clampi(t.portaTime, 1, 126) - 32) / 16.0);
		pitch_ += (targetPitch_ - pitch_) * (float)(1.0 - std::exp(-1.0 / (tau * fs)));
	}
	else pitch_ = targetPitch_;
	const int lfoPitchV = clampi(t.lfoPitch + modWheel_ + ccOfs_[77 - 71], 0, 127);
	const double depth = lfoPitchV == 0 ? 0.0 : m::kLfoPitch64 * std::pow(2.0, (lfoPitchV - 64) / 16.0);
	const double semis = pitch_ - 69 + 12 * clampi(t.octave, -3, 3) + bend_ + depth * lfoOut_ + p_.masterTune / 100.0;
	const double dt = std::min(440.0 * std::pow(2.0, semis / 12.0) / fs, 0.45);

	// --- oscillator (band-limited)
	phase_ += dt; if (phase_ >= 1.0) phase_ -= 1.0;
	float osc;
	switch (t.wave)
	{
		case kSaw: osc = (float)(2.0 * phase_ - 1.0) - polyBlep(phase_, dt); break;   // rising (measured)
		case kSquare:
		case kPwm:
		{
			float pw = (float)t.pw;
			if (t.wave == kPwm) pw = clampf(pw + m::kLfoPwmMax * (float)t.lfoPwm * lfoOut_, 0.f, 127.f);
			const double duty = t.wave == kSquare ? 0.5 : (pw + 1.0) / 128.0;      // measured: (PW+1)/128
			if (duty >= 0.999) { osc = 0.f; break; }
			osc = phase_ < duty ? 1.f : -1.f;
			osc += polyBlep(phase_, dt);
			double t2 = phase_ - duty; if (t2 < 0) t2 += 1.0;
			osc -= polyBlep(t2, dt);
			osc += (float)(1.0 - 2.0 * duty);      // remove DC so narrow pulses don't jump
			break;
		}
		default:
			noiseRng_ = noiseRng_ * 1664525u + 1013904223u;
			osc = ((float)(noiseRng_ >> 8) / 8388608.f - 1.f) * 1.732f * m::kNoiseLevel;   // white, uniform
	}

	// --- state-variable filter: one 2-pole SVF, Type 1 = LP, Type 2 = BP, Type 3 = HP
	float y = osc;
	if (t.filterType != kFilterOff)
	{
		const float envAmt = m::kEnvModMax * std::pow(clampi(t.envMod, 0, 127) / 127.f, m::kEnvModCurve) * env_;
		const float lfoAmt = m::kFilterLfoMax * (clampi(t.filterLfo, 0, 127) / 127.f) * lfoOut_;
		const float c = (float)(t.cutoff + ccOfs_[74 - 71] + stepCutOfs_) + envAmt + lfoAmt;
		const int rv = clampi(t.reso + ccOfs_[71 - 71] + stepResOfs_, 0, 127);
		const bool hp = t.filterType == kType3;
		const float fc = std::min(cutoffHz(c, (float)rv, hp), (float)(fs * 0.45));
		const float r = rv / 127.f;
		const float q = m::kQ0 / std::pow(1.f - m::kQa * r, m::kQp) * (hp ? 1.5f - 0.25f * std::min(r * 2.f, 1.f) : 1.f);
		const float g = (float)std::tan(M_PI * std::max(fc, 0.f) / fs), k = 1.f / q;
		const float a1 = 1.f / (1.f + g * (g + k)), a2 = g * a1, a3 = g * a2;
		const float v3 = osc - ic2_, v1 = a1 * ic1_ + a2 * v3, v2 = ic2_ + a2 * ic1_ + a3 * v3;
		ic1_ = 2.f * v1 - ic1_; ic2_ = 2.f * v2 - ic2_;
		if (std::abs(ic1_) > 50.f || std::abs(ic2_) > 50.f) { ic1_ = clampf(ic1_, -50.f, 50.f); ic2_ = clampf(ic2_, -50.f, 50.f); }
		if (t.filterType == kType1) y = v2;                        // low-pass
		else if (t.filterType == kType2) y = v1;                   // band-pass, peak gain = Q (measured)
		else y = osc - k * v1 - v2;                                // high-pass
		if (std::abs(y) > 1.5f) y = std::copysign(1.5f + std::tanh(std::abs(y) - 1.5f), y);   // bound big resonant peaks only
	}

	// --- VCA x velocity
	const float velScale = 1.f - (p_.velSens / 127.f) * (1.f - (velocity_ - 1) / 126.f);   // measured: (vel-1)/126
	const float out = y * amp * velScale;
	if (++scopeDiv_ >= 2) { scopeDiv_ = 0; scope_[(size_t)scopePos_] = (int8_t)clampi((int)std::lround(out * 100.f), -127, 127); scopePos_ = (scopePos_ + 1) & 511; }
	return out;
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
	gateOffBeat_ = nextTie ? -1 : beat_ + L * clampi(s.gate, 1, 100) / 100.0;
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
		const float x = processSample() * 0.5f;
		const float y = x - dcX_ + dcCoef_ * dcY_;           // DC block
		dcX_ = x; dcY_ = y;
		left[i] = right[i] = y * gain;
	}
}

} // namespace a01
