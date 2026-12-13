#pragma once

#include <juce_audio_devices/juce_audio_devices.h>
#include <array>
#include <atomic>
#include <cstdint>
#include <memory>

namespace Melodify
{

/**
 * @brief Virtual MIDI output for the standalone build.
 *
 * Creates a CoreMIDI virtual output port ("Melodify MIDI Out") that other
 * apps can connect to. The audio thread only ever writes short messages into
 * a lock-free FIFO; a dedicated drain thread performs the actual (possibly
 * blocking/allocation-prone) MidiOutput calls. No MidiOutput call is ever made
 * on the audio thread.
 */
class StandaloneMidiSink final : private juce::Thread
{
public:
    explicit StandaloneMidiSink(const juce::String& deviceName);
    ~StandaloneMidiSink() override;

    [[nodiscard]] bool isOpen() const noexcept { return output != nullptr; }

    // --- Audio thread: lock-free, non-allocating ---
    void pushNoteOn(int channel, int note, int velocity) noexcept;
    void pushNoteOff(int channel, int note) noexcept;
    void pushControlChange(int channel, int ccNumber, int value) noexcept;
    void pushPitchBend(int channel, int value14Bit) noexcept;

    // --- Control threads only ---
    // Ask the drain thread to send note-off (if note >= 0) plus All Notes Off
    // on every channel. Safe to call from any non-audio thread.
    void requestFlush(int note, int channel) noexcept;

    // Synchronously send note-off + All Notes Off. Call from the message thread
    // once audio processing has stopped (destructor / quit).
    void flushNow(int note, int channel);

private:
    struct Event
    {
        std::uint8_t size = 0;
        std::uint8_t data[3] {};
    };

    void run() override;
    void drain();
    void push3Bytes(std::uint8_t b0, std::uint8_t b1, std::uint8_t b2) noexcept;
    void sendFlush(int note, int channel);
    void sendRaw(const std::uint8_t* data, int size);

    static constexpr int capacity = 4096;

    juce::AbstractFifo fifo { capacity };
    std::array<Event, capacity> ring {};

    std::unique_ptr<juce::MidiOutput> output;
    juce::CriticalSection sendLock;

    std::atomic<bool> flushRequested { false };
    std::atomic<int> flushNote { -1 };
    std::atomic<int> flushChannel { 1 };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(StandaloneMidiSink)
};

} // namespace Melodify
