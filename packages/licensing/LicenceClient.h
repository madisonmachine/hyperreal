#pragma once

#include <juce_core/juce_core.h>

namespace hyperreal::licensing
{
// These calls run on the editor's worker task, never on the audio callback.
juce::var readStatus();
juce::var activate (const juce::String& serial);
bool openPortal();
}
