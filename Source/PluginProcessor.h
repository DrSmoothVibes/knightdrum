#pragma once
#include <JuceHeader.h>
#include <map>
#include "DrumModel.h"
#include "Proms.h"
#include <mutex>
#include "Presets.h"
#include "PatternModel.h"

class KnightDrumProcessor : public juce::AudioProcessor
{
public:
    KnightDrumProcessor();
    ~KnightDrumProcessor() override = default;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "KnightDrum"; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return true; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 2.5; }

    int getNumPrograms() override { return 300; }
    int getCurrentProgram() override { return currentYear() * 100 + presetIndex[(size_t) currentYear()]; }
    void setCurrentProgram (int index) override;
    const juce::String getProgramName (int index) override;
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    // ================================================================ editor API (message thread)
    juce::AudioProcessorValueTreeState apvts;
    int currentYear() const { return (int) apvts.getRawParameterValue ("engine")->load(); }
    int currentPresetIndex() const { return presetIndex[(size_t) currentYear()]; }
    const kd::PresetData& currentPreset() const { return kd::kPresets[currentYear()][presetIndex[(size_t) currentYear()]]; }
    juce::String currentName() const;
    juce::String currentGenre() const;
    bool currentIsUser() const { return curIsUser; }
    int currentUserSlot() const { return userSlot; }
    bool patternEdited (int year, int idx) const;

    void loadPreset (int year, int index);               // factory preset: pattern memory + full panel setup
    void togglePlay();                                   // PLAY/STOP (pattern or song)
    void startRecord();                                  // RECORD + PLAY/STOP
    // STEP RECORD (original trick: RECORD + EXT SYNC with no clock = the machine only moves when told to)
    void startStepRecord();                              // RECORD + EXT SYNC
    void stopStepRecord() { stepRec = false; }
    void stepRecHit (int voice, int level, bool open);  // pad: put the sound on this step, move on one step
    void stepRecRest();                                 // EXT SYNC: move on one step (a rest)
    int stepRecStep() const;                            // 1-based step under the cursor (in error-correct steps)
    int stepRecSteps() const;                           // steps in the pattern at that grid
    std::atomic<bool> stepRec { false };
    std::atomic<int> stepCursor { 0 };
    void startLengthMode();                              // RECORD + LENGTH
    bool eraseVoice (int voice);                         // ERASE + drum (whole pattern)
    bool erasePattern (int number);                      // ERASE + two digits
    void eraseCurrent();                                 // ERASE + PLAY/STOP: clear the pattern you are on
    void restoreFactory();                               // ERASE + LOAD: current year's memory back to factory
    bool copyTo (int number);                            // COPY + two digits (append / double)
    void setTimingAfter (int swing);                     // AFTER + A..F
    void setTimingBefore (int swing);                    // BEFORE + A..F
    void setErrorCorrect (int q);                        // ERROR CORRECT + key
    int memoryFreePercent() const;

    // song mode
    void setSongMode (bool on);
    bool songMode() const { return songModeOn.load(); }
    void selectSong (int number);
    int currentSong() const { return curSong; }
    bool songEnterStep (int pattern);                    // ENTER + digits
    void songEnd();                                      // ENTER + END
    bool songInsertStep (int pattern);                   // INSERT + digits
    bool songDeleteStep();                               // DELETE
    void songMoveCursor (int delta);                     // < >
    void songToggleStopAtEnd();                          // END (in song mode)
    void songPlayFromCursor();                           // INSERT + PLAY/STOP
    int songCursor() const { return cursor; }
    int songLength() const;
    int songStepPattern (int step) const;
    bool songStopsAtEnd() const;

    // pads / panel
    void triggerPad (int voice, int level, bool openHat = false);
    void setEraseHeld (int voice, bool held) { eraseHeld[voice] = held; }
    std::atomic<bool> eraseLatched { false };
    void beep() { beepRequests.fetch_add (1); }

    // user presets (files)
    static juce::File userFolder();
    juce::StringArray userPresetNames() const;            // 99 entries, empty = free
    juce::var userPresetInfo (int slot) const;
    bool saveUserPreset (int slot, const juce::String& name);
    bool loadUserPreset (int slot);
    bool renameUserPreset (int slot, const juce::String& name);
    bool deleteUserPreset (int slot);
    int firstFreeUserSlot() const;

    // sound PROMs: one chip per kit slot, per machine (year). Takes effect on the next hit.
    void installChip (int year, int slot, int chip);
    void resetChip (int year, int slot) { installChip (year, slot, kd::factoryChip (year, slot)); }
    void resetAllChips (int year);
    int installedChip (int year, int slot) const;
    bool chipIsFactory (int year, int slot) const { return installedChip (year, slot) == kd::factoryChip (year, slot); }
    int nonFactoryChips (int year) const;
    void installKit (int year, int kit);              // kit set: fills all 15 sockets (kit < 0 = factory chips)
    int installedKit (int year) const;                // -1 factory set, >= 0 kit, -2 mixed

    // 808-style step sequencer (edits the current pattern: 16 steps of 1/16 per page, up to 8 pages = 8 bars)
    int seqStepLevel (int voice, int absStep) const;      // -1 = empty, else level 0..2
    void seqToggleStep (int voice, int absStep, bool accent);
    void seqSetStep (int voice, int absStep, bool accent);
    int seqPages() const;                                 // pages the current pattern spans
    int seqTotalSteps() const;                            // pattern length in 1/16 steps (16 / 32 / 64 / 128 ...)

    // MIDI export (drag the MIDI key)
    juce::File writeMidiFile() const;

    // transport state for the panel
    std::atomic<bool> playing { false }, recording { false }, lengthMode { false }, songModeOn { false };
    std::atomic<int> beatTick { -1 };          // pattern-local tick while running
    std::atomic<int> playingStep { -1 };       // song step while running
    std::atomic<int> playingPattern { -1 };    // pattern playing in song mode
    std::atomic<float> displayTempo { 120.0f };
    std::atomic<bool> percMode { true };
    std::atomic<int> recordSwing { -1 };       // BEFORE setting, -1 = none
    std::atomic<int> memFullEvents { 0 };
    std::atomic<uint32_t> voiceHits[kd::kNumVoices] {};
    float uiScale = 1.0f;

    static const char* tuneIDs[6];
    static juce::String lvlID (int v) { return "lvl" + juce::String (v); }
    static juce::String panID (int v) { return "pan" + juce::String (v); }
    static constexpr int kNumOuts = 15;   // own stereo out for every sound except the click
    static juce::String outID (int v) { return "out" + juce::String (v); }
    static juce::String outName (int v)
    {
        static const char* n[kNumOuts] = { "Bass", "Snare", "Sidestick", "Hihat", "Tom Hi", "Tom Mid", "Tom Lo", "Ride", "Crash",
                                           "Cabasa", "Tamb", "Conga Hi", "Conga Lo", "Cowbell", "Claps" };
        return n[v];
    }
    bool outputRouted (int v) const;                     // "Own Output" chosen for this sound
    bool outputLive (int v) const { return v >= 0 && v < kNumOuts && outLive[(size_t) v].load(); }   // ... and the DAW has that output on
    void setAllOutputs (bool own);
    static BusesProperties makeBuses();

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
    kd::Pattern& cur();
    const kd::Pattern& curC() const;
    void applyPanelSetup (const kd::PresetData&);
    juce::var panelToVar() const;
    void panelFromVar (const juce::var&);
    static juce::String patternToString (const kd::Pattern&);
    static kd::Pattern patternFromString (const juce::String&);

    std::array<std::array<kd::Rom, kd::kNumVoices>, 3> roms;
    kd::Rom rom1984Ride2, rom1984Crash2;
    std::array<kd::VoicePlayer, kd::kNumVoices> voices;
    std::array<std::array<std::atomic<const kd::Rom*>, kd::kNumVoices>, 3> chipRom;   // nullptr = factory chip
    std::array<std::array<int, kd::kNumVoices>, 3> chipSel {};
    std::map<int, std::unique_ptr<kd::Rom>> chipCache;                                  // burned chips live for the plugin's lifetime
    mutable std::mutex chipMutex;
    juce::var chipsToVar (int year) const;
    void chipsFromVar (int year, const juce::var&);
    std::unique_ptr<juce::dsp::Oversampling<float>> oversampler, auxOversampler;
    juce::AudioBuffer<float> auxWork;
    std::array<double, 2 * 15> auxDc {}, auxDcx {};
    std::array<std::atomic<bool>, 15> outLive {};
    static constexpr int osFactorLog2 = 2;
    double hostRate = 48000.0, osRate = 192000.0;

    // pattern memory: [year][00..99] (factory contents, editable) + the loaded user pattern
    mutable juce::SpinLock memLock;
    std::array<std::array<kd::Pattern, 100>, 3> mem;
    kd::Pattern userPat;
    bool curIsUser = false;
    int userSlot = -1;
    juce::String userName, userGenre;
    std::array<int, 3> presetIndex { 1, 1, 1 };
    std::map<int, kd::Song> songs;
    int curSong = 11, cursor = 0, songStartStep = 0;

    // clock
    double internalPpq = 0.0, lengthStartPpq = 0.0;
    bool wasPlaying = false, hostWasPlaying = false;
    std::atomic<bool> lengthEndRequest { false }, resetClock { false };

    struct PadHit { int voice, level; bool open; };
    juce::AbstractFifo padFifo { 64 };
    std::array<PadHit, 64> padBuf;
    std::atomic<bool> eraseHeld[kd::kNumVoices] {};
    std::atomic<int> beepRequests { 0 };
    int beepSamples = 0; double beepPhase = 0;

    struct PendingOff { int note; int samplesLeft; };
    std::vector<PendingOff> pendingOffs;
    std::array<float, kd::kNumVoices> smLevel {}, smPanL {}, smPanR {};
    float smVol = 0.8f;
    double dcL = 0, dcR = 0, dcxL = 0, dcxR = 0;
    int lastSwingParam = -1, lastQuantParam = -1;
    bool lastSync = false;
    struct SkipHit { int voice = -1; double tick = 0; };
    std::array<SkipHit, 32> skipHits {};

    void fireVoice (int voice, int level, int flags, juce::MidiBuffer& midiOut, int sampleOffset, bool sendMidi);
    float tuneFor (int voice) const;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (KnightDrumProcessor)
};
