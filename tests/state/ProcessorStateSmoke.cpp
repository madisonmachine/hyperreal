#include "../../apps/plugin/PluginProcessor.h"
#include "../../packages/kits/PortableKit.h"
#include <atomic>
#include <chrono>
#include <cmath>
#include <fstream>
#include <iostream>
#include <thread>

namespace
{
void write16 (std::ofstream& file, unsigned int value)
{
    file.put (static_cast<char> (value & 0xff));
    file.put (static_cast<char> ((value >> 8) & 0xff));
}
void write32 (std::ofstream& file, unsigned int value)
{
    write16 (file, value & 0xffff);
    write16 (file, value >> 16);
}
bool waitForReady (HyperrealAudioProcessor& processor)
{
    for (int attempt = 0; attempt < 300; ++attempt)
    {
        if (processor.getSnapshot().getProperty ("status", {}).toString() == "ready")
            return true;
        std::this_thread::sleep_for (std::chrono::milliseconds (10));
    }
    return false;
}
}

int main()
{
    constexpr int frames = 4410;
    const auto file = juce::File::getSpecialLocation (juce::File::tempDirectory)
                          .getChildFile ("hyperreal-processor-smoke.wav");
    {
        std::ofstream wav (file.getFullPathName().toStdString(), std::ios::binary);
        wav.write ("RIFF", 4);
        write32 (wav, 36 + frames * 2);
        wav.write ("WAVEfmt ", 8);
        write32 (wav, 16);
        write16 (wav, 1);
        write16 (wav, 1);
        write32 (wav, 44100);
        write32 (wav, 88200);
        write16 (wav, 2);
        write16 (wav, 16);
        wav.write ("data", 4);
        write32 (wav, frames * 2);
        for (int frame = 0; frame < frames; ++frame)
            write16 (wav, static_cast<unsigned int> (static_cast<int> (std::sin (frame * 0.1) * 16000.0)));
    }

    juce::MemoryBlock originalWavBytes;
    if (! file.loadFileAsData (originalWavBytes))
        return 1;

    HyperrealAudioProcessor original;
    if (static_cast<bool> (original.getSnapshot().getProperty ("kitDirty", true)))
    {
        std::cerr << "A new kit should start clean\n";
        return 1;
    }
    const auto freshSnapshot = original.getSnapshot();
    const auto* freshPads = freshSnapshot.getProperty ("pads", {}).getArray();
    if (std::abs (static_cast<double> (freshSnapshot.getProperty ("masterGain", -1.0)) - 0.398) > 0.001
        || std::abs (static_cast<double> (freshSnapshot.getProperty ("padLevel", -1.0)) - 0.398) > 0.001
        || freshPads == nullptr || freshPads->size() != SampleEngine::padCount)
    {
        std::cerr << "Fresh master or pad gain is not -8 dB\n";
        return 1;
    }
    for (const auto& pad : *freshPads)
        if (std::abs (static_cast<double> (pad.getProperty ("level", -1.0)) - 0.398) > 0.001)
        {
            std::cerr << "Fresh mixer pad gain is not -8 dB\n";
            return 1;
        }
    if (original.getBusCount (false) != 17
        || original.getBus (false, 0)->getName() != "Main")
    {
        std::cerr << "Expected main and 16 optional stereo output buses\n";
        return 1;
    }
    for (int pad = 0; pad < SampleEngine::padCount; ++pad)
    {
        const auto* bus = original.getBus (false, pad + 1);
        if (bus == nullptr
            || bus->getName() != juce::String::formatted ("Pad %02d", pad + 1)
            || bus->isEnabled())
        {
            std::cerr << "Pad output bus contract mismatch\n";
            return 1;
        }
    }
    original.prepareToPlay (44100.0, 128);
    original.requestSampleLoad (file);
    if (! waitForReady (original))
    {
        std::cerr << "Processor import failed\n";
        return 1;
    }

    HyperrealAudioProcessor routed;
    routed.requestSampleLoad (file);
    if (! waitForReady (routed))
        return 1;
    auto* routeCommand = new juce::DynamicObject();
    routeCommand->setProperty ("schemaVersion", 11);
    routeCommand->setProperty ("pad", 0);
    routeCommand->setProperty ("value", 1);
    juce::var routeValue (routeCommand);
    if (! routed.setPadOutput (routeValue))
        return 1;
    auto* routedGainCommand = new juce::DynamicObject();
    routedGainCommand->setProperty ("schemaVersion", 1);
    routedGainCommand->setProperty ("value", 0.0);
    juce::var routedGainValue (routedGainCommand);
    if (! routed.setMasterGain (routedGainValue))
        return 1;
    auto routedLayout = routed.getBusesLayout();
    routedLayout.outputBuses.set (1, juce::AudioChannelSet::stereo());
    if (! routed.setBusesLayout (routedLayout))
    {
        std::cerr << "Could not enable pad output bus\n";
        return 1;
    }
    routed.prepareToPlay (44100.0, 128);
    juce::AudioBuffer<float> routedAudio (4, 128);
    juce::MidiBuffer routedMidi;
    routedMidi.addEvent (juce::MidiMessage::noteOn (1, 36, static_cast<juce::uint8> (127)), 0);
    routed.processBlock (routedAudio, routedMidi);
    if (routedAudio.getMagnitude (0, 0, 128) > 1.0e-6f
        || routedAudio.getMagnitude (2, 0, 128) < 0.01f)
    {
        std::cerr << "Pad output did not route exclusively to its enabled bus: main "
                  << routedAudio.getMagnitude (0, 0, 128) << ", pad "
                  << routedAudio.getMagnitude (2, 0, 128) << ", channels "
                  << routed.getTotalNumOutputChannels() << ", assigned "
                  << static_cast<int> (routed.getSnapshot().getProperty ("padOutput", -1))
                  << ", offset " << routed.getChannelIndexInProcessBlockBuffer (false, 1, 0)
                  << "\n";
        return 1;
    }
    auto* panCommand = new juce::DynamicObject();
    panCommand->setProperty ("schemaVersion", 12);
    panCommand->setProperty ("pad", 0);
    panCommand->setProperty ("field", "pan");
    panCommand->setProperty ("value", 0.6);
    juce::var panValue (panCommand);
    if (! routed.setPadMixer (panValue))
        return 1;
    juce::MemoryBlock routedState;
    routed.getStateInformation (routedState);
    HyperrealAudioProcessor routedRecall;
    routedRecall.setStateInformation (routedState.getData(), static_cast<int> (routedState.getSize()));
    if (static_cast<int> (routedRecall.getSnapshot().getProperty ("padOutput", -1)) != 1
        || std::abs (static_cast<double> (routedRecall.getSnapshot().getProperty ("padPan", -2.0)) - 0.6) > 0.01
        || static_cast<bool> (routedRecall.getSnapshot().getProperty ("kitDirty", true)))
    {
        std::cerr << "Pad output or pan was not recalled\n";
        return 1;
    }
    juce::MemoryInputStream routedReader (routedState.getData(), routedState.getSize(), false);
    routedReader.skipNextBytes (8);
    const auto routedParameterSize = routedReader.readInt();
    juce::MemoryBlock routedParameterBytes (static_cast<size_t> (routedParameterSize));
    routedReader.read (routedParameterBytes.getData(), routedParameterSize);
    auto phase10Parameters = juce::ValueTree::readFromData (
        routedParameterBytes.getData(), routedParameterBytes.getSize());
    phase10Parameters.setProperty ("schema_version", 10, nullptr);
    for (int child = phase10Parameters.getNumChildren() - 1; child >= 0; --child)
        if (phase10Parameters.getChild (child).getProperty ("id").toString().contains (".output.")
            || phase10Parameters.getChild (child).getProperty ("id").toString().contains (".pan."))
            phase10Parameters.removeChild (child, nullptr);
    juce::MemoryBlock phase10ParameterBytes;
    {
        juce::MemoryOutputStream phase10ParameterWriter (phase10ParameterBytes, false);
        phase10Parameters.writeToStream (phase10ParameterWriter);
    }
    juce::MemoryBlock phase10State;
    {
        juce::MemoryOutputStream phase10Writer (phase10State, false);
        phase10Writer.write ("HR10", 4);
        phase10Writer.writeInt (10);
        phase10Writer.writeInt (static_cast<int> (phase10ParameterBytes.getSize()));
        phase10Writer.write (phase10ParameterBytes.getData(), phase10ParameterBytes.getSize());
        phase10Writer.write (static_cast<const char*> (routedState.getData()) + routedReader.getPosition(),
                             routedReader.getNumBytesRemaining());
    }
    HyperrealAudioProcessor phase10Recall;
    phase10Recall.setPadOutput (routeValue);
    phase10Recall.setStateInformation (phase10State.getData(), static_cast<int> (phase10State.getSize()));
    if (static_cast<int> (phase10Recall.getSnapshot().getProperty ("padOutput", -1)) != 0
        || std::abs (static_cast<double> (phase10Recall.getSnapshot().getProperty ("padPan", -2.0))) > 0.01
        || phase10Recall.getSnapshot().getProperty ("status", {}).toString() != "ready")
    {
        std::cerr << "HR10 migration did not restore sample and default output to Main: output "
                  << static_cast<int> (phase10Recall.getSnapshot().getProperty ("padOutput", -1))
                  << ", status " << phase10Recall.getSnapshot().getProperty ("status", {}).toString()
                  << "\n";
        return 1;
    }
    auto phase11Parameters = juce::ValueTree::readFromData (
        routedParameterBytes.getData(), routedParameterBytes.getSize());
    phase11Parameters.setProperty ("schema_version", 11, nullptr);
    for (int child = phase11Parameters.getNumChildren() - 1; child >= 0; --child)
        if (phase11Parameters.getChild (child).getProperty ("id").toString().contains (".pan."))
            phase11Parameters.removeChild (child, nullptr);
    juce::MemoryBlock phase11ParameterBytes;
    {
        juce::MemoryOutputStream writer (phase11ParameterBytes, false);
        phase11Parameters.writeToStream (writer);
    }
    juce::MemoryBlock phase11State;
    {
        juce::MemoryOutputStream writer (phase11State, false);
        writer.write ("HR11", 4);
        writer.writeInt (11);
        writer.writeInt (static_cast<int> (phase11ParameterBytes.getSize()));
        writer.write (phase11ParameterBytes.getData(), phase11ParameterBytes.getSize());
        writer.write (static_cast<const char*> (routedState.getData()) + routedReader.getPosition(),
                      routedReader.getNumBytesRemaining());
    }
    HyperrealAudioProcessor phase11Recall;
    phase11Recall.setPadMixer (panValue);
    phase11Recall.setStateInformation (phase11State.getData(), static_cast<int> (phase11State.getSize()));
    if (static_cast<int> (phase11Recall.getSnapshot().getProperty ("padOutput", -1)) != 1
        || std::abs (static_cast<double> (phase11Recall.getSnapshot().getProperty ("padPan", -2.0))) > 0.01
        || phase11Recall.getSnapshot().getProperty ("status", {}).toString() != "ready")
    {
        std::cerr << "HR11 migration did not retain output and centre pan\n";
        return 1;
    }
    routedLayout.outputBuses.set (1, juce::AudioChannelSet::disabled());
    if (! routed.setBusesLayout (routedLayout))
        return 1;
    routedGainCommand->setProperty ("value", 1.0);
    if (! routed.setMasterGain (routedGainValue))
        return 1;
    routed.prepareToPlay (44100.0, 128);
    juce::AudioBuffer<float> fallbackAudio (2, 128);
    routedMidi.clear();
    routedMidi.addEvent (juce::MidiMessage::noteOn (1, 36, static_cast<juce::uint8> (127)), 0);
    routed.processBlock (fallbackAudio, routedMidi);
    if (fallbackAudio.getMagnitude (0, 0, 128) < 0.01f)
    {
        std::cerr << "Disabled pad output did not fall back to Main\n";
        return 1;
    }
    if (! routed.copyPad (0) || ! routed.pastePad (1) || ! routed.selectPad (1)
        || static_cast<int> (routed.getSnapshot().getProperty ("padOutput", -1)) != 1
        || std::abs (static_cast<double> (routed.getSnapshot().getProperty ("padPan", -2.0)) - 0.6) > 0.01
        || ! routed.clearPad (1)
        || static_cast<int> (routed.getSnapshot().getProperty ("padOutput", -1)) != 0
        || std::abs (static_cast<double> (routed.getSnapshot().getProperty ("padPan", -2.0))) > 0.01)
    {
        std::cerr << "Copy, paste or clear did not preserve output assignment\n";
        return 1;
    }
    routeCommand->setProperty ("pad", 2);
    routeCommand->setProperty ("value", 2);
    if (! routed.setPadOutput (routeValue) || ! routed.swapPads (0, 2)
        || ! routed.selectPad (0)
        || static_cast<int> (routed.getSnapshot().getProperty ("padOutput", -1)) != 2
        || std::abs (static_cast<double> (routed.getSnapshot().getProperty ("padPan", -2.0))) > 0.01
        || ! routed.selectPad (2)
        || static_cast<int> (routed.getSnapshot().getProperty ("padOutput", -1)) != 1
        || std::abs (static_cast<double> (routed.getSnapshot().getProperty ("padPan", -2.0)) - 0.6) > 0.01)
    {
        std::cerr << "Pad swap did not exchange output assignments\n";
        return 1;
    }

    auto* command = new juce::DynamicObject();
    command->setProperty ("schemaVersion", 1);
    command->setProperty ("value", 0.5);
    if (! original.setMasterGain (juce::var (command)))
    {
        std::cerr << "Master gain command failed\n";
        return 1;
    }
    auto setting = [] (int pad, int value)
    {
        auto* item = new juce::DynamicObject();
        item->setProperty ("schemaVersion", 3);
        item->setProperty ("pad", pad);
        item->setProperty ("value", value);
        return juce::var (item);
    };
    const auto modeSet = original.setPadMode (setting (0, 1));
    const auto chokeSet = original.setPadChokeGroup (setting (0, 2));
    const auto invalidPadAccepted = original.setPadMode (setting (16, 1));
    const auto invalidChokeAccepted = original.setPadChokeGroup (setting (0, 5));
    const auto muteSet = original.setPadMute (setting (0, 1));
    const auto soloSet = original.setPadSolo (setting (1, 1));
    const auto invalidMuteAccepted = original.setPadMute (setting (0, 2));
    const auto voicesSet = original.setPadVoiceLimit (setting (0, 1));
    const auto velocitySet = original.setPadVelocityCurve (setting (0, 2));
    const auto coarseSet = original.setPadCoarseTune (setting (0, 7));
    auto* fineCommand = new juce::DynamicObject();
    fineCommand->setProperty ("schemaVersion", 6);
    fineCommand->setProperty ("pad", 0);
    fineCommand->setProperty ("value", 37.5);
    const auto fineSet = original.setPadFineTune (juce::var (fineCommand));
    const auto amplitudeSetting = [] (int pad, const char* field, double value)
    {
        auto* item = new juce::DynamicObject();
        item->setProperty ("schemaVersion", 8);
        item->setProperty ("pad", pad);
        item->setProperty ("field", field);
        item->setProperty ("value", value);
        return juce::var (item);
    };
    const auto amplitudeSet = original.setPadAmplitude (amplitudeSetting (0, "attack", 0.001))
                              && original.setPadAmplitude (amplitudeSetting (0, "decay", 0.02))
                              && original.setPadAmplitude (amplitudeSetting (0, "sustain", 0.6))
                              && original.setPadAmplitude (amplitudeSetting (0, "release", 0.03));
    const auto filterSetting = [] (int pad, const char* field, double value)
    {
        auto* item = new juce::DynamicObject();
        item->setProperty ("schemaVersion", 9);
        item->setProperty ("pad", pad);
        item->setProperty ("field", field);
        item->setProperty ("value", value);
        return juce::var (item);
    };
    const auto filterSet = original.setPadFilter (filterSetting (0, "mode", 1))
                           && original.setPadFilter (filterSetting (0, "cutoff", 5000))
                           && original.setPadFilter (filterSetting (0, "resonance", 0.8))
                           && original.setPadFilter (filterSetting (0, "depth", 12))
                           && original.setPadFilter (filterSetting (0, "attack", 0.01))
                           && original.setPadFilter (filterSetting (0, "decay", 0.02))
                           && original.setPadFilter (filterSetting (0, "sustain", 0.7))
                           && original.setPadFilter (filterSetting (0, "release", 0.03));
    const auto lfoSetting = [] (int pad, const char* field, double value)
    {
        auto* item = new juce::DynamicObject();
        item->setProperty ("schemaVersion", 10);
        item->setProperty ("pad", pad);
        item->setProperty ("field", field);
        item->setProperty ("value", value);
        return juce::var (item);
    };
    const auto lfoSet = original.setPadLfo (lfoSetting (0, "destination", 1))
                        && original.setPadLfo (lfoSetting (0, "shape", 2))
                        && original.setPadLfo (lfoSetting (0, "rate", 5))
                        && original.setPadLfo (lfoSetting (0, "depth", 12))
                        && original.setPadLfo (lfoSetting (0, "phase", 1));
    const auto invalidVoicesAccepted = original.setPadVoiceLimit (setting (0, 0));
    if (! modeSet || ! chokeSet || ! muteSet || ! soloSet || ! voicesSet || ! velocitySet
        || ! coarseSet || ! fineSet || ! amplitudeSet || ! filterSet || ! lfoSet
        || original.setPadLfo (lfoSetting (0, "destination", 3))
        || original.setPadLfo (lfoSetting (0, "shape", 1.5))
        || original.setPadLfo (lfoSetting (0, "rate", 0))
        || original.setPadLfo (lfoSetting (0, "depth", 25))
        || original.setPadLfo (lfoSetting (0, "unknown", 1))
        || original.setPadFilter (filterSetting (0, "mode", 1.5))
        || original.setPadFilter (filterSetting (0, "cutoff", 20001))
        || original.setPadFilter (filterSetting (0, "resonance", 0.1))
        || original.setPadFilter (filterSetting (0, "depth", 49))
        || original.setPadFilter (filterSetting (0, "unknown", 1))
        || original.setPadAmplitude (amplitudeSetting (0, "attack", -1.0))
        || original.setPadAmplitude (amplitudeSetting (0, "sustain", 1.1))
        || original.setPadAmplitude (amplitudeSetting (0, "unknown", 0.5))
        || original.setPadCoarseTune (setting (0, 25))
        || invalidPadAccepted || invalidChokeAccepted || invalidMuteAccepted
        || invalidVoicesAccepted)
    {
        std::cerr << "Pad setting command validation failed: " << modeSet << ' '
                  << chokeSet << ' ' << invalidPadAccepted << ' ' << invalidChokeAccepted << "\n";
        return 1;
    }
    const auto hostTextMatches = [&original] (const juce::String& name,
                                               const juce::String& text,
                                               const juce::String& unit)
    {
        for (auto* parameter : original.getParameters())
            if (parameter->getName (128) == name)
                return parameter->getCurrentValueAsText() == text
                    && parameter->getLabel() == unit;
        return false;
    };
    if (! hostTextMatches ("Pad 01 amplitude attack seconds", "0.001", "s")
        || ! hostTextMatches ("Pad 01 filter cutoff Hz", "5000", "Hz")
        || ! hostTextMatches ("Pad 01 filter envelope depth semitones", "12.0", "st")
        || ! hostTextMatches ("Pad 01 LFO rate Hz", "5.00", "Hz")
        || ! hostTextMatches ("Pad 01 LFO depth semitones", "12.0", "st"))
    {
        std::cerr << "Host parameter text or unit mismatch\n";
        return 1;
    }
    HyperrealAudioProcessor hostAutomation;
    auto* automatedCutoff = static_cast<juce::AudioProcessorParameter*> (nullptr);
    auto* automatedRate = static_cast<juce::AudioProcessorParameter*> (nullptr);
    for (auto* parameter : hostAutomation.getParameters())
    {
        if (parameter->getName (128) == "Pad 01 filter cutoff Hz")
            automatedCutoff = parameter;
        if (parameter->getName (128) == "Pad 01 LFO rate Hz")
            automatedRate = parameter;
    }
    if (automatedCutoff == nullptr || automatedRate == nullptr)
        return 1;
    automatedCutoff->setValueNotifyingHost (0.25f);
    automatedRate->setValueNotifyingHost (0.7f);
    const auto automatedSnapshot = hostAutomation.getSnapshot();
    if (static_cast<double> (automatedSnapshot.getProperty ("filterCutoff", 0.0)) <= 20.0
        || static_cast<double> (automatedSnapshot.getProperty ("lfoRate", 0.0)) <= 1.0)
    {
        std::cerr << "Host-originated automation did not reach the editor snapshot\n";
        return 1;
    }
    auto* editCommand = new juce::DynamicObject();
    editCommand->setProperty ("schemaVersion", 6);
    editCommand->setProperty ("pad", 0);
    editCommand->setProperty ("startFrame", 100);
    editCommand->setProperty ("endFrame", 4000);
    editCommand->setProperty ("fadeInFrames", 40);
    editCommand->setProperty ("fadeOutFrames", 60);
    editCommand->setProperty ("reversed", true);
    juce::var editCommandValue (editCommand);
    if (! original.setPadEdit (editCommandValue))
        return 1;
    const auto sampleRevision = static_cast<juce::int64> (
        original.getSnapshot().getProperty ("sampleRevision", -1));
    editCommand->setProperty ("sampleRevision", sampleRevision + 1);
    if (original.setPadEdit (editCommandValue))
    {
        std::cerr << "Stale edit command was accepted\n";
        return 1;
    }
    editCommand->setProperty ("sampleRevision", sampleRevision);
    if (! original.setPadEdit (editCommandValue))
        return 1;

    auto* portableRoute = new juce::DynamicObject();
    portableRoute->setProperty ("schemaVersion", 11);
    portableRoute->setProperty ("pad", 0);
    portableRoute->setProperty ("value", 3);
    auto* portablePan = new juce::DynamicObject();
    portablePan->setProperty ("schemaVersion", 12);
    portablePan->setProperty ("pad", 0);
    portablePan->setProperty ("field", "pan");
    portablePan->setProperty ("value", -0.35);
    if (! original.setPadOutput (juce::var (portableRoute))
        || ! original.setPadMixer (juce::var (portablePan)))
        return 1;

    juce::MemoryBlock state;
    original.getStateInformation (state);
    if (! static_cast<bool> (original.getSnapshot().getProperty ("kitDirty", false)))
    {
        std::cerr << "Pad edits were not marked as unsaved kit changes\n";
        return 1;
    }
    auto* guardedLoad = new juce::DynamicObject();
    guardedLoad->setProperty ("schemaVersion", 13);
    guardedLoad->setProperty ("area", "user");
    guardedLoad->setProperty ("id", "MissingKit");
    const auto guardedResult = original.loadLibraryKit (juce::var (guardedLoad));
    if (static_cast<bool> (guardedResult.getProperty ("ok", true))
        || guardedResult.getProperty ("error", {}).toString() != "UNSAVED_CHANGES")
    {
        std::cerr << "Unsaved kit changes were not guarded on replacement\n";
        return 1;
    }
    const auto kitFile = file.getSiblingFile ("hyperreal-portable-smoke.hrkit");
    juce::String kitError;
    if (! original.savePortableKit (kitFile, "Portable Smoke", kitError))
    {
        std::cerr << "Portable kit save failed: " << kitError << "\n";
        return 1;
    }
    file.deleteFile();
    HyperrealAudioProcessor kitRecall;
    if (! kitRecall.loadPortableKit (kitFile, kitError)
        || kitRecall.getSnapshot().getProperty ("status", {}).toString() != "ready"
        || static_cast<int> (kitRecall.getSnapshot().getProperty ("trimStart", -1)) != 100
        || static_cast<int> (kitRecall.getSnapshot().getProperty ("trimEnd", -1)) != 4000
        || ! static_cast<bool> (kitRecall.getSnapshot().getProperty ("muted", false)))
    {
        const auto recalled = kitRecall.getSnapshot();
        std::cerr << "Portable kit did not recall embedded audio and edits after source removal: "
                  << kitError << ", status " << recalled.getProperty ("status", {}).toString()
                  << ", trim " << static_cast<int> (recalled.getProperty ("trimStart", -1))
                  << ".." << static_cast<int> (recalled.getProperty ("trimEnd", -1)) << "\n";
        return 1;
    }
    juce::MemoryBlock roundTripState;
    kitRecall.getStateInformation (roundTripState);
    auto unpackState = [] (const juce::MemoryBlock& block)
    {
        juce::MemoryInputStream input (block.getData(), block.getSize(), false);
        input.skipNextBytes (8);
        const auto length = input.readInt();
        const auto parameterEnd = input.getPosition() + static_cast<size_t> (length);
        return std::pair { juce::ValueTree::readFromData (
                           static_cast<const char*> (block.getData()) + input.getPosition(),
                           static_cast<size_t> (length)), parameterEnd };
    };
    const auto [originalParameters, originalSampleOffset] = unpackState (state);
    const auto [recalledParameters, recalledSampleOffset] = unpackState (roundTripState);
    bool allParametersMatch = originalParameters.isValid()
                              && recalledParameters.isValid()
                              && originalParameters.getNumChildren() == recalledParameters.getNumChildren();
    for (int child = 0; allParametersMatch && child < originalParameters.getNumChildren(); ++child)
    {
        const auto original = originalParameters.getChild (child);
        const auto recalled = recalledParameters.getChild (child);
        const auto originalValue = static_cast<double> (original.getProperty ("value"));
        const auto recalledValue = static_cast<double> (recalled.getProperty ("value"));
        allParametersMatch = original.getProperty ("id") == recalled.getProperty ("id")
                             && std::abs (originalValue - recalledValue)
                                    <= std::max (1.0e-6, std::abs (originalValue) * 1.0e-6);
        if (! allParametersMatch)
            std::cerr << "Portable kit parameter differs: "
                      << original.getProperty ("id").toString() << "\n";
    }
    const auto originalSampleSize = state.getSize() - originalSampleOffset;
    const auto recalledSampleSize = roundTripState.getSize() - recalledSampleOffset;
    const bool sampleDataMatches = originalSampleSize == recalledSampleSize
                                   && std::memcmp (
                                          static_cast<const char*> (state.getData()) + originalSampleOffset,
                                          static_cast<const char*> (roundTripState.getData()) + recalledSampleOffset,
                                          originalSampleSize) == 0;
    if (! allParametersMatch || ! sampleDataMatches
        || static_cast<int> (kitRecall.getSnapshot().getProperty ("padOutput", -1)) != 3
        || std::abs (static_cast<double> (
               kitRecall.getSnapshot().getProperty ("padPan", 0.0)) + 0.35) > 0.01)
    {
        std::cerr << "Portable kit did not preserve all parameters, routing, and sample data\n";
        return 1;
    }
    // The source kit intentionally saved pad 1 muted and pad 2 soloed.
    // Clear those performance flags only after verifying their recall.
    kitRecall.setPadMute (setting (0, 0));
    kitRecall.setPadSolo (setting (1, 0));
    kitRecall.prepareToPlay (44100.0, 128);
    juce::AudioBuffer<float> kitAudio (2, 128);
    juce::MidiBuffer kitMidi;
    kitMidi.addEvent (juce::MidiMessage::noteOn (1, 36, static_cast<juce::uint8> (127)), 0);
    kitRecall.processBlock (kitAudio, kitMidi);
    if (kitAudio.getMagnitude (0, 0, 128) < 0.01f)
    {
        std::cerr << "Portable kit recalled metadata but not audible sample data\n";
        return 1;
    }
    juce::ZipFile kitArchive (kitFile);
    if (kitArchive.getNumEntries() != 2
        || kitArchive.getIndexOfFileName ("manifest.json") < 0
        || kitArchive.getIndexOfFileName ("media/pad-01.hrsa") < 0)
    {
        std::cerr << "Portable kit is missing its manifest or source media\n";
        return 1;
    }
    auto manifestStream = std::unique_ptr<juce::InputStream> (
        kitArchive.createStreamForEntry (kitArchive.getIndexOfFileName ("manifest.json")));
    juce::MemoryBlock manifestBytes;
    if (manifestStream == nullptr || manifestStream->readIntoMemoryBlock (manifestBytes) == 0)
        return 1;
    const auto manifest = juce::JSON::parse (juce::String::fromUTF8 (
        static_cast<const char*> (manifestBytes.getData()), static_cast<int> (manifestBytes.getSize())));
    if (static_cast<int> (manifest.getProperty ("schemaVersion", 0)) != 1
        || ! manifest.getProperty ("parameters", {}).isObject()
        || manifest.getProperty ("pads", {}).getArray() == nullptr)
    {
        std::cerr << "Portable kit manifest omitted settings or pads\n";
        return 1;
    }
    const auto libraryRoot = file.getSiblingFile (
        "hyperreal-library-smoke-" + juce::Uuid().toString());
    const auto factoryKits = libraryRoot.getChildFile ("Factory Kits");
    const auto myKits = libraryRoot.getChildFile ("My Kits");
    if (! factoryKits.createDirectory())
        return 1;
    hyperreal::KitLibrary library (factoryKits, myKits);
    juce::String personalId;
    if (! library.saveNew (state, "Personal Smoke", personalId, kitError)
        || personalId.isEmpty() || library.list().size() != 1
        || library.list().front().area != hyperreal::KitLibrary::Area::user
        || library.list().front().name != "Personal Smoke"
        || ! library.saveExisting (state, personalId, kitError))
    {
        std::cerr << "My Kits storage failed: " << kitError << "\n";
        return 1;
    }
    const auto personalPath = myKits.getChildFile (personalId + ".hrkit");
    const auto loadedRevision = library.revision (hyperreal::KitLibrary::Area::user, personalId);
    if (loadedRevision.isEmpty()
        || ! hyperreal::PortableKit::save (state, personalPath, "Changed Elsewhere", kitError)
        || library.saveExisting (state, personalId, kitError, loadedRevision)
        || ! kitError.containsIgnoreCase ("changed in another instance")
        || hyperreal::PortableKit::inspectName (personalPath) != "Changed Elsewhere")
    {
        std::cerr << "Concurrent My Kit overwrite was not guarded: " << kitError << "\n";
        return 1;
    }
    if (! original.savePortableKit (factoryKits.getChildFile ("FactoryDemo.hrkit"),
                                    "Factory Smoke", kitError)
        || library.list().size() != 2
        || library.remove ("../FactoryDemo", kitError)
        || ! factoryKits.getChildFile ("FactoryDemo.hrkit").existsAsFile()
        || ! library.remove (personalId, kitError)
        || library.list().size() != 1)
    {
        std::cerr << "Factory/My Kits write boundary failed\n";
        return 1;
    }
    libraryRoot.deleteRecursively();
    const auto incompleteKit = file.getSiblingFile ("hyperreal-incomplete-smoke.hrkit");
    {
        juce::ZipFile::Builder builder;
        builder.addEntry (std::make_unique<juce::MemoryInputStream> (
                              manifestBytes.getData(), manifestBytes.getSize(), false),
                          0, "manifest.json", juce::Time::getCurrentTime());
        auto stream = std::unique_ptr<juce::FileOutputStream> (incompleteKit.createOutputStream());
        if (stream == nullptr || ! builder.writeToStream (*stream, nullptr))
            return 1;
    }
    const auto beforeFailure = kitRecall.getSnapshot().getProperty ("sampleRevision", -1);
    int missingPad = -1;
    if (kitRecall.loadPortableKit (incompleteKit, kitError, &missingPad)
        || ! kitError.containsIgnoreCase ("missing")
        || missingPad != 0
        || kitRecall.getSnapshot().getProperty ("sampleRevision", -1) != beforeFailure)
    {
        std::cerr << "Incomplete portable kit replaced the active sample\n";
        return 1;
    }
    const auto missingMedia = file.getSiblingFile ("hyperreal-relink-media.hrsa");
    const auto repairedKit = file.getSiblingFile ("hyperreal-repaired-smoke.hrkit");
    auto mediaStream = std::unique_ptr<juce::InputStream> (
        kitArchive.createStreamForEntry (kitArchive.getIndexOfFileName ("media/pad-01.hrsa")));
    juce::MemoryBlock mediaBytes;
    if (mediaStream == nullptr || mediaStream->readIntoMemoryBlock (mediaBytes) == 0
        || ! missingMedia.replaceWithData (mediaBytes.getData(), mediaBytes.getSize()))
        return 1;
    const auto wrongMedia = file.getSiblingFile ("hyperreal-wrong-media.hrsa");
    auto wrongBytes = mediaBytes;
    static_cast<char*> (wrongBytes.getData())[wrongBytes.getSize() - 1] ^= 1;
    if (! wrongMedia.replaceWithData (wrongBytes.getData(), wrongBytes.getSize()))
        return 1;
    const auto corruptKit = file.getSiblingFile ("hyperreal-corrupt-media.hrkit");
    {
        juce::ZipFile::Builder builder;
        builder.addEntry (std::make_unique<juce::MemoryInputStream> (
                              manifestBytes.getData(), manifestBytes.getSize(), false),
                          0, "manifest.json", juce::Time::getCurrentTime());
        builder.addEntry (std::make_unique<juce::MemoryInputStream> (
                              wrongBytes.getData(), wrongBytes.getSize(), false),
                          0, "media/pad-01.hrsa", juce::Time::getCurrentTime());
        auto stream = std::unique_ptr<juce::FileOutputStream> (corruptKit.createOutputStream());
        if (stream == nullptr || ! builder.writeToStream (*stream, nullptr))
            return 1;
    }
    if (kitRecall.loadPortableKit (corruptKit, kitError)
        || ! kitError.containsIgnoreCase ("content identifier")
        || kitRecall.getSnapshot().getProperty ("sampleRevision", -1) != beforeFailure)
    {
        std::cerr << "Corrupted kit media was accepted or changed the active sound\n";
        return 1;
    }
    corruptKit.deleteFile();
    if (kitRecall.relinkPortableKit (incompleteKit, wrongMedia,
                                     repairedKit, kitError)
        || repairedKit.existsAsFile()
        || ! kitRecall.relinkPortableKit (incompleteKit, missingMedia, repairedKit, kitError))
    {
        std::cerr << "Missing media relink failed or accepted a wrong candidate: "
                  << kitError << "\n";
        return 1;
    }
    HyperrealAudioProcessor repairedRecall;
    if (! repairedRecall.loadPortableKit (repairedKit, kitError)
        || repairedRecall.getSnapshot().getProperty ("status", {}).toString() != "ready"
        || kitRecall.getSnapshot().getProperty ("sampleRevision", -1) != beforeFailure)
    {
        std::cerr << "Repaired kit did not recall without changing the active sound\n";
        return 1;
    }
    const auto repairedFromWav = file.getSiblingFile ("hyperreal-repaired-from-wav.hrkit");
    if (! file.replaceWithData (originalWavBytes.getData(), originalWavBytes.getSize())
        || ! kitRecall.relinkPortableKit (incompleteKit, file, repairedFromWav, kitError))
    {
        std::cerr << "Original WAV did not relink by content ID: " << kitError << "\n";
        return 1;
    }
    HyperrealAudioProcessor wavRepairRecall;
    if (! wavRepairRecall.loadPortableKit (repairedFromWav, kitError)
        || wavRepairRecall.getSnapshot().getProperty ("status", {}).toString() != "ready")
        return 1;
    auto twoPadSource = std::make_unique<HyperrealAudioProcessor>();
    if (! twoPadSource->loadPortableKit (kitFile, kitError)
        || ! twoPadSource->copyPad (0) || ! twoPadSource->pastePad (1))
        return 1;
    const auto twoPadKit = file.getSiblingFile ("hyperreal-two-pad.hrkit");
    const auto twoPadBroken = file.getSiblingFile ("hyperreal-two-pad-broken.hrkit");
    const auto twoPadRepaired = file.getSiblingFile ("hyperreal-two-pad-repaired.hrkit");
    if (! twoPadSource->savePortableKit (twoPadKit, "Two Pad Search", kitError))
        return 1;
    juce::ZipFile twoPadArchive (twoPadKit);
    auto twoManifest = std::unique_ptr<juce::InputStream> (
        twoPadArchive.createStreamForEntry (twoPadArchive.getIndexOfFileName ("manifest.json")));
    juce::MemoryBlock twoManifestBytes;
    if (twoManifest == nullptr || twoManifest->readIntoMemoryBlock (twoManifestBytes) == 0)
        return 1;
    {
        juce::ZipFile::Builder builder;
        builder.addEntry (std::make_unique<juce::MemoryInputStream> (
                              twoManifestBytes.getData(), twoManifestBytes.getSize(), false),
                          0, "manifest.json", juce::Time::getCurrentTime());
        auto stream = std::unique_ptr<juce::FileOutputStream> (twoPadBroken.createOutputStream());
        if (stream == nullptr || ! builder.writeToStream (*stream, nullptr))
            return 1;
    }
    const auto searchFolder = file.getSiblingFile ("hyperreal-search-" + juce::Uuid().toString());
    const auto nestedFolder = searchFolder.getChildFile ("nested");
    const auto searchSample = nestedFolder.getChildFile (file.getFileName());
    if (! nestedFolder.createDirectory()
        || ! searchSample.replaceWithData (originalWavBytes.getData(), originalWavBytes.getSize())
        || ! searchFolder.getChildFile ("decoy.hrsa").replaceWithData (
               wrongBytes.getData(), wrongBytes.getSize()))
        return 1;
    std::atomic_bool cancelled { true };
    if (twoPadSource->searchPortableKit (twoPadBroken, searchFolder, twoPadRepaired,
                                         cancelled, kitError)
        || kitError != "CANCELLED" || twoPadRepaired.existsAsFile())
    {
        std::cerr << "Cancelled folder search wrote a kit\n";
        return 1;
    }
    cancelled.store (false);
    const auto noMatchFolder = searchFolder.getChildFile ("no-match");
    if (! noMatchFolder.createDirectory()
        || ! noMatchFolder.getChildFile ("wrong.hrsa").replaceWithData (
               wrongBytes.getData(), wrongBytes.getSize())
        || twoPadSource->searchPortableKit (twoPadBroken, noMatchFolder, twoPadRepaired,
                                             cancelled, kitError)
        || twoPadRepaired.existsAsFile())
    {
        std::cerr << "Folder search accepted mismatched media or wrote a partial kit\n";
        return 1;
    }
    cancelled.store (false);
    if (! twoPadSource->searchPortableKit (twoPadBroken, searchFolder, twoPadRepaired,
                                           cancelled, kitError))
    {
        std::cerr << "Two missing samples were not recovered from folder: "
                  << kitError << "\n";
        return 1;
    }
    auto twoPadRecall = std::make_unique<HyperrealAudioProcessor>();
    if (! twoPadRecall->loadPortableKit (twoPadRepaired, kitError)
        || ! twoPadRecall->selectPad (1)
        || twoPadRecall->getSnapshot().getProperty ("status", {}).toString() != "ready"
        || ! twoPadBroken.existsAsFile())
    {
        std::cerr << "Folder-repaired kit did not recall both samples\n";
        return 1;
    }
    searchFolder.deleteRecursively();
    twoPadRepaired.deleteFile();
    twoPadBroken.deleteFile();
    twoPadKit.deleteFile();
    file.deleteFile();
    repairedFromWav.deleteFile();
    repairedKit.deleteFile();
    missingMedia.deleteFile();
    wrongMedia.deleteFile();
    const auto unsafeKit = file.getSiblingFile ("hyperreal-unsafe-smoke.hrkit");
    {
        juce::ZipFile::Builder builder;
        builder.addEntry (std::make_unique<juce::MemoryInputStream> (
                              manifestBytes.getData(), manifestBytes.getSize(), false),
                          0, "manifest.json", juce::Time::getCurrentTime());
        builder.addEntry (std::make_unique<juce::MemoryInputStream> (
                              manifestBytes.getData(), manifestBytes.getSize(), false),
                          0, "../escape.hrsa", juce::Time::getCurrentTime());
        auto stream = std::unique_ptr<juce::FileOutputStream> (unsafeKit.createOutputStream());
        if (stream == nullptr || ! builder.writeToStream (*stream, nullptr))
            return 1;
    }
    if (kitRecall.loadPortableKit (unsafeKit, kitError)
        || ! kitError.containsIgnoreCase ("unsafe")
        || kitRecall.getSnapshot().getProperty ("sampleRevision", -1) != beforeFailure)
    {
        std::cerr << "Unsafe archive path was accepted or changed the active kit\n";
        return 1;
    }
    unsafeKit.deleteFile();
    const auto futureKit = file.getSiblingFile ("hyperreal-future-schema.hrkit");
    {
        auto futureManifest = juce::JSON::parse (juce::String::fromUTF8 (
            static_cast<const char*> (manifestBytes.getData()),
            static_cast<int> (manifestBytes.getSize())));
        futureManifest.getDynamicObject()->setProperty ("schemaVersion", 2);
        const auto futureBytes = juce::JSON::toString (futureManifest);
        juce::ZipFile::Builder builder;
        builder.addEntry (std::make_unique<juce::MemoryInputStream> (
                              futureBytes.toRawUTF8(), static_cast<size_t> (futureBytes.getNumBytesAsUTF8()),
                              true),
                          0, "manifest.json", juce::Time::getCurrentTime());
        auto stream = std::unique_ptr<juce::FileOutputStream> (futureKit.createOutputStream());
        if (stream == nullptr || ! builder.writeToStream (*stream, nullptr))
            return 1;
    }
    if (kitRecall.loadPortableKit (futureKit, kitError)
        || ! kitError.containsIgnoreCase ("unsupported future schema")
        || kitRecall.getSnapshot().getProperty ("sampleRevision", -1) != beforeFailure)
    {
        std::cerr << "Future kit schema was accepted or changed the active sound\n";
        return 1;
    }
    futureKit.deleteFile();
    incompleteKit.deleteFile();
    kitFile.deleteFile();

    // Build a Phase 2 envelope from the saved parameter tree and the known sample.
    // The previous release stored one sample directly after the HRP2 header.
    juce::MemoryInputStream stateReader (state.getData(), state.getSize(), false);
    char stateHeader[4] {};
    stateReader.read (stateHeader, 4);
    stateReader.readInt();
    const auto parameterSize = stateReader.readInt();
    juce::MemoryBlock parameterBytes (static_cast<size_t> (parameterSize));
    stateReader.read (parameterBytes.getData(), parameterSize);
    const auto phase7SampleOffset = static_cast<size_t> (stateReader.getPosition());
    juce::MemoryBlock phase7Samples (
        static_cast<const char*> (state.getData()) + phase7SampleOffset,
        state.getSize() - phase7SampleOffset);
    juce::MemoryBlock legacySamples;
    {
        juce::MemoryOutputStream output (legacySamples, false);
        for (int pad = 0; pad < SampleEngine::padCount; ++pad)
        {
            const auto present = stateReader.readByte();
            output.writeByte (present);
            if (present == 0)
                continue;
            const auto name = stateReader.readString();
            const auto rate = stateReader.readDouble();
            const auto channels = stateReader.readInt();
            const auto count = stateReader.readInt();
            output.writeString (name);
            output.writeDouble (rate);
            output.writeInt (channels);
            output.writeInt (count);
            for (int channel = 0; channel < channels; ++channel)
                for (int frame = 0; frame < count; ++frame)
                    output.writeFloat (stateReader.readFloat());
            for (int field = 0; field < 4; ++field)
                stateReader.readInt();
            stateReader.readByte();
        }
    }
    if (stateReader.getNumBytesRemaining() != 0)
        return 1;
    auto phase6Parameters = juce::ValueTree::readFromData (parameterBytes.getData(),
                                                           parameterBytes.getSize());
    phase6Parameters.setProperty ("schema_version", 6, nullptr);
    for (int child = phase6Parameters.getNumChildren() - 1; child >= 0; --child)
    {
        const auto id = phase6Parameters.getChild (child).getProperty ("id").toString();
        if (id.contains (".coarse.") || id.contains (".fine.")
            || id.contains (".amp.") || id.contains (".filter.") || id.contains (".lfo."))
            phase6Parameters.removeChild (child, nullptr);
    }
    auto phase5Parameters = juce::ValueTree::readFromData (parameterBytes.getData(),
                                                           parameterBytes.getSize());
    phase5Parameters.setProperty ("schema_version", 5, nullptr);
    for (int child = phase5Parameters.getNumChildren() - 1; child >= 0; --child)
    {
        const auto id = phase5Parameters.getChild (child).getProperty ("id").toString();
        if (id.contains (".voices.") || id.contains (".velocity.")
            || id.contains (".coarse.") || id.contains (".fine.")
            || id.contains (".amp.") || id.contains (".filter.") || id.contains (".lfo."))
            phase5Parameters.removeChild (child, nullptr);
    }
    auto phase4Parameters = juce::ValueTree::readFromData (parameterBytes.getData(),
                                                           parameterBytes.getSize());
    phase4Parameters.setProperty ("schema_version", 4, nullptr);
    for (int child = phase4Parameters.getNumChildren() - 1; child >= 0; --child)
    {
        const auto id = phase4Parameters.getChild (child).getProperty ("id").toString();
        if (id.contains (".mute.") || id.contains (".solo.")
            || id.contains (".voices.") || id.contains (".velocity.")
            || id.contains (".coarse.") || id.contains (".fine.")
            || id.contains (".amp.") || id.contains (".filter.") || id.contains (".lfo."))
            phase4Parameters.removeChild (child, nullptr);
    }
    auto makePreviousState = [&legacySamples] (const juce::ValueTree& tree,
                                              const char* magic, int version)
    {
        juce::MemoryBlock parameterData;
        {
            juce::MemoryOutputStream parameterOutput (parameterData, false);
            tree.writeToStream (parameterOutput);
        }
        juce::MemoryBlock previous;
        {
            juce::MemoryOutputStream output (previous, false);
            output.write (magic, 4);
            output.writeInt (version);
            output.writeInt (static_cast<int> (parameterData.getSize()));
            output.write (parameterData.getData(), parameterData.getSize());
            output.write (legacySamples.getData(), legacySamples.getSize());
        }
        return previous;
    };
    auto phase7Parameters = juce::ValueTree::readFromData (parameterBytes.getData(),
                                                           parameterBytes.getSize());
    phase7Parameters.setProperty ("schema_version", 7, nullptr);
    for (int child = phase7Parameters.getNumChildren() - 1; child >= 0; --child)
        if (phase7Parameters.getChild (child).getProperty ("id").toString().contains (".amp.")
            || phase7Parameters.getChild (child).getProperty ("id").toString().contains (".filter.")
            || phase7Parameters.getChild (child).getProperty ("id").toString().contains (".lfo."))
            phase7Parameters.removeChild (child, nullptr);
    juce::MemoryBlock phase7State;
    {
        juce::MemoryBlock phase7ParameterBytes;
        juce::MemoryOutputStream parametersOutput (phase7ParameterBytes, false);
        phase7Parameters.writeToStream (parametersOutput);
        juce::MemoryOutputStream output (phase7State, false);
        output.write ("HRP7", 4);
        output.writeInt (7);
        output.writeInt (static_cast<int> (phase7ParameterBytes.getSize()));
        output.write (phase7ParameterBytes.getData(), phase7ParameterBytes.getSize());
        output.write (phase7Samples.getData(), phase7Samples.getSize());
    }
    auto phase8Parameters = juce::ValueTree::readFromData (parameterBytes.getData(),
                                                           parameterBytes.getSize());
    phase8Parameters.setProperty ("schema_version", 8, nullptr);
    for (int child = phase8Parameters.getNumChildren() - 1; child >= 0; --child)
        if (phase8Parameters.getChild (child).getProperty ("id").toString().contains (".filter.")
            || phase8Parameters.getChild (child).getProperty ("id").toString().contains (".lfo."))
            phase8Parameters.removeChild (child, nullptr);
    juce::MemoryBlock phase8State;
    {
        juce::MemoryBlock phase8ParameterBytes;
        juce::MemoryOutputStream parametersOutput (phase8ParameterBytes, false);
        phase8Parameters.writeToStream (parametersOutput);
        juce::MemoryOutputStream output (phase8State, false);
        output.write ("HRP8", 4);
        output.writeInt (8);
        output.writeInt (static_cast<int> (phase8ParameterBytes.getSize()));
        output.write (phase8ParameterBytes.getData(), phase8ParameterBytes.getSize());
        output.write (phase7Samples.getData(), phase7Samples.getSize());
    }
    auto phase9Parameters = juce::ValueTree::readFromData (parameterBytes.getData(),
                                                           parameterBytes.getSize());
    phase9Parameters.setProperty ("schema_version", 9, nullptr);
    for (int child = phase9Parameters.getNumChildren() - 1; child >= 0; --child)
        if (phase9Parameters.getChild (child).getProperty ("id").toString().contains (".lfo."))
            phase9Parameters.removeChild (child, nullptr);
    juce::MemoryBlock phase9State;
    {
        juce::MemoryBlock phase9ParameterBytes;
        juce::MemoryOutputStream parametersOutput (phase9ParameterBytes, false);
        phase9Parameters.writeToStream (parametersOutput);
        juce::MemoryOutputStream output (phase9State, false);
        output.write ("HRP9", 4);
        output.writeInt (9);
        output.writeInt (static_cast<int> (phase9ParameterBytes.getSize()));
        output.write (phase9ParameterBytes.getData(), phase9ParameterBytes.getSize());
        output.write (phase7Samples.getData(), phase7Samples.getSize());
    }
    const auto phase6State = makePreviousState (phase6Parameters, "HRP6", 6);
    const auto phase5State = makePreviousState (phase5Parameters, "HRP5", 5);
    const auto phase4State = makePreviousState (phase4Parameters, "HRP4", 4);
    auto phase3Parameters = juce::ValueTree::readFromData (parameterBytes.getData(),
                                                           parameterBytes.getSize());
    phase3Parameters.setProperty ("schema_version", 3, nullptr);
    for (int child = phase3Parameters.getNumChildren() - 1; child >= 0; --child)
    {
        const auto id = phase3Parameters.getChild (child).getProperty ("id").toString();
        if (id.contains (".mode.") || id.contains (".choke.")
            || id.contains (".mute.") || id.contains (".solo.")
            || id.contains (".voices.") || id.contains (".velocity.")
            || id.contains (".coarse.") || id.contains (".fine.")
            || id.contains (".amp.") || id.contains (".filter.") || id.contains (".lfo."))
            phase3Parameters.removeChild (child, nullptr);
    }
    const auto phase3State = makePreviousState (phase3Parameters, "HRP3", 3);
    auto phase2Parameters = juce::ValueTree::readFromData (parameterBytes.getData(),
                                                           parameterBytes.getSize());
    phase2Parameters.setProperty ("schema_version", 2, nullptr);
    for (int child = phase2Parameters.getNumChildren() - 1; child >= 0; --child)
    {
        const auto id = phase2Parameters.getChild (child).getProperty ("id").toString();
        if (id.contains (".mode.") || id.contains (".choke.")
            || id.contains (".mute.") || id.contains (".solo.")
            || id.contains (".voices.") || id.contains (".velocity.")
            || id.contains (".coarse.") || id.contains (".fine.")
            || id.contains (".amp.") || id.contains (".filter.") || id.contains (".lfo."))
            phase2Parameters.removeChild (child, nullptr);
    }
    juce::MemoryBlock phase2ParameterBytes;
    {
        juce::MemoryOutputStream parametersOutput (phase2ParameterBytes, false);
        phase2Parameters.writeToStream (parametersOutput);
    }
    juce::MemoryBlock phase2State;
    {
        juce::MemoryOutputStream output (phase2State, false);
        output.write ("HRP2", 4);
        output.writeInt (2);
        output.writeInt (static_cast<int> (phase2ParameterBytes.getSize()));
        output.write (phase2ParameterBytes.getData(), phase2ParameterBytes.getSize());
        output.writeByte (1);
        output.writeString ("phase2-legacy.wav");
        output.writeDouble (44100.0);
        output.writeInt (2);
        output.writeInt (frames);
        for (int frame = 0; frame < frames; ++frame)
            output.writeFloat (static_cast<float> (
                static_cast<int> (std::sin (frame * 0.1) * 16000.0) / 32768.0));
        for (int frame = 0; frame < frames; ++frame)
            output.writeFloat (0.0f);
    }

    HyperrealAudioProcessor restored;
    restored.setStateInformation (state.getData(), static_cast<int> (state.getSize()));
    restored.prepareToPlay (44100.0, 128);
    const auto snapshot = restored.getSnapshot();
    if (snapshot.getProperty ("status", {}).toString() != "ready"
        || std::abs (static_cast<double> (snapshot.getProperty ("masterGain", 0.0)) - 0.5) > 0.001
        || static_cast<int> (snapshot.getProperty ("padMode", -1)) != 1
        || static_cast<int> (snapshot.getProperty ("chokeGroup", -1)) != 2
        || static_cast<int> (snapshot.getProperty ("voiceLimit", -1)) != 1
        || static_cast<int> (snapshot.getProperty ("velocityCurve", -1)) != 2
        || static_cast<int> (snapshot.getProperty ("coarseTune", -1)) != 7
        || std::abs (static_cast<double> (snapshot.getProperty ("fineTune", 0.0)) - 37.5) > 0.11
        || std::abs (static_cast<double> (snapshot.getProperty ("ampAttack", -1.0)) - 0.001) > 0.001
        || std::abs (static_cast<double> (snapshot.getProperty ("ampDecay", -1.0)) - 0.02) > 0.001
        || std::abs (static_cast<double> (snapshot.getProperty ("ampSustain", -1.0)) - 0.6) > 0.001
        || std::abs (static_cast<double> (snapshot.getProperty ("ampRelease", -1.0)) - 0.03) > 0.001
        || static_cast<int> (snapshot.getProperty ("filterMode", -1)) != 1
        || std::abs (static_cast<double> (snapshot.getProperty ("filterCutoff", -1.0)) - 5000.0) > 1.0
        || std::abs (static_cast<double> (snapshot.getProperty ("filterResonance", -1.0)) - 0.8) > 0.02
        || std::abs (static_cast<double> (snapshot.getProperty ("filterDepth", -100.0)) - 12.0) > 0.11
        || std::abs (static_cast<double> (snapshot.getProperty ("filterSustain", -1.0)) - 0.7) > 0.001
        || static_cast<int> (snapshot.getProperty ("lfoDestination", -1)) != 1
        || static_cast<int> (snapshot.getProperty ("lfoShape", -1)) != 2
        || std::abs (static_cast<double> (snapshot.getProperty ("lfoRate", -1.0)) - 5.0) > 0.1
        || std::abs (static_cast<double> (snapshot.getProperty ("lfoDepth", -1.0)) - 12.0) > 0.1
        || static_cast<int> (snapshot.getProperty ("lfoPhaseMode", -1)) != 1
        || static_cast<int> (snapshot.getProperty ("trimStart", -1)) != 100
        || static_cast<int> (snapshot.getProperty ("trimEnd", -1)) != 4000
        || ! static_cast<bool> (snapshot.getProperty ("reverse", false))
        || ! static_cast<bool> (snapshot.getProperty ("muted", false))
        || ! restored.selectPad (1)
        || ! static_cast<bool> (restored.getSnapshot().getProperty ("solo", false)))
    {
        std::cerr << "Full project state did not restore\n";
        return 1;
    }
    restored.selectPad (0);
    restored.setStateInformation (state.getData(), static_cast<int> (state.getSize()) - 1);
    if (restored.getSnapshot().getProperty ("status", {}).toString() != "ready"
        || std::abs (static_cast<double> (
            restored.getSnapshot().getProperty ("masterGain", 0.0)) - 0.5) > 0.001)
    {
        std::cerr << "Malformed state replaced the active project\n";
        return 1;
    }

    juce::AudioBuffer<float> audio (2, 128);
    juce::MidiBuffer midi;
    midi.addEvent (juce::MidiMessage::noteOn (1, 36, static_cast<juce::uint8> (127)), 0);
    restored.setPadMute (setting (0, 0));
    restored.setPadSolo (setting (1, 0));
    restored.processBlock (audio, midi);
    const auto magnitude = audio.getMagnitude (0, 0, 128);
    if (magnitude < 0.15f || magnitude > 0.3f)
    {
        std::cerr << "Restored playback or master gain failed: " << magnitude << "\n";
        return 1;
    }

    HyperrealAudioProcessor migrated;
    migrated.setStateInformation (phase2State.getData(), static_cast<int> (phase2State.getSize()));
    migrated.prepareToPlay (44100.0, 128);
    if (migrated.getSnapshot().getProperty ("status", {}).toString() != "ready"
        || ! migrated.selectPad (1)
        || migrated.getSnapshot().getProperty ("status", {}).toString() != "empty")
    {
        std::cerr << "Phase 2 project migration failed\n";
        return 1;
    }
    migrated.selectPad (0);
    midi.addEvent (juce::MidiMessage::noteOn (1, 36, static_cast<juce::uint8> (127)), 0);
    migrated.processBlock (audio, midi);
    if (audio.getMagnitude (0, 0, 128) < 0.15f)
    {
        std::cerr << "Migrated Phase 2 sample did not play\n";
        return 1;
    }
    migrated.prepareToPlay (44100.0, 128);
    auto* fullGain = new juce::DynamicObject();
    fullGain->setProperty ("schemaVersion", 1);
    fullGain->setProperty ("value", 1.0);
    if (! migrated.setMasterGain (juce::var (fullGain)))
        return 1;
    midi.clear();
    for (int voice = 0; voice < 4; ++voice)
        midi.addEvent (juce::MidiMessage::noteOn (
            1, 36, static_cast<juce::uint8> (127)), 0);
    migrated.processBlock (audio, midi);
    const auto clipSnapshot = migrated.getSnapshot();
    if (static_cast<double> (clipSnapshot.getProperty ("masterPeakLeft", 0.0)) < 1.0
        || ! static_cast<bool> (clipSnapshot.getProperty ("masterClipLeft", false))
        || static_cast<double> (clipSnapshot.getProperty ("masterPeakRight", 1.0)) != 0.0
        || static_cast<bool> (clipSnapshot.getProperty ("masterClipRight", true)))
    {
        std::cerr << "Stereo master meter missed a left-only clipped output block\n";
        return 1;
    }
    midi.clear();
    for (int block = 0; block < 350; ++block)
        migrated.processBlock (audio, midi);
    const auto quietSnapshot = migrated.getSnapshot();
    if (static_cast<bool> (quietSnapshot.getProperty ("masterClipLeft", true))
        || static_cast<bool> (quietSnapshot.getProperty ("masterClipRight", true))
        || static_cast<double> (quietSnapshot.getProperty ("masterPeakLeft", 1.0)) >= 0.5
        || static_cast<double> (quietSnapshot.getProperty ("masterPeakRight", 1.0)) != 0.0)
    {
        std::cerr << "Master meter did not release after silence\n";
        return 1;
    }
    juce::MemoryBlock rightOnlyState;
    {
        juce::MemoryOutputStream output (rightOnlyState, false);
        output.write ("HRP2", 4);
        output.writeInt (2);
        output.writeInt (static_cast<int> (phase2ParameterBytes.getSize()));
        output.write (phase2ParameterBytes.getData(), phase2ParameterBytes.getSize());
        output.writeByte (1);
        output.writeString ("phase2-right-only.wav");
        output.writeDouble (44100.0);
        output.writeInt (2);
        output.writeInt (frames);
        for (int frame = 0; frame < frames; ++frame)
            output.writeFloat (0.0f);
        for (int frame = 0; frame < frames; ++frame)
            output.writeFloat (static_cast<float> (
                static_cast<int> (std::sin (frame * 0.1) * 16000.0) / 32768.0));
    }
    HyperrealAudioProcessor rightOnly;
    rightOnly.setStateInformation (rightOnlyState.getData(), static_cast<int> (rightOnlyState.getSize()));
    rightOnly.prepareToPlay (44100.0, 128);
    auto* rightGain = new juce::DynamicObject();
    rightGain->setProperty ("schemaVersion", 1);
    rightGain->setProperty ("value", 1.0);
    if (! rightOnly.setMasterGain (juce::var (rightGain)))
        return 1;
    midi.clear();
    for (int voice = 0; voice < 4; ++voice)
        midi.addEvent (juce::MidiMessage::noteOn (
            1, 36, static_cast<juce::uint8> (127)), 0);
    rightOnly.processBlock (audio, midi);
    const auto rightSnapshot = rightOnly.getSnapshot();
    if (static_cast<double> (rightSnapshot.getProperty ("masterPeakRight", 0.0)) < 1.0
        || ! static_cast<bool> (rightSnapshot.getProperty ("masterClipRight", false))
        || static_cast<double> (rightSnapshot.getProperty ("masterPeakLeft", 1.0)) != 0.0
        || static_cast<bool> (rightSnapshot.getProperty ("masterClipLeft", true)))
    {
        std::cerr << "Stereo master meter missed a right-only clipped output block\n";
        return 1;
    }
    HyperrealAudioProcessor phase3Migrated;
    phase3Migrated.setStateInformation (phase3State.getData(), static_cast<int> (phase3State.getSize()));
    if (phase3Migrated.getSnapshot().getProperty ("status", {}).toString() != "ready"
        || static_cast<int> (phase3Migrated.getSnapshot().getProperty ("padMode", -1)) != 0
        || static_cast<int> (phase3Migrated.getSnapshot().getProperty ("chokeGroup", -1)) != 0)
    {
        std::cerr << "Phase 3 project migration failed\n";
        return 1;
    }
    HyperrealAudioProcessor phase4Migrated;
    phase4Migrated.setStateInformation (phase4State.getData(), static_cast<int> (phase4State.getSize()));
    if (phase4Migrated.getSnapshot().getProperty ("status", {}).toString() != "ready"
        || static_cast<int> (phase4Migrated.getSnapshot().getProperty ("padMode", -1)) != 1
        || static_cast<int> (phase4Migrated.getSnapshot().getProperty ("chokeGroup", -1)) != 2
        || static_cast<bool> (phase4Migrated.getSnapshot().getProperty ("muted", true)))
    {
        std::cerr << "Phase 4 project migration failed\n";
        return 1;
    }
    HyperrealAudioProcessor phase5Migrated;
    phase5Migrated.setStateInformation (phase5State.getData(), static_cast<int> (phase5State.getSize()));
    if (phase5Migrated.getSnapshot().getProperty ("status", {}).toString() != "ready"
        || static_cast<int> (phase5Migrated.getSnapshot().getProperty ("voiceLimit", -1)) != 4
        || static_cast<int> (phase5Migrated.getSnapshot().getProperty ("velocityCurve", -1)) != 1)
    {
        std::cerr << "Phase 5 project migration failed\n";
        return 1;
    }
    HyperrealAudioProcessor phase6Migrated;
    phase6Migrated.setStateInformation (phase6State.getData(), static_cast<int> (phase6State.getSize()));
    if (phase6Migrated.getSnapshot().getProperty ("status", {}).toString() != "ready"
        || static_cast<int> (phase6Migrated.getSnapshot().getProperty ("trimStart", -1)) != 0
        || static_cast<int> (phase6Migrated.getSnapshot().getProperty ("trimEnd", -1)) != frames
        || static_cast<int> (phase6Migrated.getSnapshot().getProperty ("coarseTune", -1)) != 0)
    {
        std::cerr << "Phase 6 project migration failed\n";
        return 1;
    }
    HyperrealAudioProcessor phase7Migrated;
    phase7Migrated.setStateInformation (phase7State.getData(), static_cast<int> (phase7State.getSize()));
    const auto phase7Snapshot = phase7Migrated.getSnapshot();
    if (phase7Snapshot.getProperty ("status", {}).toString() != "ready"
        || static_cast<int> (phase7Snapshot.getProperty ("trimStart", -1)) != 100
        || std::abs (static_cast<double> (phase7Snapshot.getProperty ("ampAttack", -1.0))) > 0.001
        || static_cast<int> (phase7Snapshot.getProperty ("filterMode", -1)) != 0
        || std::abs (static_cast<double> (phase7Snapshot.getProperty ("ampSustain", -1.0)) - 1.0) > 0.001)
    {
        std::cerr << "Phase 7 project migration failed\n";
        return 1;
    }
    HyperrealAudioProcessor phase8Migrated;
    phase8Migrated.setStateInformation (phase8State.getData(), static_cast<int> (phase8State.getSize()));
    const auto phase8Snapshot = phase8Migrated.getSnapshot();
    if (phase8Snapshot.getProperty ("status", {}).toString() != "ready"
        || static_cast<int> (phase8Snapshot.getProperty ("trimStart", -1)) != 100
        || std::abs (static_cast<double> (phase8Snapshot.getProperty ("ampSustain", -1.0)) - 0.6) > 0.001
        || static_cast<int> (phase8Snapshot.getProperty ("filterMode", -1)) != 0)
    {
        std::cerr << "Phase 8 project migration failed\n";
        return 1;
    }
    HyperrealAudioProcessor phase9Migrated;
    phase9Migrated.setStateInformation (phase9State.getData(), static_cast<int> (phase9State.getSize()));
    const auto phase9Snapshot = phase9Migrated.getSnapshot();
    if (phase9Snapshot.getProperty ("status", {}).toString() != "ready"
        || static_cast<int> (phase9Snapshot.getProperty ("filterMode", -1)) != 1
        || static_cast<int> (phase9Snapshot.getProperty ("lfoDestination", -1)) != 0
        || std::abs (static_cast<double> (phase9Snapshot.getProperty ("lfoRate", -1.0)) - 1.0) > 0.1)
    {
        std::cerr << "Phase 9 project migration failed\n";
        return 1;
    }

    HyperrealAudioProcessor operations;
    operations.setStateInformation (state.getData(), static_cast<int> (state.getSize()));
    if (! operations.copyPad (0) || ! operations.pastePad (2)
        || ! operations.selectPad (2)
        || operations.getSnapshot().getProperty ("status", {}).toString() != "ready"
        || static_cast<int> (operations.getSnapshot().getProperty ("padMode", -1)) != 1
        || static_cast<int> (operations.getSnapshot().getProperty ("chokeGroup", -1)) != 2
        || static_cast<int> (operations.getSnapshot().getProperty ("voiceLimit", -1)) != 1
        || static_cast<int> (operations.getSnapshot().getProperty ("velocityCurve", -1)) != 2
        || static_cast<int> (operations.getSnapshot().getProperty ("trimStart", -1)) != 100
        || static_cast<int> (operations.getSnapshot().getProperty ("trimEnd", -1)) != 4000
        || std::abs (static_cast<double> (
            operations.getSnapshot().getProperty ("ampSustain", -1.0)) - 0.6) > 0.001
        || std::abs (static_cast<double> (
            operations.getSnapshot().getProperty ("filterDepth", -100.0)) - 12.0) > 0.11
        || static_cast<int> (operations.getSnapshot().getProperty ("lfoDestination", -1)) != 1
        || static_cast<int> (operations.getSnapshot().getProperty ("lfoShape", -1)) != 2
        || static_cast<int> (operations.getSnapshot().getProperty ("lfoPhaseMode", -1)) != 1
        || ! static_cast<bool> (operations.getSnapshot().getProperty ("muted", false)))
    {
        std::cerr << "Pad paste did not copy sample and settings\n";
        return 1;
    }
    if (! operations.swapPads (1, 2) || ! operations.selectPad (1)
        || operations.getSnapshot().getProperty ("status", {}).toString() != "ready"
        || ! static_cast<bool> (operations.getSnapshot().getProperty ("muted", false)))
    {
        std::cerr << "Pad swap did not move sample and settings\n";
        return 1;
    }
    if (! operations.selectPad (2)
        || operations.getSnapshot().getProperty ("status", {}).toString() != "empty"
        || ! static_cast<bool> (operations.getSnapshot().getProperty ("solo", false)))
    {
        std::cerr << "Pad swap lost destination settings\n";
        return 1;
    }
    if (! operations.clearPad (1) || ! operations.selectPad (1)
        || operations.getSnapshot().getProperty ("status", {}).toString() != "empty"
        || static_cast<bool> (operations.getSnapshot().getProperty ("muted", true))
        || static_cast<int> (operations.getSnapshot().getProperty ("padMode", -1)) != 0
        || static_cast<int> (operations.getSnapshot().getProperty ("voiceLimit", -1)) != 4
        || static_cast<int> (operations.getSnapshot().getProperty ("velocityCurve", -1)) != 1
        || std::abs (static_cast<double> (
            operations.getSnapshot().getProperty ("padLevel", -1.0)) - 0.398) > 0.001
        || std::abs (static_cast<double> (
            operations.getSnapshot().getProperty ("ampSustain", -1.0)) - 1.0) > 0.001
        || static_cast<int> (operations.getSnapshot().getProperty ("filterMode", -1)) != 0
        || static_cast<int> (operations.getSnapshot().getProperty ("lfoDestination", -1)) != 0)
    {
        std::cerr << "Pad clear did not reset sample and settings\n";
        return 1;
    }

    HyperrealAudioProcessor clicked;
    clicked.setStateInformation (state.getData(), static_cast<int> (state.getSize()));
    clicked.prepareToPlay (44100.0, 128);
    clicked.setPadMute (setting (0, 0));
    clicked.setPadSolo (setting (1, 0));
    if (! clicked.producesMidi())
    {
        std::cerr << "Pad-click MIDI output was not advertised\n";
        return 1;
    }
    clicked.requestAudition (0);
    juce::MidiBuffer clickMidi;
    clickMidi.addEvent (juce::MidiMessage::noteOn (1, 37, static_cast<juce::uint8> (100)), 0);
    clicked.processBlock (audio, clickMidi);
    int outputNotes = 0;
    for (const auto event : clickMidi)
    {
        if (! event.getMessage().isNoteOn() || event.getMessage().getNoteNumber() != 36)
        {
            std::cerr << "Pad-click output contained an unexpected MIDI event\n";
            return 1;
        }
        ++outputNotes;
    }
    if (outputNotes != 1 || audio.getMagnitude (0, 0, 128) < 0.1f)
    {
        std::cerr << "Pad click did not audition and emit its MIDI note\n";
        return 1;
    }
    bool noteOffReceived = false;
    for (int block = 0; block < 40; ++block)
    {
        clickMidi.clear();
        clicked.processBlock (audio, clickMidi);
        for (const auto event : clickMidi)
            if (event.getMessage().isNoteOff() && event.getMessage().getNoteNumber() == 36)
                noteOffReceived = true;
    }
    if (! noteOffReceived)
    {
        std::cerr << "Pad-click MIDI note-off was not emitted\n";
        return 1;
    }

    // A dense synthetic kit gives a reproducible host-state size and restore-time
    // measurement without depending on any user sample folder or DAW.
    constexpr int denseFrames = 441000;
    const auto denseSample = juce::File::getSpecialLocation (juce::File::tempDirectory)
                                 .getChildFile ("hyperreal-dense-state-" + juce::Uuid().toString() + ".wav");
    {
        std::ofstream wav (denseSample.getFullPathName().toStdString(), std::ios::binary);
        wav.write ("RIFF", 4);
        write32 (wav, 36 + denseFrames * 2);
        wav.write ("WAVEfmt ", 8);
        write32 (wav, 16);
        write16 (wav, 1);
        write16 (wav, 1);
        write32 (wav, 44100);
        write32 (wav, 88200);
        write16 (wav, 2);
        write16 (wav, 16);
        wav.write ("data", 4);
        write32 (wav, denseFrames * 2);
        for (int frame = 0; frame < denseFrames; ++frame)
            write16 (wav, static_cast<unsigned int> (
                static_cast<int> (std::sin (frame * 0.173) * 16000.0)));
    }
    auto dense = std::make_unique<HyperrealAudioProcessor>();
    dense->requestSampleLoad (denseSample);
    if (! waitForReady (*dense) || ! dense->copyPad (0))
        return 1;
    for (int pad = 1; pad < SampleEngine::padCount; ++pad)
        if (! dense->pastePad (pad))
            return 1;
    juce::MemoryBlock denseState;
    const auto saveStart = std::chrono::steady_clock::now();
    dense->getStateInformation (denseState);
    const auto saveEnd = std::chrono::steady_clock::now();
    auto denseRecall = std::make_unique<HyperrealAudioProcessor>();
    denseRecall->setStateInformation (denseState.getData(), static_cast<int> (denseState.getSize()));
    const auto loadEnd = std::chrono::steady_clock::now();
    for (int pad = 0; pad < SampleEngine::padCount; ++pad)
        if (! denseRecall->selectPad (pad)
            || denseRecall->getSnapshot().getProperty ("status", {}).toString() != "ready")
        {
            std::cerr << "Dense host state lost a pad on restore\n";
            return 1;
        }
    denseSample.deleteFile();
    if (denseState.getSize() < 20 * 1024 * 1024)
    {
        std::cerr << "Dense host-state fixture was unexpectedly small\n";
        return 1;
    }
    std::cout << "Dense host state: " << denseState.getSize() << " bytes, save "
              << std::chrono::duration_cast<std::chrono::milliseconds> (saveEnd - saveStart).count()
              << " ms, restore "
              << std::chrono::duration_cast<std::chrono::milliseconds> (loadEnd - saveEnd).count()
              << " ms\n";

    std::cout << "Processor state smoke passed\n";
    return 0;
}
