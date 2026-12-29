#include "target_linux.h"
bool Target::available()
{
#ifdef PONTELLA_KDE
    if (hasKwin()) return true;
#endif
    return hasGnome() || mirrorOnly();
}
std::unique_ptr<Target> Target::create(const QString &dir)
{
#ifdef PONTELLA_KDE
    if (hasKwin()) return createKwinTarget(dir);
#endif
    if (hasGnome()) return createGnomeTarget(dir);
    if (mirrorOnly()) return createNiriTarget();
    return nullptr;
}
