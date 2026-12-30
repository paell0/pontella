#pragma once
#include <QCoreApplication>
#include <QLocale>
#include <QTranslator>

// Strings are in English in the code; translations live in i18n/pontella_<lang>.ts
namespace Language {
inline constexpr const char *All[] = {"es", "pt_BR", "zh_CN", "zh_TW", "ja", "de", "fr", "ru"};
// For the menu: each one in its own language
inline constexpr struct { const char *code, *name; } Names[] = {{"de", "Deutsch"}, {"en", "English"}, {"es", "Español"}, {"fr", "Français"}, {"pt_BR", "Português (Brasil)"}, {"ru", "Русский"}, {"ja", "日本語"}, {"zh_CN", "简体中文"}, {"zh_TW", "繁體中文"}};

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
// Can be called again to change it: only affects windows created afterwards
inline void apply(const QString &forced = {})
{
    delete qApp->findChild<QTranslator *>(QStringLiteral("language"));
    const QString code = choose(forced.isEmpty() ? QLocale::system().uiLanguages() : QStringList(forced));
    QLocale::setDefault(forced.isEmpty() ? QLocale::system() : code.isEmpty() ? QLocale(QLocale::English) : QLocale(code));
    if (code.isEmpty()) return;
    auto *t = new QTranslator(qApp);
    t->setObjectName(QStringLiteral("language"));
    if (t->load(QStringLiteral(":/i18n/pontella_%1.qm").arg(code))) QCoreApplication::installTranslator(t);
}
}
