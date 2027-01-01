#include "target_linux.h"
bool Target::available()
{
#ifdef PONTELLA_KDE
    if (hasKwin()) return true;
#endif
#ifdef PONTELLA_HYPRLAND
    if (hasHyprland()) return true;
#endif
    return hasGnome();
}
std::unique_ptr<Target> Target::create(const QString &dir)
{
#ifdef PONTELLA_KDE
    if (hasKwin()) return createKwinTarget(dir);
#endif
#ifdef PONTELLA_HYPRLAND
    if (hasHyprland()) return createHyprlandTarget();
#endif
    if (hasGnome()) return createGnomeTarget(dir);
    return nullptr;
}
