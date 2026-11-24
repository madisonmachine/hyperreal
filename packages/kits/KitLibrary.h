#pragma once

#include "PortableKit.h"
#include <vector>

namespace hyperreal
{
class KitLibrary final
{
public:
    enum class Area { factory, user };
    struct Entry
    {
        Area area;
        juce::String id;
        juce::String name;
        juce::int64 modifiedMilliseconds = 0;
    };

    KitLibrary();
    KitLibrary (juce::File factoryDirectory, juce::File userDirectory);
    const juce::File& getFactoryDirectory() const noexcept { return factory; }
    const juce::File& getUserDirectory() const noexcept { return user; }
    std::vector<Entry> list() const;
    bool saveNew (const juce::MemoryBlock& state, const juce::String& name,
                  juce::String& newId, juce::String& error) const;
    bool saveExisting (const juce::MemoryBlock& state, const juce::String& id,
                       juce::String& error, const juce::String& expectedRevision = {}) const;
    juce::String revision (Area area, const juce::String& id) const;
    bool importFile (const juce::File& source,
                     juce::AudioProcessorValueTreeState& parameters,
                     juce::String& newId, juce::String& error) const;
    bool exportFile (Area area, const juce::String& id, const juce::File& destination,
                     juce::AudioProcessorValueTreeState& parameters,
                     juce::String& error) const;
    bool relinkMissing (Area area, const juce::String& id, const juce::File& candidate,
                        juce::AudioProcessorValueTreeState& parameters,
                        juce::String& newId, juce::String& error) const;
    bool searchMissing (Area area, const juce::String& id, const juce::File& folder,
                        juce::AudioProcessorValueTreeState& parameters,
                        std::atomic_bool& cancelled,
                        juce::String& newId, juce::String& error) const;
    PortableKit::LoadResult load (Area area, const juce::String& id,
                                  juce::AudioProcessorValueTreeState& parameters) const;
    bool rename (const juce::String& id, const juce::String& name,
                 juce::AudioProcessorValueTreeState& parameters, juce::String& error) const;
    bool remove (const juce::String& id, juce::String& error) const;

private:
    static bool validId (const juce::String& id);
    juce::File path (Area area, const juce::String& id) const;
    juce::File factory;
    juce::File user;
};
}
