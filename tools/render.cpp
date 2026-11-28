// render.cpp  Command-line renderer for the engine alone (no JUCE): writes a 16-bit stereo WAV.
// usage: a01_render out.wav [test]   tests: scale, waves, filter, types, env, lfo, porta, seq, order
#include "A01Engine.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

using namespace a01;

static void writeWav(const char* path, const std::vector<float>& L, int sr)
{
	FILE* f = fopen(path, "wb"); if (!f) return;
	const uint32_t n = (uint32_t)L.size(), data = n * 4, riff = 36 + data;
	auto w32 = [&](uint32_t v) { fwrite(&v, 4, 1, f); }; auto w16 = [&](uint16_t v) { fwrite(&v, 2, 1, f); };
	fwrite("RIFF", 1, 4, f); w32(riff); fwrite("WAVEfmt ", 1, 8, f); w32(16); w16(1); w16(2); w32((uint32_t)sr); w32((uint32_t)sr * 4); w16(4); w16(16);
	fwrite("data", 1, 4, f); w32(data);
	for (uint32_t i = 0; i < n; ++i) { int16_t a = (int16_t)std::clamp(L[i] * 32767.f, -32768.f, 32767.f); w16((uint16_t)a); w16((uint16_t)a); }
	fclose(f);
}

int main(int argc, char** argv)
{
	const int sr = 48000;
	const char* out = argc > 1 ? argv[1] : "/tmp/a01.wav";
	const std::string test = argc > 2 ? argv[2] : "scale";
	Engine e; e.prepare(sr);
	Params p; p.outGainDb = 0;
	const int seqNotes[16] = { 36, 36, 48, 36, 39, 36, 51, 43, 36, 36, 48, 46, 36, 41, 53, 43 };
	for (int i = 0; i < 16; ++i)
	{
		auto& s = p.pat.steps[(size_t)i];
		s.note = seqNotes[i]; s.gate = (i % 4 == 3) ? 80 : 45; s.velocity = (i % 4 == 0) ? 127 : 90;
		s.cutoff = (i % 8 == 4) ? 30 : 0; s.sw = (i == 6) ? kStepTie : (i == 13 ? kStepOff : kStepOn);
	}
	std::vector<float> L, R;
	auto run = [&](double secs) { int n = (int)(secs * sr); size_t o = L.size(); L.resize(o + n); R.resize(o + n); e.setParams(p); e.setHostTransport(false, false, 0, 120);
		for (int pos = 0; pos < n; pos += 256) { int m = std::min(256, n - pos); e.setEventOffset(0); e.render(&L[o + pos], &R[o + pos], m); e.seqEvents().clear(); } };
	auto note = [&](int nn, double on, double off) { e.noteOn(nn, 100); run(on); e.noteOff(nn); run(off); };

	if (test == "scale") { for (int n : { 36, 43, 48, 55, 60, 67, 72, 79, 84 }) note(n, 0.3, 0.1); }
	else if (test == "waves") { p.tone.filterType = kFilterOff; for (int w = 0; w < 4; ++w) { p.tone.wave = w; note(48, 0.6, 0.2); } }
	else if (test == "filter") { p.tone.envMod = 0; p.tone.sustain = 127; p.tone.reso = 110; e.noteOn(36, 100); for (int c = 0; c <= 127; c += 2) { p.tone.cutoff = c; run(0.05); } e.noteOff(36); run(0.3); }
	else if (test == "types") { p.tone.decay = 70; p.tone.sustain = 0; p.tone.envMod = 90; p.tone.cutoff = 30; p.tone.reso = 100; for (int t = 0; t < 4; ++t) { p.tone.filterType = t; note(36, 0.6, 0.2); note(48, 0.4, 0.2); } }
	else if (test == "env") { p.tone.attack = 70; p.tone.decay = 80; p.tone.sustain = 60; p.tone.release = 90; note(48, 1.5, 1.5); p.tone.envMode = kGate; note(48, 0.5, 0.3); }
	else if (test == "lfo") { p.tone.wave = kPwm; for (int w = 0; w < 4; ++w) { p.tone.lfoWave = w; p.tone.lfoRate = 70; p.tone.lfoPwm = 100; p.tone.filterLfo = 60; note(43, 1.2, 0.1); } }
	else if (test == "porta") { p.tone.portaSw = 1; p.tone.portaTime = 70; e.noteOn(36, 100); run(0.4); e.noteOn(60, 100); run(0.6); e.noteOff(60); run(0.4); e.noteOff(36); run(0.3); }
	else if (test == "seq") { p.tone.cutoff = 50; p.tone.reso = 90; p.tone.envMod = 60; p.tone.decay = 45; p.tone.sustain = 20; p.seqRun = true; p.seqHostSync = false; p.tempo = 125; p.pat.shuffle = 40; run(8.0); p.seqRun = false; run(0.5); }
	else if (test == "order") { p.seqRun = true; p.seqHostSync = false; p.tempo = 140; for (int o = 0; o < 7; ++o) { p.pat.order = o; run(2.0); } p.seqRun = false; run(0.3); }
	writeWav(out, L, sr);
	float pk = 0; for (float x : L) pk = std::max(pk, std::abs(x));
	printf("%s: %.2fs, peak %.3f\n", test.c_str(), L.size() / (double)sr, pk);
	return 0;
}
