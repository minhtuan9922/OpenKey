#pragma once
#include <string>

namespace openkey {
// Status of Fcitx's most recent context, not a per-window or password-field probe.
enum class InputStatus { Telex, Vni, SimpleTelex1, SimpleTelex2, English, Inactive, Other, Unknown, Unavailable };
// method is the Fcitx IM name. For the unified "openkey" method, inputType is
// the addon InputType setting (Telex, VNI, SimpleTelex1, SimpleTelex2).
InputStatus classifyInput(int state, const std::string& method, const std::string& inputType = {});
const char* statusName(InputStatus status);
InputStatus readFcitxStatus();
}
