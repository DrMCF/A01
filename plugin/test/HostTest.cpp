// Headless test (A-01): drive the plugin processor with MIDI, write a WAV, report CPU; optional UI screenshot.
// Also self-checks the Roland SysEx helpers against a known message.
#include "PluginProcessor.h"
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_gui_basics/juce_gui_basics.h>
#include <chrono>
#include <cmath>
#include <functional>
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

	// Bulk dump from the real unit -> plugin (BULK=path/to/bulk.syx)
	if (const char* bulk = getenv("BULK"))
	{
		std::unique_ptr<juce::AudioProcessor> bp(createPluginFilter());
		auto& proc = *dynamic_cast<A01Processor*>(bp.get());
		juce::MemoryBlock mb; juce::File(bulk).loadFileAsData(mb);
		const auto* d = (const juce::uint8*)mb.getData(); int msgs = 0;
		for (size_t i = 0; i < mb.getSize();)
		{
			size_t j = i; while (j < mb.getSize() && d[j] != 0xF7) ++j;
			proc.hardware.injectSysex(d + i, (int)(j - i + 1)); ++msgs; i = j + 1;
		}
		proc.hardware.processReceived();
		for (int k = 0; k < 40; ++k) proc.hardware.processReceived();   // quiet period -> pattern applied
		auto get = [&](const char* id) { auto* r = proc.state.getParameter(id); return juce::roundToInt(r->convertFrom0to1(r->getValue())); };
		int fails = 0;
		auto expect = [&](const char* what, int got, int want) { const bool ok = got == want; fails += ok ? 0 : 1; printf("  %-22s %4d %s\n", what, got, ok ? "ok" : (juce::String("WANT ") + juce::String(want)).toRawUTF8()); };
		printf("bulk dump: %d messages\n", msgs);
		// temp tone = PWM Power Lead: 02 40 00 4E 00 40 28 00 7F 00 0A 5A 0A 00 00 08 (+ porta 01 01, oct 40 in the user copy)
		expect("wave (PWM)", get("wave"), 2); expect("pw", get("pw"), 0x40); expect("lfoPwm", get("lfoPwm"), 0x4E);
		expect("cutoff", get("cutoff"), 0x40); expect("reso", get("reso"), 0x28); expect("envMod", get("envMod"), 0x7F);
		expect("decay", get("decay"), 0x0A); expect("sustain", get("sustain"), 0x5A); expect("release", get("release"), 0x0A);
		expect("lfoRate", get("lfoRate"), 0x08);
		// temp pattern: 02 0F 00 00 / sw 01 01 01 01 02 ... / notes 34 40 40 37 ...
		expect("scale (16)", get("scale"), a01::kScale16); expect("lastStep", get("lastStep"), 16);
		expect("step1 note E3", get("s1_note"), 0x34); expect("step2 note", get("s2_note"), 0x40); expect("step4 note", get("s4_note"), 0x37);
		expect("step5 switch tie", get("s5_sw"), 2); expect("step1 vel", get("s1_vel"), 0x7A); expect("step1 gate", get("s1_gate"), 0x62);
		expect("step1 cut (none = --)", get("s1_cut"), -65);
		auto names = proc.hardware.unitToneNames();
		printf("  unit tones: %s\n", names.joinIntoString(" | ").toRawUTF8());
		fails += names[1] == "Soft Saw Lead" && names[15] == "Noise Shower" ? 0 : 1;
		auto pn = proc.hardware.unitPatternNames();
		printf("  unit patterns: %s\n", pn.joinIntoString(" | ").toRawUTF8());
		// round trip: the pattern rebuilt from the parameters must equal the received one
		auto a = proc.hardware.receivedPattern(), b = proc.hardware.patternImageFromParams();
		const bool rt = a.common == b.common && a.sw == b.sw && a.note == b.note && a.vel == b.vel && a.gate == b.gate && a.cut == b.cut && a.res == b.res && a.name == b.name;
		printf("  pattern round trip: %s\n", rt ? "identical" : "DIFFERENT"); fails += rt ? 0 : 1;
		// a unit tone loads into the parameters
		proc.hardware.loadUnitTone(15);
		expect("tone 16 wave (noise)", get("wave"), 3); expect("tone 16 filterLfo", get("filterLfo"), 0x7F);
		// a fresh instance must list the unit tones from the saved library without a new dump
		{
			std::unique_ptr<juce::AudioProcessor> bp2(createPluginFilter());
			auto n2 = dynamic_cast<A01Processor*>(bp2.get())->hardware.unitToneNames();
			const bool ok = n2[3] == "Clean Sqr Lead" && n2[15] == "Noise Shower";
			printf("  library after restart: %s (%s)\n", ok ? "ok" : "MISSING", HardwareLink::libraryFile().getFullPathName().toRawUTF8());
			fails += ok ? 0 : 1;
		}
		printf("BULK %s\n", fails ? "FAILED" : "PASSED");
		if (fails) return 1;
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
    for(int ch=0;ch<out.getNumChannels();++ch)for(int i=0;i<total;++i)
        if(!std::isfinite(out.getSample(ch,i))){printf("NONFINITE AUDIO\n");return 1;}
    if(out.getMagnitude(0,total)<=0.f){printf("SILENT AUDIO\n");return 1;}
	juce::WavAudioFormat wav; juce::File f(argc > 3 ? argv[3] : "/tmp/plugin_test.wav"); f.deleteFile();
	std::unique_ptr<juce::AudioFormatWriter> w(wav.createWriterFor(new juce::FileOutputStream(f), sr, 2, 24, {}, 0));
	w->writeFromAudioSampleBuffer(out, 0, total);
	if (const char* snap = getenv("SNAP"))
	{
		std::unique_ptr<juce::AudioProcessorEditor> ed(p->createEditor());
		ed->setVisible(true);
        if(getenv("UIQA")) {
            auto& proc=*dynamic_cast<A01Processor*>(p.get());
            std::function<juce::Component*(juce::Component&,const juce::String&)> find;
            find=[&](juce::Component& c,const juce::String& id)->juce::Component* {
                if(c.getComponentID()==id)return &c;
                for(auto* child:c.getChildren())if(auto* got=find(*child,id))return got;
                return nullptr;
            };
            int failures=0,sliders=0;
            for(auto* q:proc.getParameters())if(auto* r=dynamic_cast<juce::RangedAudioParameter*>(q)){
                if(auto* sl=dynamic_cast<juce::Slider*>(find(*ed,r->getParameterID()))) {
                    ++sliders;const float original=r->getValue();
                    r->setValueNotifyingHost(.71f);
                    const float target=r->convertFrom0to1(r->getValue());
                    if(std::abs((float)sl->getValue()-target)>.01f){printf("HOST BINDING FAILED %s\n",r->getParameterID().toRawUTF8());++failures;}
                    sl->setValue(r->convertFrom0to1(.29f),juce::sendNotificationSync);
                    if(std::abs((float)sl->getValue()-r->convertFrom0to1(r->getValue()))>.01f){printf("UI BINDING FAILED %s\n",r->getParameterID().toRawUTF8());++failures;}
                    r->setValueNotifyingHost(original);
                }
            }
            if(sliders!=102){printf("SLIDER COUNT %d (expected 102)\n",sliders);++failures;}
            juce::MemoryBlock before,after;proc.getStateInformation(before);
            for(auto size:{juce::Point<int>(768,510),{1152,765},{1920,1275}}) {
                ed->setSize(size.x,size.y);
                std::function<void(juce::Component&)> check=[&](juce::Component& c) {
                    for(auto* child:c.getChildren()) {
                        if(child->isVisible()&&!dynamic_cast<juce::ResizableCornerComponent*>(child)) {
                            auto r=child->getBoundsInParent().toFloat();
                            if(!c.getLocalBounds().toFloat().expanded(1).contains(r)){printf("OUT OF BOUNDS %s\n",child->getComponentID().toRawUTF8());++failures;}
                            check(*child);
                        }
                    }
                };check(*ed);
                printf("UI size %dx%d checked\n",size.x,size.y);
            }
            proc.getStateInformation(after);
            if(before!=after){printf("RESIZE CHANGED PATCH\n");++failures;}
            auto* view=dynamic_cast<juce::Button*>(find(*ed,"view-sequencer"));
            if(!view){printf("MISSING SEQUENCER TOGGLE\n");return 1;}
            std::vector<float> values;
            for(auto* q:proc.getParameters())values.push_back(q->getValue());
            const int fullWidth=ed->getWidth();
            for(int cycle=0;cycle<3;++cycle){
                view->onClick();
                if(view->getToggleState()||std::abs((double)ed->getWidth()/ed->getHeight()-1280.0/566.0)>.01){printf("COMPACT SIZE FAILED\n");++failures;}
                if(ed->getWidth()!=fullWidth){printf("TOGGLE CHANGED WIDTH\n");++failures;}
                for(int i=1;i<=16;++i)if(auto* step=find(*ed,"s"+juce::String(i)+"_note"))if(step->isVisible()){printf("HIDDEN STEP VISIBLE\n");++failures;}
                for(auto size:{juce::Point<int>(768,340),{1152,509},{1920,849}}){
                    ed->setSize(size.x,size.y);
                    std::function<void(juce::Component&)> checkCompact=[&](juce::Component& c){
                        for(auto* child:c.getChildren())if(child->isVisible()&&!dynamic_cast<juce::ResizableCornerComponent*>(child)){
                            if(!c.getLocalBounds().toFloat().expanded(1).contains(child->getBoundsInParent().toFloat())){printf("COMPACT CONTROL OUT OF BOUNDS\n");++failures;}
                            checkCompact(*child);
                        }
                    };checkCompact(*ed);
                }
                if(cycle==0){
                    juce::MemoryBlock saved;proc.getStateInformation(saved);
                    std::unique_ptr<juce::AudioProcessor> restored(createPluginFilter());
                    restored->setStateInformation(saved.getData(),(int)saved.getSize());
                    std::unique_ptr<juce::AudioProcessorEditor> restoredEd(restored->createEditor());
                    if(auto* rv=dynamic_cast<juce::Button*>(find(*restoredEd,"view-sequencer"))){if(rv->getToggleState()){printf("VIEW RESTORE FAILED\n");++failures;}}
                    else ++failures;
                }
                view->onClick();
                if(!view->getToggleState()||std::abs((double)ed->getWidth()/ed->getHeight()-1280.0/850.0)>.01){printf("FULL SIZE FAILED\n");++failures;}
                int i=0;for(auto* q:proc.getParameters())if(q->getValue()!=values[(size_t)i++]){printf("TOGGLE CHANGED PARAMETER\n");++failures;}
            }
            printf("Sequencer toggle, compact resizing, saved view and patch preservation checked\n");
            printf("UIQA %s: %d bound sliders\n",failures?"FAILED":"PASSED",sliders);
            if(failures)return 1;
        }
        if(getenv("HIDESEQ")){
            std::function<juce::Button*(juce::Component&)> findView=[&](juce::Component& c)->juce::Button*{
                if(c.getComponentID()=="view-sequencer")return dynamic_cast<juce::Button*>(&c);
                for(auto* child:c.getChildren())if(auto* found=findView(*child))return found;
                return nullptr;
            };
            if(auto* view=findView(*ed))if(view->getToggleState())view->onClick();
        }
        const float scale=getenv("SCALE")?(float)atof(getenv("SCALE")):1.f;
        ed->setSize(juce::roundToInt(1280*scale),juce::roundToInt((getenv("HIDESEQ")?566:850)*scale));
		auto img = ed->createComponentSnapshot(ed->getLocalBounds(), true, 1.0f);
		juce::File pf(snap); pf.deleteFile(); juce::FileOutputStream os(pf); juce::PNGImageFormat png; png.writeImageToStream(img, os);
	}
	return 0;
}
