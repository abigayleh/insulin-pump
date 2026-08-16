#include "ui/theme.h"

#include <QFontDatabase>
#include <QStringList>

#include <array>

namespace pump::ui::theme {

namespace {

/// First family that is actually installed, so a missing IBM Plex degrades to a close equivalent
/// instead of whatever Qt would otherwise pick.
QString firstAvailable(const QStringList& candidates, const QString& lastResort) {
    const QStringList installed = QFontDatabase::families();
    for (const QString& candidate : candidates) {
        if (installed.contains(candidate)) {
            return candidate;
        }
    }
    return lastResort;
}

QFont build(const QString& family, int pixelSize, int weight, double trackingEm) {
    QFont font(family);
    font.setPixelSize(pixelSize);
    font.setWeight(static_cast<QFont::Weight>(weight));
    if (trackingEm != 0.0) {
        // CSS letter-spacing is in em; Qt wants a percentage where 100 means unmodified.
        font.setLetterSpacing(QFont::PercentageSpacing, 100.0 + trackingEm * 100.0);
    }
    return font;
}

/// The stylesheet is written with named `{{token}}` placeholders and substituted here. Positional
/// QString::arg() over twenty-odd colours is unreadable and silently mis-binds when one is added.
QString substitute(QString sheet) {
    const std::array<std::pair<const char*, const char*>, 22> bindings{{
        {"{{ground}}", kGround},
        {"{{chrome}}", kChrome},
        {"{{panel}}", kPanel},
        {"{{tile}}", kTile},
        {"{{screen}}", kGroundDeep},
        {"{{border}}", kBorder},
        {"{{borderSubtle}}", kBorderSubtle},
        {"{{outline}}", kOutline},
        {"{{outlineStrong}}", kOutlineStrong},
        {"{{text}}", kText},
        {"{{textSecondary}}", kTextSecondary},
        {"{{textLabel}}", kTextLabel},
        {"{{textDim}}", kTextDim},
        {"{{textFaint}}", kTextFaint},
        {"{{accent}}", kAccent},
        {"{{accentPanel}}", kAccentPanel},
        {"{{accentBorder}}", kAccentBorder},
        {"{{alert}}", kAlert},
        {"{{alertStrip}}", kAlertStrip},
        {"{{alertStripBorder}}", kAlertStripBorder},
        {"{{alarm}}", kAlarm},
        {"{{alarmOutline}}", kAlarmOutline},
    }};
    for (const auto& [placeholder, value] : bindings) {
        sheet.replace(QLatin1String(placeholder), QLatin1String(value));
    }
    return sheet;
}

} // namespace

QColor color(const char* token) {
    return QColor(QString::fromLatin1(token));
}

QColor colorAlpha(const char* token, double alpha) {
    QColor c = color(token);
    c.setAlphaF(static_cast<float>(alpha));
    return c;
}

const QString& monoFamily() {
    static const QString family =
        firstAvailable({QStringLiteral("IBM Plex Mono"), QStringLiteral("SF Mono"),
                        QStringLiteral("Menlo"), QStringLiteral("DejaVu Sans Mono")},
                       QStringLiteral("monospace"));
    return family;
}

const QString& sansFamily() {
    static const QString family =
        firstAvailable({QStringLiteral("IBM Plex Sans"), QStringLiteral("SF Pro Text"),
                        QStringLiteral("Helvetica Neue")},
                       QStringLiteral("sans-serif"));
    return family;
}

QFont mono(int pixelSize, int weight, double trackingEm) {
    return build(monoFamily(), pixelSize, weight, trackingEm);
}

QFont sans(int pixelSize, int weight, double trackingEm) {
    return build(sansFamily(), pixelSize, weight, trackingEm);
}

QString styleSheet() {
    return substitute(QStringLiteral(R"(
/* Only top-level surfaces paint a ground; everything else shows what is behind it. */
QMainWindow, QDialog { background: {{ground}}; }
QWidget { color: {{text}}; }

/* --- Surfaces, keyed on the `role` property ------------------------------------------------- */
*[role="panel"] {
    background: {{panel}};
    border: 1px solid {{border}};
    border-radius: 4px;
}
*[role="tile"] {
    background: {{tile}};
    border: 1px solid {{border}};
    border-radius: 6px;
}
*[role="accentTile"] {
    background: {{accentPanel}};
    border: 1px solid {{accentBorder}};
    border-radius: 6px;
}
*[role="chrome"] {
    background: {{chrome}};
    border: none;
    border-bottom: 1px solid {{border}};
}
*[role="deviceColumn"] {
    background: {{chrome}};
    border: 1px solid {{borderSubtle}};
    border-radius: 4px;
}
*[role="screen"] {
    background: {{screen}};
    border: 1px solid #232e3a;
    border-radius: 12px;
}
*[role="deviceBody"] {
    background: qlineargradient(x1:0, y1:0, x2:0, y2:1, stop:0 #1b232d, stop:1 #141b23);
    border: 1px solid {{outlineStrong}};
    border-radius: 26px;
}
*[role="safetyStrip"] {
    background: {{alertStrip}};
    border: none;
    border-bottom: 1px solid {{alertStripBorder}};
}
*[role="alertCard"] {
    background: #16130a;
    border: 1px solid {{alertStripBorder}};
    border-radius: 4px;
}
*[role="alarmCard"] {
    background: #1f0e0c;
    border: 1px solid {{alarm}};
    border-radius: 4px;
}
*[role="hardwareButton"] {
    background: {{tile}};
    border: 1px solid {{outlineStrong}};
    border-radius: 17px;
}

/* --- Buttons --------------------------------------------------------------------------------- */
QPushButton { border-radius: 3px; padding: 7px 12px; }

QPushButton[btn="primary"] {
    background: {{accent}};
    color: {{screen}};
    border: 1px solid {{accent}};
    font-weight: 600;
}
QPushButton[btn="primary"]:hover { background: #6fd2e5; border-color: #6fd2e5; }
QPushButton[btn="primary"]:disabled {
    background: {{outlineStrong}};
    border-color: {{outlineStrong}};
    color: {{textDim}};
}

QPushButton[btn="ghost"] {
    background: transparent;
    color: {{textSecondary}};
    border: 1px solid {{outline}};
}
QPushButton[btn="ghost"]:hover { color: {{accent}}; border-color: {{accentBorder}}; }
QPushButton[btn="ghost"]:disabled { color: {{textFaint}}; border-color: {{borderSubtle}}; }

QPushButton[btn="danger"] {
    background: transparent;
    color: {{alarm}};
    border: 1px solid {{alarmOutline}};
}
QPushButton[btn="danger"]:hover { background: #1f0e0c; border-color: {{alarm}}; }

QPushButton[btn="nav"] {
    background: transparent;
    color: {{textLabel}};
    border: none;
    border-bottom: 2px solid transparent;
    border-radius: 0;
    padding: 0 14px;
}
QPushButton[btn="nav"]:hover { color: {{text}}; }
QPushButton[btn="nav"]:disabled { color: {{textFaint}}; }

QPushButton[btn="navActive"] {
    background: transparent;
    color: {{accent}};
    border: none;
    border-bottom: 2px solid {{accent}};
    border-radius: 0;
    padding: 0 14px;
}

/* --- Inputs, menus, scrollbars ---------------------------------------------------------------- */
QToolTip {
    background: {{panel}};
    color: {{text}};
    border: 1px solid {{outline}};
    padding: 4px 6px;
}
QMenu { background: {{panel}}; border: 1px solid {{outline}}; padding: 4px; }
QMenu::item { padding: 6px 18px; color: {{textSecondary}}; }
QMenu::item:selected { background: {{accentPanel}}; color: {{accent}}; }
QMenu::separator { height: 1px; background: {{borderSubtle}}; margin: 4px 6px; }

QAbstractSpinBox {
    background: {{tile}};
    border: 1px solid {{outline}};
    border-radius: 3px;
    padding: 5px 7px;
    color: {{text}};
    selection-background-color: {{accent}};
    selection-color: {{screen}};
}
QAbstractSpinBox:focus { border-color: {{accent}}; }
QAbstractSpinBox:disabled { color: {{textDim}}; border-color: {{borderSubtle}}; }
QAbstractSpinBox::up-button, QAbstractSpinBox::down-button {
    width: 14px;
    background: {{outlineStrong}};
    border: none;
}

QCheckBox { color: {{textSecondary}}; spacing: 8px; }
QCheckBox::indicator {
    width: 13px;
    height: 13px;
    border: 1px solid {{outline}};
    border-radius: 2px;
    background: {{tile}};
}
QCheckBox::indicator:checked { background: {{accent}}; border-color: {{accent}}; }

QScrollBar:vertical { background: transparent; width: 9px; margin: 0; }
QScrollBar::handle:vertical {
    background: {{outlineStrong}};
    border-radius: 4px;
    min-height: 28px;
}
QScrollBar::handle:vertical:hover { background: {{textDim}}; }
QScrollBar:horizontal { background: transparent; height: 9px; margin: 0; }
QScrollBar::handle:horizontal {
    background: {{outlineStrong}};
    border-radius: 4px;
    min-width: 28px;
}
QScrollBar::add-line, QScrollBar::sub-line, QScrollBar::add-page, QScrollBar::sub-page {
    background: none;
    height: 0;
    width: 0;
}
)"));
}

} // namespace pump::ui::theme
