/*
    SlateX - 2026
*/
#pragma once

// you're not dumb you'll get it
class HumanoidController {
public:
    static HumanoidController& Get();

    void Update();

private:
    HumanoidController() = default;
};