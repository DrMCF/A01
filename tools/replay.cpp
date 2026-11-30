// replay.cpp  Re-render a capture test (capture/captures/<test>.json) through the engine with the same tone
// settings and MIDI events, laid out exactly like the hardware recording (parts + 0.1 s gaps), mono 48 kHz WAV.
// usage: a01_replay test.json out.wav
#include "A01Engine.h"
#include <algorithm>
#include <cstdio>
#include <fstream>
#include <map>
#include <sstream>
#include <string>
#include <vector>
using namespace a01;

// minimal JSON reader for the capture files: [{"settings":{k:v..},"events":[[t,[b0,b1,b2]],..],"seconds":x},..]
struct Part { std::map<std::string, double> s; std::vector<std::pair<double, std::vector<int>>> ev; double secs = 0; };
static std::vector<Part> parse(const std::string& j)
{
	std::vector<Part> out; size_t i = 0;
	auto skip = [&] { while (i < j.size() && isspace((unsigned char)j[i])) ++i; };
	auto num = [&] { skip(); size_t k = i; while (k < j.size() && (isdigit((unsigned char)j[k]) || j[k] == '-' || j[k] == '.' || j[k] == 'e' || j[k] == '+')) ++k; double v = atof(j.substr(i, k - i).c_str()); i = k; return v; };
	auto str = [&] { skip(); ++i; size_t k = j.find('"', i); std::string s = j.substr(i, k - i); i = k + 1; return s; };
	skip(); ++i;   // [
	while (true)
	{
		skip(); if (j[i] == ']') break; if (j[i] == ',') { ++i; continue; }
		++i; Part p;   // {
		while (true)
		{
			skip(); if (j[i] == '}') { ++i; break; } if (j[i] == ',') { ++i; continue; }
			std::string key = str(); skip(); ++i;   // :
			if (key == "settings")
			{
				skip(); ++i;
				while (true) { skip(); if (j[i] == '}') { ++i; break; } if (j[i] == ',') { ++i; continue; } std::string k = str(); skip(); ++i; p.s[k] = num(); }
			}
			else if (key == "events")
			{
				skip(); ++i;
				while (true)
				{
					skip(); if (j[i] == ']') { ++i; break; } if (j[i] == ',') { ++i; continue; }
					++i; double t = num(); skip(); ++i; skip(); ++i; std::vector<int> b;
					while (true) { skip(); if (j[i] == ']') { ++i; break; } if (j[i] == ',') { ++i; continue; } b.push_back((int)num()); }
					skip(); ++i;   // ]
					p.ev.push_back({ t, b });
				}
			}
			else p.secs = num();
		}
		out.push_back(p);
	}
	return out;
}

static void writeWav(const char* path, const std::vector<float>& x, int sr)
{
	FILE* f = fopen(path, "wb"); const uint32_t n = (uint32_t)x.size(), data = n * 4;
	auto w32 = [&](uint32_t v) { fwrite(&v, 4, 1, f); }; auto w16 = [&](uint16_t v) { fwrite(&v, 2, 1, f); };
	fwrite("RIFF", 1, 4, f); w32(36 + data); fwrite("WAVEfmt ", 1, 8, f); w32(16); w16(3); w16(1); w32((uint32_t)sr); w32((uint32_t)sr * 4); w16(4); w16(32);
	fwrite("data", 1, 4, f); w32(data); fwrite(x.data(), 4, n, f); fclose(f);
}

int main(int argc, char** argv)
{
	if (argc < 3) { printf("usage: a01_replay test.json out.wav\n"); return 1; }
	std::ifstream in(argv[1]); std::stringstream ss; ss << in.rdbuf();
	auto parts = parse(ss.str());
	const int sr = 48000; std::vector<float> out, tmp(1);
	Engine e; e.prepare(sr);
	for (auto& p : parts)
	{
		Params P; auto& t = P.tone; auto g = [&](const char* k, int d) { auto it = p.s.find(k); return it == p.s.end() ? d : (int)it->second; };
		t.wave = g("wave", 0); t.pw = g("pw", 64); t.lfoPitch = g("lfoPitch", 0); t.filterType = g("filterType", 3); t.cutoff = g("cutoff", 127);
		t.reso = g("reso", 0); t.filterLfo = g("filterLfo", 0); t.envMod = g("envMod", 0); t.attack = g("attack", 0); t.decay = g("decay", 64);
		t.sustain = g("sustain", 127); t.release = g("release", 0); t.envMode = g("envMode", 0); t.lfoWave = g("lfoWave", 0); t.lfoRate = g("lfoRate", 64);
		t.lfoPwm = g("lfoPwm", 0); t.portaSw = g("portaSw", 0); t.portaTime = g("portaTime", 1); t.octave = g("octave", 0);
		P.outGainDb = 0;
		e.reset(); e.setParams(P);
		std::sort(p.ev.begin(), p.ev.end(), [](auto& a, auto& b) { return a.first < b.first; });
		const int n = (int)(p.secs * sr); size_t k = 0; float r;
		for (int i = 0; i < n; ++i)
		{
			while (k < p.ev.size() && p.ev[k].first * sr <= i)
			{
				auto& b = p.ev[k].second; const int st = b[0] & 0xF0;
				if (b[0] == 0xF0 && b.size() >= 14 && b[1] == 0x41 && b[7] == 0x12 && b[8] == 0x00 && b[9] == 0x20 && b[10] == 0x00)
				{   // DT1 to the temporary tone: filter type / cutoff / resonance
					const int a = b[11], v = b[12];
					if (a == 0x14) P.tone.filterType = std::min(3, v);
					else if (a == 0x15) P.tone.cutoff = v;
					else if (a == 0x16) P.tone.reso = v;
					e.setParams(P); ++k; continue;
				}
				if (st == 0x90 && b[2] > 0) e.noteOn(b[1], b[2]);
				else if (st == 0x80 || st == 0x90) e.noteOff(b[1]);
				else if (st == 0xE0) e.pitchBend(b[1] | (b[2] << 7));
				else if (st == 0xB0)
				{
					const int cc = b[1], v = b[2];
					if (cc == 1) e.modWheel(v);
					else if (cc == 64) e.hold(v >= 64);
					else if (cc == 5) { P.tone.portaTime = std::max(1, std::min(126, v)); e.setParams(P); }
					else if (cc >= 71 && cc <= 77) e.controlOffset(cc, v);
					else if (cc == 121) e.resetControllers();
					else if (cc == 123) e.allNotesOff();
				}
				++k;
			}
			float l; e.render(&l, &r, 1); out.push_back(l);
		}
		out.insert(out.end(), (size_t)(0.1 * sr), 0.f);
	}
	writeWav(argv[2], out, sr);
	return 0;
}
