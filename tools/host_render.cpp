// Test host: loads KnightDrum.vst3, follows a fake DAW transport (SYNC on) and renders presets to WAV.
#include <JuceHeader.h>
struct FakeHead : juce::AudioPlayHead {
    double ppq = 0, bpm = 120; bool playing = true;
    juce::Optional<PositionInfo> getPosition() const override {
        PositionInfo p; p.setBpm (bpm); p.setPpqPosition (ppq); p.setIsPlaying (playing); return p;
    }
};
int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI init;
    juce::String path = argv[1], outDir = argv[2];
    juce::VST3PluginFormat fmt; juce::OwnedArray<juce::PluginDescription> found;
    fmt.findAllTypesForFile (found, path);
    if (found.isEmpty()) { printf ("no plugin\n"); return 1; }
    juce::String err;
    auto inst = fmt.createInstanceFromDescription (*found[0], 48000.0, 512, err);
    if (! inst) { printf ("load failed %s\n", err.toRawUTF8()); return 1; }
    FakeHead head; inst->setPlayHead (&head);
    inst->setPlayConfigDetails (0, 2, 48000.0, 512);
    for (int a = 3; a < argc; ++a)
    {
        int prog = juce::String (argv[a]).getIntValue();
        inst->setCurrentProgram (prog);
        for (int i = 0; i < 20; ++i) juce::MessageManager::getInstance()->runDispatchLoopUntil (5);
        auto params = inst->getParameters();
        float tempo = 120;
        for (auto* p : params) {
            if (p->getName (64) == "Sync") p->setValue (1.0f);
            if (p->getName (64) == "Tempo") tempo = 30.0f + p->getValue() * 220.0f;
        }
        head.bpm = std::round (tempo); head.ppq = 0; head.playing = true;
        inst->prepareToPlay (48000.0, 512);
        const int bars = std::getenv ("KD_BARS") ? std::atoi (std::getenv ("KD_BARS")) : 4; const int total = (int) (48000.0 * 60.0 / head.bpm * 4 * bars);
        juce::AudioBuffer<float> out (2, total), buf (2, 512);
        juce::MidiBuffer midi; int midiNotes = 0;
        for (int pos = 0; pos < total; pos += 512) {
            int n = juce::jmin (512, total - pos);
            buf.setSize (2, n, false, false, true); buf.clear(); midi.clear();
            inst->processBlock (buf, midi);
            for (const auto m : midi) if (m.getMessage().isNoteOn()) ++midiNotes;
            for (int c = 0; c < 2; ++c) out.copyFrom (c, pos, buf, c, 0, n);
            head.ppq += n * head.bpm / 60.0 / 48000.0;
        }
        juce::String name = inst->getProgramName (prog).replaceCharacter (' ', '_');
        juce::File f (outDir + "/" + name + ".wav"); f.deleteFile();
        juce::WavAudioFormat wav;
        std::unique_ptr<juce::AudioFormatWriter> w (wav.createWriterFor (new juce::FileOutputStream (f), 48000.0, 2, 24, {}, 0));
        w->writeFromAudioSampleBuffer (out, 0, total);
        printf ("%-34s bpm %5.1f peak %.3f rms %.3f midiNotes %d\n", name.toRawUTF8(), head.bpm, out.getMagnitude (0, total), out.getRMSLevel (0, 0, total), midiNotes);
        inst->releaseResources();
    }
    return 0;
}
