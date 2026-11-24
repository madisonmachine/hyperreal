#include "KitLibrary.h"

namespace hyperreal
{
KitLibrary::KitLibrary()
    : KitLibrary (
          juce::File::getSpecialLocation (juce::File::commonApplicationDataDirectory)
              .getChildFile ("HYPERREAL").getChildFile ("Factory Kits"),
          juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory)
              .getChildFile ("HYPERREAL").getChildFile ("My Kits"))
{}

KitLibrary::KitLibrary (juce::File factoryDirectory, juce::File userDirectory)
    : factory (std::move (factoryDirectory)), user (std::move (userDirectory))
{}

bool KitLibrary::validId (const juce::String& id)
{
    if (id.isEmpty() || id.length() > 64)
        return false;
    for (const auto character : id)
        if (! ((character >= 'a' && character <= 'z')
               || (character >= 'A' && character <= 'Z')
               || (character >= '0' && character <= '9')
               || character == '-' || character == '_'))
            return false;
    return true;
}

juce::File KitLibrary::path (Area area, const juce::String& id) const
{
    return (area == Area::factory ? factory : user).getChildFile (id + ".hrkit");
}

std::vector<KitLibrary::Entry> KitLibrary::list() const
{
    std::vector<Entry> entries;
    for (const auto area : { Area::factory, Area::user })
    {
        const auto& directory = area == Area::factory ? factory : user;
        if (! directory.isDirectory())
            continue;
        juce::Array<juce::File> files;
        directory.findChildFiles (files, juce::File::findFiles, false, "*.hrkit");
        for (const auto& file : files)
        {
            const auto id = file.getFileNameWithoutExtension();
            if (! validId (id) || file.isSymbolicLink())
                continue;
            const auto name = PortableKit::inspectName (file);
            if (name.isNotEmpty())
                entries.push_back ({ area, id, name,
                                     file.getLastModificationTime().toMilliseconds() });
        }
    }
    return entries;
}

bool KitLibrary::saveNew (const juce::MemoryBlock& state, const juce::String& name,
                          juce::String& newId, juce::String& error) const
{
    newId.clear();
    if (! user.createDirectory())
    {
        error = "Could not create the My Kits folder.";
        return false;
    }
    for (int attempt = 0; attempt < 10; ++attempt)
    {
        const auto id = juce::Uuid().toString();
        const auto destination = path (Area::user, id);
        if (destination.exists())
            continue;
        if (! PortableKit::save (state, destination, name, error))
            return false;
        newId = id;
        return true;
    }
    error = "Could not assign a unique kit ID.";
    return false;
}

juce::String KitLibrary::revision (Area area, const juce::String& id) const
{
    if (! validId (id) || path (area, id).isSymbolicLink()
        || ! path (area, id).existsAsFile())
        return {};
    return juce::SHA256 (path (area, id)).toHexString();
}

bool KitLibrary::saveExisting (const juce::MemoryBlock& state, const juce::String& id,
                               juce::String& error, const juce::String& expectedRevision) const
{
    if (! validId (id) || path (Area::user, id).isSymbolicLink()
        || ! path (Area::user, id).existsAsFile())
    {
        error = "The selected My Kit is missing.";
        return false;
    }
    juce::InterProcessLock fileLock ("HYPERREAL-MyKit-" + id);
    if (! fileLock.enter (0))
    {
        error = "This My Kit is being changed by another instance. Try again.";
        return false;
    }
    struct Unlock { juce::InterProcessLock& lock; ~Unlock() { lock.exit(); } } unlock { fileLock };
    if (expectedRevision.isNotEmpty()
        && revision (Area::user, id) != expectedRevision)
    {
        error = "This My Kit changed in another instance. Load it again or use Save As.";
        return false;
    }
    const auto name = PortableKit::inspectName (path (Area::user, id));
    if (name.isEmpty())
    {
        error = "The selected My Kit is invalid.";
        return false;
    }
    return PortableKit::save (state, path (Area::user, id), name, error);
}

bool KitLibrary::importFile (const juce::File& source,
                             juce::AudioProcessorValueTreeState& parameters,
                             juce::String& newId, juce::String& error) const
{
    newId.clear();
    if (! source.hasFileExtension (".hrkit") || source.isSymbolicLink())
    {
        error = "Choose a regular .hrkit file.";
        return false;
    }
    auto loaded = PortableKit::load (source, parameters);
    if (! loaded.succeeded())
    {
        error = loaded.error;
        if (loaded.missingPath.isNotEmpty())
            error += " " + loaded.missingPath + " (SHA-256 " + loaded.expectedContentId + ")";
        return false;
    }
    const auto name = PortableKit::inspectName (source);
    if (name.isEmpty())
    {
        error = "Kit name is invalid.";
        return false;
    }
    return saveNew (loaded.hostState, name, newId, error);
}

bool KitLibrary::exportFile (Area area, const juce::String& id,
                             const juce::File& destination,
                             juce::AudioProcessorValueTreeState& parameters,
                             juce::String& error) const
{
    if (! validId (id) || path (area, id).isSymbolicLink()
        || ! path (area, id).existsAsFile())
    {
        error = "The selected kit is missing.";
        return false;
    }
    if (! destination.hasFileExtension (".hrkit"))
    {
        error = "Export destination must end in .hrkit.";
        return false;
    }
    if (destination == path (area, id) || destination.exists())
    {
        error = "Choose a new export file name; the destination already exists.";
        return false;
    }
    auto loaded = PortableKit::load (path (area, id), parameters);
    if (! loaded.succeeded())
    {
        error = loaded.error;
        return false;
    }
    const auto name = PortableKit::inspectName (path (area, id));
    return name.isNotEmpty()
        ? PortableKit::save (loaded.hostState, destination, name, error)
        : (error = "The selected kit name is invalid.", false);
}

bool KitLibrary::relinkMissing (
    Area area, const juce::String& id, const juce::File& candidate,
    juce::AudioProcessorValueTreeState& parameters,
    juce::String& newId, juce::String& error) const
{
    newId.clear();
    if (! validId (id) || path (area, id).isSymbolicLink()
        || ! path (area, id).existsAsFile())
    {
        error = "The selected kit is missing.";
        return false;
    }
    if (! user.createDirectory())
    {
        error = "Could not create the My Kits folder.";
        return false;
    }
    for (int attempt = 0; attempt < 10; ++attempt)
    {
        const auto freshId = juce::Uuid().toString();
        const auto destination = path (Area::user, freshId);
        if (destination.exists())
            continue;
        if (! PortableKit::relinkMissing (path (area, id), candidate,
                                          destination, parameters, error))
            return false;
        newId = freshId;
        return true;
    }
    error = "Could not assign a unique repaired kit ID.";
    return false;
}

bool KitLibrary::searchMissing (
    Area area, const juce::String& id, const juce::File& folder,
    juce::AudioProcessorValueTreeState& parameters, std::atomic_bool& cancelled,
    juce::String& newId, juce::String& error) const
{
    newId.clear();
    if (! validId (id) || path (area, id).isSymbolicLink()
        || ! path (area, id).existsAsFile())
    {
        error = "The selected kit is missing.";
        return false;
    }
    if (! user.createDirectory())
    {
        error = "Could not create the My Kits folder.";
        return false;
    }
    for (int attempt = 0; attempt < 10; ++attempt)
    {
        const auto freshId = juce::Uuid().toString();
        const auto destination = path (Area::user, freshId);
        if (destination.exists())
            continue;
        if (! PortableKit::searchMissing (path (area, id), folder,
                                          destination, parameters, cancelled, error))
            return false;
        newId = freshId;
        return true;
    }
    error = "Could not assign a unique repaired kit ID.";
    return false;
}

PortableKit::LoadResult KitLibrary::load (
    Area area, const juce::String& id, juce::AudioProcessorValueTreeState& parameters) const
{
    if (! validId (id) || path (area, id).isSymbolicLink())
        return { {}, "Invalid kit ID.", {}, {} };
    return PortableKit::load (path (area, id), parameters);
}

bool KitLibrary::rename (const juce::String& id, const juce::String& name,
                         juce::AudioProcessorValueTreeState& parameters, juce::String& error) const
{
    if (! validId (id) || path (Area::user, id).isSymbolicLink()
        || ! path (Area::user, id).existsAsFile())
    {
        error = "The selected My Kit is missing.";
        return false;
    }
    juce::InterProcessLock fileLock ("HYPERREAL-MyKit-" + id);
    if (! fileLock.enter (0))
    {
        error = "This My Kit is being changed by another instance. Try again.";
        return false;
    }
    struct Unlock { juce::InterProcessLock& lock; ~Unlock() { lock.exit(); } } unlock { fileLock };
    if (! path (Area::user, id).existsAsFile())
    {
        error = "The selected My Kit is missing.";
        return false;
    }
    auto loaded = PortableKit::load (path (Area::user, id), parameters);
    if (! loaded.succeeded())
    {
        error = loaded.error;
        return false;
    }
    return PortableKit::save (loaded.hostState, path (Area::user, id), name, error);
}

bool KitLibrary::remove (const juce::String& id, juce::String& error) const
{
    if (! validId (id) || path (Area::user, id).isSymbolicLink()
        || ! path (Area::user, id).existsAsFile())
    {
        error = "The selected My Kit is missing.";
        return false;
    }
    juce::InterProcessLock fileLock ("HYPERREAL-MyKit-" + id);
    if (! fileLock.enter (0))
    {
        error = "This My Kit is being changed by another instance. Try again.";
        return false;
    }
    struct Unlock { juce::InterProcessLock& lock; ~Unlock() { lock.exit(); } } unlock { fileLock };
    if (! path (Area::user, id).deleteFile())
    {
        error = "Could not delete the selected My Kit.";
        return false;
    }
    return true;
}
}
