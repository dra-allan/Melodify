#pragma once

#include <memory>
#include <vector>
#include <cstdint>
#include "Events/PitchFrame.h"
#include "Events/AudioFrameMetadata.h"
#include "Events/EngineConfiguration.h"

namespace Melodify
{

/**
 * @brief Abstract pitch detector interface.
 *
 * All implementations must be real-time safe:
 * - No memory allocation in process()
 * - No locking
 * - Deterministic execution time
 */
class PitchDetector
{
public:
    virtual ~PitchDetector() = default;

    /**
     * @brief Initialize the detector with configuration.
     * @param config Engine configuration (sample rate, pitch range, etc.)
     * @return true on success, false on failure
     */
    virtual bool prepare(const EngineConfiguration& config) = 0;

    /**
     * @brief Process a single audio frame and produce a pitch estimate.
     *
     * Must be safe to call from the real-time audio thread.
     * No allocation, no locks, bounded execution time.
     *
     * @param input Audio buffer (mono, numSamples long)
     * @param numSamples Number of samples in the frame
     * @param metadata Frame metadata (sample rate, timing, signal quality)
     * @param[out] outFrame Filled with pitch analysis results
     * @return true if a pitch was detected, false otherwise
     */
    virtual bool process(const float* input, int numSamples,
                         const AudioFrameMetadata& metadata,
                         PitchFrame& outFrame) = 0;

    /**
     * @brief Reset internal state (e.g., between voices or on parameter change).
     */
    virtual void reset() = 0;

    /**
     * @brief Get the algorithm name/identifier.
     */
    virtual const char* getName() const noexcept = 0;

    /**
     * @brief Check if the detector is prepared and ready.
     */
    virtual bool isPrepared() const noexcept = 0;
};

/**
 * @brief Factory function to create pitch detectors by name.
 *
 * Supported types:
 * - "yin"        : YIN time-domain periodicity detector
 * - "mcleod"     : McLeod Pitch Method (autocorrelation-based)
 * - "hybrid"     : YIN + spectral refinement (future)
 *
 * @param type Detector type string
 * @return Unique pointer to detector, or nullptr if type unknown
 */
std::unique_ptr<PitchDetector> createPitchDetector(const std::string& type);

} // namespace Melodify