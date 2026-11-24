#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_cryptography/juce_cryptography.h>
#include <atomic>

namespace hyperreal
{
class PortableKit final
{
public:
    struct LoadResult
    {
        juce::MemoryBlock hostState;
        juce::String error;
        juce::String missingPath;
        juce::String expectedContentId;
        int missingPad = -1;
        bool succeeded() const noexcept { return error.isEmpty(); }
    };

    // These operations perform disk I/O and must never be called from processBlock.
    static bool save (const juce::MemoryBlock& hostState, const juce::File& destination,
                      const juce::String& name, juce::String& error);
    static LoadResult load (const juce::File& source,
                            juce::AudioProcessorValueTreeState& parameterTemplate);
    static bool relinkMissing (const juce::File& source, const juce::File& candidate,
                               const juce::File& destination,
                               juce::AudioProcessorValueTreeState& parameterTemplate,
                               juce::String& error, bool allowPartial = false,
                               const std::atomic_bool* cancelled = nullptr);
    static bool searchMissing (const juce::File& source, const juce::File& folder,
                               const juce::File& destination,
                               juce::AudioProcessorValueTreeState& parameterTemplate,
                               std::atomic_bool& cancelled, juce::String& error);
    static juce::String inspectName (const juce::File& source);
};
}
