#include "ToneLabRender.h"
#include "BYOD.h"
#include "state/presets/PresetManager.h"
#include "processors/chain/ProcessorChainStateHelper.h"
#include <cmath>

ToneLabRender::ToneLabRender()
{
    commandOption = "--render-preset";
    argumentDescription = "--render-preset --input=DI.wav --preset=effect.chowpreset --output=render.wav";
    shortDescription = "Render local WAV through the real Guitar Tone Lab DSP";
    longDescription = "Offline only; never accesses a network or modifies source audio.";
    command = [] (const ArgumentList& args) { render (args); };
}

void ToneLabRender::render (const ArgumentList& args)
{
    const auto input = args.getExistingFileForOption ("--input");
    const auto presetFile = args.getExistingFileForOption ("--preset");
    const auto output = args.getFileForOption ("--output");
    if (! input.hasFileExtension ("wav") || ! output.hasFileExtension ("wav")
        || output == input || output == presetFile || output.exists())
        ConsoleApplication::fail ("Use a local WAV input and a fresh separate WAV output.");
    if (presetFile.getSize() > 4 * 1024 * 1024)
        ConsoleApplication::fail ("Preset exceeds the local safety limit.");
    std::unique_ptr<XmlElement> xml = XmlDocument::parse (presetFile);
    if (xml == nullptr || ! xml->hasTagName ("Preset"))
        ConsoleApplication::fail ("Invalid preset.");
    const auto* state = xml->getChildByName ("proc_chain");
    BYOD plugin;
    if (! ProcessorChainStateHelper::validateProcChainState (state, plugin.getProcChain().getProcStore()))
        ConsoleApplication::fail ("Preset includes an unknown or unavailable effect.");
    constexpr int block = 128;
    WavAudioFormat wav;
    std::unique_ptr<AudioFormatReader> reader (wav.createReaderFor (input.createInputStream().release(), true));
    if (reader == nullptr || reader->lengthInSamples < 1
        || reader->numChannels < 1 || reader->numChannels > 2
        || reader->sampleRate < 22050.0 || reader->sampleRate > 192000.0
        || reader->lengthInSamples > int64 (reader->sampleRate * 120.0))
        ConsoleApplication::fail ("Supported local WAV: mono/stereo, 22.05–192 kHz, up to 120 seconds.");
    // Use the same preset loading, routing, and processors as VST3/standalone.
    auto& manager = static_cast<PresetManager&> (plugin.getPresetManager());
    manager.loadPresetState (state);
    MessageManager::getInstance()->runDispatchLoopUntil (100);
    const auto loaded = manager.savePresetState();
    int expected = 0, found = 0;
    for (auto* child : state->getChildIterator())
        if (child->getTagName() != "Input" && child->getTagName() != "Output")
            ++expected;
    for (auto* child : loaded->getChildIterator())
        if (child->getTagName() != "Input" && child->getTagName() != "Output")
            ++found;
    if (expected != found)
        ConsoleApplication::fail ("Preset graph did not load completely.");
    // Stereo output is intentional for stereo modulation/reverb, mono input is copied to both channels.
    plugin.prepareToPlay (reader->sampleRate, block);
    auto stream = output.createOutputStream();
    if (stream == nullptr || ! stream->openedOk())
        ConsoleApplication::fail ("Cannot create output.");
    std::unique_ptr<AudioFormatWriter> writer (wav.createWriterFor (stream.get(), reader->sampleRate, 2, 32, {}, 0));
    if (writer == nullptr)
        ConsoleApplication::fail ("Cannot create WAV writer.");
    stream.release();
    AudioBuffer<float> audio (2, block);
    MidiBuffer midi;
    double sumSquares = 0.0, peak = 0.0;
    int64 samples = 0, clipped = 0;
    for (int64 offset = 0; offset < reader->lengthInSamples; offset += block)
    {
        audio.clear();
        const int n = (int) jmin (int64 (block), reader->lengthInSamples - offset);
        if (! reader->read (&audio, 0, n, offset, true, reader->numChannels == 2))
            ConsoleApplication::fail ("WAV read failed.");
        if (reader->numChannels == 1)
            audio.copyFrom (1, 0, audio, 0, 0, block);
        midi.clear();
        plugin.processBlock (audio, midi);
        for (int ch=0; ch<2; ++ch)
            for (int i=0; i<n; ++i)
            {
                const double x=audio.getSample (ch, i);
                if (! std::isfinite (x)) ConsoleApplication::fail ("Invalid numeric output.");
                peak=jmax (peak, std::abs (x));
                sumSquares += x*x;
                clipped += std::abs (x) >= 1.0;
                ++samples;
            }
        if (! writer->writeFromAudioSampleBuffer (audio, 0, n))
            ConsoleApplication::fail ("WAV write failed.");
    }
    writer.reset();
    plugin.releaseResources();
    std::cout << "TONE_LAB_RESULT {\"peak\":" << peak
              << ",\"rms\":" << std::sqrt (sumSquares / double (samples))
              << ",\"clipped_samples\":" << clipped
              << ",\"latency_samples\":" << plugin.getLatencySamples()
              << ",\"frames\":" << reader->lengthInSamples << "}" << std::endl;
}
