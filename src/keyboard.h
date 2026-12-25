#pragma once
// The PS4's own on-screen keyboard. Open it, then call update() every frame until it closes.

#include <cstddef>
#include <cstdint>
#include <string>

// These need size_t from above.
#include <orbis/CommonDialog.h>
#include <orbis/ImeDialog.h>
#include <orbis/Sysmodule.h>

namespace core {

class Keyboard {
public:
    enum class State { closed, open, accepted, cancelled };

    void load() {
        sceSysmoduleLoadModule(ORBIS_SYSMODULE_IME_DIALOG);
        sceCommonDialogInitialize();
    }

    // Returns false if the keyboard could not be shown.
    bool open(int user, const char* title, const std::string& text, bool any_text = false) {
        copy(title, title_text);
        copy(text, typed);
        OrbisImeDialogSetting options{};
        options.userId = static_cast<uint32_t>(user);
        options.type = any_text ? ORBIS_TYPE_BASIC_LATIN : ORBIS_TYPE_TYPE_URL;  // The second has digits, "." and ":"
        options.maxTextLength = limit;
        // The PS4 expects 16-bit characters here. Our compiler's wchar_t is 32-bit, so these cannot be wchar_t arrays.
        options.inputTextBuffer = reinterpret_cast<wchar_t*>(typed);
        options.title = reinterpret_cast<const wchar_t*>(title_text);
        options.posx = 960;
        options.posy = 540;
        options.horizontalAlignment = ORBIS_H_CENTER;
        options.verticalAlignment = ORBIS_V_CENTER;
        showing = sceImeDialogInit(&options, nullptr) >= 0;
        return showing;
    }

    State update(std::string& text) {
        if (!showing) return State::closed;
        if (sceImeDialogGetStatus() != ORBIS_DIALOG_STATUS_STOPPED) return State::open;
        OrbisDialogResult result{};
        sceImeDialogGetResult(&result);
        sceImeDialogTerm();
        showing = false;
        if (result.endstatus != ORBIS_DIALOG_OK) return State::cancelled;
        text.clear();
        for (int i = 0; i < limit && typed[i] != 0; ++i) text += typed[i] < 128 ? static_cast<char>(typed[i]) : '?';
        return State::accepted;
    }

private:
    static constexpr int limit = 31;
    static void copy(const std::string& from, uint16_t (&to)[limit + 1]) {
        for (int i = 0; i <= limit; ++i) to[i] = i < limit && i < static_cast<int>(from.size()) ? static_cast<unsigned char>(from[i]) : 0;
    }
    uint16_t typed[limit + 1] = {}, title_text[limit + 1] = {};
    bool showing = false;
};

}  // namespace core
