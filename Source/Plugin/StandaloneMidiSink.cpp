#include "StandaloneMidiSink.h"

namespace Melodify
{

StandaloneMidiSink::StandaloneMidiSink(const juce::String& deviceName)
    : juce::Thread("Melodify MIDI Out")
{
    output = juce::MidiOutput::createNewDevice(deviceName);

    if (output != nullptr)
    {
        // Drain thread does the real MidiOutput work, off the audio thread.
        startThread(juce::Thread::Priority::high);
    }
}

StandaloneMidiSink::~StandaloneMidiSink()
{
    // Quit: release anything still held, then stop the drain thread.
    flushNow(flushNote.load(), flushChannel.load());

    signalThreadShouldExit();
    stopThread(1000);
    output.reset();
}

void StandaloneMidiSink::push3Bytes(std::uint8_t b0, std::uint8_t b1, std::uint8_t b2) noexcept
{
    int start1 = 0, size1 = 0, start2 = 0, size2 = 0;
    fifo.prepareToWrite(1, start1, size1, start2, size2);

    Event* slot = nullptr;
    if (size1 > 0)      slot = &ring[static_cast<size_t>(start1)];
    else if (size2 > 0) slot = &ring[static_cast<size_t>(start2)];

    if (slot == nullptr)
        return; // FIFO full: drop rather than block the audio thread.

    slot->size = 3;
    slot->data[0] = b0;
    slot->data[1] = b1;
    slot->data[2] = b2;

    fifo.finishedWrite(1);
}

void StandaloneMidiSink::pushNoteOn(int channel, int note, int velocity) noexcept
{
    const auto status = static_cast<std::uint8_t>(0x90 | ((channel - 1) & 0x0f));
    push3Bytes(status,
               static_cast<std::uint8_t>(note & 0x7f),
               static_cast<std::uint8_t>(velocity & 0x7f));
}

void StandaloneMidiSink::pushNoteOff(int channel, int note) noexcept
{
    const auto status = static_cast<std::uint8_t>(0x80 | ((channel - 1) & 0x0f));
    push3Bytes(status, static_cast<std::uint8_t>(note & 0x7f), 0);
}

void StandaloneMidiSink::pushControlChange(int channel, int ccNumber, int value) noexcept
{
    const auto status = static_cast<std::uint8_t>(0xB0 | ((channel - 1) & 0x0f));
    push3Bytes(status,
               static_cast<std::uint8_t>(ccNumber & 0x7f),
               static_cast<std::uint8_t>(value & 0x7f));
}

void StandaloneMidiSink::pushPitchBend(int channel, int value14Bit) noexcept
{
    const auto status = static_cast<std::uint8_t>(0xE0 | ((channel - 1) & 0x0f));
    const int clamped = value14Bit < 0 ? 0 : (value14Bit > 16383 ? 16383 : value14Bit);
    push3Bytes(status,
               static_cast<std::uint8_t>(clamped & 0x7f),
               static_cast<std::uint8_t>((clamped >> 7) & 0x7f));
}

void StandaloneMidiSink::requestFlush(int note, int channel) noexcept
{
    flushNote.store(note);
    flushChannel.store(channel);
    flushRequested.store(true);
}

void StandaloneMidiSink::flushNow(int note, int channel)
{
    sendFlush(note, channel);
}

void StandaloneMidiSink::run()
{
    while (!threadShouldExit())
    {
        if (flushRequested.exchange(false))
            sendFlush(flushNote.load(), flushChannel.load());

        drain();

        wait(1.0);
    }

    drain();
}

void StandaloneMidiSink::drain()
{
    int start1 = 0, size1 = 0, start2 = 0, size2 = 0;
    fifo.prepareToRead(fifo.getNumReady(), start1, size1, start2, size2);

    for (int i = 0; i < size1; ++i)
    {
        const auto& e = ring[static_cast<size_t>(start1 + i)];
        sendRaw(e.data, e.size);
    }
    for (int i = 0; i < size2; ++i)
    {
        const auto& e = ring[static_cast<size_t>(start2 + i)];
        sendRaw(e.data, e.size);
    }

    fifo.finishedRead(size1 + size2);
}

void StandaloneMidiSink::sendFlush(int note, int channel)
{
    const juce::ScopedLock lock(sendLock);

    if (output == nullptr)
        return;

    if (note >= 0 && note <= 127)
    {
        const auto status = static_cast<std::uint8_t>(0x80 | ((channel - 1) & 0x0f));
        const std::uint8_t off[3] = { status,
                                      static_cast<std::uint8_t>(note & 0x7f),
                                      0 };
        output->sendMessageNow(juce::MidiMessage(off, 3, 0.0));
    }

    // All Notes Off (CC 123) on every channel, so nothing is left hanging even
    // if our per-note bookkeeping missed something.
    for (int ch = 1; ch <= 16; ++ch)
    {
        const std::uint8_t cc[3] = { static_cast<std::uint8_t>(0xb0 | (ch - 1)), 123, 0 };
        output->sendMessageNow(juce::MidiMessage(cc, 3, 0.0));
    }
}

void StandaloneMidiSink::sendRaw(const std::uint8_t* data, int size)
{
    const juce::ScopedLock lock(sendLock);

    if (output != nullptr)
        output->sendMessageNow(juce::MidiMessage(data, size, 0.0));
}

} // namespace Melodify
