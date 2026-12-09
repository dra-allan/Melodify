// Offscreen renderer for design review: builds the real editor with the real
// processor and writes a 2x PNG, so screenshots never include host chrome.
// Usage: MelodifySnapshot out.png [--live]

#include <juce_gui_basics/juce_gui_basics.h>
#include <juce_audio_processors/juce_audio_processors.h>

#include "MelodifyAudioProcessor.h"
#include "MelodifyAudioProcessorEditor.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>

int main(int argc, char** argv)
{
    if (argc < 2)
    {
        std::fprintf(stderr, "usage: MelodifySnapshot out.png [--live]\n");
        return 1;
    }

    const juce::File output = juce::File::getCurrentWorkingDirectory()
                                  .getChildFile(juce::String(argv[1]));
    const bool live = argc > 2 && juce::String(argv[2]) == "--live";

    juce::ScopedJuceInitialiser_GUI gui;

    Melodify::MelodifyAudioProcessor processor;
    processor.prepareToPlay(48000.0, 512);

    if (live)
    {
        juce::AudioBuffer<float> buffer(2, 512);
        juce::MidiBuffer midi;
        double phase = 0.0;
        const double inc = juce::MathConstants<double>::twoPi * 220.0 / 48000.0;

        for (int block = 0; block < 200; ++block)
        {
            buffer.clear();
            for (int i = 0; i < buffer.getNumSamples(); ++i)
            {
                const auto s = 0.26f * static_cast<float>(std::sin(phase))
                             + 0.003f * static_cast<float>(std::sin(phase * 5.7));
                phase += inc;
                buffer.setSample(0, i, s);
                buffer.setSample(1, i, s);
            }
            processor.processBlock(buffer, midi);
        }
    }

    std::unique_ptr<juce::AudioProcessorEditor> editor(processor.createEditor());
    editor->setSize(980, 620);

    if (auto* mel = dynamic_cast<Melodify::MelodifyAudioProcessorEditor*>(editor.get()))
        mel->refreshState();

    const auto image = editor->createComponentSnapshot(editor->getLocalBounds(), true, 2.0f);

    output.deleteFile();
    if (auto stream = output.createOutputStream())
    {
        juce::PNGImageFormat png;
        if (png.writeImageToStream(image, *stream))
        {
            stream->flush();
            stream.reset();

            std::printf("wrote %s (%d x %d)\n",
                        output.getFullPathName().toRawUTF8(),
                        image.getWidth(), image.getHeight());
            std::fflush(stdout);
            // The tool links the plugin's shared code as a static library for a
            // one-shot render; skip global destructors (duplicate JUCE module
            // copies can race during teardown) now that the PNG is on disk.
            std::_Exit(0);
        }
    }

    std::fprintf(stderr, "could not write %s\n", output.getFullPathName().toRawUTF8());
    std::fflush(stderr);
    std::_Exit(1);
}
