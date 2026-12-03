#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "../../packages/engine/SampleEngine.h"
#include "../../packages/kits/KitLibrary.h"
#include <array>
#include <mutex>

class HyperrealAudioProcessor final : public juce::AudioProcessor
{
public:
    HyperrealAudioProcessor();

    void prepareToPlay (double sampleRate, int maximumExpectedSamplesPerBlock) override;
    void releaseResources() override;
    void processBlock (juce::AudioBuffer<float>& audio, juce::MidiBuffer& midi) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override;
    const juce::String getName() const override;
    bool acceptsMidi() const override;
    bool producesMidi() const override;
    bool isMidiEffect() const override;
    double getTailLengthSeconds() const override;
    int getNumPrograms() override;
    int getCurrentProgram() override;
    void setCurrentProgram (int index) override;
    const juce::String getProgramName (int index) override;
    void changeProgramName (int index, const juce::String& name) override;
    void getStateInformation (juce::MemoryBlock& destination) override;
    void setStateInformation (const void* data, int size) override;
    bool savePortableKit (const juce::File& file, const juce::String& name,
                          juce::String& error);
    bool loadPortableKit (const juce::File& file, juce::String& error,
                          int* missingPad = nullptr);
    juce::var listKitLibrary() const;
    juce::var saveKitAs (const juce::var& command);
    juce::var saveCurrentKit();
    struct PreparedKitLoad
    {
        juce::MemoryBlock hostState;
        juce::String id, name, area, revision;
        juce::String error, missingPath, expectedContentId;
        int missingPad = -1;
        juce::uint64 signature = 0;
        juce::uint64 stateGeneration = 0;
    };
    PreparedKitLoad prepareLibraryKitLoad (const juce::var& command);
    juce::var applyPreparedKitLoad (PreparedKitLoad&& prepared);
    juce::var loadLibraryKit (const juce::var& command);
    juce::var renameLibraryKit (const juce::var& command);
    juce::var deleteLibraryKit (const juce::var& command);
    juce::var importExternalKit (const juce::File& source);
    juce::var exportLibraryKit (const juce::var& command, const juce::File& destination);
    juce::var relinkLibraryKit (const juce::var& command, const juce::File& candidate);
    bool relinkPortableKit (const juce::File& source, const juce::File& candidate,
                            const juce::File& destination, juce::String& error);
    juce::var searchLibraryKit (const juce::var& command, const juce::File& folder,
                                std::atomic_bool& cancelled);
    bool searchPortableKit (const juce::File& source, const juce::File& folder,
                            const juce::File& destination, std::atomic_bool& cancelled,
                            juce::String& error);

    void requestSampleLoad (int pad, juce::File file) { engine.requestLoad (pad, std::move (file)); }
    void requestSampleLoadData (int pad, juce::String name, juce::MemoryBlock data)
    {
        engine.requestLoadData (pad, std::move (name), std::move (data));
    }
    void requestSampleLoad (juce::File file) { requestSampleLoad (0, std::move (file)); }
    void cancelSampleLoad (int pad) { engine.cancelLoad (pad); }
    void requestAudition (int pad) noexcept;
    void requestAudition() noexcept { requestAudition (selectedPad.load()); }
    bool selectPad (int pad) noexcept;
    int getSelectedPad() const noexcept { return selectedPad.load(); }
    juce::var getSnapshot() const;
    void setLicenceReady (bool ready) noexcept { licenceReady.store (ready, std::memory_order_release); }
    void setEditorMetering (bool enabled) noexcept { editorMetering.store (enabled); }
    juce::var getWaveform (int pad, int level) const { return engine.getWaveform (pad, level); }
    bool setMasterGain (const juce::var& command);
    bool setPadMode (const juce::var& command);
    bool setPadChokeGroup (const juce::var& command);
    bool setPadMute (const juce::var& command);
    bool setPadSolo (const juce::var& command);
    bool setPadVoiceLimit (const juce::var& command);
    bool setPadVelocityCurve (const juce::var& command);
    bool setPadOutput (const juce::var& command);
    bool setPadMixer (const juce::var& command);
    bool setPadEdit (const juce::var& command);
    bool setPadCoarseTune (const juce::var& command);
    bool setPadFineTune (const juce::var& command);
    bool setPadAmplitude (const juce::var& command);
    bool setPadFilter (const juce::var& command);
    bool setPadLfo (const juce::var& command);
    bool copyPad (int pad);
    bool pastePad (int pad);
    bool swapPads (int first, int second);
    bool clearPad (int pad);

private:
    static BusesProperties createOutputBuses();
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    static juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();
    bool setPadDiscreteParameter (const juce::var& command, const char* name,
                                  int maximum, int minimum = 0, int version = 3);
    std::array<float, 28> readPadSettings (int pad) const;
    void applyPadSettings (int pad, const std::array<float, 28>& values);
    juce::uint64 kitSignature() const noexcept;
    void markHostStateRestored();

    juce::AudioProcessorValueTreeState parameters;
    SampleEngine engine;
    hyperreal::KitLibrary kitLibrary;
    mutable std::mutex kitMetadataMutex;
    juce::String currentKitId;
    juce::String currentKitName;
    juce::String currentKitArea;
    juce::String currentKitRevision;
    std::atomic<juce::uint64> cleanKitSignature { 0 };
    std::atomic<juce::uint64> hostStateGeneration { 0 };
    std::array<std::atomic<float>*, SampleEngine::padCount> padLevelParameters {};
    std::array<std::atomic<float>*, SampleEngine::padCount> padOutputParameters {};
    std::array<std::atomic<float>*, SampleEngine::padCount> padPanParameters {};
    std::array<std::atomic<float>*, SampleEngine::padCount> padModeParameters {};
    std::array<std::atomic<float>*, SampleEngine::padCount> padChokeParameters {};
    std::array<std::atomic<float>*, SampleEngine::padCount> padMuteParameters {};
    std::array<std::atomic<float>*, SampleEngine::padCount> padSoloParameters {};
    std::array<std::atomic<float>*, SampleEngine::padCount> padVoiceLimitParameters {};
    std::array<std::atomic<float>*, SampleEngine::padCount> padVelocityCurveParameters {};
    std::array<std::atomic<float>*, SampleEngine::padCount> padCoarseTuneParameters {};
    std::array<std::atomic<float>*, SampleEngine::padCount> padFineTuneParameters {};
    std::array<std::array<std::atomic<float>*, 4>, SampleEngine::padCount> padAmplitudeParameters {};
    std::array<std::array<std::atomic<float>*, 8>, SampleEngine::padCount> padFilterParameters {};
    std::array<std::array<std::atomic<float>*, 5>, SampleEngine::padCount> padLfoParameters {};
    std::array<float, 28> clipboardSettings { 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 4.0f, 1.0f, 0.0f, 0.0f,
                                               0.0f, 0.0f, 1.0f, 0.0f,
                                               0.0f, 20000.0f, 0.707f, 0.0f,
                                               0.0f, 0.0f, 1.0f, 0.0f,
                                               0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f };
    bool clipboardSettingsReady = false;
    std::atomic<int> selectedPad { 0 };
    std::array<std::atomic<unsigned int>, SampleEngine::padCount> padClickCounters {};
    std::array<unsigned int, SampleEngine::padCount> padClickSeen {};
    std::array<int, SampleEngine::padCount> noteOffCountdown {};
    double currentSampleRate = 44100.0;
    bool transportWasPlaying = false;
    juce::SmoothedValue<float> smoothedMasterGain;
    std::array<float, 2> meterEnvelope {}; // Audio-thread state, published as a transient snapshot.
    std::array<int, 2> clipHoldFrames {};
    std::array<std::atomic<float>, 2> masterMeterPeak {};
    std::array<std::atomic<bool>, 2> masterMeterClip {};
    std::atomic<bool> editorMetering { false };
    std::atomic<bool> licenceReady { false };
    std::array<std::atomic<float>, SampleEngine::padCount> padMeterPeak {};
    std::array<std::atomic<float>, SampleEngine::padCount> padMeterRms {};
    std::array<std::atomic<float>, SampleEngine::padCount> padMeterHold {};
    std::array<std::atomic<bool>, SampleEngine::padCount> padMeterClip {};
    std::array<float, SampleEngine::padCount> meterWindowPeak {};
    std::array<double, SampleEngine::padCount> meterWindowSquares {};
    std::array<float, SampleEngine::padCount> meterHeldPeak {};
    std::array<int, SampleEngine::padCount> meterHoldFrames {};
    std::array<int, SampleEngine::padCount> padClipFrames {};
    int meterWindowFrames = 0;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (HyperrealAudioProcessor)
};
