#pragma once

/**
 * @file MelodifyCore.h
 * @brief Umbrella header for the MelodifyCore static library.
 *
 * Include this single header to access all core event types, the pitch
 * detection interface, and the note state machine.
 *
 * MelodifyCore is deliberately independent of JUCE and any UI framework:
 * it is plain C++23 suitable for the shared engine used by both the
 * standalone application and the DAW plugins.
 */

// --- Event / data model ---
#include "Events/PitchFrame.h"
#include "Events/NoteEvent.h"
#include "Events/ExpressionFrame.h"
#include "Events/MelodifyMidiEvent.h"
#include "Events/AudioFrameMetadata.h"
#include "Events/EngineConfiguration.h"

// --- Pitch intelligence ---
#include "Pitch/PitchDetector.h"
#include "Pitch/YinDetector.h"

// --- Note generation ---
#include "Notes/NoteStateMachine.h"

// --- Streaming pipeline ---
#include "Streaming/StreamingPitchPipeline.h"

namespace Melodify
{

/// Library version for runtime/diagnostic reporting.
inline constexpr const char* MelodifyCoreVersion = "0.1.0";

/// Source engine identifiers used by events.
enum class EngineId : int
{
    Live   = 0,  ///< Real-time vocal engine (Melodify Live)
    Studio = 1   ///< Offline transcription engine (Melodify Studio / NeuralNote)
};

} // namespace Melodify