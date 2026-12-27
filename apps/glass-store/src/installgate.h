// Install gate (security batch1095): Settings "Ask to buy"
// (Family > Children) and "Allowed store content: None"
// (Screen Time > Content & Privacy Restrictions) are enforced
// only as polkit rules (49-vision-ask-to-buy.rules /
// 47-vision-store.rules). Store's Flatpak lane installs with
// `flatpak install --user`, which never reaches polkit, so
// both restrictions were silently bypassed by the very Store
// they govern: a child account could install any Flatpak with
// Ask to buy on, and with store content set to None. The Arch
// lane already prompts via pkexec pacman, which the ask rule
// covers. Store therefore reads the same rule files Settings
// writes and applies the same markers before every Flatpak
// --user install (direct, reinstall, routed .flatpakref/.flatpak
// file, queued retry). Std-only so the harness builds without
// Qt; the backend owns file IO and the approval prompt.
#pragma once

#include <string_view>

namespace StoreInstallGate {

enum class Decision {
    Allow,
    // Store content None: refuse; approval cannot override.
    DenyStoreContentNone,
    // Ask to buy: an administrator must approve this install.
    NeedAdminApproval,
};

// Markers are exactly the lines SettingsBackend::setAskToBuy /
// setStoreContent write; absent files read as empty text (the
// known off/All state), anything else does not gate.
inline Decision decide(std::string_view askToBuyRuleText,
                       std::string_view storeContentRuleText) {
    if (storeContentRuleText.find("// vision-store-content: none")
        != std::string_view::npos)
        return Decision::DenyStoreContentNone;
    if (askToBuyRuleText.find("// vision-ask-to-buy: on=1")
        != std::string_view::npos)
        return Decision::NeedAdminApproval;
    return Decision::Allow;
}

} // namespace StoreInstallGate
