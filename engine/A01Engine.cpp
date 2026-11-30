// A01Engine.cpp
#include "A01Engine.h"
#include <algorithm>
#include <cmath>

namespace a01 {

// ------------------------------------------------------------------ measured on Starsky's A-01 (29 Nov 2026)
namespace m {
// Measured on Starsky's A-01 (FullCapture, 29 Nov 2026): cutoff (Hz) per filter type x resonance x cutoff value.
constexpr int kCutPts = 22;
constexpr float kCutX[kCutPts] = { 0.f, 2.f, 4.f, 6.f, 8.f, 12.f, 16.f, 20.f, 24.f, 32.f, 40.f, 48.f, 56.f, 64.f, 72.f, 80.f, 88.f, 96.f, 104.f, 112.f, 120.f, 127.f };
constexpr float kResoX[9] = { 0.f, 16.f, 32.f, 48.f, 64.f, 80.f, 96.f, 112.f, 127.f };
constexpr float kCutHz[3][9][kCutPts] = {
	{ // LP
		{ 0.f, 110.f, 220.f, 360.f, 500.f, 781.f, 1075.f, 1264.f, 1485.f, 2050.f, 2823.f, 3571.f, 4193.f, 5024.f, 5865.f, 6637.f, 7600.f, 8732.f, 10145.f, 12172.f, 15611.f, 16967.f },   // reso 0
		{ 0.f, 110.f, 220.f, 360.f, 500.f, 781.f, 1063.f, 1245.f, 1461.f, 2009.f, 2758.f, 3444.f, 4005.f, 4923.f, 5539.f, 6296.f, 7228.f, 8323.f, 9359.f, 10783.f, 12629.f, 13872.f },   // reso 16
		{ 0.f, 110.f, 220.f, 360.f, 500.f, 781.f, 1064.f, 1245.f, 1459.f, 2002.f, 2741.f, 3309.f, 3919.f, 4662.f, 5412.f, 6107.f, 6928.f, 7786.f, 8697.f, 9674.f, 11049.f, 11917.f },   // reso 32
		{ 0.f, 110.f, 220.f, 360.f, 500.f, 781.f, 1061.f, 1238.f, 1443.f, 1963.f, 2665.f, 3288.f, 3888.f, 4625.f, 5203.f, 5806.f, 6602.f, 7371.f, 8173.f, 9052.f, 10043.f, 10960.f },   // reso 48
		{ 0.f, 110.f, 220.f, 360.f, 500.f, 781.f, 1049.f, 1208.f, 1391.f, 1846.f, 2442.f, 3228.f, 3855.f, 4394.f, 5045.f, 5717.f, 6318.f, 7056.f, 7768.f, 8577.f, 9380.f, 10030.f },   // reso 64
		{ 0.f, 110.f, 220.f, 360.f, 500.f, 781.f, 1023.f, 1183.f, 1370.f, 1833.f, 2447.f, 3263.f, 3717.f, 4318.f, 5061.f, 5823.f, 6423.f, 6784.f, 7590.f, 8380.f, 8706.f, 9103.f },   // reso 80
		{ 0.f, 110.f, 220.f, 360.f, 500.f, 781.f, 1037.f, 1171.f, 1321.f, 1685.f, 2143.f, 2723.f, 3479.f, 4447.f, 5653.f, 6136.f, 6483.f, 6791.f, 7286.f, 7921.f, 8204.f, 8409.f },   // reso 96
		{ 0.f, 110.f, 220.f, 360.f, 500.f, 781.f, 1007.f, 1250.f, 1461.f, 1997.f, 2495.f, 3002.f, 3463.f, 4024.f, 4553.f, 5106.f, 5570.f, 6100.f, 6649.f, 7086.f, 7532.f, 7837.f },   // reso 112
		{ 0.f, 110.f, 220.f, 360.f, 500.f, 781.f, 1007.f, 1250.f, 1461.f, 1997.f, 2495.f, 3002.f, 3463.f, 4024.f, 4553.f, 5106.f, 5570.f, 6100.f, 6649.f, 7086.f, 7967.f, 7967.f },   // reso 127
	},
	{ // BP
		{ 0.f, 110.f, 220.f, 360.f, 500.f, 789.f, 1083.f, 1336.f, 1605.f, 2159.f, 2820.f, 3447.f, 4042.f, 4754.f, 5424.f, 6111.f, 6837.f, 7510.f, 8143.f, 8795.f, 9382.f, 9774.f },   // reso 0
		{ 0.f, 110.f, 220.f, 360.f, 500.f, 789.f, 1071.f, 1332.f, 1631.f, 2161.f, 2705.f, 3314.f, 3944.f, 4626.f, 5320.f, 5933.f, 6658.f, 7381.f, 8029.f, 8834.f, 9347.f, 9778.f },   // reso 16
		{ 0.f, 110.f, 220.f, 360.f, 500.f, 789.f, 1072.f, 1337.f, 1612.f, 2143.f, 2669.f, 3260.f, 3853.f, 4510.f, 5172.f, 5824.f, 6498.f, 7246.f, 7871.f, 8601.f, 9224.f, 9723.f },   // reso 32
		{ 0.f, 110.f, 220.f, 360.f, 500.f, 789.f, 1069.f, 1315.f, 1572.f, 2094.f, 2698.f, 3204.f, 3795.f, 4428.f, 5039.f, 5652.f, 6300.f, 6966.f, 7634.f, 8273.f, 8992.f, 9568.f },   // reso 48
		{ 0.f, 110.f, 220.f, 360.f, 500.f, 789.f, 1057.f, 1281.f, 1571.f, 2097.f, 2612.f, 3153.f, 3752.f, 4276.f, 4888.f, 5523.f, 6071.f, 6705.f, 7354.f, 8001.f, 8661.f, 9189.f },   // reso 64
		{ 0.f, 110.f, 220.f, 360.f, 500.f, 789.f, 1031.f, 1260.f, 1561.f, 2072.f, 2583.f, 3127.f, 3669.f, 4215.f, 4817.f, 5385.f, 5970.f, 6456.f, 7097.f, 7787.f, 8258.f, 8624.f },   // reso 80
		{ 0.f, 110.f, 220.f, 360.f, 500.f, 789.f, 1045.f, 1260.f, 1529.f, 2045.f, 2572.f, 3092.f, 3540.f, 4143.f, 4687.f, 5214.f, 5708.f, 6228.f, 6747.f, 7321.f, 7785.f, 8148.f },   // reso 96
		{ 0.f, 110.f, 220.f, 360.f, 500.f, 789.f, 1014.f, 1255.f, 1462.f, 1989.f, 2480.f, 2987.f, 3428.f, 3964.f, 4490.f, 5019.f, 5454.f, 5951.f, 6463.f, 6864.f, 7271.f, 7596.f },   // reso 112
		{ 0.f, 110.f, 220.f, 360.f, 500.f, 789.f, 1014.f, 1255.f, 1462.f, 1989.f, 2480.f, 2987.f, 3428.f, 3964.f, 4490.f, 5019.f, 5454.f, 5951.f, 6463.f, 6864.f, 7691.f, 7691.f },   // reso 127
	},
	{ // HP
		{ 0.f, 110.f, 220.f, 360.f, 500.f, 720.f, 959.f, 1233.f, 1436.f, 2014.f, 2517.f, 3075.f, 3542.f, 4142.f, 4770.f, 5203.f, 5932.f, 6398.f, 6940.f, 7422.f, 7962.f, 8093.f },   // reso 0
		{ 0.f, 110.f, 220.f, 360.f, 500.f, 720.f, 938.f, 1186.f, 1458.f, 2042.f, 2516.f, 3107.f, 3586.f, 4097.f, 4670.f, 5266.f, 5823.f, 6471.f, 6994.f, 7524.f, 7985.f, 8415.f },   // reso 16
		{ 0.f, 110.f, 220.f, 360.f, 500.f, 720.f, 975.f, 1194.f, 1442.f, 1959.f, 2393.f, 3076.f, 3601.f, 4138.f, 4602.f, 5243.f, 5866.f, 6473.f, 6963.f, 7563.f, 7997.f, 8525.f },   // reso 32
		{ 0.f, 110.f, 220.f, 360.f, 500.f, 720.f, 1001.f, 1204.f, 1461.f, 2005.f, 2447.f, 2975.f, 3506.f, 4112.f, 4571.f, 5238.f, 5756.f, 6368.f, 6894.f, 7499.f, 8100.f, 8610.f },   // reso 48
		{ 0.f, 110.f, 220.f, 360.f, 500.f, 720.f, 994.f, 1211.f, 1441.f, 1952.f, 2472.f, 3012.f, 3534.f, 4043.f, 4543.f, 5089.f, 5592.f, 6256.f, 6806.f, 7355.f, 7925.f, 8374.f },   // reso 64
		{ 0.f, 110.f, 220.f, 360.f, 500.f, 720.f, 958.f, 1223.f, 1481.f, 1943.f, 2434.f, 2965.f, 3470.f, 3962.f, 4399.f, 4969.f, 5558.f, 6101.f, 6624.f, 7159.f, 7774.f, 8113.f },   // reso 80
		{ 0.f, 110.f, 220.f, 360.f, 500.f, 720.f, 947.f, 1206.f, 1415.f, 1889.f, 2403.f, 2907.f, 3323.f, 3881.f, 4236.f, 4834.f, 5272.f, 5832.f, 6394.f, 6882.f, 7349.f, 7782.f },   // reso 96
		{ 0.f, 110.f, 220.f, 360.f, 500.f, 720.f, 909.f, 1149.f, 1372.f, 1863.f, 2297.f, 2792.f, 3219.f, 3702.f, 4115.f, 4656.f, 5071.f, 5587.f, 6084.f, 6552.f, 6882.f, 7211.f },   // reso 112
		{ 0.f, 110.f, 220.f, 360.f, 500.f, 720.f, 909.f, 1149.f, 1372.f, 1863.f, 2297.f, 2792.f, 3219.f, 3702.f, 4115.f, 4656.f, 5071.f, 5587.f, 6084.f, 6552.f, 6882.f, 7211.f },   // reso 127
	},
};
constexpr float kQ[3][9] = {
	{ 0.81f, 0.95f, 1.17f, 1.45f, 1.90f, 2.32f, 2.48f, 3.80f, 16.00f },   // LP
	{ 1.11f, 1.26f, 1.46f, 1.75f, 2.22f, 2.72f, 3.26f, 4.22f, 16.00f },   // BP
	{ 1.19f, 1.36f, 1.58f, 1.80f, 2.33f, 2.75f, 3.15f, 3.77f, 16.60f },   // HP
};
constexpr float kLpLeakLow = 0.07f, kLpLeakMid = 0.04f;   // LP lets the input through at about -23 dB (cutoff 2..8) / -28 dB (12..24), gone by 32
constexpr int kFilterOS = 4;                              // SVF runs at 4x: the unit's filter has no extra dip near the top of the band
constexpr float kPreEmph = 0.2f;                          // 3-tap pre-emphasis: cancels the up/down-sampling droop (within 0.5 dB to 13 kHz)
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
static float cutoffHz(int type, float c, float reso)
{
	c = clampf(c, 0.f, 127.f); reso = clampf(reso, 0.f, 127.f);
	int k = 0; while (k < 7 && reso > m::kResoX[k + 1]) ++k;
	const float t = (reso - m::kResoX[k]) / (m::kResoX[k + 1] - m::kResoX[k]);
	const float a = interp1(m::kCutX, m::kCutHz[type][k], m::kCutPts, c), b = interp1(m::kCutX, m::kCutHz[type][k + 1], m::kCutPts, c);
	return a + t * (b - a);
}

static double interpLog(const float* xs, const float* ys, int n, float x)
{
	if (x <= xs[0]) return ys[0];
	for (int k = 1; k < n; ++k)
		if (x <= xs[k]) { const double t = (x - xs[k - 1]) / (xs[k] - xs[k - 1]); return std::exp(std::log((double)ys[k - 1]) + t * (std::log((double)ys[k]) - std::log((double)ys[k - 1]))); }
	return ys[n - 1];
}

static float filterQ(int type, float reso) { return interp1(m::kResoX, m::kQ[type], 9, clampf(reso, 0.f, 127.f)); }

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
	reset();
}

void Engine::reset()
{
	held_.clear(); sustained_.clear(); gate_ = false; stage_ = kIdle; env_ = 0; gateAmp_ = 0;
	ic1_ = ic2_ = 0; for (int i = 0; i < 3; ++i) cplX_[i] = cplY_[i] = 0; phase_ = 0;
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

	// --- state-variable filter: one 2-pole SVF, Type 1 = LP, Type 2 = BP, Type 3 = HP
	float y = osc;
	if (t.filterType != kFilterOff)
	{
		// depths work in whole cutoff steps: value / 4, so 127 -> 31 steps (measured: LFO 127 on cutoff 32 bottoms out at step 1, still sounding)
		const float envAmt = (float)(clampi(t.envMod, 0, 127) >> 2) * env_;
		const float lfoAmt = (float)(clampi(t.filterLfo, 0, 127) >> 2) * lfoOut_;
		const float cBase = scaleReg((float)t.cutoff, cc74_) + envAmt;   // knob + step + envelope: below step 1 the unit is silent
		const float c = cBase < 1.f ? cBase : std::max(cBase + lfoAmt, 1.f);       // the LFO alone never mutes it (measured: bottoms out at step 1)
		const int rv = clampi((int)std::lround(scaleReg((float)t.reso, cc71_)), 0, 127);
		const int ft = t.filterType;   // 0 LP, 1 BP, 2 HP
		const float fc = std::min(cutoffHz(ft, c, (float)rv), (float)(fs * 0.45));
		const float q = filterQ(ft, (float)rv);
		const double fsF = fs * m::kFilterOS;
		const float g = (float)std::tan(M_PI * std::max(fc, 0.f) / fsF), k = 1.f / q;
		const float a1 = 1.f / (1.f + g * (g + k)), a2 = g * a1, a3 = g * a2;
		float lpS = 0, bpS = 0, hpS = 0;
		const float pre = -m::kPreEmph * oscZ2_ + (1.f + 2.f * m::kPreEmph) * oscZ1_ - m::kPreEmph * osc;
		for (int os = 0; os < m::kFilterOS; ++os)
		{
			const float in = prevOsc_ + (pre - prevOsc_) * (float)(os + 1) / (float)m::kFilterOS;   // linear interpolation up
			const float v3 = in - ic2_, v1 = a1 * ic1_ + a2 * v3, v2 = ic2_ + a2 * ic1_ + a3 * v3;
			ic1_ = 2.f * v1 - ic1_; ic2_ = 2.f * v2 - ic2_;
			lpS += v2; bpS += v1; hpS += in - k * v1 - v2;
		}
		prevOsc_ = pre;
		const float inv = 1.f / (float)m::kFilterOS;   // average down
		lpS *= inv; bpS *= inv; hpS *= inv;
		if (std::abs(ic1_) > 50.f || std::abs(ic2_) > 50.f) { ic1_ = clampf(ic1_, -50.f, 50.f); ic2_ = clampf(ic2_, -50.f, 50.f); }
		if (t.filterType == kType1)                                // low-pass (+ the unit's leakage at low cutoffs)
		{
			const float cc = clampf(c, 0.f, 127.f);
			float leak = 0.f;
			if (cc > 0.f && cc <= 8.f) leak = m::kLpLeakLow;
			else if (cc > 8.f && cc < 12.f) leak = m::kLpLeakLow + (m::kLpLeakMid - m::kLpLeakLow) * (cc - 8.f) / 4.f;
			else if (cc >= 12.f && cc <= 24.f) leak = m::kLpLeakMid;
			else if (cc > 24.f && cc < 32.f) leak = m::kLpLeakMid * (32.f - cc) / 8.f;
			y = lpS + leak * (osc - lpS);
		}
		else if (t.filterType == kType2) y = bpS;                   // band-pass, peak gain = Q (measured)
		else y = hpS;                                              // high-pass
		if (std::abs(y) > 1.5f) y = std::copysign(1.5f + std::tanh(std::abs(y) - 1.5f), y);   // bound big resonant peaks only
		// the unit works in whole cutoff steps and step 0 is silence, for every type (measured, also when Env Mod falls back to 0)
		cutGate_ += ((cBase < 1.f ? 0.f : 1.f) - cutGate_) * 0.02f;
		y *= cutGate_;
	}

	oscZ2_ = oscZ1_; oscZ1_ = osc;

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
