#pragma once
#include <QCoreApplication>
#include <QLocale>
#include <QTranslator>

// Strings are in English in the code; translations live in i18n/pontella_<lang>.ts
namespace Language {
inline constexpr const char *All[] = {"es", "pt_BR", "zh_CN", "zh_TW", "ja", "de", "fr", "ru"};

// Following the user's preferred order: first known language. Empty (English) if none is known
inline QString choose(const QStringList &preferred)
{
    for (const auto &l : preferred) {
        if (l.isEmpty()) continue;
        const QLocale loc(l);
        switch (loc.language()) {
        case QLocale::English: return {};
        case QLocale::Spanish: return QStringLiteral("es");
        case QLocale::Portuguese: return QStringLiteral("pt_BR");
        case QLocale::Chinese:
            return loc.script() == QLocale::TraditionalHanScript || loc.territory() == QLocale::Taiwan || loc.territory() == QLocale::HongKong || loc.territory() == QLocale::Macao
                ? QStringLiteral("zh_TW") : QStringLiteral("zh_CN");
        case QLocale::Japanese: return QStringLiteral("ja");
        case QLocale::German: return QStringLiteral("de");
        case QLocale::French: return QStringLiteral("fr");
        case QLocale::Russian: return QStringLiteral("ru");
        default: break;
        }
    }
    return {};
}
inline void apply(const QString &forced = {})
{
    const QString code = choose(forced.isEmpty() ? QLocale::system().uiLanguages() : QStringList(forced));
    if (!forced.isEmpty()) QLocale::setDefault(code.isEmpty() ? QLocale(QLocale::English) : QLocale(code));
    if (code.isEmpty()) return;
    auto *t = new QTranslator(qApp);
    if (t->load(QStringLiteral(":/i18n/pontella_%1.qm").arg(code))) QCoreApplication::installTranslator(t);
}
}
