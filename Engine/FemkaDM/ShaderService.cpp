/*
    SlateX - 2026
*/
#include "ShaderService.hpp"
#include "BaseScript.hpp"
#include "DataModel.hpp"
#include "NetworkService.hpp"
#include "../JoinScript/AssetResolver.hpp"
#include "../../Rendering/Slaves/Compiler/ShaderCompiler.hpp"
#include "../AppSettings.h"
#include "../Scripting/KakaScheduler.hpp"
#include <sstream>
#include <iostream>

namespace {

// same "#type <tag>" protocol as ShaderCompiler::ParseSections, but on
// a string in memory — asset shaders arrive as bytes, not files, and
// ShaderCompiler only splits from disk today. Requires both "vertex"
// and "fragment" sections or it's not a valid custom shader
bool SplitSections(const std::string& Src,
                   std::unordered_map<std::string, std::string>& Out) {
    std::istringstream In(Src);
    std::string Line;
    std::string* Cur = nullptr;

    while (std::getline(In, Line)) {
        if (!Line.empty() && Line.back() == '\r') Line.pop_back();

        if (Line.rfind("#type ", 0) == 0) {
            std::string Tag = Line.substr(6);
            while (!Tag.empty() && Tag.back() == ' ') Tag.pop_back();
            Out[Tag] = "";
            Cur = &Out[Tag];
            continue;
        }
        if (Cur) *Cur += Line + "\n";
    }
    return Out.count("vertex") && Out.count("fragment");
}

} // namespace

GLuint ShaderService::GetOrCreateDefaultProgram() {
    if (m_slotPrograms[0]) return m_slotPrograms[0];
    if (m_defaultTried)    return 0; // already failed once — dont recompile every frame
    m_defaultTried = true;

    std::string Path = AppSettings::Get().ContentFolder + "/shaders/default.glsl";
    m_slotPrograms[0] = ShaderCompiler::Compile(Path);
    if (!m_slotPrograms[0])
        std::cerr << "[ShaderService] default shader failed to compile, parts wont render\n";
    return m_slotPrograms[0];
}

GLuint ShaderService::GetActiveProgram() {
    int Slot = (m_activeSlot >= 0 && m_activeSlot <= 1) ? m_activeSlot : 0;
    GLuint Prog = m_slotPrograms[Slot];
    if (!Prog) Prog = GetOrCreateDefaultProgram();
    return Prog;
}

bool ShaderService::SetActive(int Slot) {
    if (BaseScript::IsProcessServer()) return false;
    if (Slot != 0 && Slot != 1) {
        std::cerr << "[ShaderService] SetActive(" << Slot << "): only 0/1 exist\n";
        return false;
    }
    m_activeSlot = Slot;
    return true;
}

void ShaderService::SetActiveSlot(int Slot) { SetActive(Slot); }

void ShaderService::ReportError(const std::string& Message) {
    std::cerr << "[ShaderService] " << Message << "\n";
    auto NetSvc = DataModel::GetNetworkService();
    if (!NetSvc) return;
    lua_State* L = KakaScheduler::Get().GetLua().lua_state();
    NetSvc->ErrorOccured.Fire({ sol::make_object(L, Message) });
}

bool ShaderService::Load(int Slot, const std::string& SlxId) {
    if (BaseScript::IsProcessServer()) return false;

    // slot 0 is da immutable default — see class comment
    if (Slot != 1) {
        ReportError("ShaderService.Load: slot " + std::to_string(Slot) +
                    " rejected (only 1 is loadable, 0 is da default)");
        return false;
    }

    // in-flight dedup — da EXACT same crash story as CoreGuiService::
    // AddCore's m_inFlight: back-to-back curl/OpenSSL calls from a
    // script hammering da same fetch killed da whole process once
    // already. A script calling Load every Heartbeat would do it again
    if (m_inFlight.count(SlxId)) {
        std::cerr << "[ShaderService] Load('" << SlxId << "'): already in flight, ignoring\n";
        return false;
    }
    m_inFlight.insert(SlxId);
    struct InFlightGuard {
        std::unordered_set<std::string>& Set;
        std::string P;
        ~InFlightGuard() { Set.erase(P); }
    } Guard{ m_inFlight, SlxId };

    // assumes /Assets/Asset serves GLSL under da same signed envelope
    // as Lua source — if shaders ever get deir own backend route,
    // swap AssetResolver for a ShaderResolver and nothing else here changes
    auto Fetch = AssetResolver::Resolve(SlxId);
    if (!Fetch.Success) {
        ReportError("ShaderService.Load('" + SlxId + "'): " + Fetch.ErrorMessage);
        return false;
    }

    std::unordered_map<std::string, std::string> Sections;
    if (!SplitSections(Fetch.Code, Sections)) {
        ReportError("ShaderService.Load('" + SlxId + "'): missing '#type vertex'/'#type fragment' sections");
        return false;
    }

    GLuint Vert = ShaderCompiler::CompileStage(Sections["vertex"], GL_VERTEX_SHADER);
    GLuint Frag = ShaderCompiler::CompileStage(Sections["fragment"], GL_FRAGMENT_SHADER);
    GLuint Prog = 0;
    if (Vert && Frag)
        Prog = ShaderCompiler::Link(Vert, Frag, "ShaderService:" + SlxId);
    else {
        if (Vert) glDeleteShader(Vert);
        if (Frag) glDeleteShader(Frag);
    }

    if (!Prog) {
        // fallback contract — see class comment for why reload keeps
        // da old program instead of nuking it
        if (!m_slotPrograms[1]) m_slotPrograms[1] = GetOrCreateDefaultProgram();
        ReportError("ShaderService.Load('" + SlxId + "'): compile failed, slot keeps " +
                    (m_slotPrograms[1] == GetOrCreateDefaultProgram() ? "default" : "previous custom shader"));
        return false;
    }

    // != default check matters: after a failed first load slot 1 IS
    // da default program, and deleting it here would kill rendering
    if (m_slotPrograms[1] && m_slotPrograms[1] != m_slotPrograms[0])
        glDeleteProgram(m_slotPrograms[1]);
    m_slotPrograms[1] = Prog;
    m_slotIds[1] = SlxId;

    std::cout << "[ShaderService] Loaded custom shader slot 1: " << SlxId << "\n";
    return true;
}

void ShaderService::ShutdownGL() {
    for (int i = 0; i < 2; i++) {
        if (m_slotPrograms[i]) glDeleteProgram(m_slotPrograms[i]);
        m_slotPrograms[i] = 0;
    }
    m_defaultTried = false; // fresh attempt next Init, matches oder render singletons
    m_inFlight.clear();
    std::cout << "[ShaderService] GL resources released\n";
}

// =============================================
//  Lua registration
// =============================================
namespace {
    bool RegisterShaderServiceClass = [] {
        ClassDescriptor Desc;
        Desc.className     = "ShaderService";
        Desc.baseClassName = "Instance";
        // client-local by design — NEVER set replicated on dis, it's
        // one local player's own eyes, not shared state
        Desc.members.push_back(MakeProperty<ShaderService>("ActiveSlot",
            &ShaderService::GetActiveSlot, &ShaderService::SetActiveSlot));
        Desc.luaCreatable = false;   // lua-only restriction, C++ factory stays
        ClassRegistry::Get().Register(std::move(Desc));

        ClassRegistry::Get().RegisterFactory("ShaderService",
            [] { return std::make_shared<ShaderService>(); });

        ClassRegistry::Get().RegisterPush("ShaderService",
            [](InstanceRef ref, sol::state_view L) -> sol::object {
                return sol::make_object(L, std::static_pointer_cast<ShaderService>(ref));
            });

        ClassRegistry::Get().RegisterBindLua("ShaderService",
            [](sol::state& Lua) {
                Lua.new_usertype<ShaderService>("ShaderService",
                    sol::no_constructor,
                    sol::base_classes, sol::bases<Instance>(),

                    sol::meta_function::index,     InstanceIndex,
                    sol::meta_function::new_index, InstanceNewIndex,

                    "ActiveSlot", sol::property(&ShaderService::GetActiveSlot, &ShaderService::SetActiveSlot),
                    "SetActive", &ShaderService::SetActive,
                    "Load",      &ShaderService::Load
                );
            });

        return true;
    }();
}