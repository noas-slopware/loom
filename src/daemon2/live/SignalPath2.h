// Roon's signal path texts per stage (win_signal_path): see SignalPath2.cpp.
#pragma once

#include "roon2/intern/ObjectGraph.h"

#include <string>

namespace loom::daemon2 {

// The popup's row variables (win_signal_path 15727-15760).
struct SpVars {
    bool firstOutput = false;   // is_first_output_element
    bool firstMqa = false;      // is_first_mqa_element
    bool last = false;          // lastitem
};

struct SpTexts {
    std::string title, explanation, subtitle, bubble;
    bool haveTitle = false, haveExplanation = false, haveSubtitle = false;
};

// element: the SignalPathElement; kind: its member name ("DSP", "Output", ...); stage: that member's object.
SpTexts signalPathTexts(const loom::intern2::ObjectGraph &g, const loom::intern2::RoonObject &element, const std::string &kind,
                        const loom::intern2::RoonObject *stage, const SpVars &vars);

} // namespace loom::daemon2
