#include "PluginProcessor.h"
#include "PluginEditor.h"

using namespace kd;

const char* KnightDrumProcessor::tuneIDs[6] = { "tuneSnare", "tuneTomHi", "tuneTomMid", "tuneTomLo", "tuneCongaHi", "tuneCongaLo" };
static const int kGmNote[kNumVoices] = { 36, 38, 37, 42, 50, 47, 43, 51, 49, 69, 54, 62, 64, 56, 39, 33 };
static constexpr int kMemCapacityPerYear = 32768;

juce::AudioProcessorValueTreeState::ParameterLayout KnightDrumProcessor::createLayout()
{
    using namespace juce;
    std::vector<std::unique_ptr<RangedAudioParameter>> p;
    p.push_back (std::make_unique<AudioParameterChoice> (ParameterID { "engine", 1 }, "Engine", StringArray { "1980", "1982", "1984" }, 1));
    p.push_back (std::make_unique<AudioParameterFloat> (ParameterID { "tempo", 1 }, "Tempo", NormalisableRange<float> (30.0f, 250.0f, 0.1f), 120.0f,
                                                       AudioParameterFloatAttributes().withLabel ("BPM")));
    p.push_back (std::make_unique<AudioParameterFloat> (ParameterID { "volume", 1 }, "Volume", NormalisableRange<float> (0.0f, 1.0f), 0.8f));
    const char* tn[6] = { "Snare Tune", "Tom Hi Tune", "Tom Mid Tune", "Tom Lo Tune", "Conga Hi Tune", "Conga Lo Tune" };
    for (int i = 0; i < 6; ++i)
        p.push_back (std::make_unique<AudioParameterFloat> (ParameterID { tuneIDs[i], 1 }, tn[i], NormalisableRange<float> (-12.0f, 12.0f, 0.1f), 0.0f,
                                                           AudioParameterFloatAttributes().withLabel ("st")));
    p.push_back (std::make_unique<AudioParameterFloat> (ParameterID { "hhDecay", 1 }, "Hihat Decay", NormalisableRange<float> (0.0f, 1.0f), 0.5f));
    const char* vn[kNumVoices] = { "Bass", "Snare", "Sidestick", "Hihat", "Tom Hi", "Tom Mid", "Tom Lo", "Ride", "Crash", "Cabasa",
                                   "Tamb", "Conga Hi", "Conga Lo", "Cowbell", "Claps", "Click" };
    for (int v = 0; v < kNumVoices; ++v)
        p.push_back (std::make_unique<AudioParameterFloat> (ParameterID { lvlID (v), 1 }, String (vn[v]) + " Level", NormalisableRange<float> (0.0f, 1.0f), 0.7f));
    for (int v = 0; v < kNumVoices; ++v)
        p.push_back (std::make_unique<AudioParameterFloat> (ParameterID { panID (v), 1 }, String (vn[v]) + " Pan", NormalisableRange<float> (-1.0f, 1.0f), 0.0f));
    for (int v = 0; v < kNumOuts; ++v)
        p.push_back (std::make_unique<AudioParameterChoice> (ParameterID { outID (v), 1 }, String (vn[v]) + " Output", StringArray { "Master", "Own Output" }, 0));
    p.push_back (std::make_unique<AudioParameterChoice> (ParameterID { "swing", 1 }, "Timing", StringArray { "A 50%", "B 54%", "C 58%", "D 62%", "E 66%", "F 71%" }, 0));
    p.push_back (std::make_unique<AudioParameterChoice> (ParameterID { "quant", 1 }, "Error Correct", StringArray { "1/8", "1/8T", "1/16", "1/16T", "1/32", "1/32T", "HI" }, 2));
    p.push_back (std::make_unique<AudioParameterBool> (ParameterID { "sync", 1 }, "Sync", false));
    p.push_back (std::make_unique<AudioParameterBool> (ParameterID { "midi", 1 }, "MIDI", true));
    return { p.begin(), p.end() };
}

KnightDrumProcessor::KnightDrumProcessor()
    : AudioProcessor (makeBuses()),
      apvts (*this, nullptr, "KnightDrum", createLayout())
{
    for (int e = 0; e < 3; ++e)
        for (int v = 0; v < kNumVoices; ++v)
        {
            if (e == E1980 && (v == RIDE || v == CRASH))
            {   // LM-1 had no cymbals: the LinnDrum cymbal played through the 1980 hardware (28 kHz, darker voice card)
                roms[(size_t) e][(size_t) v] = RomBuilder::build (E1982, v);
                roms[(size_t) e][(size_t) v].rate = 28000.0;
                roms[(size_t) e][(size_t) v].filterHz = RomBuilder::filterFor (E1980, 28000.0);
            }
            else roms[(size_t) e][(size_t) v] = RomBuilder::build (e, v);
        }
    rom1984Ride2 = RomBuilder::build (E1984, RIDE, 1);
    rom1984Crash2 = RomBuilder::build (E1984, CRASH, 1);
    for (int y = 0; y < 3; ++y)
        for (int v = 0; v < kNumVoices; ++v) { chipRom[(size_t) y][(size_t) v].store (nullptr); chipSel[(size_t) y][(size_t) v] = v < kNumSlots ? factoryChip (y, v) : -1; }
    for (int y = 0; y < 3; ++y)
        for (int i = 0; i < 100; ++i) mem[(size_t) y][(size_t) i] = factoryPattern (y, i);
    songs[11] = {};
    loadPreset (1, 1);   // opens on 1982 / 01
}

// main stereo out (Out 1/2) + one optional stereo out per sound (Out 3/4 = Bass ... Out 31/32 = Claps)
juce::AudioProcessor::BusesProperties KnightDrumProcessor::makeBuses()
{
    auto b = BusesProperties().withOutput ("Master", juce::AudioChannelSet::stereo(), true);
    for (int v = 0; v < kNumOuts; ++v) b = b.withOutput (outName (v), juce::AudioChannelSet::stereo(), false);
    return b;
}

bool KnightDrumProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    if (layouts.getMainOutputChannelSet() != juce::AudioChannelSet::stereo()) return false;
    for (int i = 1; i < layouts.outputBuses.size(); ++i)
        if (! layouts.outputBuses[i].isDisabled() && layouts.outputBuses[i] != juce::AudioChannelSet::stereo()) return false;
    return true;
}

bool KnightDrumProcessor::outputRouted (int v) const
{
    return v >= 0 && v < kNumOuts && apvts.getRawParameterValue (outID (v))->load() > 0.5f;
}
void KnightDrumProcessor::setAllOutputs (bool own)
{
    for (int v = 0; v < kNumOuts; ++v)
        if (auto* p = apvts.getParameter (outID (v))) p->setValueNotifyingHost (own ? 1.0f : 0.0f);
}

void KnightDrumProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    hostRate = sampleRate;
    oversampler = std::make_unique<juce::dsp::Oversampling<float>> (2, osFactorLog2, juce::dsp::Oversampling<float>::filterHalfBandPolyphaseIIR, true, false);
    oversampler->initProcessing ((size_t) samplesPerBlock);
    auxOversampler = std::make_unique<juce::dsp::Oversampling<float>> ((size_t) (2 * kNumOuts), osFactorLog2, juce::dsp::Oversampling<float>::filterHalfBandPolyphaseIIR, true, false);
    auxOversampler->initProcessing ((size_t) samplesPerBlock);
    auxWork.setSize (2 * kNumOuts, samplesPerBlock, false, true, false);
    auxDc.fill (0.0); auxDcx.fill (0.0);
    osRate = sampleRate * (1 << osFactorLog2);
    setLatencySamples ((int) std::round (oversampler->getLatencyInSamples()));
    for (auto& v : voices) v.active = false;
    for (int v = 0; v < kNumVoices; ++v)
    {
        smLevel[(size_t) v] = apvts.getRawParameterValue (lvlID (v))->load();
        float pan = apvts.getRawParameterValue (panID (v))->load();
        smPanL[(size_t) v] = std::cos ((pan + 1.0f) * juce::MathConstants<float>::pi * 0.25f);
        smPanR[(size_t) v] = std::sin ((pan + 1.0f) * juce::MathConstants<float>::pi * 0.25f);
    }
    smVol = apvts.getRawParameterValue ("volume")->load();
    pendingOffs.clear();
    pendingOffs.reserve (256);
}

// ------------------------------------------------------------------ helpers
Pattern& KnightDrumProcessor::cur() { return curIsUser ? userPat : mem[(size_t) currentYear()][(size_t) presetIndex[(size_t) currentYear()]]; }
const Pattern& KnightDrumProcessor::curC() const { return curIsUser ? userPat : mem[(size_t) currentYear()][(size_t) presetIndex[(size_t) currentYear()]]; }

juce::String KnightDrumProcessor::currentName() const { return curIsUser ? userName : juce::String (currentPreset().name); }
juce::String KnightDrumProcessor::currentGenre() const { return curIsUser ? userGenre : juce::String (currentPreset().genre); }
bool KnightDrumProcessor::patternEdited (int y, int i) const { const juce::SpinLock::ScopedLockType l (memLock); return mem[(size_t) y][(size_t) i].edited; }

float KnightDrumProcessor::tuneFor (int voice) const
{
    switch (voice)
    {
        case SNARE:   return apvts.getRawParameterValue ("tuneSnare")->load();
        case TOMHI:   return apvts.getRawParameterValue ("tuneTomHi")->load();
        case TOMMID:  return apvts.getRawParameterValue ("tuneTomMid")->load();
        case TOMLO:   return apvts.getRawParameterValue ("tuneTomLo")->load();
        case CONGAHI: return apvts.getRawParameterValue ("tuneCongaHi")->load();
        case CONGALO: return apvts.getRawParameterValue ("tuneCongaLo")->load();
        default: return 0.0f;
    }
}

void KnightDrumProcessor::fireVoice (int v, int level, int flags, juce::MidiBuffer& midiOut, int sampleOffset, bool sendMidi)
{
    const int eng = currentYear();
    float g;
    if (eng == E1984)      g = level == 0 ? 0.36f : level == 1 ? 0.68f : 1.0f;    // velocity pads
    else if (eng == E1982) g = level == 0 ? 0.42f : level == 1 ? 0.7f : 1.0f;
    else                   g = level == 0 ? 0.5f : 1.0f;                           // LM-1: two dynamics
    const Rom* rom = chipRom[(size_t) eng][(size_t) v].load();          // an installed alternate chip, if any
    if (rom == nullptr)
    {
        rom = &roms[(size_t) eng][(size_t) v];
        if (eng == E1984 && (flags & 2) && (v == RIDE || v == CRASH)) rom = v == RIDE ? &rom1984Ride2 : &rom1984Crash2;
    }
    float decayMul = 1.0f;
    const bool open = (flags & 1) != 0;
    if (v == HIHAT && ! open)
    {   // closed hat = the running hat sample with a short VCA decay (hi-hat decay knob)
        float k = apvts.getRawParameterValue ("hhDecay")->load();
        double T = 0.025 * (1.0 + 26.0 * k * k);
        decayMul = (float) std::exp (-1.0 / (T * osRate));
    }
    voices[(size_t) v].trigger (rom, osRate, tuneFor (v), g, decayMul);
    voiceHits[v].fetch_add (1);
    if (sendMidi && v != CLICK)
    {
        int note = (v == HIHAT && open) ? 46 : kGmNote[v];
        midiOut.addEvent (juce::MidiMessage::noteOn (10, note, (juce::uint8) (level == 0 ? 60 : level == 1 ? 95 : 127)), sampleOffset);
        if (pendingOffs.size() < 250) pendingOffs.push_back ({ note, sampleOffset + 64 });
    }
}

void KnightDrumProcessor::triggerPad (int voice, int level, bool openHat)
{
    int s1, z1, s2, z2;
    padFifo.prepareToWrite (1, s1, z1, s2, z2);
    if (z1 > 0) padBuf[(size_t) s1] = { voice, level, openHat };
    padFifo.finishedWrite (z1 + z2);
}

// ------------------------------------------------------------------ transport commands (message thread)
void KnightDrumProcessor::togglePlay()
{
    const bool sync = apvts.getRawParameterValue ("sync")->load() > 0.5f;
    if (lengthMode) { lengthEndRequest = true; return; }
    if (recording) { recording = false; if (! sync) playing = false; return; }
    if (sync) return;   // transport follows the DAW
    if (playing) { playing = false; return; }
    {
        const juce::SpinLock::ScopedLockType l (memLock);
        if (songModeOn ? songs[curSong].steps.empty() : curC().empty()) { beep(); return; }   // empty: beep, as the original
        songStartStep = 0;
    }
    resetClock = true;
    playing = true;
}

void KnightDrumProcessor::startRecord()
{
    if (songModeOn) { beep(); return; }
    {
        const juce::SpinLock::ScopedLockType l (memLock);
        cur().events.reserve ((size_t) kMaxEvents);    // no allocation on the audio thread while recording
    }
    recording = true;
    if (apvts.getRawParameterValue ("sync")->load() < 0.5f && ! playing) { resetClock = true; playing = true; }
}

void KnightDrumProcessor::startLengthMode()
{
    if (songModeOn) { beep(); return; }
    recording = false;
    lengthMode = true;
    resetClock = true;
    playing = true;
}

bool KnightDrumProcessor::eraseVoice (int voice)
{
    { const juce::SpinLock::ScopedLockType l (memLock); cur().eraseVoice (voice); }
    beep(); return true;
}

bool KnightDrumProcessor::erasePattern (int number)
{
    if (number < 0 || number > 99) return false;
    { const juce::SpinLock::ScopedLockType l (memLock); mem[(size_t) currentYear()][(size_t) number].clear(); }
    beep(); return true;
}

void KnightDrumProcessor::eraseCurrent()
{
    playing = false; recording = false;
    { const juce::SpinLock::ScopedLockType l (memLock); auto& p = cur(); const int len = p.lengthTicks; p.clear(); p.lengthTicks = len; p.edited = true; }
    beep();
}

void KnightDrumProcessor::restoreFactory()
{
    const int y = currentYear();
    { const juce::SpinLock::ScopedLockType l (memLock);
      for (int i = 0; i < 100; ++i) mem[(size_t) y][(size_t) i] = factoryPattern (y, i); }
    beep();
}

bool KnightDrumProcessor::copyTo (int number)
{
    if (number < 0 || number > 99) return false;
    bool ok;
    {
        const juce::SpinLock::ScopedLockType l (memLock);
        auto& dst = mem[(size_t) currentYear()][(size_t) number];
        if (! curIsUser && number == presetIndex[(size_t) currentYear()]) { Pattern src = dst; ok = dst.append (src); }   // same number: double length
        else { Pattern src = curC(); ok = dst.append (src); }
    }
    beep(); if (! ok) beep();
    return ok;
}

void KnightDrumProcessor::setTimingAfter (int s)
{
    s = juce::jlimit (0, 5, s);
    {
        const juce::SpinLock::ScopedLockType l (memLock);
        auto& p = cur(); p.swing = s;
        for (auto& e : p.events) e.swing = -1;
        p.edited = true;
        lastSwingParam = s;
    }
    if (auto* prm = apvts.getParameter ("swing")) prm->setValueNotifyingHost (prm->convertTo0to1 ((float) s));
    beep();
}

void KnightDrumProcessor::setTimingBefore (int s) { recordSwing = juce::jlimit (0, 5, s); beep(); }

void KnightDrumProcessor::setErrorCorrect (int q)
{
    q = juce::jlimit (0, 6, q);
    { const juce::SpinLock::ScopedLockType l (memLock); cur().quant = q; lastQuantParam = q; }
    if (auto* prm = apvts.getParameter ("quant")) prm->setValueNotifyingHost (prm->convertTo0to1 ((float) q));
}

int KnightDrumProcessor::memoryFreePercent() const
{
    const juce::SpinLock::ScopedLockType l (memLock);
    size_t used = 0;
    for (auto& p : mem[(size_t) currentYear()]) used += p.events.size();
    return juce::jlimit (0, 99, (int) (99.0 * (1.0 - (double) used / kMemCapacityPerYear)));
}

// ------------------------------------------------------------------ song mode
void KnightDrumProcessor::setSongMode (bool on) { playing = false; recording = false; songModeOn = on; cursor = on ? songLength() : 0; }
void KnightDrumProcessor::selectSong (int n) { const juce::SpinLock::ScopedLockType l (memLock); curSong = n; cursor = (int) songs[n].steps.size(); }
int KnightDrumProcessor::songLength() const { const juce::SpinLock::ScopedLockType l (memLock); auto it = songs.find (curSong); return it == songs.end() ? 0 : (int) it->second.steps.size(); }
int KnightDrumProcessor::songStepPattern (int step) const
{
    const juce::SpinLock::ScopedLockType l (memLock);
    auto it = songs.find (curSong);
    if (it == songs.end() || step < 0 || step >= (int) it->second.steps.size()) return -1;
    return it->second.steps[(size_t) step];
}
bool KnightDrumProcessor::songStopsAtEnd() const { const juce::SpinLock::ScopedLockType l (memLock); auto it = songs.find (curSong); return it != songs.end() && it->second.stopAtEnd; }

bool KnightDrumProcessor::songEnterStep (int pattern)
{
    const juce::SpinLock::ScopedLockType l (memLock);
    auto& s = songs[curSong].steps;
    if (cursor >= 99) return false;
    if (cursor < (int) s.size()) s[(size_t) cursor] = pattern; else s.push_back (pattern);
    ++cursor; return true;
}
void KnightDrumProcessor::songEnd() { { const juce::SpinLock::ScopedLockType l (memLock); auto& s = songs[curSong].steps; if (cursor < (int) s.size()) s.resize ((size_t) cursor); } beep(); }
bool KnightDrumProcessor::songInsertStep (int pattern)
{
    { const juce::SpinLock::ScopedLockType l (memLock);
      auto& s = songs[curSong].steps; if (s.size() >= 99) return false;
      s.insert (s.begin() + juce::jlimit (0, (int) s.size(), cursor), pattern); ++cursor; }
    beep(); return true;
}
bool KnightDrumProcessor::songDeleteStep()
{
    { const juce::SpinLock::ScopedLockType l (memLock);
      auto& s = songs[curSong].steps; if (cursor <= 0 || cursor > (int) s.size()) return false;
      s.erase (s.begin() + (cursor - 1)); cursor = juce::jmin (cursor, (int) s.size()); }
    beep(); return true;
}
void KnightDrumProcessor::songMoveCursor (int d) { cursor = juce::jlimit (0, songLength(), cursor + d); }
void KnightDrumProcessor::songToggleStopAtEnd() { { const juce::SpinLock::ScopedLockType l (memLock); songs[curSong].stopAtEnd = ! songs[curSong].stopAtEnd; } beep(); }
void KnightDrumProcessor::songPlayFromCursor()
{
    if (apvts.getRawParameterValue ("sync")->load() > 0.5f) return;
    { const juce::SpinLock::ScopedLockType l (memLock);
      if (songs[curSong].steps.empty()) { beep(); return; }
      songStartStep = juce::jlimit (0, (int) songs[curSong].steps.size() - 1, cursor - 1); }
    resetClock = true; playing = true;
}

// ------------------------------------------------------------------ audio
void KnightDrumProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;
    const int n = buffer.getNumSamples();
    buffer.clear();
    if (oversampler == nullptr) return;

    const juce::SpinLock::ScopedLockType memScope (memLock);
    const bool midiOn = apvts.getRawParameterValue ("midi")->load() > 0.5f;
    const bool sync = apvts.getRawParameterValue ("sync")->load() > 0.5f;
    if (lastSync && ! sync) { playing = false; recording = false; }   // SYNC off: always stop cleanly
    lastSync = sync;

    // keep the pattern's timing / error correct in step with the parameters (automation = AFTER)
    {
        const int sw = (int) apvts.getRawParameterValue ("swing")->load();
        if (sw != lastSwingParam) { auto& p = cur(); if (lastSwingParam >= 0) { p.swing = sw; for (auto& e : p.events) e.swing = -1; } lastSwingParam = sw; }
        const int q = (int) apvts.getRawParameterValue ("quant")->load();
        if (q != lastQuantParam) { cur().quant = q; lastQuantParam = q; }
    }

    struct Ev { int pos; int voice; int level; int flags; bool live; };
    juce::MidiBuffer midiOut;
    Ev evs[512]; int nev = 0;
    auto push = [&] (Ev e) { if (nev < 512) evs[nev++] = e; };

    if (midiOn)
        for (const auto meta : midi)
        {
            auto m = meta.getMessage();
            if (! m.isNoteOn()) continue;
            int note = m.getNoteNumber(), vel = m.getVelocity(), voice = -1, flags = 0;
            switch (note)
            {
                case 35: case 36: voice = BASS; break;          case 38: case 40: voice = SNARE; break;
                case 37: case 75: voice = SIDESTICK; break;     case 42: case 44: voice = HIHAT; break;
                case 46: voice = HIHAT; flags = 1; break;       case 48: case 50: voice = TOMHI; break;
                case 45: case 47: voice = TOMMID; break;        case 41: case 43: voice = TOMLO; break;
                case 51: case 53: case 59: voice = RIDE; break; case 49: case 52: case 55: case 57: voice = CRASH; break;
                case 69: case 70: voice = CABASA; break;        case 54: voice = TAMB; break;
                case 60: case 62: case 65: voice = CONGAHI; break; case 61: case 63: case 64: case 66: voice = CONGALO; break;
                case 56: voice = COWBELL; break;                case 39: voice = CLAPS; break;
                case 33: case 34: case 76: voice = CLICK; break; default: break;
            }
            if (voice < 0) continue;
            int level = vel < 50 ? 0 : vel < 100 ? 1 : 2;
            if (currentYear() == E1984 && (voice == RIDE || voice == CRASH) && vel >= 120) flags |= 2;
            push ({ meta.samplePosition, voice, level, flags, true });
        }
    {
        int s1, z1, s2, z2;
        padFifo.prepareToRead (padFifo.getNumReady(), s1, z1, s2, z2);
        auto add = [&] (int i) { auto h = padBuf[(size_t) i]; push ({ 0, h.voice, juce::jlimit (0, 2, h.level), h.open ? 1 : 0, true }); };
        for (int i = 0; i < z1; ++i) add (s1 + i);
        for (int i = 0; i < z2; ++i) add (s2 + i);
        padFifo.finishedRead (z1 + z2);
    }

    // ------------------------------------------------ clock
    double bpm = apvts.getRawParameterValue ("tempo")->load();
    if (resetClock.exchange (false)) internalPpq = 0.0;
    bool run = playing.load();
    double ppqStart = internalPpq;
    const bool useHost = sync && ! lengthMode;
    if (useHost)
    {
        if (auto* ph = getPlayHead())
            if (auto pos = ph->getPosition())
            {
                if (auto b = pos->getBpm()) bpm = *b;
                const bool hp = pos->getIsPlaying();
                run = hp; playing = hp;
                if (auto q = pos->getPpqPosition()) ppqStart = *q;
                hostWasPlaying = hp;
            }
    }
    displayTempo = (float) bpm;
    const double ppqPerSample = bpm / 60.0 / hostRate;
    const double ppqEnd = ppqStart + ppqPerSample * n;
    const double T0 = ppqStart * kPPQ, T1 = ppqEnd * kPPQ, tps = ppqPerSample * kPPQ;   // ticks
    auto posOf = [&] (double t) { return juce::jlimit (0, n - 1, (int) ((t - T0) / tps)); };
    const bool recNow = run && recording.load() && ! songModeOn;
    for (auto& sk : skipHits) if (sk.voice >= 0 && sk.tick < T0 - 2) sk.voice = -1;

    if (run)
    {
        if (lengthMode)
        {
            // quarter-note clicks, louder on the downbeat; PLAY/STOP marks where the loop restarts
            for (long m = (long) std::ceil (T0 / kPPQ); m * (double) kPPQ < T1; ++m)
                push ({ posOf (m * (double) kPPQ), CLICK, (m % 4 == 0) ? 2 : 0, 0, false });
            beatTick = (int) T0;
            if (lengthEndRequest.exchange (false))
            {
                int len = (int) std::lround (T1 / 96.0) * 96;
                cur().setLength (juce::jmax (96, len));
                lengthMode = false; playing = false; run = false;
                beepRequests.fetch_add (1);
            }
        }
        else if (songModeOn)
        {
            auto& song = songs[curSong];
            const int nSteps = (int) song.steps.size();
            long long total = 0, startOff = 0;
            for (int i = 0; i < nSteps; ++i) { if (i < songStartStep) startOff += mem[(size_t) currentYear()][(size_t) song.steps[(size_t) i]].lengthTicks; total += mem[(size_t) currentYear()][(size_t) song.steps[(size_t) i]].lengthTicks; }
            if (total > 0)
            {
                double g0 = T0 + (useHost ? 0.0 : (double) startOff), g1 = T1 + (useHost ? 0.0 : (double) startOff);
                if (! useHost && song.stopAtEnd && g0 >= (double) total) { playing = false; run = false; }
                else
                {
                    for (long k = (long) std::floor (g0 / total); k * (double) total < g1; ++k)
                    {
                        long long base = k * total, ss = 0;
                        if (! useHost && song.stopAtEnd && k > 0) break;
                        for (int i = 0; i < nSteps; ++i)
                        {
                            const Pattern& p = mem[(size_t) currentYear()][(size_t) song.steps[(size_t) i]];
                            const double a = (double) (base + ss), b = a + p.lengthTicks;
                            if (b > g0 && a < g1)
                            {
                                if (g0 >= a && g0 < b) { playingStep = i; playingPattern = song.steps[(size_t) i]; beatTick = (int) (g0 - a); }
                                for (auto& e : p.events)
                                {
                                    const double t = a + p.playTick (e);
                                    if (t >= g0 && t < g1) push ({ posOf (t - (useHost ? 0.0 : (double) startOff)), e.voice, e.level, e.flags, false });
                                }
                            }
                            ss += p.lengthTicks;
                        }
                    }
                }
            }
        }
        else
        {
            Pattern& p = cur();
            const double len = p.lengthTicks;
            for (long k = (long) std::floor (T0 / len); k * len < T1; ++k)
                for (auto& e : p.events)
                {
                    const double t = k * len + p.playTick (e);
                    if (t >= T0 && t < T1)
                    {
                        bool skip = false;
                        for (auto& sk : skipHits) if (sk.voice == e.voice && std::abs (sk.tick - t) < 1.5) { skip = true; sk.voice = -1; }
                        if (! skip) push ({ posOf (t), e.voice, e.level, e.flags, false });
                    }
                }
            beatTick = (int) std::fmod (T0, len);
            playingStep = -1;
            if (recNow)
            {
                // record click: eight per bar, louder downbeat
                for (long m = (long) std::ceil (T0 / 96.0); m * 96.0 < T1; ++m)
                    push ({ posOf (m * 96.0), CLICK, (m % 8 == 0) ? 2 : 0, 0, false });
                // ERASE held + drum held: remove that drum as the pattern passes
                if (eraseLatched.load())
                {
                    const int half = juce::jmax (12, kQuantTicks[p.quant] / 2);
                    for (int v = 0; v < kNumVoices; ++v)
                        if (eraseHeld[v].load())
                        {
                            int a = (int) std::fmod (T0 - half + len * 4, len), b = (int) std::fmod (T1 + half, len);
                            p.eraseVoiceRange (v, a, b);
                        }
                }
            }
        }
    }
    else { beatTick = -1; playingStep = -1; }
    if (! useHost && run) internalPpq = ppqEnd;
    wasPlaying = run;

    std::stable_sort (evs, evs + nev, [] (const Ev& a, const Ev& b) { return a.pos < b.pos; });

    // record live hits (pads / MIDI) into the pattern with error correct
    if (recNow)
    {
        Pattern& p = cur();
        for (int i = 0; i < nev; ++i)
        {
            const auto& e = evs[i];
            if (! e.live || e.voice == CLICK || eraseLatched.load()) continue;
            const double raw = std::fmod (T0 + e.pos * tps, (double) p.lengthTicks);
            const int rs = recordSwing.load();
            Event ne {};
            ne.unit = (uint8_t) p.quant;
            ne.tick = p.quantise (raw, p.quant, rs >= 0 ? rs : p.swing);
            ne.voice = (uint8_t) e.voice; ne.level = (uint8_t) e.level; ne.flags = (uint8_t) e.flags;
            ne.swing = (int8_t) rs;
            if (! p.addEvent (ne)) { memFullEvents.fetch_add (1); beepRequests.fetch_add (1); continue; }
            // the hit already sounded live: don't play it again if its corrected position is just ahead
            const double hitT = T0 + e.pos * tps;
            double next = std::floor (hitT / p.lengthTicks) * p.lengthTicks + p.playTick (ne);
            if (next < hitT - kQuantTicks[p.quant]) next += p.lengthTicks;
            if (next >= T1 && next - hitT <= kQuantTicks[p.quant] + 1)
                for (auto& sk : skipHits) if (sk.voice < 0) { sk.voice = e.voice; sk.tick = next; break; }
        }
    }

    // ------------------------------------------------ render (oversampled analog stage)
    // each sound goes to the master out, or to its own stereo out when "Own Output" is chosen AND the host has that
    // output switched on (otherwise it stays on the master, so nothing ever goes silent)
    int dest[kNumVoices]; bool anyAux = false;
    for (int v = 0; v < kNumVoices; ++v)
    {
        dest[v] = 0;
        if (v < kNumOuts && outputRouted (v))
            if (auto* bus = getBus (false, v + 1); bus != nullptr && bus->isEnabled() && bus->getNumberOfChannels() == 2) { dest[v] = v + 1; anyAux = true; }
        if (v < kNumOuts) outLive[(size_t) v] = dest[v] > 0;
    }
    juce::dsp::AudioBlock<float> block (buffer);
    auto up = oversampler->processSamplesUp (block.getSubsetChannelBlock (0, 2));
    float* L = up.getChannelPointer (0);
    float* R = up.getChannelPointer (1);
    const int osN = (int) up.getNumSamples();
    const int osF = 1 << osFactorLog2;
    juce::dsp::AudioBlock<float> auxUp;
    if (anyAux && auxWork.getNumSamples() >= n)
    {
        for (int ch = 0; ch < auxWork.getNumChannels(); ++ch) juce::FloatVectorOperations::clear (auxWork.getWritePointer (ch), n);
        juce::dsp::AudioBlock<float> ab (auxWork.getArrayOfWritePointers(), (size_t) auxWork.getNumChannels(), (size_t) n);
        auxUp = auxOversampler->processSamplesUp (ab);
    }
    else anyAux = false;
    float tgtLevel[kNumVoices], tgtPL[kNumVoices], tgtPR[kNumVoices];
    for (int v = 0; v < kNumVoices; ++v)
    {
        float l = apvts.getRawParameterValue (lvlID (v))->load();
        tgtLevel[v] = l * l * 1.15f;
        float pan = apvts.getRawParameterValue (panID (v))->load();
        tgtPL[v] = std::cos ((pan + 1.0f) * juce::MathConstants<float>::pi * 0.25f);
        tgtPR[v] = std::sin ((pan + 1.0f) * juce::MathConstants<float>::pi * 0.25f);
    }
    const float vol = apvts.getRawParameterValue ("volume")->load();
    const float sm = 1.0f - std::exp (-1.0f / (0.01f * (float) osRate));
    int ei = 0;
    for (int i = 0; i < osN; ++i)
    {
        while (ei < nev && evs[ei].pos * osF <= i)
        {
            auto& e = evs[ei++];
            fireVoice (e.voice, e.level, e.flags, midiOut, e.pos, ! e.live && midiOn);
        }
        float l = 0, r = 0;
        for (int v = 0; v < kNumVoices; ++v)
        {
            smLevel[(size_t) v] += (tgtLevel[v] - smLevel[(size_t) v]) * sm;
            smPanL[(size_t) v] += (tgtPL[v] - smPanL[(size_t) v]) * sm;
            smPanR[(size_t) v] += (tgtPR[v] - smPanR[(size_t) v]) * sm;
            if (! voices[(size_t) v].active) continue;
            float s = voices[(size_t) v].tick() * smLevel[(size_t) v];
            if (dest[v] > 0)
            {   // own output: its fader and pan, same analog stage, not the master VOLUME
                const int ch = 2 * (dest[v] - 1);
                auxUp.getChannelPointer ((size_t) ch)[i] = std::tanh (s * smPanL[(size_t) v] * 0.82f * 1.15f) * 0.9f;
                auxUp.getChannelPointer ((size_t) ch + 1)[i] = std::tanh (s * smPanR[(size_t) v] * 0.82f * 1.15f) * 0.9f;
                continue;
            }
            l += s * smPanL[(size_t) v];
            r += s * smPanR[(size_t) v];
        }
        smVol += (vol - smVol) * sm;
        l *= smVol * 0.82f; r *= smVol * 0.82f;
        L[i] = std::tanh (l * 1.15f) * 0.9f;
        R[i] = std::tanh (r * 1.15f) * 0.9f;
    }
    { auto mainBlock = block.getSubsetChannelBlock (0, 2); oversampler->processSamplesDown (mainBlock); }
    if (anyAux)
    {
        juce::dsp::AudioBlock<float> ab (auxWork.getArrayOfWritePointers(), (size_t) auxWork.getNumChannels(), (size_t) n);
        auxOversampler->processSamplesDown (ab);
        const double cc = 1.0 - 2.0 * juce::MathConstants<double>::pi * 8.0 / hostRate;
        for (int v = 0; v < kNumOuts; ++v)
        {
            if (dest[v] == 0) continue;
            auto ob = getBusBuffer (buffer, false, v + 1);
            if (ob.getNumChannels() < 2) continue;
            for (int ch = 0; ch < 2; ++ch)
            {
                const float* src = auxWork.getReadPointer (2 * v + ch);
                float* dst = ob.getWritePointer (ch);
                double& y = auxDc[(size_t) (2 * v + ch)]; double& xp = auxDcx[(size_t) (2 * v + ch)];
                for (int i = 0; i < n; ++i) { const double xx = src[i]; y = xx - xp + cc * y; xp = xx; dst[i] = (float) y; }
            }
        }
    }

    float* oL = buffer.getWritePointer (0);
    float* oR = buffer.getWritePointer (1);
    const double c = 1.0 - 2.0 * juce::MathConstants<double>::pi * 8.0 / hostRate;
    if (beepRequests.load() > 0 && beepSamples <= 0) { beepRequests.fetch_sub (1); beepSamples = (int) (0.07 * hostRate); beepPhase = 0; }
    for (int i = 0; i < n; ++i)
    {
        double xl = oL[i], xr = oR[i];
        dcL = xl - dcxL + c * dcL; dcxL = xl;
        dcR = xr - dcxR + c * dcR; dcxR = xr;
        float bp = 0.0f;
        if (beepSamples > 0)
        {   // confirmation beep (like the original's)
            beepPhase += 1650.0 / hostRate;
            const double env = juce::jmin (1.0, beepSamples / (0.004 * hostRate));
            bp = (float) ((std::fmod (beepPhase, 1.0) < 0.5 ? 0.09 : -0.09) * env);
            --beepSamples;
        }
        oL[i] = (float) dcL + bp; oR[i] = (float) dcR + bp;
    }

    for (auto it = pendingOffs.begin(); it != pendingOffs.end();)
    {
        if (it->samplesLeft < n) { midiOut.addEvent (juce::MidiMessage::noteOff (10, it->note), juce::jmax (0, it->samplesLeft)); it = pendingOffs.erase (it); }
        else { it->samplesLeft -= n; ++it; }
    }
    midi.swapWith (midiOut);
}

// ------------------------------------------------------------------ presets
void KnightDrumProcessor::applyPanelSetup (const PresetData& p)
{
    auto set = [this] (const juce::String& id, float value) {
        if (auto* prm = apvts.getParameter (id)) prm->setValueNotifyingHost (prm->convertTo0to1 (value));
    };
    set ("tempo", (float) p.bpm);
    set ("volume", p.volume);
    for (int i = 0; i < 6; ++i) set (tuneIDs[i], p.tune[i]);
    set ("hhDecay", p.hhDecay);
    for (int v = 0; v < kNumVoices; ++v) { set (lvlID (v), p.level[v]); set (panID (v), p.pan[v]); }
}

void KnightDrumProcessor::loadPreset (int year, int index)
{
    year = juce::jlimit (0, 2, year);
    index = juce::jlimit (0, 99, index);
    int sw, q;
    { const juce::SpinLock::ScopedLockType l (memLock); sw = mem[(size_t) year][(size_t) index].swing; q = mem[(size_t) year][(size_t) index].quant; }
    auto set = [this] (const juce::String& id, float value) {
        if (auto* prm = apvts.getParameter (id)) prm->setValueNotifyingHost (prm->convertTo0to1 (value));
    };
    set ("engine", (float) year);
    applyPanelSetup (kPresets[year][index]);
    set ("swing", (float) sw);
    set ("quant", (float) q);
    {
        const juce::SpinLock::ScopedLockType l (memLock);
        presetIndex[(size_t) year] = index;
        curIsUser = false; userSlot = -1;
        lastSwingParam = sw; lastQuantParam = q;
    }
    recordSwing = -1;
    updateHostDisplay (ChangeDetails().withProgramChanged (true));
}

void KnightDrumProcessor::setCurrentProgram (int index)
{
    index = juce::jlimit (0, 299, index);
    if (juce::MessageManager::getInstance()->isThisTheMessageThread()) loadPreset (index / 100, index % 100);
    else juce::MessageManager::callAsync ([this, index] { loadPreset (index / 100, index % 100); });
}

const juce::String KnightDrumProcessor::getProgramName (int index)
{
    index = juce::jlimit (0, 299, index);
    return juce::String (1980 + 2 * (index / 100)) + " " + juce::String (index % 100).paddedLeft ('0', 2) + " " + kPresets[index / 100][index % 100].name;
}

// ------------------------------------------------------------------ serialisation
juce::String KnightDrumProcessor::patternToString (const Pattern& p)
{
    juce::String s;
    s << "L" << p.lengthTicks << ";Q" << p.quant << ";S" << p.swing << ";";
    for (auto& e : p.events) s << e.tick << "," << (int) e.voice << "," << (int) e.level << "," << (int) e.flags << "," << (int) e.unit << "," << (int) e.swing << "|";
    return s;
}

Pattern KnightDrumProcessor::patternFromString (const juce::String& str)
{
    Pattern p;
    auto head = juce::StringArray::fromTokens (str.upToLastOccurrenceOf (";", false, false), ";", "");
    for (auto& h : head)
    {
        if (h.startsWith ("L")) p.lengthTicks = juce::jlimit (kPPQ / 2, kMaxLengthTicks, h.substring (1).getIntValue());
        if (h.startsWith ("Q")) p.quant = juce::jlimit (0, 6, h.substring (1).getIntValue());
        if (h.startsWith ("S")) p.swing = juce::jlimit (0, 5, h.substring (1).getIntValue());
    }
    auto evs = juce::StringArray::fromTokens (str.fromLastOccurrenceOf (";", false, false), "|", "");
    for (auto& es : evs)
    {
        auto f = juce::StringArray::fromTokens (es, ",", "");
        if (f.size() < 6 || (int) p.events.size() >= kMaxEvents) continue;
        Event e {};
        e.tick = juce::jlimit (0, p.lengthTicks - 1, f[0].getIntValue());
        e.voice = (uint8_t) juce::jlimit (0, kNumVoices - 1, f[1].getIntValue());
        e.level = (uint8_t) juce::jlimit (0, 2, f[2].getIntValue());
        e.flags = (uint8_t) juce::jlimit (0, 3, f[3].getIntValue());
        e.unit = (uint8_t) juce::jlimit (0, 6, f[4].getIntValue());
        e.swing = (int8_t) juce::jlimit (-1, 5, f[5].getIntValue());
        p.events.push_back (e);
    }
    p.edited = true;
    return p;
}

juce::var KnightDrumProcessor::panelToVar() const
{
    auto* o = new juce::DynamicObject();
    for (auto* prm : getParameters())
        if (auto* rp = dynamic_cast<juce::RangedAudioParameter*> (prm))
            if (rp->getParameterID() != "sync" && rp->getParameterID() != "midi" && ! rp->getParameterID().startsWith ("out"))   // outputs = studio setup, not part of a sound
                o->setProperty (rp->getParameterID(), rp->convertFrom0to1 (rp->getValue()));
    return juce::var (o);
}

void KnightDrumProcessor::panelFromVar (const juce::var& v)
{
    if (auto* o = v.getDynamicObject())
        for (auto& p : o->getProperties())
            if (auto* prm = apvts.getParameter (p.name.toString()); prm != nullptr && ! p.name.toString().startsWith ("out"))
                prm->setValueNotifyingHost (prm->convertTo0to1 ((float) (double) p.value));
}

void KnightDrumProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto state = apvts.copyState();
    std::unique_ptr<juce::XmlElement> xml (state.createXml());
    xml->setAttribute ("p1980", presetIndex[0]);
    xml->setAttribute ("p1982", presetIndex[1]);
    xml->setAttribute ("p1984", presetIndex[2]);
    xml->setAttribute ("uiScale", (double) uiScale);
    xml->setAttribute ("percMode", percMode.load());
    {
        const juce::SpinLock::ScopedLockType l (memLock);
        auto* memXml = xml->createNewChildElement ("PatternMemory");
        for (int y = 0; y < 3; ++y)
            for (int i = 0; i < 100; ++i)
                if (mem[(size_t) y][(size_t) i].edited)
                {
                    auto* e = memXml->createNewChildElement ("P");
                    e->setAttribute ("y", y); e->setAttribute ("i", i);
                    e->setAttribute ("d", patternToString (mem[(size_t) y][(size_t) i]));
                }
        if (curIsUser)
        {
            auto* u = xml->createNewChildElement ("UserPattern");
            u->setAttribute ("slot", userSlot); u->setAttribute ("name", userName); u->setAttribute ("genre", userGenre);
            u->setAttribute ("d", patternToString (userPat));
        }
        auto* sx = xml->createNewChildElement ("Songs");
        sx->setAttribute ("current", curSong);
        sx->setAttribute ("songMode", songModeOn.load());
        for (auto& [num, song] : songs)
        {
            if (song.steps.empty() && ! song.stopAtEnd) continue;
            auto* s = sx->createNewChildElement ("S");
            juce::StringArray st; for (int p : song.steps) st.add (juce::String (p));
            s->setAttribute ("n", num); s->setAttribute ("steps", st.joinIntoString (","));
            s->setAttribute ("stop", song.stopAtEnd);
        }
    }
    {
        auto* cx = xml->createNewChildElement ("Chips");
        for (int y = 0; y < 3; ++y)
            for (int v = 0; v < kNumSlots; ++v)
                if (! chipIsFactory (y, v))
                {
                    auto* e = cx->createNewChildElement ("C");
                    e->setAttribute ("y", y); e->setAttribute ("v", v);
                    e->setAttribute ("id", juce::String (chipLibrary()[(size_t) installedChip (y, v)].id));
                }
    }
    copyXmlToBinary (*xml, destData);
}

void KnightDrumProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    std::unique_ptr<juce::XmlElement> xml (getXmlFromBinary (data, sizeInBytes));
    if (xml == nullptr || ! xml->hasTagName (apvts.state.getType())) return;
    uiScale = (float) xml->getDoubleAttribute ("uiScale", 1.0);
    percMode = xml->getBoolAttribute ("percMode", true);
    {
        const juce::SpinLock::ScopedLockType l (memLock);
        presetIndex[0] = juce::jlimit (0, 99, xml->getIntAttribute ("p1980", 1));
        presetIndex[1] = juce::jlimit (0, 99, xml->getIntAttribute ("p1982", 1));
        presetIndex[2] = juce::jlimit (0, 99, xml->getIntAttribute ("p1984", 1));
        for (int y = 0; y < 3; ++y)
            for (int i = 0; i < 100; ++i) mem[(size_t) y][(size_t) i] = factoryPattern (y, i);
        if (auto* m = xml->getChildByName ("PatternMemory"))
            for (auto* e : m->getChildIterator())
            {
                int y = juce::jlimit (0, 2, e->getIntAttribute ("y")), i = juce::jlimit (0, 99, e->getIntAttribute ("i"));
                mem[(size_t) y][(size_t) i] = patternFromString (e->getStringAttribute ("d"));
            }
        curIsUser = false; userSlot = -1;
        if (auto* u = xml->getChildByName ("UserPattern"))
        {
            curIsUser = true; userSlot = u->getIntAttribute ("slot", -1);
            userName = u->getStringAttribute ("name"); userGenre = u->getStringAttribute ("genre");
            userPat = patternFromString (u->getStringAttribute ("d"));
        }
        songs.clear(); songs[11] = {};
        if (auto* sx = xml->getChildByName ("Songs"))
        {
            curSong = sx->getIntAttribute ("current", 11);
            songModeOn = sx->getBoolAttribute ("songMode", false);
            for (auto* s : sx->getChildIterator())
            {
                Song song;
                for (auto& t : juce::StringArray::fromTokens (s->getStringAttribute ("steps"), ",", ""))
                    if (t.isNotEmpty()) song.steps.push_back (juce::jlimit (0, 99, t.getIntValue()));
                song.stopAtEnd = s->getBoolAttribute ("stop");
                songs[s->getIntAttribute ("n", 11)] = song;
            }
        }
        lastSwingParam = -1; lastQuantParam = -1;
    }
    for (int y = 0; y < 3; ++y) resetAllChips (y);
    if (auto* cx = xml->getChildByName ("Chips"))
        for (auto* e : cx->getChildIterator())
        {
            const int y = e->getIntAttribute ("y", -1), v = e->getIntAttribute ("v", -1);
            const int chip = chipIndexById (e->getStringAttribute ("id").toStdString());
            if (y >= 0 && y < 3 && v >= 0 && v < kNumSlots && chip >= 0) installChip (y, v, chip);
        }
    xml->deleteAllChildElementsWithTagName ("Chips");
    xml->deleteAllChildElementsWithTagName ("PatternMemory");
    xml->deleteAllChildElementsWithTagName ("UserPattern");
    xml->deleteAllChildElementsWithTagName ("Songs");
    apvts.replaceState (juce::ValueTree::fromXml (*xml));
    {
        const juce::SpinLock::ScopedLockType l (memLock);
        lastSwingParam = (int) apvts.getRawParameterValue ("swing")->load();
        lastQuantParam = (int) apvts.getRawParameterValue ("quant")->load();
    }
}

// ------------------------------------------------------------------ user presets on disk
juce::File KnightDrumProcessor::userFolder()
{
   #if JUCE_MAC
    auto f = juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory).getChildFile ("Application Support/Knightsnare/KnightDrum/User Presets");
   #else
    auto f = juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory).getChildFile ("Knightsnare/KnightDrum/User Presets");
   #endif
    f.createDirectory();
    return f;
}

static juce::File userFile (int slot) { return KnightDrumProcessor::userFolder().getChildFile ("U" + juce::String (slot).paddedLeft ('0', 2) + ".knightdrum"); }

juce::var KnightDrumProcessor::userPresetInfo (int slot) const
{
    auto f = userFile (slot);
    if (! f.existsAsFile()) return {};
    return juce::JSON::parse (f);
}

juce::StringArray KnightDrumProcessor::userPresetNames() const
{
    juce::StringArray s;
    for (int i = 1; i <= 99; ++i) { auto v = userPresetInfo (i); s.add (v.isObject() ? v["name"].toString() : juce::String()); }
    return s;
}

int KnightDrumProcessor::firstFreeUserSlot() const
{
    for (int i = 1; i <= 99; ++i) if (! userFile (i).existsAsFile()) return i;
    return -1;
}

bool KnightDrumProcessor::saveUserPreset (int slot, const juce::String& rawName)
{
    if (slot < 1 || slot > 99) return false;
    const juce::String name = rawName.trim().toUpperCase().substring (0, 18);
    const juce::String genreNow = currentGenre();
    auto* o = new juce::DynamicObject();
    o->setProperty ("format", "KnightDrum user preset 1");
    o->setProperty ("name", name.isEmpty() ? juce::String ("USER ") + juce::String (slot) : name);
    o->setProperty ("year", 1980 + 2 * currentYear());
    o->setProperty ("basedOn", curIsUser ? userName : juce::String (currentPreset().name));
    o->setProperty ("genre", genreNow);
    o->setProperty ("bpm", (double) apvts.getRawParameterValue ("tempo")->load());
    o->setProperty ("panel", panelToVar());
    o->setProperty ("chips", chipsToVar (currentYear()));
    Pattern copy;
    { const juce::SpinLock::ScopedLockType l (memLock); copy = curC(); }
    o->setProperty ("pattern", patternToString (copy));
    const bool ok = userFile (slot).replaceWithText (juce::JSON::toString (juce::var (o)));
    if (ok)
    {
        const juce::SpinLock::ScopedLockType l (memLock);
        userPat = copy; curIsUser = true; userSlot = slot;
        userName = name.isEmpty() ? juce::String ("USER ") + juce::String (slot) : name;
        userGenre = genreNow;
    }
    beep();
    return ok;
}

bool KnightDrumProcessor::loadUserPreset (int slot)
{
    auto v = userPresetInfo (slot);
    if (! v.isObject()) return false;
    const int year = juce::jlimit (0, 2, ((int) v["year"] - 1980) / 2);
    if (auto* prm = apvts.getParameter ("engine")) prm->setValueNotifyingHost (prm->convertTo0to1 ((float) year));
    Pattern p = patternFromString (v["pattern"].toString());
    panelFromVar (v["panel"]);
    chipsFromVar (year, v["chips"]);
    if (auto* prm = apvts.getParameter ("swing")) prm->setValueNotifyingHost (prm->convertTo0to1 ((float) p.swing));
    if (auto* prm = apvts.getParameter ("quant")) prm->setValueNotifyingHost (prm->convertTo0to1 ((float) p.quant));
    p.events.reserve ((size_t) kMaxEvents);
    {
        const juce::SpinLock::ScopedLockType l (memLock);
        userPat = std::move (p); curIsUser = true; userSlot = slot;
        userName = v["name"].toString(); userGenre = v["genre"].toString();
        lastSwingParam = userPat.swing; lastQuantParam = userPat.quant;
    }
    recordSwing = -1;
    return true;
}

bool KnightDrumProcessor::renameUserPreset (int slot, const juce::String& name)
{
    auto v = userPresetInfo (slot);
    if (! v.isObject() || name.trim().isEmpty()) return false;
    v.getDynamicObject()->setProperty ("name", name.trim().toUpperCase().substring (0, 18));
    if (curIsUser && userSlot == slot) userName = name.trim().toUpperCase().substring (0, 18);
    return userFile (slot).replaceWithText (juce::JSON::toString (v));
}

bool KnightDrumProcessor::deleteUserPreset (int slot)
{
    if (curIsUser && userSlot == slot) userSlot = -1;
    return userFile (slot).deleteFile();
}

// ------------------------------------------------------------------ MIDI file export (drag the MIDI key into the DAW)
juce::File KnightDrumProcessor::writeMidiFile() const
{
    juce::MidiMessageSequence seq;
    const double bpm = apvts.getRawParameterValue ("sync")->load() > 0.5f ? displayTempo.load() : apvts.getRawParameterValue ("tempo")->load();
    seq.addEvent (juce::MidiMessage::tempoMetaEvent ((int) std::round (60000000.0 / bpm)), 0);
    seq.addEvent (juce::MidiMessage::timeSignatureMetaEvent (4, 4), 0);
    const double k = 960.0 / kPPQ;
    juce::String name;
    {
        const juce::SpinLock::ScopedLockType l (memLock);
        auto addPattern = [&] (const Pattern& p, double offset) {
            for (auto& e : p.events)
            {
                if (e.voice == CLICK) continue;
                const int note = (e.voice == HIHAT && (e.flags & 1)) ? 46 : kGmNote[e.voice];
                const auto vel = (juce::uint8) (e.level == 0 ? 60 : e.level == 1 ? 95 : 127);
                const double t = (offset + p.playTick (e)) * k;
                seq.addEvent (juce::MidiMessage::noteOn (10, note, vel), t);
                seq.addEvent (juce::MidiMessage::noteOff (10, note), t + 60);
            }
        };
        if (songModeOn)
        {
            auto it = songs.find (curSong);
            double off = 0;
            if (it != songs.end())
                for (int s : it->second.steps) { const auto& p = mem[(size_t) currentYear()][(size_t) s]; addPattern (p, off); off += p.lengthTicks; }
            name = "KnightDrum Song " + juce::String (curSong);
            seq.addEvent (juce::MidiMessage::endOfTrack(), off * k);
        }
        else
        {
            addPattern (curC(), 0);
            name = "KnightDrum " + juce::String (1980 + 2 * currentYear()) + " " + (curIsUser ? userName : juce::String (currentPreset().name));
            seq.addEvent (juce::MidiMessage::endOfTrack(), curC().lengthTicks * k);
        }
    }
    seq.sort();
    seq.updateMatchedPairs();
    juce::MidiFile mf;
    mf.setTicksPerQuarterNote (960);
    mf.addTrack (seq);
    auto dir = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("KnightDrum MIDI");
    dir.createDirectory();
    auto f = dir.getChildFile (juce::File::createLegalFileName (name) + ".mid");
    f.deleteFile();
    juce::FileOutputStream out (f);
    if (out.openedOk()) { mf.writeTo (out); out.flush(); }
    return f;
}

juce::AudioProcessorEditor* KnightDrumProcessor::createEditor() { return new KnightDrumEditor (*this); }
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new KnightDrumProcessor(); }

// ------------------------------------------------------------------ sound PROMs
void KnightDrumProcessor::installChip (int year, int slot, int chip)
{
    const auto& L = chipLibrary();
    if (year < 0 || year > 2 || slot < 0 || slot >= kNumSlots || chip < 0 || chip >= (int) L.size()) return;
    if ((L[(size_t) chip].fits & bit (slot)) == 0) return;
    std::lock_guard<std::mutex> g (chipMutex);
    chipSel[(size_t) year][(size_t) slot] = chip;
    if (chip == factoryChip (year, slot)) { chipRom[(size_t) year][(size_t) slot].store (nullptr); return; }
    auto& r = chipCache[chip * 64 + year * 16 + slot];
    if (r == nullptr) r = std::make_unique<Rom> (ChipBuilder::build (chip, year, slot));   // burn it for this socket
    chipRom[(size_t) year][(size_t) slot].store (r.get());                                 // the next hit plays it
}

void KnightDrumProcessor::resetAllChips (int year)
{
    for (int v = 0; v < kNumSlots; ++v) resetChip (year, v);
}

int KnightDrumProcessor::installedChip (int year, int slot) const
{
    if (year < 0 || year > 2 || slot < 0 || slot >= kNumSlots) return -1;
    std::lock_guard<std::mutex> g (chipMutex);
    return chipSel[(size_t) year][(size_t) slot];
}

int KnightDrumProcessor::nonFactoryChips (int year) const
{
    int n = 0; for (int v = 0; v < kNumSlots; ++v) if (! chipIsFactory (year, v)) ++n;
    return n;
}

juce::var KnightDrumProcessor::chipsToVar (int year) const
{
    auto* o = new juce::DynamicObject();
    for (int v = 0; v < kNumSlots; ++v)
        o->setProperty (juce::Identifier ("s" + juce::String (v)), juce::String (chipLibrary()[(size_t) installedChip (year, v)].id));
    return juce::var (o);
}

void KnightDrumProcessor::chipsFromVar (int year, const juce::var& v)
{
    resetAllChips (year);                     // presets saved before PROMs existed = factory chips
    if (auto* o = v.getDynamicObject())
        for (auto& p : o->getProperties())
        {
            const int slot = p.name.toString().substring (1).getIntValue();
            const int chip = chipIndexById (p.value.toString().toStdString());
            if (chip >= 0) installChip (year, slot, chip);
        }
}

void KnightDrumProcessor::installKit (int year, int kit)
{
    if (kit < 0 || kit >= (int) kitLibrary().size()) { resetAllChips (year); return; }
    for (int v = 0; v < kNumSlots; ++v) installChip (year, v, kitChip (kit, v));
}

int KnightDrumProcessor::installedKit (int year) const
{
    if (nonFactoryChips (year) == 0) return -1;
    for (int k = 0; k < (int) kitLibrary().size(); ++k)
    {
        bool all = true;
        for (int v = 0; v < kNumSlots && all; ++v) all = installedChip (year, v) == kitChip (k, v);
        if (all) return k;
    }
    return -2;
}

// ------------------------------------------------------------------ 808-style step sequencer
static constexpr int kStepTicks = kPPQ / 4;     // one step = 1/16

int KnightDrumProcessor::seqStepLevel (int voice, int absStep) const
{
    const juce::SpinLock::ScopedLockType l (memLock);
    const auto& p = curC();
    const int t0 = absStep * kStepTicks, t1 = t0 + kStepTicks;
    int lvl = -1;
    for (const auto& e : p.events) if (e.voice == voice && e.tick >= t0 && e.tick < t1) lvl = juce::jmax (lvl, (int) e.level);
    return lvl;
}

void KnightDrumProcessor::seqSetStep (int voice, int absStep, bool accent)
{
    absStep = juce::jlimit (0, 127, absStep);
    const juce::SpinLock::ScopedLockType l (memLock);
    auto& p = cur();
    p.events.reserve ((size_t) kMaxEvents);
    const int t0 = absStep * kStepTicks;
    if (t0 >= p.lengthTicks) p.lengthTicks = juce::jmin (kMaxLengthTicks, (absStep / 16 + 1) * kBarTicks);   // a new page extends the pattern
    p.events.erase (std::remove_if (p.events.begin(), p.events.end(), [&] (const Event& e) { return e.voice == voice && e.tick >= t0 && e.tick < t0 + kStepTicks; }), p.events.end());
    Event e {};
    e.tick = t0; e.voice = (uint8_t) voice; e.level = (uint8_t) (accent ? 2 : 1); e.flags = 0; e.unit = 2; e.swing = -1;
    p.addEvent (e);
}

void KnightDrumProcessor::seqToggleStep (int voice, int absStep, bool accent)
{
    if (seqStepLevel (voice, absStep) >= 0)
    {
        const juce::SpinLock::ScopedLockType l (memLock);
        auto& p = cur();
        const int t0 = absStep * kStepTicks;
        p.events.erase (std::remove_if (p.events.begin(), p.events.end(), [&] (const Event& e) { return e.voice == voice && e.tick >= t0 && e.tick < t0 + kStepTicks; }), p.events.end());
        p.edited = true;
        return;
    }
    seqSetStep (voice, absStep, accent);
}

int KnightDrumProcessor::seqPages() const
{
    const juce::SpinLock::ScopedLockType l (memLock);
    return juce::jlimit (1, 8, (curC().lengthTicks + kBarTicks - 1) / kBarTicks);
}

int KnightDrumProcessor::seqTotalSteps() const
{
    const juce::SpinLock::ScopedLockType l (memLock);
    return juce::jmax (1, (curC().lengthTicks + kStepTicks - 1) / kStepTicks);
}

// ------------------------------------------------------------------ STEP RECORD
static int stepTicksFor (int quant) { return quant >= 6 ? kQuantTicks[4] : kQuantTicks[juce::jlimit (0, 5, quant)]; }   // HI steps in 1/32s

void KnightDrumProcessor::startStepRecord()
{
    playing = false; recording = false;
    stepCursor = 0; stepRec = true;
    beep();
}

void KnightDrumProcessor::stepRecHit (int voice, int level, bool open)
{
    if (! stepRec.load()) return;
    {
        const juce::SpinLock::ScopedLockType l (memLock);
        auto& p = cur();
        const int st = stepTicksFor (p.quant);
        Event e {};
        e.tick = stepCursor.load() % juce::jmax (1, p.lengthTicks);
        e.voice = (uint8_t) voice; e.level = (uint8_t) juce::jlimit (0, 2, level);
        e.flags = (uint8_t) (open ? 1 : 0); e.unit = (uint8_t) juce::jmin (p.quant, 5); e.swing = -1;
        if (! p.addEvent (e)) { memFullEvents.fetch_add (1); beepRequests.fetch_add (1); }
        stepCursor = (stepCursor.load() + st) % juce::jmax (st, p.lengthTicks);
    }
    triggerPad (voice, level, open);
}

void KnightDrumProcessor::stepRecRest()
{
    if (! stepRec.load()) return;
    const juce::SpinLock::ScopedLockType l (memLock);
    const auto& p = curC();
    const int st = stepTicksFor (p.quant);
    stepCursor = (stepCursor.load() + st) % juce::jmax (st, p.lengthTicks);
}

int KnightDrumProcessor::stepRecStep() const
{
    const juce::SpinLock::ScopedLockType l (memLock);
    return stepCursor.load() / stepTicksFor (curC().quant) + 1;
}

int KnightDrumProcessor::stepRecSteps() const
{
    const juce::SpinLock::ScopedLockType l (memLock);
    const int st = stepTicksFor (curC().quant);
    return (curC().lengthTicks + st - 1) / st;
}
