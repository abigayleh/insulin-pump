#include "ui/device_face.h"

#include "ui/theme.h"
#include "ui/trace_chart.h"
#include "ui/ui_primitives.h"

#include <QGraphicsDropShadowEffect>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QVBoxLayout>

namespace pump::ui {

namespace {

constexpr int kBodyWidth = 320;
constexpr int kBodyHeight = 560;

/// The device screen plots the same trailing day the instrumentation does.
constexpr std::int64_t kTraceWindowMinutes = 24 * 60;
constexpr std::int64_t kTraceStepMinutes = 15;

QString twoDigit(std::int64_t value) {
    return QStringLiteral("%1").arg(value, 2, 10, QLatin1Char('0'));
}

QString clockText(SimTime now) {
    const TimeOfDay tod = TimeOfDay::from(now);
    return twoDigit(tod.hour()) + QStringLiteral(":") + twoDigit(tod.minute());
}

/// Arrow for the five-minute change, on the same thresholds a CGM display conventionally uses.
QString trendArrow(double deltaOverFiveMinutes) {
    const double magnitude = std::abs(deltaOverFiveMinutes);
    if (magnitude < 2.0) {
        return QStringLiteral("→"); // flat
    }
    const bool rising = deltaOverFiveMinutes > 0.0;
    if (magnitude < 6.0) {
        return rising ? QStringLiteral("↗") : QStringLiteral("↘");
    }
    return rising ? QStringLiteral("↑") : QStringLiteral("↓");
}

/// Tile used for IOB and last bolus.
QWidget* metricTile(const QString& caption, QLabel** valueOut) {
    QFrame* tile = surface(theme::kRoleTile);
    auto* layout = new QVBoxLayout(tile);
    layout->setContentsMargins(10, 8, 10, 8);
    layout->setSpacing(2);

    auto* captionLabelWidget = new QLabel(caption);
    captionLabelWidget->setFont(theme::mono(8, QFont::Normal, 0.14));
    captionLabelWidget->setStyleSheet(
        QStringLiteral("color: %1;").arg(QLatin1String(theme::kTextLabel)));

    *valueOut = monoLabel(QStringLiteral("—"), 20, theme::kText);

    layout->addWidget(captionLabelWidget);
    layout->addWidget(*valueOut);
    return tile;
}

} // namespace

DeviceFace::DeviceFace(app::PumpController& controller, QWidget* parent)
    : QWidget(parent), controller_(controller) {
    auto* outer = new QVBoxLayout(this);
    outer->setContentsMargins(0, 0, 0, 0);
    outer->setSpacing(14);
    outer->setAlignment(Qt::AlignHCenter);

    QFrame* body = surface(theme::kRoleDeviceBody);
    body->setFixedSize(kBodyWidth, kBodyHeight);

    auto* shadow = new QGraphicsDropShadowEffect(body);
    shadow->setBlurRadius(60);
    shadow->setOffset(0, 24);
    shadow->setColor(QColor(0, 0, 0, 128));
    body->setGraphicsEffect(shadow);

    auto* bodyLayout = new QVBoxLayout(body);
    bodyLayout->setContentsMargins(14, 18, 14, 18);
    bodyLayout->setSpacing(12);

    // Speaker slot.
    auto* slot = new QFrame;
    slot->setFixedSize(54, 4);
    slot->setStyleSheet(QStringLiteral("background: %1; border-radius: 2px;")
                            .arg(QLatin1String(theme::kOutlineStrong)));
    auto* slotRow = new QHBoxLayout;
    slotRow->addStretch();
    slotRow->addWidget(slot);
    slotRow->addStretch();
    bodyLayout->addLayout(slotRow);

    bodyLayout->addWidget(buildScreen(), 1);

    outer->addWidget(body, 0, Qt::AlignHCenter);
    outer->addWidget(buildHardwareButtons(), 0, Qt::AlignHCenter);

    refresh();
}

QWidget* DeviceFace::buildScreen() {
    QFrame* screen = surface(theme::kRoleScreen);
    auto* layout = new QVBoxLayout(screen);
    layout->setContentsMargins(14, 14, 14, 14);
    layout->setSpacing(10);

    // --- Status row ---
    clockLabel_ = monoLabel(QStringLiteral("--:--"), 9, theme::kTextLabel);
    reservoirLabel_ = monoLabel(QStringLiteral("RES —"), 9, theme::kAlert);
    batteryLabel_ = monoLabel(QStringLiteral("BATT —"), 9, theme::kTextLabel);

    auto* statusRow = new QHBoxLayout;
    statusRow->setSpacing(7);
    statusRow->addWidget(clockLabel_);
    statusRow->addStretch();
    statusRow->addWidget(reservoirLabel_);
    statusRow->addWidget(batteryLabel_);
    layout->addLayout(statusRow);

    // --- Glucose ---
    auto* sensorCaption = new QLabel(QStringLiteral("SENSOR GLUCOSE"));
    sensorCaption->setFont(theme::mono(9, QFont::Normal, 0.18));
    sensorCaption->setStyleSheet(
        QStringLiteral("color: %1;").arg(QLatin1String(theme::kTextLabel)));
    sensorCaption->setAlignment(Qt::AlignCenter);
    layout->addWidget(sensorCaption);

    glucoseLabel_ = monoLabel(QStringLiteral("- - -"), 62, theme::kGood, QFont::Medium);
    trendLabel_ = monoLabel(QString(), 26, theme::kGood);

    auto* readoutRow = new QHBoxLayout;
    readoutRow->setSpacing(8);
    readoutRow->addStretch();
    readoutRow->addWidget(glucoseLabel_, 0, Qt::AlignBottom);
    readoutRow->addWidget(trendLabel_, 0, Qt::AlignBottom);
    readoutRow->addStretch();
    layout->addLayout(readoutRow);

    glucoseFootnote_ = monoLabel(QStringLiteral("mg/dL"), 10, theme::kTextLabel);
    glucoseFootnote_->setAlignment(Qt::AlignCenter);
    layout->addWidget(glucoseFootnote_);

    // --- Trailing trace ---
    trace_ = new TraceChart;
    trace_->setFixedHeight(76);
    trace_->setValueRange(40.0, 300.0);
    trace_->setBand(controller_.displayBandLow().count(), controller_.displayBandHigh().count(),
                    theme::kGood, 0.08);
    trace_->setEndCap(true, theme::kGood);
    layout->addWidget(trace_);

    auto* traceCaption = new QLabel(QStringLiteral("LAST 24 H"));
    traceCaption->setFont(theme::mono(8, QFont::Normal, 0.1));
    traceCaption->setStyleSheet(QStringLiteral("color: %1;").arg(QLatin1String(theme::kTextFaint)));
    traceCaption->setAlignment(Qt::AlignCenter);
    layout->addWidget(traceCaption);

    // --- Mode ---
    modeTile_ = surface(theme::kRoleAccentTile);
    auto* modeLayout = new QHBoxLayout(modeTile_);
    modeLayout->setContentsMargins(10, 8, 10, 8);
    modeLabel_ = monoLabel(QStringLiteral("—"), 10, theme::kAccent, QFont::Normal, 0.1);
    modeRateLabel_ = monoLabel(QStringLiteral("—"), 10, theme::kAccentMuted);
    modeLayout->addWidget(modeLabel_);
    modeLayout->addStretch();
    modeLayout->addWidget(modeRateLabel_);
    layout->addWidget(modeTile_);

    // --- Metric tiles ---
    auto* tiles = new QHBoxLayout;
    tiles->setSpacing(8);
    tiles->addWidget(metricTile(QStringLiteral("INSULIN ON BOARD"), &iobLabel_));
    tiles->addWidget(metricTile(QStringLiteral("LAST BOLUS"), &lastBolusLabel_));
    layout->addLayout(tiles);

    layout->addStretch();

    // --- Actions ---
    bolusButton_ = new QPushButton(QStringLiteral("BOLUS"));
    bolusButton_->setFont(theme::mono(11, QFont::DemiBold, 0.1));
    setButtonVariant(bolusButton_, theme::kBtnPrimary);

    menuButton_ = new QPushButton(QStringLiteral("MENU"));
    menuButton_->setFont(theme::mono(11, QFont::Normal, 0.1));
    setButtonVariant(menuButton_, theme::kBtnGhost);

    auto* actions = new QHBoxLayout;
    actions->setSpacing(8);
    actions->addWidget(bolusButton_);
    actions->addWidget(menuButton_);
    layout->addLayout(actions);

    connect(bolusButton_, &QPushButton::clicked, this, &DeviceFace::bolusRequested);
    connect(menuButton_, &QPushButton::clicked, this, &DeviceFace::menuRequested);

    layout->addWidget(horizontalRule());

    // SAFETY: the disclaimer is on the device screen itself, not only in the host chrome. A
    // screenshot of just the pump face still says what this is.
    auto* disclaimer = new QLabel(QStringLiteral("SIMULATION ONLY — NOT FOR CLINICAL USE"));
    disclaimer->setFont(theme::mono(9, QFont::Normal, 0.14));
    disclaimer->setStyleSheet(QStringLiteral("color: %1;").arg(QLatin1String(theme::kAlert)));
    disclaimer->setAlignment(Qt::AlignCenter);
    disclaimer->setWordWrap(true);
    layout->addWidget(disclaimer);

    return screen;
}

QWidget* DeviceFace::buildHardwareButtons() {
    // Cosmetic: the design draws three hardware buttons on the case. They are not wired to
    // anything, and pretending otherwise by making them clickable would be worse than leaving
    // them inert.
    auto* row = new QWidget;
    auto* layout = new QHBoxLayout(row);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(26);

    for (int i = 0; i < 3; ++i) {
        auto* disc = new QFrame;
        disc->setFixedSize(34, 34);
        setRole(disc, theme::kRoleHardwareButton);
        layout->addWidget(disc);
    }
    return row;
}

void DeviceFace::refreshGlucose(const app::PumpStatus& status) {
    if (!status.glucoseValid) {
        glucoseLabel_->setText(QStringLiteral("- - -"));
        glucoseLabel_->setStyleSheet(
            QStringLiteral("color: %1;").arg(QLatin1String(theme::kTextDim)));
        trendLabel_->setText(QString());
        glucoseFootnote_->setText(QStringLiteral("mg/dL · NO SIGNAL"));
        return;
    }

    const double bg = status.glucose.count();
    const double low = controller_.displayBandLow().count();
    const double high = controller_.displayBandHigh().count();

    const char* tone = theme::kGood;
    QString band = QStringLiteral("IN RANGE");
    if (bg < low) {
        tone = theme::kAlarm;
        band = QStringLiteral("BELOW BAND");
    } else if (bg > high) {
        tone = theme::kAlert;
        band = QStringLiteral("ABOVE BAND");
    }

    const auto earlier = controller_.glucoseAt(status.now - Minutes{5});
    const double delta = earlier.valid ? bg - earlier.value.count() : 0.0;

    glucoseLabel_->setText(QString::number(bg, 'f', 0));
    glucoseLabel_->setStyleSheet(QStringLiteral("color: %1;").arg(QLatin1String(tone)));
    trendLabel_->setText(earlier.valid ? trendArrow(delta) : QString());
    trendLabel_->setStyleSheet(QStringLiteral("color: %1;").arg(QLatin1String(tone)));
    trace_->setEndCap(true, tone);

    QString footnote = QStringLiteral("mg/dL · ") + band;
    if (earlier.valid) {
        footnote += QStringLiteral(" · Δ5m %1%2")
                        .arg(delta >= 0 ? QStringLiteral("+") : QStringLiteral("−"))
                        .arg(std::abs(delta), 0, 'f', 0);
    }
    glucoseFootnote_->setText(footnote);
}

void DeviceFace::refreshTrace(const app::PumpStatus& status) {
    std::vector<double> series;
    series.reserve(static_cast<std::size_t>(kTraceWindowMinutes / kTraceStepMinutes) + 1);

    for (std::int64_t offset = kTraceWindowMinutes; offset >= 0; offset -= kTraceStepMinutes) {
        const auto sample = controller_.glucoseAt(status.now - Minutes{offset});
        if (sample.valid) {
            series.push_back(sample.value.count());
        }
    }
    trace_->setSeries(std::move(series));
}

void DeviceFace::refreshLastBolus() {
    const EventRecord* last = controller_.log().lastOf(EventType::BolusDelivered);
    if (last == nullptr) {
        lastBolusLabel_->setText(QStringLiteral("—"));
        return;
    }
    lastBolusLabel_->setText(
        QStringLiteral("%1 <span style='font-size:10px; color:%2'>U · %3</span>")
            .arg(last->magnitude, 0, 'f', 1)
            .arg(QLatin1String(theme::kTextLabel))
            .arg(clockText(last->timestamp)));
    lastBolusLabel_->setTextFormat(Qt::RichText);
}

void DeviceFace::refresh() {
    const app::PumpStatus status = controller_.status();

    clockLabel_->setText(clockText(status.now));

    const double reservoirFraction = status.reservoirCapacity > Units::zero()
                                         ? status.reservoirRemaining / status.reservoirCapacity
                                         : 0.0;
    reservoirLabel_->setText(
        QStringLiteral("RES %1 U").arg(status.reservoirRemaining.count(), 0, 'f', 0));
    reservoirLabel_->setStyleSheet(
        QStringLiteral("color: %1;")
            .arg(QLatin1String(reservoirFraction < 0.15 ? theme::kAlert : theme::kTextLabel)));

    batteryLabel_->setText(
        QStringLiteral("BATT %1%").arg(status.batteryFraction * 100.0, 0, 'f', 0));

    refreshGlucose(status);
    refreshTrace(status);
    refreshLastBolus();

    modeLabel_->setText(QString::fromUtf8(describe(status.mode)).toUpper());
    if (status.deliveryPermitted) {
        setRole(modeTile_, theme::kRoleAccentTile);
        modeLabel_->setStyleSheet(QStringLiteral("color: %1;").arg(QLatin1String(theme::kAccent)));
        modeRateLabel_->setText(
            QStringLiteral("%1 U/h").arg(status.activeBasalRate.count(), 0, 'f', 2));
        modeRateLabel_->setStyleSheet(
            QStringLiteral("color: %1;").arg(QLatin1String(theme::kAccentMuted)));
    } else {
        setRole(modeTile_, theme::kRoleTile);
        modeLabel_->setStyleSheet(QStringLiteral("color: %1;").arg(QLatin1String(theme::kAlarm)));
        modeRateLabel_->setText(QStringLiteral("NO DELIVERY"));
        modeRateLabel_->setStyleSheet(
            QStringLiteral("color: %1;").arg(QLatin1String(theme::kTextDim)));
    }

    iobLabel_->setText(QStringLiteral("%1 <span style='font-size:10px; color:%2'>U</span>")
                           .arg(status.iob.count(), 0, 'f', 2)
                           .arg(QLatin1String(theme::kTextLabel)));
    iobLabel_->setTextFormat(Qt::RichText);

    bolusButton_->setEnabled(status.deliveryPermitted);
}

} // namespace pump::ui
