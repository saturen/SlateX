/*
    SlateX - 2026
*/
#pragma once
#include "Instance.hpp"
#include "../Reflection/Reflection.hpp"
#include "../Reflection/PropTraits.hpp"
#include <GLES3/gl3.h>
#include <string>
#include <unordered_set>

// ShaderService — CLIENT-ONLY. Slot 0 is da immutable engine default
// (Content/shaders/default.glsl, compiled lazily on first use — same
// source PartRenderer used to compile in its own Init). Slot 1 is da
// user custom program, loaded via Load(1, "slxid://...").
//
// Fallback contract: a failed compile NEVER leaves a slot wif nothing
// to draw. A failed first load points da slot at slot 0's program; a
// failed REload keeps da previous working custom program (losing a
// good shader to a one-character typo in a hot-reload would be
// hostile). Slot 0 itself is NOT loadable — it must stay immutable or
// da whole "fallback to default" promise becomes a lie.
//
// da shader ABI — custom shaders receive da exact same uniform/attrib
// traffic as da default program. Any uniform you don't declare just
// resolves to location -1 and da engine's glUniform call becomes a
// documented no-op, so partial shaders are legal (renamed uniforms
// just silently stop working — author's problem):
//   attributes:  location 0 = aPos (vec3), location 1 = aNormal (vec3)
//   mat4:        uModel, uViewProj, uLightViewProj
//   vec3:        uLightDir, uLightColor, uAmbient, uOutdoorAmbient, uColor
//   float:       uBrightness, uAlpha, uTime
//   textures:    unit 0 free (future per-part diffuse), unit 1 =
//                shadow map depth (always bound — sample or ignore)
// Source must carry its own "#version 300 es" + precision lines (GLES3).
//
// da depth pass (shadows) and da sky keep deir own programs — slot 1
// only ever shades parts in da main pass. Alpha-quality consequence:
// a part a custom shader draws fully transparent STILL casts a full
// shadow, ShadowMapRenderer doesn't know slot 1 exists.
//
// Server: every method early-outs on IsProcessServer() — GL calls
// widout a current context are UB and a server has none. Da real class
// still exists in da server's DataModel so da tree shape matches
// across processes (same reasoning as NetworkService); server scripts
// poking it get clean false/no-op instead of a missing service.
class ShaderService : public Instance {
public:
    ShaderService() : Instance("ShaderService") {}

    int  GetActiveSlot() const { return m_activeSlot; }
    bool SetActive(int Slot);          // method form — returns success
    void SetActiveSlot(int Slot);      // property setter form (sol wants void)

    bool Load(int Slot, const std::string& SlxId);

    // program PartRenderer should draw wif dis frame — active slot's,
    // falling back to default if dat slot never got one. Can return 0
    // (no context / broken install) — PartRenderer treats 0 as "dont draw"
    GLuint GetActiveProgram();

    // called from Renderer::Shutdown (context still alive dere)
    void ShutdownGL();

    bool IsA(const std::string& ClassName) const override {
        if (ClassName == "ShaderService") return true;
        return Instance::IsA(ClassName);
    }

private:
    GLuint GetOrCreateDefaultProgram();
    void   ReportError(const std::string& Message);

    int    m_activeSlot  = 0;
    GLuint m_slotPrograms[2] = { 0, 0 };
    std::string m_slotIds[2];     // asset id each slot was loaded from
    bool   m_defaultTried = false; // default compile attempted once —
                                   // dont retry every frame on broken install
    // same in-flight dedup as CoreGuiService::AddCore — see Load's comment
    std::unordered_set<std::string> m_inFlight;
};