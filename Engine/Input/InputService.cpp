/*
    SlateX - 2026
*/
#include "InputService.hpp"
#include "../Scripting/KakaScheduler.hpp"
#include <string>

InputService& InputService::Get() {
    static InputService Instance;
    return Instance;
}

void InputService::BeginFrame() {
    m_mouseDX     = 0;
    m_mouseDY     = 0;
    m_scrollDelta = 0;
}

bool InputService::IsKeyDown(int Scancode) const {
    if (Scancode < 0 || Scancode >= 512) return false;
    return m_keys[Scancode];
}

bool InputService::IsMouseButtonDown(int Button) const {
    if (Button < 1 || Button > 3) return false;
    return m_mouseButtons[Button];
}

void InputService::OnKeyDown(int Scancode) {
    if (Scancode < 0 || Scancode >= 512) return;
    if (m_keys[Scancode]) return; // already down — SDL key-repeat, ignore
    m_keys[Scancode] = true;
    lua_State* L = KakaScheduler::Get().GetLua().lua_state();
    KeyDown.Fire({ sol::make_object(L, Scancode) });
}

void InputService::OnKeyUp(int Scancode) {
    if (Scancode < 0 || Scancode >= 512) return;
    m_keys[Scancode] = false;
    lua_State* L = KakaScheduler::Get().GetLua().lua_state();
    KeyUp.Fire({ sol::make_object(L, Scancode) });
}

void InputService::OnMouseMove(int X, int Y, int Dx, int Dy) {
    m_mouseX = X;
    m_mouseY = Y;
    m_mouseDX += Dx;
    m_mouseDY += Dy;
    if (Dx != 0 || Dy != 0) {
        lua_State* L = KakaScheduler::Get().GetLua().lua_state();
        MouseMoved.Fire({ sol::make_object(L, Dx), sol::make_object(L, Dy) });
    }
}

void InputService::OnMouseButton(int Button, bool Down) {
    if (Button < 1 || Button > 3) return;
    m_mouseButtons[Button] = Down;

    if (Down) {
        if (Button == 1) { m_lmbWasDown = true; LMBDown.Fire({}); }
        else if (Button == 2) { m_rmbWasDown = true; RMBDown.Fire({}); }
        else if (Button == 3) { m_mmbWasDown = true; MMBDown.Fire({}); }
        return;
    }

    if (Button == 1) {
        if (m_lmbWasDown) LMBClick.Fire({});
        m_lmbWasDown = false;
        LMBUp.Fire({});
    } else if (Button == 2) {
        if (m_rmbWasDown) RMBClick.Fire({});
        m_rmbWasDown = false;
        RMBUp.Fire({});
    } else if (Button == 3) {
        if (m_mmbWasDown) MMBClick.Fire({});
        m_mmbWasDown = false;
        MMBUp.Fire({});
    }
}

void InputService::OnScroll(int Delta) {
    m_scrollDelta += Delta;
    if (Delta > 0) ScrollUp.Fire({});
    else if (Delta < 0) ScrollDown.Fire({});
}

void InputService::RegisterLua(sol::state& Lua) {
    Lua.new_usertype<InputService>("UserInputServiceType",
        sol::no_constructor,
        "IsKeyDown",         &InputService::IsKeyDown,
        "IsMouseButtonDown", &InputService::IsMouseButtonDown,

        "MouseX",        sol::readonly_property(&InputService::GetMouseX),
        "MouseY",        sol::readonly_property(&InputService::GetMouseY),
        "MouseDeltaX",   sol::readonly_property(&InputService::GetMouseDeltaX),
        "MouseDeltaY",   sol::readonly_property(&InputService::GetMouseDeltaY),
        "ScrollDelta",   sol::readonly_property(&InputService::GetScrollDelta),
        "MouseCaptured", sol::property(&InputService::IsMouseCaptured,
                                       &InputService::SetMouseCapture),

        // same pattern as Players::PlayerAdded — Signal exposed by
        // reference, sol2 handles da rest (:SetConnection/:Wait/:DoOnce)
        "KeyDown",       sol::property([](InputService& self) -> Signal& { return self.KeyDown; }),
        "KeyUp",         sol::property([](InputService& self) -> Signal& { return self.KeyUp; }),
        "MouseMoved",    sol::property([](InputService& self) -> Signal& { return self.MouseMoved; }),
        "LMBDown",       sol::property([](InputService& self) -> Signal& { return self.LMBDown; }),
        "LMBUp",         sol::property([](InputService& self) -> Signal& { return self.LMBUp; }),
        "LMBClick",      sol::property([](InputService& self) -> Signal& { return self.LMBClick; }),
        "RMBDown",       sol::property([](InputService& self) -> Signal& { return self.RMBDown; }),
        "RMBUp",         sol::property([](InputService& self) -> Signal& { return self.RMBUp; }),
        "RMBClick",      sol::property([](InputService& self) -> Signal& { return self.RMBClick; }),
        "MMBDown",       sol::property([](InputService& self) -> Signal& { return self.MMBDown; }),
        "MMBUp",         sol::property([](InputService& self) -> Signal& { return self.MMBUp; }),
        "MMBClick",      sol::property([](InputService& self) -> Signal& { return self.MMBClick; }),
        "ScrollUp",      sol::property([](InputService& self) -> Signal& { return self.ScrollUp; }),
        "ScrollDown",    sol::property([](InputService& self) -> Signal& { return self.ScrollDown; })
    );

    // real Roblox name, not gen2's plain "InputService"
    Lua["UserInputService"] = &InputService::Get();

    // Enum.KeyCode.* / Enum.UserInputType.MouseButton* — plain integer
    // constants, same pattern as Enum.NetType in NetworkEvent.cpp.
    //
    // values ARE da raw SDL_SCANCODE_* numbers (dis class stays SDL-free
    // in its own code, but da numbers demselves are just a long-stable
    // public ABI — every USB keyboard scancode table agrees on dem, no
    // need to drag in <SDL2/SDL.h> just to spell out integer literals).
    //
    // dis is a SUBSET — common letters/digits/arrows/modifiers/F-keys,
    // not da full ~200-entry Roblox KeyCode list. add more as scripts
    // actually need dem, not preemptively.
    sol::table EnumTable = Lua["Enum"].get_or_create<sol::table>();

    sol::table KeyCodeTbl = Lua.create_table();
    const char* Letters = "ABCDEFGHIJKLMNOPQRSTUVWXYZ";
    for (int i = 0; i < 26; i++)
        KeyCodeTbl[std::string(1, Letters[i])] = 4 + i; // SDL_SCANCODE_A..Z = 4..29

    const char* Digits = "1234567890";
    for (int i = 0; i < 10; i++)
        KeyCodeTbl["Num" + std::string(1, Digits[i])] = 30 + i; // SDL_SCANCODE_1..0 = 30..39

    KeyCodeTbl["Return"]    = 40;
    KeyCodeTbl["Escape"]    = 41;
    KeyCodeTbl["Backspace"] = 42;
    KeyCodeTbl["Tab"]       = 43;
    KeyCodeTbl["Space"]     = 44;

    for (int i = 0; i < 12; i++)
        KeyCodeTbl["F" + std::to_string(i + 1)] = 58 + i; // SDL_SCANCODE_F1..F12 = 58..69

    KeyCodeTbl["Right"]     = 79;
    KeyCodeTbl["Left"]      = 80;
    KeyCodeTbl["Down"]      = 81;
    KeyCodeTbl["Up"]        = 82;

    KeyCodeTbl["LeftCtrl"]  = 224;
    KeyCodeTbl["LeftShift"] = 225;
    KeyCodeTbl["LeftAlt"]   = 226;
    KeyCodeTbl["RightCtrl"]  = 228;
    KeyCodeTbl["RightShift"] = 229;
    KeyCodeTbl["RightAlt"]   = 230;

    EnumTable["KeyCode"] = KeyCodeTbl;

    sol::table UserInputTypeTbl = Lua.create_table();
    UserInputTypeTbl["Keyboard"]     = 0;
    UserInputTypeTbl["MouseButton1"] = 1; // LMB
    UserInputTypeTbl["MouseButton2"] = 2; // RMB
    UserInputTypeTbl["MouseButton3"] = 3; // MMB
    UserInputTypeTbl["MouseWheel"]   = 4;
    UserInputTypeTbl["MouseMovement"] = 5;
    EnumTable["UserInputType"] = UserInputTypeTbl;

    Lua["Enum"] = EnumTable;
}