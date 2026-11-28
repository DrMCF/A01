// Headless test (A-01): drive the plugin processor with MIDI, write a WAV, report CPU; optional UI screenshot.
// Also self-checks the Roland SysEx helpers against a known message.
#include "PluginProcessor.h"
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_gui_basics/juce_gui_basics.h>
#include <chrono>
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter();

int main(int argc, char** argv)
{
	juce::ScopedJuceInitialiser_GUI init;
	// RQ1 of the temporary tone: F0 41 10 00 00 00 1B 11 00 20 00 00 00 00 00 28 38 F7  (sum 0x48 -> 128-72 = 0x38)
	{
		auto b = HardwareLink::makeRq1(0x10, 0x00200000, 0x28);
		const juce::uint8 want[] = { 0xF0, 0x41, 0x10, 0, 0, 0, 0x1B, 0x11, 0x00, 0x20, 0, 0, 0, 0, 0, 0x28, 0x38, 0xF7 };
		if (b.getSize() != sizeof(want) || std::memcmp(b.getData(), want, sizeof(want)) != 0) { printf("RQ1 FAILED\n"); return 1; }
		printf("RQ1 ok\n");
	}
	double sr = argc > 1 ? atof(argv[1]) : 48000; int bs = 256;
	std::unique_ptr<juce::AudioProcessor> p(createPluginFilter());
	p->setPlayConfigDetails(0, 2, sr, bs);
	p->prepareToPlay(sr, bs);
	auto setp = [&](const char* id, float v) {
		for (auto* q : p->getParameters()) if (auto* r = dynamic_cast<juce::RangedAudioParameter*>(q)) if (r->getParameterID() == id) r->setValueNotifyingHost(r->convertTo0to1(v)); };
	if (getenv("PROGRAM")) p->setCurrentProgram(atoi(getenv("PROGRAM")));
	if (getenv("SEQ")) { setp("seqRun", 1); setp("seqHost", 0); }
	double secs = argc > 2 ? atof(argv[2]) : 8.0; int total = (int)(secs * sr);
	juce::AudioBuffer<float> out(2, total), buf(2, bs);
	const int notes[] = { 36, 43, 48, 55, 60, 67, 72, 79, 84 };
	double cpu = 0;
	for (int pos = 0; pos < total; pos += bs)
	{
		int n = std::min(bs, total - pos);
		buf.setSize(2, n, false, false, true);
		juce::MidiBuffer midi;
		if (!getenv("SEQ"))
			for (int i = 0; i < n; ++i)
			{
				int s = pos + i, beat = (int)(sr * 0.35);
				if (s % beat == 0) midi.addEvent(juce::MidiMessage::noteOn(1, notes[(s / beat) % 9], (juce::uint8)100), i);
				if (s % beat == (int)(sr * 0.25)) midi.addEvent(juce::MidiMessage::noteOff(1, notes[(s / beat) % 9]), i);
			}
		auto t0 = std::chrono::high_resolution_clock::now();
		p->processBlock(buf, midi);
		cpu += std::chrono::duration<double>(std::chrono::high_resolution_clock::now() - t0).count();
		for (int ch = 0; ch < 2; ++ch) out.copyFrom(ch, pos, buf, ch, 0, n);
	}
	printf("rendered %.1fs in %.3fs CPU -> %.2f%% of one core\n", secs, cpu, 100 * cpu / secs);
	printf("peak %.3f\n", out.getMagnitude(0, total));
	juce::WavAudioFormat wav; juce::File f(argc > 3 ? argv[3] : "/tmp/plugin_test.wav"); f.deleteFile();
	std::unique_ptr<juce::AudioFormatWriter> w(wav.createWriterFor(new juce::FileOutputStream(f), sr, 2, 24, {}, 0));
	w->writeFromAudioSampleBuffer(out, 0, total);
	if (const char* snap = getenv("SNAP"))
	{
		std::unique_ptr<juce::AudioProcessorEditor> ed(p->createEditor());
		juce::Thread::sleep(200); ed->setVisible(true);
		auto img = ed->createComponentSnapshot(ed->getLocalBounds(), true, 1.0f);
		juce::File pf(snap); pf.deleteFile(); juce::FileOutputStream os(pf); juce::PNGImageFormat png; png.writeImageToStream(img, os);
	}
	return 0;
}
