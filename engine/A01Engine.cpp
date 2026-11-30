// A01Engine.cpp
#include "A01Engine.h"
#include <algorithm>
#include <cmath>

namespace a01 {

// ------------------------------------------------------------------ measured on Starsky's A-01 (29 Nov 2026)
namespace m {
// Measured on Starsky's A-01 (FullCapture, 29 Nov 2026): cutoff (Hz) per filter type x resonance x cutoff value.
// ---- Filter, measured 30 Nov at every cutoff value (held C2 saw, LP x17 / BP x9 / HP x9 resonance values):
// one Chamberlin state-variable filter at 48 kHz feeds all three types. Its coefficient is F = (cutoff + 0.5) / 127
// (cutoff 127 = about 7.9 kHz; the brightness above that comes from the filter running at 48 kHz), damping 1/Q from
// kDamp, band-pass peak gain = Q. The LP output carries a little of the high-pass, inverted (kLpLeakT).
// Cutoff 0 and 1 are silent, except HP with resonance, which then passes flat at kHpOpenDb.
constexpr float kFilterRate = 48000.f;
constexpr float kDampX[17] = { 0, 8, 16, 24, 32, 40, 48, 56, 64, 72, 80, 88, 96, 104, 112, 120, 127 };
constexpr float kDamp[17]  = { 0.963f, 0.932f, 0.855f, 0.804f, 0.727f, 0.688f, 0.613f, 0.552f, 0.482f, 0.432f, 0.406f, 0.396f, 0.368f, 0.368f, 0.327f, 0.235f, 0.020f };
constexpr float kLeakX[13] = { 2, 4, 8, 12, 16, 24, 32, 48, 64, 80, 96, 112, 127 };
constexpr float kLpLeakT[17][13] = {
	{ 0.039f, 0.039f, 0.033f, 0.032f, 0.028f, 0.019f, 0.015f, 0.018f, 0.011f, 0.009f, 0.005f, 0.004f, 0.000f },
	{ 0.035f, 0.037f, 0.036f, 0.032f, 0.027f, 0.023f, 0.016f, 0.014f, 0.015f, 0.009f, 0.008f, 0.012f, 0.012f },
	{ 0.040f, 0.040f, 0.036f, 0.029f, 0.025f, 0.021f, 0.016f, 0.011f, 0.014f, 0.008f, 0.006f, 0.008f, 0.010f },
	{ 0.039f, 0.039f, 0.036f, 0.029f, 0.027f, 0.022f, 0.014f, 0.012f, 0.013f, 0.013f, 0.008f, 0.010f, 0.014f },
	{ 0.037f, 0.040f, 0.036f, 0.028f, 0.030f, 0.023f, 0.021f, 0.011f, 0.012f, 0.010f, 0.003f, 0.002f, 0.014f },
	{ 0.034f, 0.034f, 0.036f, 0.034f, 0.030f, 0.021f, 0.018f, 0.009f, 0.016f, 0.012f, 0.012f, 0.006f, 0.022f },
	{ 0.036f, 0.038f, 0.038f, 0.034f, 0.031f, 0.024f, 0.020f, 0.009f, 0.016f, 0.012f, 0.007f, 0.007f, 0.013f },
	{ 0.045f, 0.039f, 0.039f, 0.034f, 0.031f, 0.024f, 0.016f, 0.010f, 0.014f, 0.012f, 0.005f, 0.009f, 0.020f },
	{ 0.047f, 0.045f, 0.036f, 0.035f, 0.029f, 0.026f, 0.021f, 0.013f, 0.011f, 0.011f, 0.007f, 0.009f, 0.014f },
	{ 0.045f, 0.046f, 0.044f, 0.039f, 0.034f, 0.025f, 0.019f, 0.018f, 0.010f, 0.017f, 0.011f, 0.015f, 0.000f },
	{ 0.044f, 0.049f, 0.042f, 0.040f, 0.042f, 0.041f, 0.035f, 0.027f, 0.002f, 0.040f, 0.022f, 0.032f, 0.000f },
	{ 0.051f, 0.051f, 0.055f, 0.051f, 0.052f, 0.053f, 0.045f, 0.069f, 0.015f, 0.067f, 0.043f, 0.040f, 0.000f },
	{ 0.058f, 0.058f, 0.063f, 0.060f, 0.059f, 0.072f, 0.067f, 0.094f, 0.057f, 0.099f, 0.063f, 0.032f, 0.000f },
	{ 0.064f, 0.064f, 0.060f, 0.074f, 0.074f, 0.084f, 0.090f, 0.108f, 0.093f, 0.127f, 0.092f, 0.025f, 0.000f },
	{ 0.068f, 0.075f, 0.071f, 0.083f, 0.089f, 0.101f, 0.106f, 0.126f, 0.115f, 0.154f, 0.113f, 0.025f, 0.000f },
	{ 0.057f, 0.058f, 0.103f, 0.113f, 0.092f, 0.117f, 0.122f, 0.145f, 0.121f, 0.176f, 0.124f, 0.034f, 0.007f },
	{ 0.054f, 0.055f, 0.090f, 0.091f, 0.046f, 0.112f, 0.125f, 0.132f, 0.136f, 0.110f, 0.064f, 0.025f, 0.000f }
};
// HP output carries a little low-pass at high resonance (measured, resonance 80 and up): hp + kHpLeakT * lp
constexpr float kHpLeakX[5] = { 64, 80, 96, 112, 127 };
constexpr float kHpLeakT[5][13] = {
	{ 0.f, 0.f, 0.f, 0.f, 0.f, 0.f, 0.f, 0.f, 0.f, 0.f, 0.f, 0.f, 0.f },
	{ -0.052f, -0.051f, -0.013f, 0.006f, 0.006f, -0.000f, -0.000f, -0.000f, -0.000f, -0.000f, -0.000f, -0.000f, -0.000f },
	{ -0.019f, -0.030f, -0.030f, -0.016f, -0.002f, -0.002f, -0.000f, -0.001f, -0.001f, -0.001f, -0.001f, -0.000f, -0.000f },
	{ -0.115f, -0.105f, -0.034f, -0.021f, -0.016f, -0.010f, -0.006f, -0.004f, -0.004f, -0.002f, -0.002f, -0.001f, -0.001f },
	{ 0.081f, -0.003f, -0.040f, -0.040f, -0.015f, -0.015f, -0.015f, -0.012f, -0.012f, -0.005f, -0.003f, -0.003f, -0.004f },
};
constexpr float kHpOpenX[9]  = { 0, 16, 32, 48, 64, 80, 96, 112, 127 };
constexpr float kHpOpenDb[9] = { -120.f, -9.8f, -13.0f, -9.6f, -11.5f, -9.8f, -6.9f, -7.3f, -6.0f };
constexpr float kLfoPwmMax = 0.52f;                       // PW steps per LFO PWM step (127 sweeps the full range)
constexpr float kPulseDc = 0.774f;                         // share of the pulse's DC offset that reaches the output (measured)
//                      // PW 127 still sounds, 22 dB below the square (measured)
constexpr float kNoiseHp = 6250.f, kNoiseLp = 12000.f;     // the unit's noise is tilted: 1-pole HP 6.25 kHz + 1-pole LP 12 kHz (measured)
constexpr float kNoiseShapeGain = 2.026f;                  // restores the rms after shaping
constexpr float kNoiseLevel = 0.37f;                      // white noise rms, relative to the square's level
constexpr float kEnvFloor = 1.f / 128.f;                 // the envelope drops to silence below about -42 dB (measured)
constexpr float kGateLevel = 1.25f;                       // gate mode is ~2 dB above full sustain
// envelope times at 0, 8, ..., 120, 126 (measured, full suite): attack = linear ramp time to full,
// decay/release = exponential time constant (126 = never)
constexpr float kEnvX[17] = { 0, 8, 16, 24, 32, 40, 48, 56, 64, 72, 80, 88, 96, 104, 112, 120, 126 };
constexpr float kAttackT[17] = { 0.0005f, 0.0005f, 0.0006f, 0.001f, 0.0067f, 0.0133f, 0.020f, 0.033f, 0.056f, 0.078f, 0.124f, 0.167f, 0.256f, 0.340f, 1.071f, 2.336f, 9.79f };
constexpr float kTauT[17]    = { 0.0042f, 0.0083f, 0.0135f, 0.020f, 0.031f, 0.044f, 0.066f, 0.087f, 0.127f, 0.172f, 0.250f, 0.338f, 0.497f, 0.666f, 1.93f, 3.74f, 1.0e9f };
// portamento time constant at 0(=1), 8, ..., 120, 126 (measured up and down; exponential glide)
constexpr float kPortaT[17]  = { 0.009f, 0.012f, 0.015f, 0.028f, 0.047f, 0.069f, 0.115f, 0.157f, 0.247f, 0.340f, 0.513f, 0.690f, 1.0f, 1.25f, 4.0f, 8.0f, 20.0f };
// LFO rate (Hz) at 0, 8, 16, ..., 120, 127 (measured; doubles every 16 steps, linear in between; 0 = stopped)
constexpr float kLfoX[17] = { 0, 8, 16, 24, 32, 40, 48, 56, 64, 72, 80, 88, 96, 104, 112, 120, 127 };
constexpr float kLfoHzT[17] = { 0.f, 0.245f, 0.979f, 1.468f, 1.957f, 2.939f, 3.918f, 5.877f, 7.829f, 11.745f, 15.678f, 23.508f, 31.338f, 47.0f, 62.7f, 94.0f, 121.5f };
// LFO pitch depth (+- semitones) at 0, 8, ..., 120, 127 (measured; doubles every 16 steps, linear in between)
constexpr float kLfoDepthT[17] = { 0.f, 0.03f, 0.1225f, 0.184f, 0.245f, 0.3675f, 0.49f, 0.735f, 0.98f, 1.47f, 1.96f, 2.94f, 3.92f, 5.88f, 7.84f, 11.76f, 15.19f };
}

static inline float clampf(float x, float lo, float hi) { return x < lo ? lo : (x > hi ? hi : x); }
static inline int clampi(int x, int lo, int hi) { return x < lo ? lo : (x > hi ? hi : x); }

// CC 74 / 71 and step values (measured on the unit): above 64 move the matching fraction of the way from the tone's
// value up to 127, below 64 the matching fraction of the way down to 0
static float scaleReg(float base, int v)
{
	return v >= 64 ? base + (127.f - base) * (float)(v - 64) / 63.f : base * (float)v / 64.f;
}

static float interp1(const float* xs, const float* ys, int n, float x)
{
	if (x <= xs[0]) return ys[0];
	for (int k = 1; k < n; ++k)
		if (x <= xs[k]) { const float t = (x - xs[k - 1]) / (xs[k] - xs[k - 1]); return ys[k - 1] + t * (ys[k] - ys[k - 1]); }
	return ys[n - 1];
}

// cutoff value (0..127, fractional) + resonance (0..127) -> Hz, per filter type (0 LP, 1 BP, 2 HP); bilinear in the tables

static double interpLog(const float* xs, const float* ys, int n, float x)
{
	if (x <= xs[0]) return ys[0];
	for (int k = 1; k < n; ++k)
		if (x <= xs[k]) { const double t = (x - xs[k - 1]) / (xs[k] - xs[k - 1]); return std::exp(std::log((double)ys[k - 1]) + t * (std::log((double)ys[k]) - std::log((double)ys[k - 1]))); }
	return ys[n - 1];
}

static float interpHpLeak(float reso, float c)
{
	int k = 0; while (k < 3 && reso > m::kHpLeakX[k + 1]) ++k;
	const float u = clampf((reso - m::kHpLeakX[k]) / (m::kHpLeakX[k + 1] - m::kHpLeakX[k]), 0.f, 1.f);
	const float a = interp1(m::kLeakX, m::kHpLeakT[k], 13, c), b = interp1(m::kLeakX, m::kHpLeakT[k + 1], 13, c);
	return a + u * (b - a);
}

static float interpLeak(float reso, float c)
{
	int k = 0; while (k < 15 && reso > m::kDampX[k + 1]) ++k;
	const float u = clampf((reso - m::kDampX[k]) / (m::kDampX[k + 1] - m::kDampX[k]), 0.f, 1.f);
	const float a = interp1(m::kLeakX, m::kLpLeakT[k], 13, c), b = interp1(m::kLeakX, m::kLpLeakT[k + 1], 13, c);
	return a + u * (b - a);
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
	filtDiv_ = std::max(1, (int)std::lround(hostRate / m::kFilterRate));   // 88.2/96 kHz -> 2, 176.4/192 -> 4
	filtRate_ = hostRate / filtDiv_; fltRate_ = -1.0;
	reset();
}

void Engine::reset()
{
	held_.clear(); sustained_.clear(); gate_ = false; stage_ = kIdle; env_ = 0; gateAmp_ = 0;
	svLp_ = svBp_ = filtAcc_ = filtOut_ = filtPrev_ = 0; filtCnt_ = 0; for (int i = 0; i < 3; ++i) cplX_[i] = cplY_[i] = 0; phase_ = 0;
	seqRunning_ = prevRun_ = false; seqNote_ = -1; gateOffBeat_ = -1; tieHold_ = false;
	for (auto& o : ccAbs_) o = -1;
	cc71_ = cc74_ = 64;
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
	if (!held_.empty()) startNote(held_.back(), velocity_, true);    // last-note priority; the unit retriggers the envelope on return (measured)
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
	// measured: CC 71 (reso) and 74 (cutoff) are offsets (64 = no change, as the unit's sequencer sends them);
	// CC 72, 73, 75, 76, 77 set the value absolutely until that parameter is edited or controllers reset
	if (cc == 71) { cc71_ = clampi(value, 0, 127); return; }
	if (cc == 74) { cc74_ = clampi(value, 0, 127); return; }
	if (cc < 71 || cc > 77) return;
	const Tone& t = p_.tone;
	const int base[7] = { t.reso, t.release, t.attack, t.cutoff, t.decay, t.lfoRate, t.lfoPitch };
	ccAbs_[cc - 71] = clampi(value, 0, 127);
	ccBase_[cc - 71] = base[cc - 71];
}

void Engine::resetControllers()   // CC 121: bend centre, modulation 0, hold off (as documented)
{
	bend_ = 0; modWheel_ = 0; hold(false);
}

void Engine::allNotesOff() { held_.clear(); sustained_.clear(); gateOff(); }

void Engine::startNote(int note, int vel, bool retrigger)
{
	// portamento glides from the last pitch played, also between detached notes (measured)
	const bool glide = p_.tone.portaSw != 0 && havePitch_;
	targetPitch_ = (float)note;
	if (!glide) pitch_ = targetPitch_;
	havePitch_ = true;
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
	const int rateV = clampi(ccVal(76, t.lfoRate), 0, 127);
	const double lfoHz = interp1(m::kLfoX, m::kLfoHzT, 17, (float)rateV);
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
	const int att = clampi(ccVal(73, t.attack), 0, 126);
	const int dec = clampi(ccVal(75, t.decay), 0, 126);
	const int rel = clampi(ccVal(72, t.release), 0, 126);
	const float sus = clampi(t.sustain, 0, 127) / 127.f;
	auto coef = [&](int v) { return v >= 126 ? 0.f : (float)(1.0 - std::exp(-1.0 / (interpLog(m::kEnvX, m::kTauT, 17, (float)v) * fs))); };
	switch (stage_)
	{
		case kAttack:
			env_ += (float)(1.0 / (interpLog(m::kEnvX, m::kAttackT, 17, (float)att) * fs));
			if (env_ >= 1.f) { env_ = 1.f; stage_ = kDecay; }
			break;
		case kDecay:
			env_ += (sus - env_) * coef(dec);
			if (std::abs(env_ - sus) < 1e-5f || env_ < m::kEnvFloor) { env_ = env_ < m::kEnvFloor ? 0.f : sus; stage_ = kSustain; }
			break;
		case kSustain: env_ = sus < m::kEnvFloor ? 0.f : sus; break;
		case kRelease:
			env_ -= env_ * coef(rel);
			if (env_ < m::kEnvFloor) { env_ = 0; stage_ = kIdle; }
			break;
		default: env_ = 0; break;
	}
	gateAmp_ += ((gate_ ? m::kGateLevel : 0.f) - gateAmp_) * 0.02f;   // ~1 ms, avoids clicks
	const float amp = t.envMode == kGate ? gateAmp_ : env_;

	// --- pitch
	if (t.portaSw)
	{
		const double tau = interpLog(m::kEnvX, m::kPortaT, 17, (float)clampi(t.portaTime, 1, 126));
		pitch_ += (targetPitch_ - pitch_) * (float)(1.0 - std::exp(-1.0 / (tau * fs)));
	}
	else pitch_ = targetPitch_;
	const int lfoPitchV = clampi(ccVal(77, t.lfoPitch) + modWheel_, 0, 127);
	const double depth = interp1(m::kLfoX, m::kLfoDepthT, 17, (float)lfoPitchV);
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
			if (t.wave == kPwm && t.lfoPwm > 0) pw = clampf(pw + m::kLfoPwmMax * (float)t.lfoPwm * lfoOut_, -1.f, 127.f);   // PWM can close the pulse at both ends (measured)
			const double duty = t.wave == kSquare ? 0.5 : (pw + 1.0) / 128.0;      // measured: (PW+1)/128; 127 = closed (DC only)
			if (duty <= 0.0005 || duty >= 0.9995) { osc = (duty > 0.5 ? 1.f : -1.f) * m::kPulseDc; break; }
			osc = phase_ < duty ? 1.f : -1.f;
			osc += polyBlep(phase_, dt);
			double t2 = phase_ - duty; if (t2 < 0) t2 += 1.0;
			osc -= polyBlep(t2, dt);
			osc += (float)(1.0 - 2.0 * duty) * (1.f - m::kPulseDc);   // the unit keeps 0.77 of the pulse's DC: width changes and note-ons thump (measured)
			break;
		}
		default:
			noiseRng_ = noiseRng_ * 1664525u + 1013904223u;
			{
				if (noiseRate_ != hostRate_) {
					noiseRate_ = hostRate_;
					const double fsOS = hostRate_;
					const double g = std::tan(3.14159265358979 * std::min((double)m::kNoiseHp, 0.45 * fsOS) / fsOS);
					nHpB_ = (float)(1.0 / (1.0 + g)); nHpA_ = (float)((g - 1.0) / (g + 1.0));
					const double gl = std::tan(3.14159265358979 * std::min((double)m::kNoiseLp, 0.45 * fsOS) / fsOS);
					nLpB_ = (float)(gl / (1.0 + gl)); nLpA_ = (float)((gl - 1.0) / (gl + 1.0));
				}
				const float w = ((float)(noiseRng_ >> 8) / 8388608.f - 1.f) * 1.732f;
				const float hp = nHpB_ * (w - nX1_) - nHpA_ * nH1_; nX1_ = w; nH1_ = hp;
				const float lp = nLpB_ * (hp + nH2_) - nLpA_ * nL1_; nH2_ = hp; nL1_ = lp;
				osc = lp * m::kNoiseShapeGain * m::kNoiseLevel;
			}
	}

	// --- filter: one Chamberlin SVF at 48 kHz (measured), Type 1 = LP, Type 2 = BP, Type 3 = HP
	float y = osc;
	if (t.filterType != kFilterOff)
	{
		// depths work in whole cutoff steps: value / 4, so 127 -> 31 steps (measured)
		const float envAmt = (float)(clampi(t.envMod, 0, 127) >> 2) * env_;
		const float lfoAmt = (float)(clampi(t.filterLfo, 0, 127) >> 2) * lfoOut_;
		const float reg = scaleReg((float)t.cutoff, cc74_);                    // knob, CC 74 and step value
		const float cBase = reg + envAmt;
		// silent below step 2 (measured: cutoff 0 and 1 are silent; when Env Mod brings it down it cuts out as the
		// envelope's share falls below one step)
		const bool closed = (envAmt > 0.f ? reg + std::ceil(envAmt) : reg) < 2.f;
		const float c = std::max(cBase + lfoAmt, 1.f);                         // the LFO alone never closes it
		const float rv = (float)clampi((int)std::lround(scaleReg((float)t.reso, cc71_)), 0, 127);
		const float damp = interp1(m::kDampX, m::kDamp, 17, rv);
		// coefficient at the unit's 48 kHz; at other rates the same cutoff frequency
		const float F48 = std::min(1.f, (c + 0.5f * (1.f - rv / 127.f)) / 127.f);   // the +0.5 offset fades out with resonance (measured: at 127 the resonance sits on F = cutoff / 127)
		if (F48 != filtF48_ || filtRate_ != fltRate_)
		{
			filtF48_ = F48; fltRate_ = filtRate_;
			const double fcHz = m::kFilterRate / M_PI * std::asin(0.5 * F48);
			filtF_ = (float)std::min(1.0, 2.0 * std::sin(M_PI * std::min(fcHz, filtRate_ / 6.0) / filtRate_));
		}
		// run at the rate nearest 48 kHz (every filtDiv_ host samples), linear interpolation back up
		filtAcc_ += osc;
		if (++filtCnt_ >= filtDiv_)
		{
			const float x = filtAcc_ / (float)filtDiv_; filtAcc_ = 0.f; filtCnt_ = 0;
			svLp_ += filtF_ * svBp_;
			const float hp = x - svLp_ - damp * svBp_;
			svBp_ += filtF_ * hp;
			if (std::abs(svBp_) > 8.f) svBp_ = std::copysign(8.f + std::tanh(std::abs(svBp_) - 8.f), svBp_);   // bound self-oscillation
			if (std::abs(svLp_) > 16.f) svLp_ = clampf(svLp_, -16.f, 16.f);
			float o;
			if (t.filterType == kType1)
			{
				const float leak = interpLeak(rv, c);
				o = svLp_ - leak * hp;
			}
			else if (t.filterType == kType2) o = svBp_;
			else
			{
				const float hl = rv > 64.f ? interpHpLeak(rv, c) : 0.f;
				o = hp + hl * svLp_;
			}
			filtPrev_ = filtOut_; filtOut_ = o;
		}
		y = filtDiv_ == 1 ? filtOut_ : filtPrev_ + (filtOut_ - filtPrev_) * (float)(filtCnt_ + 1) / (float)filtDiv_;
		if (std::abs(y) > 1.5f) y = std::copysign(1.5f + std::tanh(std::abs(y) - 1.5f), y);   // bound big resonant peaks only
		float gate = 1.f;
		if (closed)
			gate = (t.filterType == kType3 && rv > 0.f) ? std::pow(10.f, interp1(m::kHpOpenX, m::kHpOpenDb, 9, std::max(rv, 16.f)) / 20.f) : 0.f;
		if (closed && t.filterType == kType3 && rv > 0.f) y = osc;                // HP with resonance passes the input flat
		cutGate_ += (gate - cutGate_) * 0.02f;
		y *= cutGate_;
	}


	// --- VCA x velocity
	const float velScale = 1.f - (p_.velSens / 127.f) * (1.f - (velocity_ - 1) / 126.f);   // measured: (vel-1)/126
	float out = y * amp * velScale;
	// output coupling: three one-pole high-passes at 2, 4, 2 Hz (fitted to the unit's DC thump)
	if (dcRate_ != hostRate_) {
		dcRate_ = hostRate_;
		const double hz[3] = { 2.0, 4.0, 2.0 };
		for (int i = 0; i < 3; ++i) cplR_[i] = (float)std::exp(-2.0 * 3.14159265358979 * hz[i] / hostRate_);
	}
	for (int i = 0; i < 3; ++i) { const float o = out - cplX_[i] + cplR_[i] * cplY_[i]; cplX_[i] = out; cplY_[i] = o; out = o; }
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
	const double L = stepBeats(p_.pat.scale);
	// Tie (Gate Time 101%), measured on the unit's own sequencer: the tied note carries on through the next step.
	// That step's pitch is ignored (no retrigger); its gate - or its own tie - decides when the note ends.
	// A rest after a tie ends the note just after the rest starts.
	const bool fromTie = tieHold_ && seqNote_ >= 0;
	tieHold_ = false;
	if (s.sw == kStepOff)
	{
		if (fromTie) gateOffBeat_ = beat_ + 0.01 * L;
		return;   // rest: an untied previous note was already released by its gate
	}
	// step cutoff/resonance go to the same register as CC 74/71; a step with no value keeps the last one (measured)
	if (s.cutoff != kStepNone) cc74_ = clampi(s.cutoff + 64, 0, 127);
	if (s.reso != kStepNone) cc71_ = clampi(s.reso + 64, 0, 127);
	if (fromTie)
	{
		tieHold_ = s.sw == kStepTie;
		gateOffBeat_ = tieHold_ ? -1 : beat_ + L * clampi(s.gate, 1, 100) / 100.0;
		return;
	}
	const int prev = seqNote_;
	seqNote_ = clampi(s.note, 0, 127);
	startNote(seqNote_, clampi(s.velocity, 1, 127), true);
	gate_ = true;
	tieHold_ = s.sw == kStepTie;
	gateOffBeat_ = tieHold_ ? -1 : beat_ + L * clampi(s.gate, 1, 100) / 100.0;   // a tie holds until the next step decides
	const int at = evOffset_ + evSample_;
	if (prev >= 0) seqEvents_.push_back({ at, false, prev, 0, 0, 0, false });
	seqEvents_.push_back({ at, true, seqNote_, s.velocity, s.cutoff, s.reso, false });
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
		seqRunning_ = false; gateOffBeat_ = -1; tieHold_ = false;
		if (seqNote_ >= 0) { seqEvents_.push_back({ evOffset_, false, seqNote_, 0, 0, 0, false }); seqNote_ = -1; }
		cc71_ = cc74_ = 64;
		if (held_.empty()) gateOff();
	}
	prevRun_ = run;
	hostPpq_ += beatInc_ * numSamples;   // expected position for the next sub-block of this host block

	const float gain = std::pow(10.f, p_.outGainDb / 20.f);
	const bool srOn = p_.srReduceHz < 47900.f && p_.srReduceHz < hostRate_;
	const double srStep = std::max(250.0, (double)p_.srReduceHz) / hostRate_;
	if (!srOn) srPhase_ = 1.0;
	for (int i = 0; i < numSamples; ++i)
	{
		evSample_ = i;
		if (seqRunning_) seqProcessSample();
		float x = processSample() * 0.5f;
		if (srOn)   // sample and hold at the reduced rate
		{
			srPhase_ += srStep;
			if (srPhase_ >= 1.0) { srPhase_ -= std::floor(srPhase_); srHeld_ = x; }
			x = srHeld_;
		}
		left[i] = right[i] = x * gain;   // DC is handled by the measured output coupling in processSample
	}
}

} // namespace a01
