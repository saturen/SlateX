/*
    SlateX - 2026
*/
#pragma once
#include <algorithm>
#include <vector>
#include "Instance.hpp"
#include "../Reflection/Reflection.hpp"
#include "../../Network/Shared/Signal.hpp"

// Selection — editor selection state (Roblox Studio's plugin Selection
// service, same idea). Lives under the Workshop-only hidden
// "WorkshopStuff" service, holds which Instance(s) the editor currently
// has selected and fires SelectionChanged whenever that changes.
//
// Deliberately NOT serialized anywhere: PlaceXml/PlaceBinary only save
// the 5 top-level services, and selection is session-only state anyway.
// Regular games never see this class — it only exists inside
// WorkshopStuff, which the Workshop's own Explorer hides.
class Selection : public Instance {
public:
    Selection() : Instance("Selection") {}

    const std::vector<InstanceRef>& GetSelection() const { return m_selection; }

    void SetSelection(std::vector<InstanceRef> Sel) {
        // drop already-destroyed entries — a Destroy()'d part can still
        // be held by a shared_ptr somewhere in the editor; keeping it
        // selected would mean rendering/editing a ghost
        Sel.erase(std::remove_if(Sel.begin(), Sel.end(),
                    [](const InstanceRef& R) { return !R || R->IsDestroyed(); }),
                  Sel.end());
        m_selection = std::move(Sel);
        SelectionChangedSignal.Fire({});
    }

    void Clear() { SetSelection({}); }

    bool IsA(const std::string& ClassName) const override {
        if (ClassName == "Selection") return true;
        return Instance::IsA(ClassName);
    }

    Signal SelectionChangedSignal;

private:
    std::vector<InstanceRef> m_selection;
};

SLATE_CLASS_BEGIN(Selection, Instance)
SLATE_NON_CREATABLE(Selection, Instance)

SLATE_SIGNAL(Selection, SelectionChanged, SelectionChangedSignal)
