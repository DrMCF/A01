// HardwareLink.h  Links the plugin to a real A-01 over MIDI (USB), so it doubles as an editor for the unit.
// Tone edits go to the unit's Temporary Tone as Roland DT1 SysEx (one message per changed parameter,
// coalesced every 10 ms on the message thread, never the audio thread). "Get tone" reads the unit's
// current tone with RQ1 and loads it into the plugin.
// Notes and the plugin's sequencer can play the unit; MIDI clock + Start/Stop can follow the DAW.
#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_audio_devices/juce_audio_devices.h>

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
	void setDeviceIdByte(int d) { devId_ = (juce::uint8)juce::jlimit(0x10, 0x7F, d); }
	int getDeviceIdByte() const { return devId_; }
	void setSendChanges(bool b) { sendChanges_ = b; }
	bool getSendChanges() const { return sendChanges_; }
	void setPlayNotes(bool b) { playNotes_ = b; }
	bool getPlayNotes() const { return playNotes_; }
	void setSyncClock(bool b) { syncClock_ = b; }
	bool getSyncClock() const { return syncClock_; }

	void sendWholeTone();        // DT1 of the whole 28H-byte Temporary Tone (name + unknown bytes from the last read)
	void requestTone();          // RQ1 Temporary Tone; the reply is loaded into the parameters
	std::function<void(const juce::String&)> onStatus;   // message thread: short status text ("tone received", ...)

	// audio thread
	void forwardMessage(const juce::MidiMessage& m);    // notes, bend, mod, hold: queued, sent by the timer
	void processTransport(bool playing, double ppqAtStart, double bpm, int numSamples, double sampleRate);
	void addSeqEvent(int samplePos, bool on, int note, int velocity, int cutOfs, int resOfs);

	void saveTo(juce::ValueTree& v) const;
	void loadFrom(const juce::ValueTree& v);

	// helpers (also used by tests)
	static juce::MemoryBlock makeDt1(juce::uint8 dev, juce::uint32 addr, const juce::uint8* data, int n);
	static juce::MemoryBlock makeRq1(juce::uint8 dev, juce::uint32 addr, juce::uint32 size);
	static juce::uint8 checksum(const juce::uint8* p, int n);

private:
	void parameterChanged(const juce::String& id, float) override;
	void timerCallback() override;
	void handleIncomingMidiMessage(juce::MidiInput*, const juce::MidiMessage&) override;
	void applyToneBytes(juce::uint32 offset, const juce::uint8* d, int n);
	void send(const juce::MidiMessage& m);
	void sendSysex(const juce::MemoryBlock& b);
	void flushBlock(double sampleRate);
	int storedValue(int fieldIndex) const;

	juce::AudioProcessorValueTreeState& state_;
	juce::CriticalSection deviceLock_;
	std::unique_ptr<juce::MidiOutput> out_;
	std::unique_ptr<juce::MidiInput> in_;
	juce::String deviceId_;
	std::atomic<int> channel_{ 1 };
	std::atomic<juce::uint8> devId_{ 0x10 };
	std::atomic<bool> sendChanges_{ true }, playNotes_{ false }, syncClock_{ false };
	std::array<juce::uint8, 0x28> toneRaw_{};            // last tone read from the unit (keeps name + unmapped bytes)
	bool toneRawValid_ = false;
	bool applying_ = false;                              // loading a received tone: don't echo it back
	std::vector<std::atomic<bool>> dirty_;
	std::vector<juce::RangedAudioParameter*> fieldParam_;

	juce::CriticalSection rxLock_;
	std::vector<juce::MemoryBlock> rx_;                  // SysEx from the unit, handled on the timer

	bool wasPlaying_ = false;
	double lastTick_ = -1;
	juce::MidiBuffer outBuf_;                            // audio thread: clock + sequencer notes, timestamped
	juce::AbstractFifo fifo_{ 512 };
	std::array<uint32_t, 512> fifoBuf_{};
};
