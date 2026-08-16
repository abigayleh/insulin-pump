#include "ui/instrument_panels.h"

#include "ui/basal_profile_bars.h"
#include "ui/theme.h"
#include "ui/trace_chart.h"
#include "ui/ui_primitives.h"

#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QPushButton>
#include <QTableWidget>
#include <QVBoxLayout>

#include <algorithm>

namespace pump::ui {

namespace {

constexpr std::array<Mode, 4> kAllModes{Mode::Startup, Mode::Manual, Mode::AutomatedDelivery,
                                        Mode::Suspended};

QString twoDigit(std::int64_t value) {
    return QStringLiteral("%1").arg(value, 2, 10, QLatin1Char('0'));
}

QString clockText(SimTime at) {
    const TimeOfDay tod = TimeOfDay::from(at);
    return twoDigit(tod.hour()) + QStringLiteral(":") + twoDigit(tod.minute());
}

QString timeOfDayText(TimeOfDay tod) {
    return twoDigit(tod.hour()) + QStringLiteral(":") + twoDigit(tod.minute());
}

/// Design token for an event's tone. Keeping the mapping here — and the classification in
/// `core/log` — is what stops the viewer from forming its own opinion about what a record means.
const char* toneToken(EventTone tone) {
    switch (tone) {
    case EventTone::Good:
        return theme::kGood;
    case EventTone::Alert:
        return theme::kAlert;
    case EventTone::Alarm:
        return theme::kAlarm;
    case EventTone::Neutral:
        return theme::kTextSecondary;
    }
    return theme::kTextSecondary;
}

QLabel* panelCaption(const QString& text) {
    return captionLabel(text);
}

/// Header row shared by the panels: caption on the left, free-form status on the right.
QHBoxLayout* captionRow(const QString& caption, QLabel** trailingOut) {
    auto* row = new QHBoxLayout;
    row->setContentsMargins(0, 0, 0, 0);
    row->addWidget(panelCaption(caption));
    row->addStretch();
    if (trailingOut != nullptr) {
        *trailingOut = monoLabel(QString(), 10, theme::kTextDim);
        row->addWidget(*trailingOut);
    }
    return row;
}

QVBoxLayout* panelLayout(QFrame* frame) {
    auto* layout = new QVBoxLayout(frame);
    layout->setContentsMargins(16, 14, 16, 14);
    layout->setSpacing(10);
    return layout;
}

} // namespace

// --- ConditionCard -------------------------------------------------------------------------

ConditionCard::ConditionCard(app::PumpController& controller, QWidget* parent)
    : QFrame(parent), controller_(controller) {
    setRole(this, theme::kRoleAlertCard);

    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(16, 13, 16, 13);
    layout->setSpacing(7);

    kindLabel_ = monoLabel(QString(), 10, theme::kAlert, QFont::Normal, 0.16);
    titleLabel_ = sansLabel(QString(), 16, theme::kAlertTitle, QFont::DemiBold);
    detailLabel_ = monoLabel(QString(), 10, theme::kAlertBody);
    detailLabel_->setWordWrap(true);

    acknowledgeButton_ = new QPushButton(QStringLiteral("ACKNOWLEDGE"));
    acknowledgeButton_->setFont(theme::mono(11, QFont::DemiBold, 0.1));
    setButtonVariant(acknowledgeButton_, theme::kBtnDanger);
    connect(acknowledgeButton_, &QPushButton::clicked, this, &ConditionCard::acknowledged);

    layout->addWidget(kindLabel_);
    layout->addWidget(titleLabel_);
    layout->addWidget(detailLabel_);
    layout->addWidget(acknowledgeButton_);
}

bool ConditionCard::refresh() {
    const auto& active = controller_.alarms().active();
    if (active.empty()) {
        hide();
        return false;
    }

    // An unacknowledged alarm outranks everything; otherwise show the most recent condition.
    const ActiveAlarm* chosen = nullptr;
    for (const ActiveAlarm& candidate : active) {
        if (candidate.severity == Severity::Alarm && !candidate.acknowledged) {
            chosen = &candidate;
            break;
        }
    }
    if (chosen == nullptr) {
        chosen = &active.back();
    }

    const bool isAlarm = chosen->severity == Severity::Alarm;
    setRole(this, isAlarm ? theme::kRoleAlarmCard : theme::kRoleAlertCard);

    kindLabel_->setText(isAlarm ? QStringLiteral("■ ALARM — DELIVERY SUSPENDED")
                                : QStringLiteral("◆ ALERT · NO ACKNOWLEDGEMENT REQUIRED"));
    kindLabel_->setStyleSheet(
        QStringLiteral("color: %1;").arg(QLatin1String(isAlarm ? theme::kAlarm : theme::kAlert)));

    titleLabel_->setText(QString::fromUtf8(describe(chosen->code))
                             .toUpper()
                             .replace(QLatin1Char(' '), QLatin1Char('_')));
    titleLabel_->setStyleSheet(
        QStringLiteral("color: %1;")
            .arg(QLatin1String(isAlarm ? theme::kAlarmTitle : theme::kAlertTitle)));

    const Minutes age = controller_.now() - chosen->raisedAt;
    QString detail = isAlarm
                         ? QStringLiteral("Pump entered SUSPENDED per fail-safe default. "
                                          "Acknowledgement is required before delivery can resume.")
                         : QStringLiteral("Delivery continues. No acknowledgement required.");
    detail += QStringLiteral("  Raised %1 min ago at %2.")
                  .arg(age.count())
                  .arg(clockText(chosen->raisedAt));
    if (chosen->acknowledged) {
        detail += QStringLiteral("  Acknowledged.");
    }
    detailLabel_->setText(detail);
    detailLabel_->setStyleSheet(
        QStringLiteral("color: %1;")
            .arg(QLatin1String(isAlarm ? theme::kAlarmBody : theme::kAlertBody)));

    acknowledgeButton_->setVisible(isAlarm && !chosen->acknowledged);
    show();
    return true;
}

// --- StateMachinePanel ---------------------------------------------------------------------

StateMachinePanel::StateMachinePanel(app::PumpController& controller, QWidget* parent)
    : QFrame(parent), controller_(controller) {
    setRole(this, theme::kRolePanel);
    auto* layout = panelLayout(this);

    layout->addWidget(
        panelCaption(QStringLiteral("PumpStateMachine — exhaustive switch, no default case")));

    auto* chipRow = new QHBoxLayout;
    chipRow->setSpacing(6);
    for (std::size_t i = 0; i < kAllModes.size(); ++i) {
        chips_[i] = chip(QString::fromUtf8(describe(kAllModes[i]))
                             .toUpper()
                             .replace(QLatin1Char(' '), QLatin1Char('_')),
                         theme::kTextDim, nullptr, theme::kBorder);
        chipRow->addWidget(chips_[i]);
    }
    chipRow->addStretch();
    layout->addLayout(chipRow);

    layout->addWidget(horizontalRule());

    summaryLabel_ = monoLabel(QString(), 10, theme::kTextDim);
    summaryLabel_->setWordWrap(true);
    layout->addWidget(summaryLabel_);
    layout->addStretch();

    refresh();
}

void StateMachinePanel::refresh() {
    const Mode current = controller_.status().mode;

    for (std::size_t i = 0; i < kAllModes.size(); ++i) {
        const bool isCurrent = kAllModes[i] == current;
        const QString text = QString::fromUtf8(describe(kAllModes[i]))
                                 .toUpper()
                                 .replace(QLatin1Char(' '), QLatin1Char('_')) +
                             (isCurrent ? QStringLiteral(" ●") : QString());
        chips_[i]->setText(text);
        chips_[i]->setStyleSheet(
            QStringLiteral("color: %1; background: %2; border: 1px solid %3;"
                           " border-radius: 3px; padding: 5px 10px;")
                .arg(QLatin1String(isCurrent ? theme::kAccent : theme::kTextDim))
                .arg(QLatin1String(isCurrent ? theme::kAccentPanel : "transparent"))
                .arg(QLatin1String(isCurrent ? theme::kAccentBorder : theme::kBorder)));
    }

    const EventLog& log = controller_.log();
    const std::size_t transitions = log.countOf(EventType::ModeChanged);
    const EventRecord* last = log.lastOf(EventType::ModeChanged);

    QString summary;
    if (last != nullptr && last->detail != nullptr) {
        summary = QStringLiteral("LAST TRANSITION → %1 at %2\n")
                      .arg(QString::fromUtf8(last->detail).toUpper())
                      .arg(clockText(last->timestamp));
    }
    summary += QStringLiteral("%1 transitions this run · 0 undefined").arg(transitions);
    if (controller_.status().alarmPending) {
        summary += QStringLiteral("\nALARM LATCHED — resume refused until acknowledged");
    }
    summaryLabel_->setText(summary);
}

// --- IobPanel ------------------------------------------------------------------------------

IobPanel::IobPanel(app::PumpController& controller, QWidget* parent)
    : QFrame(parent), controller_(controller) {
    setRole(this, theme::kRolePanel);
    auto* layout = panelLayout(this);

    headingLabel_ = panelCaption(QStringLiteral("IOBTracker"));
    layout->addWidget(headingLabel_);

    decayChart_ = new TraceChart;
    decayChart_->setFixedHeight(72);
    decayChart_->setLineColor(theme::kAccent);
    decayChart_->setGridLines({0.0});
    layout->addWidget(decayChart_);

    summaryLabel_ = monoLabel(QString(), 10, theme::kTextDim);
    summaryLabel_->setWordWrap(true);
    layout->addWidget(summaryLabel_);
    layout->addStretch();

    refresh();
}

void IobPanel::refresh() {
    const IOBTracker& tracker = controller_.iobTracker();
    const Minutes dia = tracker.model().duration();
    const SimTime now = controller_.now();

    headingLabel_->setText(
        QStringLiteral("IOBTRACKER — DIA %1 H").arg(dia.hours(), 0, 'f', 1).toUpper());

    // Projected decay of what is on board right now — the real curve for the real doses, not a
    // generic model shape.
    constexpr int kSamples = 40;
    std::vector<double> series;
    series.reserve(kSamples + 1);
    double peak = 0.0;
    for (int i = 0; i <= kSamples; ++i) {
        const std::int64_t offset = dia.count() * i / kSamples;
        const double value = tracker.iobAt(now + Minutes{offset}).count();
        series.push_back(value);
        peak = std::max(peak, value);
    }

    decayChart_->setValueRange(0.0, std::max(peak, 0.1));
    decayChart_->setSeries(std::move(series));

    summaryLabel_->setText(
        QStringLiteral("ACTIVE %1 U across %2 dose(s)\ncorrections subtract IOB before delivery")
            .arg(tracker.iobAt(now).count(), 0, 'f', 2)
            .arg(tracker.activeDoses()));
}

// --- BasalPanel ----------------------------------------------------------------------------

BasalPanel::BasalPanel(app::PumpController& controller, QWidget* parent)
    : QFrame(parent), controller_(controller) {
    setRole(this, theme::kRolePanel);
    auto* layout = panelLayout(this);

    layout->addLayout(captionRow(QStringLiteral("BasalScheduler — 24 h profile"), &totalsLabel_));

    bars_ = new BasalProfileBars;
    layout->addWidget(bars_);

    auto* axis = new QHBoxLayout;
    axis->setContentsMargins(0, 0, 0, 0);
    for (int hour = 0; hour <= 24; hour += 4) {
        axis->addWidget(monoLabel(twoDigit(hour), 9, theme::kTextFaint));
        if (hour < 24) {
            axis->addStretch();
        }
    }
    layout->addLayout(axis);

    refresh();
}

void BasalPanel::refresh() {
    const BasalProfile& profile = controller_.basalProfile();
    const TimeOfDay now = TimeOfDay::from(controller_.now());

    bars_->setProfile(profile, now);

    // Current segment runs from the last start at or before now, to the next boundary.
    TimeOfDay segmentStart = profile.segments().front().start;
    for (const BasalSegment& segment : profile.segments()) {
        if (segment.start <= now) {
            segmentStart = segment.start;
        }
    }
    const std::int64_t endMinutes =
        now.minutesSinceMidnight() + profile.untilNextBoundary(now).count();

    totalsLabel_->setText(
        QStringLiteral("TOTAL %1 U/day · SEGMENT %2–%3")
            .arg(profile.totalDaily().count(), 0, 'f', 1)
            .arg(timeOfDayText(segmentStart))
            .arg(twoDigit(endMinutes / 60) + QStringLiteral(":") + twoDigit(endMinutes % 60)));
}

// --- EventLogPanel -------------------------------------------------------------------------

EventLogPanel::EventLogPanel(app::PumpController& controller, QWidget* parent)
    : QFrame(parent), controller_(controller) {
    setRole(this, theme::kRolePanel);

    auto* layout = panelLayout(this);
    layout->setSpacing(8);
    layout->addWidget(panelCaption(QStringLiteral("Event log — append-only · pre-action write")));

    table_ = new QTableWidget(0, 5);
    table_->setHorizontalHeaderLabels({QStringLiteral("TIME"), QStringLiteral("SEQ"),
                                       QStringLiteral("SOURCE"), QStringLiteral("RECORD"),
                                       QStringLiteral("RESULT")});
    table_->verticalHeader()->setVisible(false);
    table_->setEditTriggers(QAbstractItemView::NoEditTriggers);
    table_->setSelectionMode(QAbstractItemView::NoSelection);
    table_->setShowGrid(false);
    table_->setFocusPolicy(Qt::NoFocus);
    table_->setFont(theme::mono(11));
    table_->horizontalHeader()->setFont(theme::mono(9, QFont::Normal, 0.1));
    table_->horizontalHeader()->setSectionResizeMode(3, QHeaderView::Stretch);
    table_->setColumnWidth(0, 78);
    table_->setColumnWidth(1, 92);
    table_->setColumnWidth(2, 132);
    table_->setColumnWidth(4, 92);
    table_->verticalHeader()->setDefaultSectionSize(24);

    table_->setStyleSheet(
        QStringLiteral("QTableWidget { background: transparent; border: none; color: %1;"
                       " gridline-color: transparent; }"
                       "QTableWidget::item { border-bottom: 1px solid %2; padding: 2px 4px; }"
                       "QHeaderView::section { background: transparent; color: %3;"
                       " border: none; border-bottom: 1px solid %4; padding: 4px; }")
            .arg(QLatin1String(theme::kTextSecondary))
            .arg(QLatin1String(theme::kRowRule))
            .arg(QLatin1String(theme::kTextDim))
            .arg(QLatin1String(theme::kBorderSubtle)));

    layout->addWidget(table_, 1);
    refresh();
}

void EventLogPanel::refresh() {
    const std::vector<EventRecord>& records = controller_.log().records();

    // Append only what is new. The log never rewrites history, and neither does this view.
    for (std::size_t i = renderedRows_; i < records.size(); ++i) {
        const EventRecord& record = records[i];
        const int row = table_->rowCount();
        table_->insertRow(row);

        auto* time = new QTableWidgetItem(clockText(record.timestamp));
        time->setForeground(theme::color(theme::kText));

        auto* seq = new QTableWidgetItem(
            QStringLiteral("0x%1").arg(record.sequence, 6, 16, QLatin1Char('0')));
        seq->setForeground(theme::color(theme::kTextDim));

        auto* source = new QTableWidgetItem(QString::fromUtf8(describeSource(record.type)));
        source->setForeground(theme::color(toneToken(toneOf(record.type))));

        QString text = QString::fromUtf8(describe(record.type));
        if (record.detail != nullptr) {
            text += QStringLiteral(" · ") + QString::fromUtf8(record.detail);
        }
        if (record.magnitude != 0.0) {
            text += QStringLiteral(" (%1)").arg(record.magnitude, 0, 'f', 3);
        }
        auto* body = new QTableWidgetItem(text);
        body->setForeground(theme::color(theme::kTextSecondary));

        auto* result = new QTableWidgetItem(QString::fromUtf8(describeOutcome(record.type)));
        result->setForeground(theme::color(toneToken(toneOf(record.type))));

        table_->setItem(row, 0, time);
        table_->setItem(row, 1, seq);
        table_->setItem(row, 2, source);
        table_->setItem(row, 3, body);
        table_->setItem(row, 4, result);
    }

    if (records.size() != renderedRows_) {
        renderedRows_ = records.size();
        table_->scrollToBottom();
    }
}

} // namespace pump::ui
