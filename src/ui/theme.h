#pragma once

#include <QColor>
#include <QFont>
#include <QString>

/// Design tokens for the engineering-console look.
///
/// Every colour and font in the UI comes from here. Tokens are kept as hex strings because both
/// consumers need them: Qt stylesheets want text, QPainter wants a QColor, and having one literal
/// serve both is what stops the two drifting apart.
namespace pump::ui::theme {

// --- Ground ------------------------------------------------------------------------------------
inline constexpr const char* kGroundDeep = "#06090d"; ///< Device screen, deepest surface.
inline constexpr const char* kGround = "#0b0f14";     ///< Window background.
inline constexpr const char* kChrome = "#0e141b";     ///< Title chrome and the device column.
inline constexpr const char* kPanel = "#11171f";      ///< Instrument panel.
inline constexpr const char* kTile = "#10161d";       ///< Tile nested inside a panel.

// --- Lines -------------------------------------------------------------------------------------
inline constexpr const char* kBorder = "#1e2732";
inline constexpr const char* kBorderSubtle = "#1a222c";
inline constexpr const char* kRowRule = "#131a23";
inline constexpr const char* kOutline = "#24313f";
inline constexpr const char* kOutlineStrong = "#2b3644";

// --- Text --------------------------------------------------------------------------------------
inline constexpr const char* kText = "#dfe6ef";
inline constexpr const char* kTextSecondary = "#97a6b8";
inline constexpr const char* kTextLabel = "#7c8b9e";
inline constexpr const char* kTextDim = "#55657a";
inline constexpr const char* kTextFaint = "#3f4d5e";

// --- Accent ------------------------------------------------------------------------------------
inline constexpr const char* kAccent = "#4fc3d9";
inline constexpr const char* kAccentMuted = "#7bb9c7";
inline constexpr const char* kAccentPanel = "#0f2830";
inline constexpr const char* kAccentBorder = "#24606f";

// --- Semantic ----------------------------------------------------------------------------------
inline constexpr const char* kGood = "#5cc999";

inline constexpr const char* kAlert = "#e0a33e";
inline constexpr const char* kAlertDim = "#8a6f2e";
inline constexpr const char* kAlertStrip = "#1a1409";
inline constexpr const char* kAlertStripBorder = "#3d2f10";
inline constexpr const char* kAlertCard = "#16130a";
inline constexpr const char* kAlertTitle = "#f0d9a8";
inline constexpr const char* kAlertBody = "#a08a56";

inline constexpr const char* kAlarm = "#e05c4a";
inline constexpr const char* kAlarmCard = "#1f0e0c";
inline constexpr const char* kAlarmTitle = "#ffd9d3";
inline constexpr const char* kAlarmBody = "#c99189";
inline constexpr const char* kAlarmOutline = "#6b2f26";

// --- Shape -------------------------------------------------------------------------------------
inline constexpr int kRadiusChip = 3;
inline constexpr int kRadiusPanel = 4;
inline constexpr int kRadiusTile = 6;
inline constexpr int kRadiusScreen = 12;
inline constexpr int kRadiusBody = 26;

/// Token string to a paintable colour.
QColor color(const char* token);

/// Same, with an alpha multiplier in [0, 1] — for the shaded target band and dimmed rules.
QColor colorAlpha(const char* token, double alpha);

/// Resolved font families. IBM Plex if installed, otherwise the closest system equivalent, so the
/// app still reads correctly on a machine without the design's fonts.
const QString& monoFamily();
const QString& sansFamily();

/// Sizes are in pixels, matching the design directly. Qt scales them for the display's device
/// pixel ratio, so this stays correct on a Retina panel.
QFont mono(int pixelSize, int weight = QFont::Normal, double trackingEm = 0.0);
QFont sans(int pixelSize, int weight = QFont::Normal, double trackingEm = 0.0);

/// Application-wide stylesheet: surfaces, inputs, scrollbars, menus, tooltips.
///
/// Surfaces are selected on the dynamic property `role` rather than by setting a stylesheet on
/// each frame. A stylesheet set on a widget also applies to its children, so a bare
/// `background: …; border: …` on a panel would draw a border around every label inside it. Keeping
/// the rules global and property-keyed avoids that entirely, and means a surface is declared once.
QString styleSheet();

/// Values for the `role` property. Apply with `setRole(widget, kRolePanel)`.
inline constexpr const char* kRolePanel = "panel";
inline constexpr const char* kRoleTile = "tile";
inline constexpr const char* kRoleAccentTile = "accentTile";
inline constexpr const char* kRoleChrome = "chrome";
inline constexpr const char* kRoleDeviceColumn = "deviceColumn";
inline constexpr const char* kRoleScreen = "screen";
inline constexpr const char* kRoleDeviceBody = "deviceBody";
inline constexpr const char* kRoleSafetyStrip = "safetyStrip";
inline constexpr const char* kRoleAlertCard = "alertCard";
inline constexpr const char* kRoleAlarmCard = "alarmCard";
inline constexpr const char* kRoleHardwareButton = "hardwareButton";

/// Values for the `btn` property on QPushButton.
inline constexpr const char* kBtnPrimary = "primary";
inline constexpr const char* kBtnGhost = "ghost";
inline constexpr const char* kBtnDanger = "danger";
inline constexpr const char* kBtnNav = "nav";
inline constexpr const char* kBtnNavActive = "navActive";

} // namespace pump::ui::theme
