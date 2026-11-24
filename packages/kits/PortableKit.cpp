#include "PortableKit.h"
#include <juce_audio_formats/juce_audio_formats.h>
#include <algorithm>
#include <cmath>
#include <cstring>
#include <limits>
#include <vector>

namespace hyperreal
{
namespace
{
constexpr int padCount = 16;
constexpr int hostVersion = 12;
constexpr juce::int64 maxMediaBytes = 128ll * 1024 * 1024;
constexpr juce::int64 maxKitBytes = 512ll * 1024 * 1024;
constexpr juce::int64 maxManifestBytes = 1024 * 1024;

bool numeric (const juce::var& value)
{
    return value.isInt() || value.isInt64() || value.isDouble();
}

bool integer (const juce::var& value, int minimum, int maximum)
{
    if (! numeric (value))
        return false;
    const auto number = static_cast<double> (value);
    return std::isfinite (number) && number == std::trunc (number)
           && number >= minimum && number <= maximum;
}

juce::String mediaPath (int pad)
{
    return juce::String::formatted ("media/pad-%02d.hrsa", pad + 1);
}

juce::var editObject (int start, int end, int fadeIn, int fadeOut, bool reverse)
{
    auto* edit = new juce::DynamicObject();
    edit->setProperty ("startFrame", start);
    edit->setProperty ("endFrame", end);
    edit->setProperty ("fadeInFrames", fadeIn);
    edit->setProperty ("fadeOutFrames", fadeOut);
    edit->setProperty ("reverse", reverse);
    return juce::var (edit);
}

bool readEdit (const juce::var& value, int frames, int& start, int& end,
               int& fadeIn, int& fadeOut, bool& reverse)
{
    if (! value.isObject())
        return false;
    const auto a = value.getProperty ("startFrame", {});
    const auto b = value.getProperty ("endFrame", {});
    const auto c = value.getProperty ("fadeInFrames", {});
    const auto d = value.getProperty ("fadeOutFrames", {});
    const auto r = value.getProperty ("reverse", {});
    if (! integer (a, 0, frames - 1) || ! integer (b, 1, frames)
        || ! integer (c, 0, frames) || ! integer (d, 0, frames) || ! r.isBool())
        return false;
    start = static_cast<int> (a);
    end = static_cast<int> (b);
    fadeIn = static_cast<int> (c);
    fadeOut = static_cast<int> (d);
    reverse = static_cast<bool> (r);
    return start < end && fadeIn <= end - start && fadeOut <= end - start;
}

bool readMediaHeader (juce::InputStream& stream, juce::int64& audioBytes,
                      int& frames, bool checkSamples)
{
    if (stream.getNumBytesRemaining() < 1 || stream.readByte() != 1)
        return false;
    const auto name = stream.readString();
    const auto rate = stream.readDouble();
    const auto channels = stream.readInt();
    frames = stream.readInt();
    if (name.isEmpty() || name.length() > 255 || channels < 1 || channels > 2
        || frames < 1 || ! std::isfinite (rate) || rate <= 0.0 || rate > 384000.0
        || frames > rate * 60.0)
        return false;
    audioBytes = static_cast<juce::int64> (channels) * frames * 4;
    if (audioBytes > maxMediaBytes
        || stream.getNumBytesRemaining() < audioBytes)
        return false;
    if (! checkSamples)
        return stream.setPosition (stream.getPosition() + audioBytes);
    for (juce::int64 sample = 0; sample < audioBytes / 4; ++sample)
    {
        const auto value = stream.readFloat();
        if (! std::isfinite (value) || std::abs (value) > 100.0f)
            return false;
    }
    return stream.getNumBytesRemaining() == 0;
}

bool readEntry (juce::ZipFile& archive, int index, juce::MemoryBlock& result)
{
    const auto* entry = archive.getEntry (index);
    if (entry == nullptr || entry->uncompressedSize < 0
        || entry->uncompressedSize > maxMediaBytes + 512)
        return false;
    auto stream = std::unique_ptr<juce::InputStream> (archive.createStreamForEntry (index));
    if (stream == nullptr)
        return false;
    const auto expected = static_cast<size_t> (entry->uncompressedSize);
    return stream->readIntoMemoryBlock (result, static_cast<int> (expected + 1)) == expected
           && stream->isExhausted();
}
}

bool PortableKit::save (const juce::MemoryBlock& hostState, const juce::File& destination,
                        const juce::String& name, juce::String& error)
{
    error.clear();
    if (name.trim().isEmpty() || name.length() > 64 || hostState.getSize() > maxKitBytes + maxManifestBytes)
    {
        error = "Kit name or state size is invalid.";
        return false;
    }
    juce::MemoryInputStream input (hostState.getData(), hostState.getSize(), false);
    char magic[4] {};
    if (input.read (magic, 4) != 4 || std::memcmp (magic, "HR12", 4) != 0
        || input.readInt() != hostVersion)
    {
        error = "Only current HR12 project state can be exported as a kit.";
        return false;
    }
    const auto parameterBytes = input.readInt();
    if (parameterBytes <= 0 || parameterBytes > maxManifestBytes
        || input.getNumBytesRemaining() < parameterBytes)
    {
        error = "Project parameters are invalid.";
        return false;
    }
    const auto* bytes = static_cast<const char*> (hostState.getData());
    const auto parameters = juce::ValueTree::readFromData (bytes + input.getPosition(),
                                                          static_cast<size_t> (parameterBytes));
    input.skipNextBytes (parameterBytes);
    if (! parameters.hasType ("HYPERREAL_STATE")
        || static_cast<int> (parameters.getProperty ("schema_version", 0)) != hostVersion)
    {
        error = "Project parameter schema is invalid.";
        return false;
    }

    auto* manifest = new juce::DynamicObject();
    manifest->setProperty ("schemaVersion", 1);
    manifest->setProperty ("hostStateVersion", hostVersion);
    manifest->setProperty ("name", name.trim());
    auto* settings = new juce::DynamicObject();
    for (const auto& child : parameters)
    {
        const auto id = child.getProperty ("id").toString();
        const auto value = child.getProperty ("value");
        if (! child.hasType ("PARAM") || id.isEmpty() || ! numeric (value)
            || ! std::isfinite (static_cast<double> (value)) || settings->hasProperty (id))
        {
            error = "Project contains an invalid parameter.";
            return false;
        }
        settings->setProperty (id, value);
    }
    manifest->setProperty ("parameters", juce::var (settings));

    juce::Array<juce::var> pads;
    juce::ZipFile::Builder archive;
    juce::int64 totalAudioBytes = 0;
    for (int pad = 0; pad < padCount; ++pad)
    {
        const auto recordStart = input.getPosition();
        if (input.getNumBytesRemaining() < 1)
        {
            error = "Project sample records are incomplete.";
            return false;
        }
        const auto present = input.readByte();
        auto* item = new juce::DynamicObject();
        item->setProperty ("slot", pad + 1);
        if (present == 0)
        {
            item->setProperty ("sample", juce::var());
            item->setProperty ("edit", juce::var());
        }
        else if (present == 1)
        {
            input.setPosition (recordStart);
            juce::int64 audioBytes = 0;
            int frames = 0;
            if (! readMediaHeader (input, audioBytes, frames, false)
                || input.getNumBytesRemaining() < 17)
            {
                error = "Project sample data is invalid.";
                return false;
            }
            totalAudioBytes += audioBytes;
            if (totalAudioBytes > maxKitBytes)
            {
                error = "Kit exceeds the 512 MB decoded audio limit.";
                return false;
            }
            const auto recordEnd = input.getPosition();
            const auto start = input.readInt();
            const auto end = input.readInt();
            const auto fadeIn = input.readInt();
            const auto fadeOut = input.readInt();
            const auto reverseByte = input.readByte();
            if (start < 0 || end > frames || start >= end || fadeIn < 0 || fadeOut < 0
                || fadeIn > end - start || fadeOut > end - start || reverseByte > 1)
            {
                error = "Project sample edit is invalid.";
                return false;
            }
            const auto path = mediaPath (pad);
            const auto length = static_cast<size_t> (recordEnd - recordStart);
            const auto hash = juce::SHA256 (bytes + recordStart, length).toHexString();
            auto* sample = new juce::DynamicObject();
            sample->setProperty ("relativePath", path);
            sample->setProperty ("contentId", hash);
            item->setProperty ("sample", juce::var (sample));
            item->setProperty ("edit", editObject (start, end, fadeIn, fadeOut, reverseByte == 1));
            archive.addEntry (std::make_unique<juce::MemoryInputStream> (
                                  bytes + recordStart, length, false), 0, path, juce::Time::getCurrentTime());
        }
        else
        {
            error = "Project sample presence flag is invalid.";
            return false;
        }
        pads.add (juce::var (item));
    }
    if (input.getNumBytesRemaining() != 0)
    {
        error = "Project state contains unexpected trailing data.";
        return false;
    }
    manifest->setProperty ("pads", juce::var (pads));
    const auto json = juce::JSON::toString (juce::var (manifest), true);
    if (json.getNumBytesAsUTF8() > maxManifestBytes)
    {
        error = "Kit manifest is too large.";
        return false;
    }
    archive.addEntry (std::make_unique<juce::MemoryInputStream> (
                          json.toRawUTF8(), static_cast<size_t> (json.getNumBytesAsUTF8()), true),
                      0, "manifest.json", juce::Time::getCurrentTime());
    juce::TemporaryFile temporary (destination);
    auto output = std::unique_ptr<juce::FileOutputStream> (temporary.getFile().createOutputStream());
    if (output == nullptr || ! archive.writeToStream (*output, nullptr))
    {
        error = "Could not write the kit bundle.";
        return false;
    }
    output->flush();
    if (output->getStatus().failed())
    {
        error = "Could not flush the kit bundle.";
        return false;
    }
    output.reset();
    if (! temporary.overwriteTargetFileWithTemporary())
    {
        error = "Could not replace the kit bundle safely.";
        return false;
    }
    return true;
}

PortableKit::LoadResult PortableKit::load (
    const juce::File& source, juce::AudioProcessorValueTreeState& parameterTemplate)
{
    LoadResult result;
    juce::ZipFile archive (source);
    if (! source.existsAsFile() || source.getSize() > maxKitBytes + maxManifestBytes + 1024 * 1024
        || archive.getNumEntries() < 1 || archive.getNumEntries() > padCount + 1)
    {
        result.error = "Kit bundle is missing or exceeds the size limit.";
        return result;
    }
    std::array<int, padCount> mediaIndexes;
    mediaIndexes.fill (-1);
    int manifestIndex = -1;
    juce::int64 totalExpanded = 0;
    for (int index = 0; index < archive.getNumEntries(); ++index)
    {
        const auto* entry = archive.getEntry (index);
        if (entry == nullptr || entry->isSymbolicLink || entry->uncompressedSize < 0)
        {
            result.error = "Kit contains an invalid archive entry.";
            return result;
        }
        totalExpanded += entry->uncompressedSize;
        if (totalExpanded > maxKitBytes + maxManifestBytes + 8192)
        {
            result.error = "Kit expands beyond the size limit.";
            return result;
        }
        if (entry->filename == "manifest.json" && manifestIndex < 0
            && entry->uncompressedSize <= maxManifestBytes)
            manifestIndex = index;
        else
        {
            bool matched = false;
            for (int pad = 0; pad < padCount; ++pad)
                if (entry->filename == mediaPath (pad) && mediaIndexes[pad] < 0
                    && entry->uncompressedSize <= maxMediaBytes + 512)
                {
                    mediaIndexes[pad] = index;
                    matched = true;
                    break;
                }
            if (! matched)
            {
                result.error = "Kit contains an unexpected or unsafe archive path.";
                return result;
            }
        }
    }
    if (manifestIndex < 0)
    {
        result.error = "Kit manifest is missing.";
        return result;
    }
    juce::MemoryBlock manifestBytes;
    if (! readEntry (archive, manifestIndex, manifestBytes))
    {
        result.error = "Kit manifest could not be read.";
        return result;
    }
    const auto manifest = juce::JSON::parse (juce::String::fromUTF8 (
        static_cast<const char*> (manifestBytes.getData()), static_cast<int> (manifestBytes.getSize())));
    if (! manifest.isObject())
    {
        result.error = "Kit manifest is invalid JSON.";
        return result;
    }
    const auto version = manifest.getProperty ("schemaVersion", {});
    if (! integer (version, 1, std::numeric_limits<int>::max()))
    {
        result.error = "Kit schema version is invalid.";
        return result;
    }
    if (static_cast<int> (version) != 1)
    {
        result.error = "This kit uses an unsupported future schema version.";
        return result;
    }
    const auto name = manifest.getProperty ("name", {});
    const auto settings = manifest.getProperty ("parameters", {});
    const auto pads = manifest.getProperty ("pads", {});
    if (! name.isString() || name.toString().trim().isEmpty() || name.toString().length() > 64
        || ! integer (manifest.getProperty ("hostStateVersion", {}), hostVersion, hostVersion)
        || ! settings.isObject() || pads.getArray() == nullptr || pads.getArray()->size() != padCount)
    {
        result.error = "Kit manifest fields are incomplete.";
        return result;
    }
    auto tree = parameterTemplate.copyState();
    if (! tree.hasType ("HYPERREAL_STATE")
        || settings.getDynamicObject()->getProperties().size() != tree.getNumChildren())
    {
        result.error = "Kit parameter set is incomplete.";
        return result;
    }
    for (auto child : tree)
    {
        const auto id = child.getProperty ("id").toString();
        const auto value = settings.getProperty (id, {});
        const auto* parameter = parameterTemplate.getParameter (id);
        if (! child.hasType ("PARAM") || parameter == nullptr || ! numeric (value)
            || ! std::isfinite (static_cast<double> (value))
            || static_cast<double> (value) < parameter->getNormalisableRange().start
            || static_cast<double> (value) > parameter->getNormalisableRange().end)
        {
            result.error = "Kit contains an invalid parameter value.";
            return result;
        }
        child.setProperty ("value", value, nullptr);
    }
    tree.setProperty ("schema_version", hostVersion, nullptr);
    juce::MemoryBlock treeBytes;
    juce::MemoryOutputStream treeOutput (treeBytes, false);
    tree.writeToStream (treeOutput);
    treeOutput.flush();
    juce::MemoryOutputStream output (result.hostState, false);
    output.write ("HR12", 4);
    output.writeInt (hostVersion);
    output.writeInt (static_cast<int> (treeBytes.getSize()));
    output.write (treeBytes.getData(), treeBytes.getSize());

    juce::int64 totalAudioBytes = 0;
    for (int pad = 0; pad < padCount; ++pad)
    {
        const auto item = pads.getArray()->getReference (pad);
        if (! item.isObject() || ! item.getDynamicObject()->hasProperty ("sample")
            || ! item.getDynamicObject()->hasProperty ("edit")
            || ! integer (item.getProperty ("slot", {}), pad + 1, pad + 1))
        {
            result.error = "Kit pad order is invalid.";
            return result;
        }
        const auto sample = item.getProperty ("sample", {});
        if (sample.isVoid())
        {
            if (mediaIndexes[pad] >= 0 || ! item.getProperty ("edit", {}).isVoid())
            {
                result.error = "Kit contains unreferenced media.";
                return result;
            }
            output.writeByte (0);
            continue;
        }
        const auto path = sample.getProperty ("relativePath", {}).toString();
        const auto expectedHash = sample.getProperty ("contentId", {}).toString();
        if (! sample.isObject() || path != mediaPath (pad) || expectedHash.length() != 64)
        {
            result.error = "Kit media reference is invalid or unsafe.";
            return result;
        }
        if (mediaIndexes[pad] < 0)
        {
            result.error = "Kit sample media is missing.";
            result.missingPath = path;
            result.expectedContentId = expectedHash;
            result.missingPad = pad;
            return result;
        }
        juce::MemoryBlock media;
        if (! readEntry (archive, mediaIndexes[pad], media))
        {
            result.error = "Kit sample media could not be read.";
            return result;
        }
        if (! juce::SHA256 (media).toHexString().equalsIgnoreCase (expectedHash))
        {
            result.error = "Kit sample content identifier does not match.";
            return result;
        }
        juce::MemoryInputStream mediaInput (media.getData(), media.getSize(), false);
        juce::int64 audioBytes = 0;
        int frames = 0;
        if (! readMediaHeader (mediaInput, audioBytes, frames, true))
        {
            result.error = "Kit sample data is invalid.";
            return result;
        }
        totalAudioBytes += audioBytes;
        if (totalAudioBytes > maxKitBytes)
        {
            result.error = "Kit exceeds the 512 MB decoded audio limit.";
            return result;
        }
        int start = 0, end = 0, fadeIn = 0, fadeOut = 0;
        bool reverse = false;
        if (! readEdit (item.getProperty ("edit", {}), frames,
                        start, end, fadeIn, fadeOut, reverse))
        {
            result.error = "Kit sample edit is invalid.";
            return result;
        }
        output.write (media.getData(), media.getSize());
        output.writeInt (start);
        output.writeInt (end);
        output.writeInt (fadeIn);
        output.writeInt (fadeOut);
        output.writeByte (reverse ? 1 : 0);
    }
    output.flush();
    return result;
}

bool PortableKit::relinkMissing (
    const juce::File& source, const juce::File& candidate,
    const juce::File& destination, juce::AudioProcessorValueTreeState& parameterTemplate,
    juce::String& error, bool allowPartial, const std::atomic_bool* cancelled)
{
    error.clear();
    const auto wasCancelled = [cancelled] { return cancelled != nullptr && cancelled->load(); };
    if (wasCancelled())
    {
        error = "CANCELLED";
        return false;
    }
    if (source == destination || source.isSymbolicLink() || candidate.isSymbolicLink()
        || ! candidate.existsAsFile() || candidate.getSize() > maxMediaBytes + 512)
    {
        error = "Choose a regular sample file under 128 MB and a new destination.";
        return false;
    }
    auto missing = load (source, parameterTemplate);
    if (missing.missingPath.isEmpty() || missing.expectedContentId.isEmpty())
    {
        error = missing.succeeded() ? "This kit has no missing media." : missing.error;
        return false;
    }

    juce::MemoryBlock media;
    if (candidate.hasFileExtension (".hrsa"))
    {
        if (! candidate.loadFileAsData (media))
        {
            error = "Could not read the selected media file.";
            return false;
        }
    }
    else if (candidate.hasFileExtension (".wav;.aif;.aiff;.flac"))
    {
        juce::AudioFormatManager formats;
        formats.registerBasicFormats();
        auto reader = std::unique_ptr<juce::AudioFormatReader> (formats.createReaderFor (candidate));
        if (reader == nullptr || reader->numChannels < 1 || reader->numChannels > 2
            || ! std::isfinite (reader->sampleRate) || reader->sampleRate <= 0.0
            || reader->sampleRate > 384000.0 || reader->lengthInSamples < 1
            || reader->lengthInSamples > reader->sampleRate * 60.0
            || reader->lengthInSamples > std::numeric_limits<int>::max()
            || reader->lengthInSamples * static_cast<juce::int64> (reader->numChannels) * 4
                > maxMediaBytes)
        {
            error = "Selected audio is outside the supported sample limits.";
            return false;
        }
        const auto frames = static_cast<int> (reader->lengthInSamples);
        juce::AudioBuffer<float> audio (static_cast<int> (reader->numChannels), frames);
        for (int start = 0; start < frames; start += 16384)
        {
            if (wasCancelled())
            {
                error = "CANCELLED";
                return false;
            }
            const auto count = std::min (16384, frames - start);
            if (! reader->read (&audio, start, count, start, true, true))
            {
                error = "Could not decode the selected audio.";
                return false;
            }
        }
        juce::MemoryOutputStream output (media, false);
        output.writeByte (1);
        output.writeString (candidate.getFileName());
        output.writeDouble (reader->sampleRate);
        output.writeInt (audio.getNumChannels());
        output.writeInt (frames);
        for (int channel = 0; channel < audio.getNumChannels(); ++channel)
            for (int frame = 0; frame < frames; ++frame)
            {
                if ((frame & 4095) == 0 && wasCancelled())
                {
                    error = "CANCELLED";
                    return false;
                }
                output.writeFloat (audio.getSample (channel, frame));
            }
        output.flush();
    }
    else
    {
        error = "Choose the original WAV, AIFF, FLAC or .hrsa media file.";
        return false;
    }
    if (! juce::SHA256 (media).toHexString().equalsIgnoreCase (missing.expectedContentId))
    {
        error = "The selected sample does not match the kit content identifier.";
        return false;
    }
    juce::MemoryInputStream mediaInput (media.getData(), media.getSize(), false);
    juce::int64 audioBytes = 0;
    int frames = 0;
    if (! readMediaHeader (mediaInput, audioBytes, frames, true))
    {
        error = "Selected sample data is invalid.";
        return false;
    }

    if (wasCancelled())
    {
        error = "CANCELLED";
        return false;
    }
    juce::ZipFile archive (source);
    juce::ZipFile::Builder repaired;
    for (int index = 0; index < archive.getNumEntries(); ++index)
    {
        const auto* entry = archive.getEntry (index);
        if (entry == nullptr || entry->isSymbolicLink)
        {
            error = "The source kit has an invalid entry.";
            return false;
        }
        auto stream = std::unique_ptr<juce::InputStream> (archive.createStreamForEntry (index));
        if (stream == nullptr)
        {
            error = "Could not read the source kit.";
            return false;
        }
        repaired.addEntry (std::move (stream), 0, entry->filename, juce::Time::getCurrentTime());
    }
    repaired.addEntry (std::make_unique<juce::MemoryInputStream> (
                           media.getData(), media.getSize(), false),
                       0, missing.missingPath, juce::Time::getCurrentTime());
    juce::TemporaryFile temporary (destination);
    auto output = std::unique_ptr<juce::FileOutputStream> (temporary.getFile().createOutputStream());
    if (output == nullptr || ! repaired.writeToStream (*output, nullptr))
    {
        error = "Could not construct the repaired kit.";
        return false;
    }
    output->flush();
    if (output->getStatus().failed())
    {
        error = "Could not flush the repaired kit.";
        return false;
    }
    output.reset();
    auto verified = load (temporary.getFile(), parameterTemplate);
    if (wasCancelled())
    {
        error = "CANCELLED";
        return false;
    }
    if (! verified.succeeded())
    {
        if (allowPartial && verified.missingPath.isNotEmpty())
        {
            if (temporary.overwriteTargetFileWithTemporary())
                return true;
            error = "Could not stage the partial repair.";
            return false;
        }
        error = verified.error;
        return false;
    }
    return save (verified.hostState, destination, inspectName (source), error);
}

bool PortableKit::searchMissing (
    const juce::File& source, const juce::File& folder, const juce::File& destination,
    juce::AudioProcessorValueTreeState& parameterTemplate,
    std::atomic_bool& cancelled, juce::String& error)
{
    error.clear();
    if (! folder.isDirectory() || folder.isSymbolicLink() || source == destination)
    {
        error = "Choose a regular folder and a new kit destination.";
        return false;
    }
    std::vector<juce::File> directories { folder };
    std::vector<juce::File> candidates;
    int visited = 0;
    juce::int64 candidateBytes = 0;
    for (size_t directory = 0; directory < directories.size(); ++directory)
    {
        for (const auto& entry : juce::RangedDirectoryIterator (
                 directories[directory], false, "*",
                 juce::File::findFilesAndDirectories, juce::File::FollowSymlinks::no))
        {
            if (cancelled.load())
            {
                error = "CANCELLED";
                return false;
            }
            if (++visited > 1024)
            {
                error = "Folder search reached 1024 entries. Choose a smaller folder.";
                return false;
            }
            const auto file = entry.getFile();
            if (file.isSymbolicLink())
                continue;
            if (entry.isDirectory())
            {
                if (directories.size() >= 64)
                {
                    error = "Folder search reached 64 directories. Choose a smaller folder.";
                    return false;
                }
                directories.push_back (file);
            }
            else if (file.hasFileExtension (".wav;.aif;.aiff;.flac;.hrsa")
                     && file.getSize() > 0 && file.getSize() <= maxMediaBytes + 512)
            {
                candidateBytes += file.getSize();
                if (candidates.size() >= 256 || candidateBytes > maxKitBytes)
                {
                    error = "Folder search reached 256 samples or 512 MB. Choose a smaller folder.";
                    return false;
                }
                candidates.push_back (file);
            }
        }
    }
    if (candidates.empty())
    {
        error = "No supported sample files were found in the chosen folder.";
        return false;
    }

    std::unique_ptr<juce::TemporaryFile> currentStage;
    bool repairedAny = false;
    auto current = source;
    for (int pad = 0; pad < padCount; ++pad)
    {
        if (cancelled.load())
        {
            error = "CANCELLED";
            return false;
        }
        auto state = load (current, parameterTemplate);
        if (state.succeeded())
        {
            if (! repairedAny)
            {
                error = "This kit has no missing media.";
                return false;
            }
            juce::TemporaryFile finalStage (destination);
            if (! save (state.hostState, finalStage.getFile(), inspectName (source), error))
                return false;
            if (cancelled.load())
            {
                error = "CANCELLED";
                return false;
            }
            if (! finalStage.overwriteTargetFileWithTemporary())
            {
                error = "Could not commit the repaired kit.";
                return false;
            }
            return true;
        }
        if (state.missingPath.isEmpty())
        {
            error = state.error;
            return false;
        }
        bool found = false;
        for (const auto& candidate : candidates)
        {
            if (cancelled.load())
            {
                error = "CANCELLED";
                return false;
            }
            auto stage = std::make_unique<juce::TemporaryFile> (destination);
            juce::String attemptError;
            if (relinkMissing (current, candidate, stage->getFile(),
                               parameterTemplate, attemptError, true, &cancelled))
            {
                current = stage->getFile();
                currentStage = std::move (stage);
                repairedAny = true;
                found = true;
                break;
            }
            if (attemptError == "CANCELLED")
            {
                error = attemptError;
                return false;
            }
        }
        if (! found)
        {
            error = "No matching sample found for " + state.missingPath
                + " (SHA-256 " + state.expectedContentId + ").";
            return false;
        }
    }
    error = "Kit contains too many missing samples.";
    return false;
}

juce::String PortableKit::inspectName (const juce::File& source)
{
    if (! source.existsAsFile() || source.getSize() > maxKitBytes + maxManifestBytes + 1024 * 1024)
        return {};
    juce::ZipFile archive (source);
    const auto index = archive.getIndexOfFileName ("manifest.json");
    const auto* entry = archive.getEntry (index);
    if (entry == nullptr || entry->isSymbolicLink || entry->uncompressedSize > maxManifestBytes)
        return {};
    juce::MemoryBlock bytes;
    if (! readEntry (archive, index, bytes))
        return {};
    const auto manifest = juce::JSON::parse (juce::String::fromUTF8 (
        static_cast<const char*> (bytes.getData()), static_cast<int> (bytes.getSize())));
    if (! manifest.isObject() || ! integer (manifest.getProperty ("schemaVersion", {}), 1, 1))
        return {};
    const auto name = manifest.getProperty ("name", {});
    return name.isString() && ! name.toString().trim().isEmpty()
           && name.toString().length() <= 64 ? name.toString() : juce::String();
}
}
