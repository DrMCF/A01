// HardwareLink.h  Links the plugin to a real A-01 over USB MIDI, so it doubles as an editor/librarian for the unit.
//
// What the A-01 does (tested on Starsky's unit, 29 Nov 2026):
//  - accepts Roland DT1 SysEx (device 10H) to the Temporary Tone: single bytes and the whole 28H-byte block
//    change the sound immediately. Device 7FH is ignored.
//  - does NOT answer RQ1 data requests. Reading from the unit = MENU > Bulk Dump on the A-01, which sends
//    system, temporary tone/patch/pattern and all 16 user tones/patches/patterns as DT1.
//  - CC 74 (and 71-77) act as relative offsets, as documented.
//
// So: tone and pattern edits go out as DT1 (coalesced every 10 ms on the message thread, never the audio
// thread); a bulk dump from the unit loads its current tone + pattern into the plugin and fills the
// 16-slot "unit tones" / "unit patterns" lists. Notes, the plugin's sequencer and MIDI clock can play the unit.
#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_audio_devices/juce_audio_devices.h>
#include <deque>

class HardwareLink : private juce::AudioProcessorValueTreeState::Listener, private juce::Timer, private juce::MidiInputCallback
{
public:
	explicit HardwareLink(juce::AudioProcessorValueTreeState& state);
	~HardwareLink() override;

	void setDevice(const juce::String& outputIdentifier);   // empty = off; also opens the input with the same name
	juce::String getDeviceId() const { return deviceId_; }
	bool isOpen() const;
	bool hasInput() const;

	void setChannel(int ch) { channel_ = juce::jlimit(1, 16, ch); }
	int getChannel() const { return channel_; }
	void setDeviceIdByte(int d) { devId_ = (juce::uint8)juce::jlimit(0x10, 0x1F, d); }
	int getDeviceIdByte() const { return devId_; }
	void setSendChanges(bool b) { sendChanges_ = b; }
	bool getSendChanges() const { return sendChanges_; }
	void setPlayNotes(bool b) { playNotes_ = b; }
	bool getPlayNotes() const { return playNotes_; }
	void setSyncClock(bool b) { syncClock_ = b; }
	bool getSyncClock() const { return syncClock_; }

	// message thread
	void sendWholeTone();                 // DT1 of the whole tone to the Temporary Tone
	void sendWholePattern();              // DT1 of all pattern blocks to the Temporary Pattern
	juce::StringArray unitToneNames() const;      // 16 names from the last bulk dump ("" = not received)
	juce::StringArray unitPatternNames() const;
	void loadUnitTone(int slot);          // 0-15: into the plugin (and to the unit's temporary tone)
	void loadUnitPattern(int slot);
	std::function<void(const juce::String&)> onStatus;   // short status text
	std::function<void()> onLibraryChanged;              // unit tone/pattern lists changed

	// audio thread
	void forwardMessage(const juce::MidiMessage& m);    // notes, bend, mod, hold: queued, sent by the timer
	void processTransport(bool playing, double ppqAtStart, double bpm, int numSamples, double sampleRate);
	void addSeqEvent(int samplePos, bool on, int note, int velocity, int cutOfs, int resOfs);

	void saveTo(juce::ValueTree& v) const;
	void loadFrom(const juce::ValueTree& v);

	// helpers (also used by the test)
	static juce::MemoryBlock makeDt1(juce::uint8 dev, juce::uint32 addr, const juce::uint8* data, int n);
	static juce::MemoryBlock makeRq1(juce::uint8 dev, juce::uint32 addr, juce::uint32 size);
	static juce::uint8 checksum(const juce::uint8* p, int n);
	void injectSysex(const juce::uint8* data, int size);  // as if received from the unit
	static juce::File libraryFile();                      // last bulk dump, reloaded at start-up
	void processReceived() { handleReceived(); }           // test: run the receive step now
	struct PatternRaw;
	PatternRaw patternImageFromParams() const;
	PatternRaw receivedPattern() const;

	// One pattern as stored on the unit (layout decoded from a bulk dump, 28 Nov 2026).
	struct PatternRaw
	{
		std::array<juce::uint8, 4> common{ 2, 15, 0, 0 };   // scale (0 8T, 1 16T, 2 16, 3 32), last step 0-15, off step, ?
		std::array<juce::uint8, 16> sw{}, vel{}, gate{};
		std::array<juce::uint8, 32> note{}, cut{}, res{};   // two nibbles per step; cut/res 0F 0F = none
		std::array<juce::uint8, 16> name{};
		bool any = false;
		juce::uint16 got = 0;                               // which blocks arrived (bit per block)
	};

private:
	void parameterChanged(const juce::String& id, float) override;
	void timerCallback() override;
	void handleIncomingMidiMessage(juce::MidiInput*, const juce::MidiMessage&) override;
	void handleReceived();
	void applyToneBytes(juce::uint32 offset, const juce::uint8* d, int n);
	void applyPattern(const PatternRaw& p);
	PatternRaw patternFromParams() const;
	static bool storePatternBlock(PatternRaw& p, juce::uint32 sub, const juce::uint8* d, int n);
	void queueSysex(const juce::MemoryBlock& b);
	void send(const juce::MidiMessage& m);
	void flushBlock(double sampleRate);
	int storedValue(int fieldIndex) const;
	void setParam(const juce::String& id, float value);
	int paramInt(const juce::String& id) const;

	juce::AudioProcessorValueTreeState& state_;
	juce::CriticalSection deviceLock_;
	std::unique_ptr<juce::MidiOutput> out_;
	std::unique_ptr<juce::MidiInput> in_;
	juce::String deviceId_;
	std::atomic<int> channel_{ 1 };
	std::atomic<juce::uint8> devId_{ 0x10 };
	std::atomic<bool> sendChanges_{ true }, playNotes_{ false }, syncClock_{ false };

	std::array<juce::uint8, 0x28> toneRaw_{};           // current tone image (keeps name + unmapped bytes)
	bool toneRawValid_ = false;
	PatternRaw patRaw_;                                  // current pattern image (keeps name, common byte 3)
	std::array<std::array<juce::uint8, 0x28>, 16> unitTones_{};
	std::array<bool, 16> unitToneValid_{};
	std::array<PatternRaw, 16> unitPatterns_{};
	bool applying_ = false;                              // loading data from the unit: don't echo it back
	std::vector<std::atomic<bool>> dirty_;
	std::vector<juce::RangedAudioParameter*> fieldParam_;
	std::atomic<bool> patternDirty_{ false };
	int patternQuiet_ = 0;                               // timer ticks since the last pattern edit
	std::deque<juce::MemoryBlock> tx_;                   // SysEx out, paced 1 message per 10 ms tick (pattern)

	juce::CriticalSection rxLock_;
	std::vector<juce::MemoryBlock> rx_;                  // SysEx from the unit, handled on the timer
	int rxTotal_ = 0, rxQuiet_ = 0;
	bool rxTone_ = false, rxPattern_ = false;
	int rxUserTones_ = 0, rxUserPatterns_ = 0;
	juce::MemoryBlock rxDump_;                           // user tone/pattern messages of the current dump, saved when it ends
	bool loadingLibrary_ = false;
	void loadLibrary();

	bool wasPlaying_ = false;
	double lastTick_ = -1;
	juce::MidiBuffer outBuf_;                            // audio thread: clock + sequencer notes, timestamped
	juce::AbstractFifo fifo_{ 512 };
	std::array<uint32_t, 512> fifoBuf_{};
};
