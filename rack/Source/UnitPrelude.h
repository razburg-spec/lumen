#pragma once
// Everything the plug-ins' sources include from outside their own folder, included once at global
// scope before a unit's sources are compiled inside its namespace (gravity::, vertex::, razor::). Include
// guards then keep these headers global, while each plug-in's own classes (Theme, ChromeKnob,
// ParamID, ...) become unit-local, so identical names in different plug-ins never collide.
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_audio_utils/juce_audio_utils.h>
#include <juce_dsp/juce_dsp.h>
#include <juce_gui_basics/juce_gui_basics.h>
#include <juce_cryptography/juce_cryptography.h>
#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <deque>
#include <functional>
#include <memory>
#include <random>
#include <vector>
#include <rba/GainReductionMeter.h>
#include <rba/StateIO.h>
#include <rba/Activation.h>
#include <rba/Licence.h>
#include <rba/Guard.h>
#include <rba/ActivationPanel.h>
#include <rba/UpdateBanner.h>
#include <rba/EditorSize.h>
#include <rba/ParamValue.h>
#include <rba/Immersive.h>
#include <rba/ChannelMeters.h>
#include <rba/HostBypass.h>
#include <rba/SwitchFade.h>
#include <BinaryData.h>
#include "GravityBinaryData.h"
#include "VertexBinaryData.h"
#include "RazorBinaryData.h"
