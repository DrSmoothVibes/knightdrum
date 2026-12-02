// Headless test of the LinnDrum-style workflow against the real processor.
#include <JuceHeader.h>
#include "../Source/PluginProcessor.h"
static int fails = 0;
#define CHECK(c, msg) do { if (c) printf ("  ok   %s\n", msg); else { printf ("  FAIL %s\n", msg); ++fails; } } while (0)

static void run (KnightDrumProcessor& p, double seconds) {
    juce::AudioBuffer<float> b (2, 256); juce::MidiBuffer m;
    for (int i = 0; i < (int) (seconds * 48000 / 256); ++i) { m.clear(); p.processBlock (b, m); }
}
static int hits (KnightDrumProcessor& p, int v) { return (int) p.voiceHits[v].load(); }

int main()
{
    juce::ScopedJuceInitialiser_GUI init;
    KnightDrumProcessor p;
    p.prepareToPlay (48000, 256);
    p.apvts.getParameter ("tempo")->setValueNotifyingHost (p.apvts.getParameter ("tempo")->convertTo0to1 (120));

    printf ("opens on 1982/01:\n");
    CHECK (p.currentYear() == 1 && p.currentPresetIndex() == 1, "1982 preset 01");

    printf ("empty pattern refuses to play:\n");
    p.loadPreset (1, 0);
    p.apvts.getParameter ("tempo")->setValueNotifyingHost (p.apvts.getParameter ("tempo")->convertTo0to1 (120));
    p.togglePlay(); CHECK (! p.playing.load(), "INIT does not start (beep)");

    printf ("record with error correct 1/16:\n");
    p.setErrorCorrect (2);
    p.startRecord(); CHECK (p.recording.load() && p.playing.load(), "RECORD + PLAY/STOP starts recording");
    run (p, 0.01);
    // 120 bpm: 16th = 0.125 s. hit bass slightly late on beat 1 and 3 of bar 1
    p.triggerPad (kd::BASS, 2); run (p, 0.98);       // ~ beat 1
    p.triggerPad (kd::BASS, 2); run (p, 0.02);       // ~ beat 3 (t ~ 1.0 s)
    p.triggerPad (kd::SNARE, 1); run (p, 2.5);
    int before = hits (p, kd::CLICK);
    run (p, 1.0);
    CHECK (hits (p, kd::CLICK) > before, "record click running (8 per bar)");
    p.togglePlay(); CHECK (! p.recording.load() && ! p.playing.load(), "PLAY/STOP ends recording");
    juce::MemoryBlock st; p.getStateInformation (st);
    auto xml = juce::AudioProcessor::getXmlFromBinary (st.getData(), (int) st.getSize());
    auto* memx = xml->getChildByName ("PatternMemory");
    juce::String d = memx && memx->getChildElement (0) ? memx->getChildElement (0)->getStringAttribute ("d") : "";
    printf ("    pattern 1982/00 = %s\n", d.substring (0, 120).toRawUTF8());
    CHECK (d.contains ("|"), "hits stored in pattern memory");
    juce::StringArray ev; ev.addTokens (d.fromLastOccurrenceOf (";", false, false), "|", ""); ev.removeEmptyStrings();
    bool onGrid = true; for (auto& e : ev) if (e.getIntValue() % 48 != 0) onGrid = false;
    CHECK (ev.size() == 3 && onGrid, "3 hits, all corrected onto the 1/16 grid");

    printf ("playback plays each hit once per loop:\n");
    int b0 = hits (p, kd::BASS);
    p.togglePlay(); run (p, 7.9); p.togglePlay();          // just under 2 loops of 2 bars (4 s each @120)
    int played = hits (p, kd::BASS) - b0;
    CHECK (played == 4, ("bass played 4 times in ~2 loops (got " + juce::String (played) + ")").toRawUTF8());

    printf ("ERASE + drum:\n");
    p.eraseVoice (kd::SNARE);
    p.getStateInformation (st); xml = juce::AudioProcessor::getXmlFromBinary (st.getData(), (int) st.getSize());
    d = xml->getChildByName ("PatternMemory")->getChildElement (0)->getStringAttribute ("d");
    CHECK (! d.contains (",1,1,"), "snare erased");

    printf ("LENGTH (1 bar):\n");
    p.startLengthMode(); CHECK (p.lengthMode.load(), "RECORD + LENGTH enters length mode");
    run (p, 2.0); p.togglePlay(); run (p, 0.02);
    p.getStateInformation (st); xml = juce::AudioProcessor::getXmlFromBinary (st.getData(), (int) st.getSize());
    d = xml->getChildByName ("PatternMemory")->getChildElement (0)->getStringAttribute ("d");
    CHECK (d.startsWith ("L768;"), ("length now 1 bar (" + d.upToFirstOccurrenceOf (";", false, false) + ")").toRawUTF8());

    printf ("COPY onto itself doubles:\n");
    p.copyTo (0);
    p.getStateInformation (st); xml = juce::AudioProcessor::getXmlFromBinary (st.getData(), (int) st.getSize());
    d = xml->getChildByName ("PatternMemory")->getChildElement (0)->getStringAttribute ("d");
    CHECK (d.startsWith ("L1536;"), "doubled to 2 bars");

    printf ("AFTER timing:\n");
    p.setTimingAfter (3); run (p, 0.01);
    CHECK ((int) p.apvts.getRawParameterValue ("swing")->load() == 3, "whole pattern timing = D");

    printf ("SONG mode:\n");
    p.setSongMode (true); p.selectSong (11);
    p.songEnterStep (12); p.songEnterStep (13); p.songEnterStep (12); p.songEnd();
    CHECK (p.songLength() == 3, "3 steps entered");
    p.songMoveCursor (-1); p.songDeleteStep(); CHECK (p.songLength() == 2, "DELETE removes a step");
    p.songInsertStep (15); CHECK (p.songLength() == 3 && p.songStepPattern (2) == 15, "INSERT adds a step");
    p.togglePlay(); run (p, 4.5);
    CHECK (p.playingStep.load() >= 1, ("song advances (step " + juce::String (p.playingStep.load() + 1) + ")").toRawUTF8());
    p.togglePlay(); p.setSongMode (false);

    printf ("user presets:\n");
    p.loadPreset (2, 7);
    int slot = 98;
    p.deleteUserPreset (slot);
    CHECK (p.saveUserPreset (slot, "test groove"), "SAVE CURRENT");
    p.loadPreset (0, 3);
    CHECK (p.loadUserPreset (slot) && p.currentIsUser() && p.currentYear() == 2, "load back (year 1984 restored)");
    CHECK (p.currentName() == "TEST GROOVE", "name stored");
    CHECK (p.renameUserPreset (slot, "renamed"), "rename");
    CHECK (p.deleteUserPreset (slot), "delete");

    printf ("MIDI export:\n");
    p.loadPreset (1, 1);
    auto f = p.writeMidiFile();
    juce::MidiFile mf; juce::FileInputStream in (f); mf.readFrom (in);
    int notes = 0; for (auto* e : *mf.getTrack (0)) if (e->message.isNoteOn()) ++notes;
    CHECK (f.existsAsFile() && notes > 20, ("wrote " + f.getFileName() + " with " + juce::String (notes) + " notes").toRawUTF8());

    printf ("state round trip:\n");
    p.loadPreset (1, 0); p.startRecord(); run (p, 0.05); p.triggerPad (kd::CLAPS, 2); run (p, 0.3); p.togglePlay();
    p.getStateInformation (st);
    KnightDrumProcessor q; q.setStateInformation (st.getData(), (int) st.getSize());
    CHECK (q.patternEdited (1, 0) && q.currentPresetIndex() == 0, "edited pattern + selection restored");

    printf ("SYNC off stops cleanly:\n");
    p.loadPreset (1, 1); p.togglePlay(); run (p, 0.2);
    p.apvts.getParameter ("sync")->setValueNotifyingHost (1.0f); run (p, 0.05);
    p.apvts.getParameter ("sync")->setValueNotifyingHost (0.0f); run (p, 0.05);
    CHECK (! p.playing.load(), "stopped after SYNC off");


    printf ("sound PROMs:\n");
    {
        // every selectable chip, in every socket of every machine, burns to working audio
        int bad = 0, total = 0;
        for (int y = 0; y < 3; ++y)
            for (int v = 0; v < kd::kNumSlots; ++v)
                for (int c : kd::chipsForSlot (y, v))
                {
                    auto r = kd::ChipBuilder::build (c, y, v); ++total;
                    float pk = 0; bool finite = true;
                    for (float x : r.data) { pk = std::max (pk, std::abs (x)); finite = finite && std::isfinite (x); }
                    if (r.data.size() < 200 || pk < 0.3f || ! finite) { ++bad; printf ("    bad chip %s in %d/%d\n", kd::chipLibrary()[(size_t) c].id.c_str(), y, v); }
                }
        CHECK (bad == 0, ("all " + juce::String (total) + " chip/socket combinations play audio").toRawUTF8());

        auto render = [] (KnightDrumProcessor& pp, double sec) {
            juce::AudioBuffer<float> b (2, 256); juce::MidiBuffer m; double e = 0;
            for (int i = 0; i < (int) (sec * 48000 / 256); ++i) { m.clear(); pp.processBlock (b, m); e += b.getRMSLevel (0, 0, 256); }
            return e; };
        p.loadPreset (1, 1);
        p.resetAllChips (1);
        const float tuneBefore = p.apvts.getRawParameterValue ("tuneSnare")->load();
        const float lvlBefore = p.apvts.getRawParameterValue ("lvl1")->load();
        p.togglePlay(); run (p, 1.0);
        const int sn0 = hits (p, kd::SNARE);
        const int gated = kd::chipIndexById ("R_SNGATED");
        p.installChip (1, kd::SNARE, gated);                      // swap the snare chip while the pattern plays
        run (p, 2.0);
        CHECK (p.playing.load() && hits (p, kd::SNARE) > sn0, "pattern keeps playing snare hits after the swap");
        CHECK (p.installedChip (1, kd::SNARE) == gated && ! p.chipIsFactory (1, kd::SNARE), "gated snare installed in the 1982 snare slot");
        CHECK (p.apvts.getRawParameterValue ("tuneSnare")->load() == tuneBefore && p.apvts.getRawParameterValue ("lvl1")->load() == lvlBefore
               && p.currentPresetIndex() == 1, "pattern, tuning and mixer untouched");
        CHECK (p.chipIsFactory (1, kd::BASS) && p.chipIsFactory (1, kd::HIHAT), "other slots keep their chips");
        p.togglePlay(); run (p, 0.5);
        // pad hit plays the new chip: compare the snare alone on factory vs gated chip
        KnightDrumProcessor a, b2; a.prepareToPlay (48000, 256); b2.prepareToPlay (48000, 256);
        b2.installChip (1, kd::SNARE, gated);
        a.triggerPad (kd::SNARE, 2); b2.triggerPad (kd::SNARE, 2);
        juce::AudioBuffer<float> ba (2, 256), bb (2, 256); juce::MidiBuffer m; double diff = 0;
        for (int i = 0; i < 60; ++i) { a.processBlock (ba, m); b2.processBlock (bb, m); for (int k = 0; k < 256; ++k) diff += std::abs (ba.getSample (0, k) - bb.getSample (0, k)); }
        CHECK (diff > 1.0, "next pad hit plays the replacement sound");
        // MIDI note 38 also plays the slot
        {
            juce::AudioBuffer<float> bm (2, 256); juce::MidiBuffer mm; mm.addEvent (juce::MidiMessage::noteOn (10, 38, (juce::uint8) 120), 0);
            const int h0 = hits (b2, kd::SNARE); b2.processBlock (bm, mm);
            CHECK (hits (b2, kd::SNARE) == h0 + 1, "MIDI note plays the slot (with the new chip)");
        }
        // reopen the project
        juce::MemoryBlock ps; p.getStateInformation (ps);
        KnightDrumProcessor r2; r2.setStateInformation (ps.getData(), (int) ps.getSize());
        CHECK (r2.installedChip (1, kd::SNARE) == gated, "reopened project still has the gated snare chip");
        // user preset stores chips
        const int us = 98; p.deleteUserPreset (us);
        p.saveUserPreset (us, "chip test"); p.resetAllChips (1); p.loadUserPreset (us);
        CHECK (p.installedChip (1, kd::SNARE) == gated, "user preset restores its chips");
        p.deleteUserPreset (us);
        // reset to factory chip
        r2.resetChip (1, kd::SNARE);
        CHECK (r2.chipIsFactory (1, kd::SNARE) && r2.nonFactoryChips (1) == 0, "reset to factory chip restores the original snare");
        juce::MemoryBlock ps2; r2.getStateInformation (ps2);
        KnightDrumProcessor r3; r3.setStateInformation (ps2.getData(), (int) ps2.getSize());
        CHECK (r3.chipIsFactory (1, kd::SNARE), "factory chip saved back into the project");
        p.resetAllChips (1);
    }


    printf ("preset lengths + step sequencer:\n");
    {
        int cnt[4] = {}; bool run3 = false;
        for (int y = 0; y < 3; ++y)
            for (int i = 1; i <= 99; ++i)
            {
                const int s = kd::presetSteps (y, i);
                cnt[s == 16 ? 0 : s == 32 ? 1 : s == 64 ? 2 : 3]++;
                if (i >= 3 && s == kd::presetSteps (y, i - 1) && s == kd::presetSteps (y, i - 2)) run3 = true;
            }
        CHECK (cnt[0] == 72 && cnt[1] == 75 && cnt[2] == 75 && cnt[3] == 75 && ! run3, "a quarter each of 16/32/64/128 steps, mixed (no 3 in a row)");
        int y128 = -1, i128 = -1;
        for (int i = 1; i <= 99 && i128 < 0; ++i) if (kd::presetSteps (1, i) == 128) { y128 = 1; i128 = i; }
        p.loadPreset (y128, i128);
        CHECK (p.seqTotalSteps() == 128 && p.seqPages() == 8, "128-step preset spans 8 pages");
        bool late = false; for (int s = 96; s < 128; ++s) for (int v = 0; v < 16; ++v) if (p.seqStepLevel (v, s) >= 0) late = true;
        CHECK (late, "its last pages have hits (shown straight away in the sequencer)");
        for (int i = 1; i <= 99; ++i) if (kd::presetSteps (1, i) == 16) { p.loadPreset (1, i); break; }
        CHECK (p.seqTotalSteps() == 16, "16-step preset is one page");
        p.seqToggleStep (kd::CLAPS, 3, true);
        CHECK (p.seqStepLevel (kd::CLAPS, 3) == 2, "step 4 programmed with accent");
        p.seqToggleStep (kd::CLAPS, 3, false);
        CHECK (p.seqStepLevel (kd::CLAPS, 3) < 0, "tapping it again removes it");
        p.seqToggleStep (kd::BASS, 40, false);
        CHECK (p.seqTotalSteps() == 48 && p.seqStepLevel (kd::BASS, 40) == 1, "programming page 3 extends the pattern");
        const int b0 = hits (p, kd::BASS);
        p.togglePlay(); run (p, 6.0); p.togglePlay();
        CHECK (hits (p, kd::BASS) > b0, "programmed steps play");
    }


    printf ("1982 P01 showcase:\n");
    {
        p.loadPreset (1, 1);
        CHECK (juce::String (kd::kPresets[1][1].name) == "NEON BOULEVARD" && p.seqTotalSteps() == 64 && p.seqPages() == 4, "1982 P01 is NEON BOULEVARD, 64 steps / 4 pages");
        bool fill = p.seqStepLevel (kd::TOMLO, 63) >= 0 && p.seqStepLevel (kd::CRASH, 0) >= 0;
        CHECK (fill, "crash at the top, tom run at the end");
        const int b0 = hits (p, kd::CABASA);
        p.togglePlay(); run (p, 3.0); p.togglePlay();
        CHECK (hits (p, kd::CABASA) > b0 + 10, "it plays");
    }


    printf ("individual outputs + panning:\n");
    {
        int spread = 0;
        for (int i = 1; i <= 99; ++i) { const auto& pr = kd::kPresets[1][i]; if (std::abs (pr.pan[kd::TOMHI] - pr.pan[kd::TOMLO]) > 0.4f) ++spread; }
        CHECK (spread > 90 && std::abs (kd::kPresets[1][5].pan[kd::BASS]) < 0.05f, "toms spread across the stereo field, bass centred");
        KnightDrumProcessor q;
        auto lay = q.getBusesLayout();
        CHECK (lay.outputBuses.size() == 16, "16 stereo outputs (master + 15 sounds)");
        lay.outputBuses.getReference (2) = juce::AudioChannelSet::stereo();     // DAW switches on the Snare output
        CHECK (q.setBusesLayout (lay), "DAW can enable the Snare output");
        q.prepareToPlay (48000, 256);
        const int nch = q.getTotalNumOutputChannels();
        auto renderSnare = [&] (double& mainE, double& auxE) {
            juce::AudioBuffer<float> b (nch, 256); juce::MidiBuffer m; mainE = auxE = 0;
            q.triggerPad (kd::SNARE, 2);
            for (int k = 0; k < 40; ++k)
            {
                b.clear(); q.processBlock (b, m);
                auto mb = q.getBusBuffer (b, false, 0); auto ab = q.getBusBuffer (b, false, 2);
                mainE += mb.getRMSLevel (0, 0, 256) + mb.getRMSLevel (1, 0, 256);
                if (ab.getNumChannels() == 2) auxE += ab.getRMSLevel (0, 0, 256) + ab.getRMSLevel (1, 0, 256);
            }
        };
        double me, ae;
        renderSnare (me, ae);
        CHECK (me > 0.5 && ae < 1e-4, "MASTER: snare plays on the master only");
        q.apvts.getParameter (KnightDrumProcessor::outID (kd::SNARE))->setValueNotifyingHost (1.0f);
        renderSnare (me, ae);
        CHECK (ae > 0.5 && me < 0.05 && q.outputLive (kd::SNARE), "OWN OUTPUT: snare moves to Out 5/6, gone from the master");
        q.apvts.getParameter (KnightDrumProcessor::outID (kd::BASS))->setValueNotifyingHost (1.0f);
        CHECK (q.outputRouted (kd::BASS), "bass set to own output");
        {
            juce::AudioBuffer<float> b (nch, 256); juce::MidiBuffer m; double mainE = 0;
            q.triggerPad (kd::BASS, 2);
            for (int k = 0; k < 40; ++k) { b.clear(); q.processBlock (b, m); mainE += q.getBusBuffer (b, false, 0).getRMSLevel (0, 0, 256); }
            CHECK (mainE > 0.3 && ! q.outputLive (kd::BASS), "output switched off in the DAW: bass stays on the master (never silent)");
        }
        q.setAllOutputs (false);
        CHECK (! q.outputRouted (kd::SNARE) && ! q.outputRouted (kd::BASS), "ALL TO MASTER");
        q.setAllOutputs (true);
        juce::MemoryBlock st; q.getStateInformation (st);
        KnightDrumProcessor q2; q2.setStateInformation (st.getData(), (int) st.getSize());
        CHECK (q2.outputRouted (kd::CLAPS), "routing saved with the project");
        q.loadPreset (1, 7);
        CHECK (q.outputRouted (kd::CLAPS), "changing preset keeps the routing");
    }


    printf ("STEP RECORD (RECORD + EXT SYNC):\n");
    {
        p.loadPreset (1, 0);                                   // 00 INIT, empty
        p.apvts.getParameter ("quant")->setValueNotifyingHost (p.apvts.getParameter ("quant")->convertTo0to1 (2.0f));   // 1/16
        { juce::AudioBuffer<float> b (2, 256); juce::MidiBuffer m; p.processBlock (b, m); }
        p.startStepRecord();
        CHECK (p.stepRec.load() && p.stepRecStep() == 1, "step record starts on step 1");
        p.stepRecHit (kd::BASS, 2, false);                     // step 1: bass
        p.stepRecRest(); p.stepRecRest(); p.stepRecRest();     // steps 2-4 rests
        p.stepRecHit (kd::BASS, 2, false);                     // step 5: bass
        CHECK (p.stepRecStep() == 6, "cursor moved: hit, 3 rests, hit = step 6");
        CHECK (p.seqStepLevel (kd::BASS, 0) == 2 && p.seqStepLevel (kd::BASS, 4) == 2 && p.seqStepLevel (kd::BASS, 1) < 0, "bass on steps 1 and 5, rests empty");
        for (int i = 0; i < p.stepRecSteps() - 5; ++i) p.stepRecRest();   // wrap around for the next sound
        CHECK (p.stepRecStep() == 1, "cursor wraps to step 1 for the next sound");
        p.stepRecRest(); p.stepRecRest(); p.stepRecRest(); p.stepRecRest();
        p.stepRecHit (kd::SNARE, 1, false);
        CHECK (p.seqStepLevel (kd::SNARE, 4) == 1 && p.seqStepLevel (kd::BASS, 4) == 2, "snare added on step 5 next to the bass");
        p.stopStepRecord();
        const int h0 = hits (p, kd::BASS);
        p.togglePlay(); run (p, 2.0); p.togglePlay();
        CHECK (! p.stepRec.load() && hits (p, kd::BASS) > h0, "the stepped beat plays");
    }


    printf ("ERASE + PLAY/STOP:\n");
    {
        p.loadPreset (1, 3);
        const int len0 = p.seqTotalSteps();
        bool any = false; for (int s = 0; s < 16; ++s) for (int v = 0; v < 16; ++v) any = any || p.seqStepLevel (v, s) >= 0;
        p.eraseCurrent();
        bool left = false; for (int s = 0; s < 128; ++s) for (int v = 0; v < 16; ++v) left = left || p.seqStepLevel (v, s) >= 0;
        CHECK (any && ! left && p.seqTotalSteps() == len0, "clears the current pattern (01-09 too), keeps its length");
        p.restoreFactory();
    }


    printf ("STEP RECORD backbeat (snare on 2 and 4 with rests):\n");
    {
        p.loadPreset (1, 0); p.eraseCurrent();
        p.startStepRecord();
        for (int i = 0; i < 4; ++i) p.stepRecRest();
        p.stepRecHit (kd::SNARE, 2, false);
        for (int i = 0; i < 7; ++i) p.stepRecRest();
        p.stepRecHit (kd::SNARE, 2, false);
        p.stopStepRecord();
        juce::String where; int n = 0;
        for (int s = 0; s < p.seqTotalSteps(); ++s) if (p.seqStepLevel (kd::SNARE, s) >= 0) { where << (s + 1) << " "; ++n; }
        printf ("    snare on steps: %s\n", where.toRawUTF8());
        CHECK (n == 2 && p.seqStepLevel (kd::SNARE, 4) >= 0 && p.seqStepLevel (kd::SNARE, 12) >= 0, "snare only on steps 5 and 13");
        run (p, 0.3);                                         // the step-record auditions sound now (as in the plugin)
        const int h0 = hits (p, kd::SNARE);
        const double bpm = p.apvts.getRawParameterValue ("tempo")->load();
        p.togglePlay(); run (p, 4 * 60.0 / bpm - 0.01); p.togglePlay();      // exactly one bar
        printf ("    snare hits in one bar of playback: %d\n", hits (p, kd::SNARE) - h0);
        CHECK (hits (p, kd::SNARE) - h0 == 2, "plays 2 snares per bar (beats 2 and 4), not every beat");
    }


    printf ("INIT lengths:\n");
    {
        p.loadPreset (0, 0); const int a = p.seqTotalSteps();
        p.loadPreset (1, 0); const int b = p.seqTotalSteps();
        p.loadPreset (2, 0); const int c = p.seqTotalSteps();
        printf ("    1980 %d  1982 %d  1984 %d\n", a, b, c);
        CHECK (a == 16 && b == 32 && c == 64, "00 INIT = 16 steps (1980), 32 (1982), 64 (1984)");
        p.loadPreset (1, 1);
    }

    printf ("\n%s (%d failures)\n", fails ? "FAILED" : "ALL PASSED", fails);
    return fails ? 1 : 0;
}
