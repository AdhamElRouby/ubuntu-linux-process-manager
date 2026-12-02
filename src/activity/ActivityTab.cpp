#include "activity/ActivityTab.h"

#include "shared/Theme.h"

#include <QAction>
#include <QApplication>
#include <QComboBox>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QFileSystemWatcher>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QLocale>
#include <QPainter>
#include <QStackedWidget>
#include <QTreeWidget>
#include <QVBoxLayout>

namespace {

constexpr int MaxEntries = 10000; // newest kept in memory

// Action names agreed with Part B (see PERSON_B_PLAN.md).
const QList<QPair<QString, QString>> KnownActions = {
    {"stop", QString::fromUtf8("Stop (TERM → KILL)")},
    {"force-kill", "Force kill"},
    {"pause", "Pause"},
    {"resume", "Resume"},
    {"signal", "Send signal"},
    {"renice", "Change priority"},
};

QString actionLabel(const QString &action) {
    for (const auto &known : KnownActions) {
        if (known.first == action) {
            return known.second;
        }
    }
    QString label = action;
    label.replace('-', ' ');
    if (!label.isEmpty()) {
        label[0] = label[0].toUpper();
    }
    return label;
}

enum Outcome { Ok, Cancelled, Blocked, Failed };

Outcome outcomeOf(const QString &result) {
    const QString r = result.toLower();
    if (r.contains("block")) return Blocked;
    if (r.contains("cancel")) return Cancelled;
    for (const char *word : {"fail", "error", "denied", "not permitted", "eperm", "esrch", "no such", "timeout"}) {
        if (r.contains(QLatin1String(word))) return Failed;
    }
    return Ok;
}

QIcon dotIcon(const QColor &color) {
    const qreal dpr = qApp->devicePixelRatio();
    QPixmap pm(QSize(14, 14) * dpr);
    pm.setDevicePixelRatio(dpr);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(Qt::NoPen);
    p.setBrush(color);
    p.drawEllipse(QPointF(7, 7), 4, 4);
    return QIcon(pm);
}

// Fusion draws a hard-edged arrow button; the stylesheet hides it and we draw a themed chevron.
class FilterCombo : public QComboBox {
public:
    using QComboBox::QComboBox;

protected:
    void paintEvent(QPaintEvent *event) override {
        QComboBox::paintEvent(event);
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        p.setPen(QPen(Theme::colors().muted, 1.6, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        const QPointF c(width() - 17, height() / 2.0 + 1);
        const QPointF chevron[3] = {c + QPointF(-4, -2), c + QPointF(0, 2), c + QPointF(4, -2)};
        p.drawPolyline(chevron, 3);
    }
};

QString formatTime(const QDateTime &time) {
    const QDateTime local = time.toLocalTime();
    const QDate today = QDate::currentDate();
    if (local.date() == today) return local.toString("HH:mm:ss");
    if (local.date() == today.addDays(-1)) return "Yesterday " + local.toString("HH:mm");
    if (local.date().year() == today.year()) return QLocale().toString(local, "MMM d, HH:mm");
    return local.toString("yyyy-MM-dd HH:mm");
}

} // namespace

ActivityTab::ActivityTab(QWidget *parent) : QWidget(parent) {
    search_ = new QLineEdit(this);
    search_->setPlaceholderText("Search process, PID, user or result");
    search_->setMaximumWidth(420);
    searchIcon_ = search_->addAction(QIcon(), QLineEdit::LeadingPosition);
    clearAction_ = search_->addAction(QIcon(), QLineEdit::TrailingPosition);
    clearAction_->setVisible(false);
    connect(clearAction_, &QAction::triggered, search_, &QLineEdit::clear);

    actionFilter_ = new FilterCombo(this);
    actionFilter_->addItem("All actions", QString());
    for (const auto &known : KnownActions) {
        actionFilter_->addItem(known.second, known.first);
        actions_.insert(known.first);
    }
    timeFilter_ = new FilterCombo(this);
    timeFilter_->addItem("Last hour", 3600);
    timeFilter_->addItem("Last 24 hours", 24 * 3600);
    timeFilter_->addItem("Last 7 days", 7 * 24 * 3600);
    timeFilter_->addItem("All time", 0);
    timeFilter_->setCurrentIndex(1);

    auto *bar = new QHBoxLayout;
    bar->setSpacing(10);
    bar->addWidget(search_, 1);
    bar->addStretch();
    bar->addWidget(actionFilter_);
    bar->addWidget(timeFilter_);

    table_ = new QTreeWidget(this);
    table_->setColumnCount(5);
    table_->setHeaderLabels({"Time", "User", "Action", "Target", "Result"});
    table_->setRootIsDecorated(false);
    table_->setUniformRowHeights(true);
    table_->setAllColumnsShowFocus(true);
    table_->setSelectionMode(QAbstractItemView::SingleSelection);
    table_->setAccessibleName("Audit log entries");
    QHeaderView *header = table_->header();
    header->setStretchLastSection(false);
    header->setDefaultAlignment(Qt::AlignLeft | Qt::AlignVCenter);
    header->setSectionResizeMode(QHeaderView::Interactive);
    header->setSectionResizeMode(3, QHeaderView::Stretch);
    table_->setColumnWidth(0, 150);
    table_->setColumnWidth(1, 110);
    table_->setColumnWidth(2, 180);
    table_->setColumnWidth(4, 240);

    empty_ = new QLabel(this);
    empty_->setObjectName("emptyState");
    empty_->setAlignment(Qt::AlignCenter);
    empty_->setWordWrap(true);

    stack_ = new QStackedWidget(this);
    stack_->addWidget(table_);
    stack_->addWidget(empty_);

    status_ = new QLabel(this);
    status_->setObjectName("status");

    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(18, 16, 18, 12);
    layout->setSpacing(12);
    layout->addLayout(bar);
    layout->addWidget(stack_, 1);
    layout->addWidget(status_);

    // Live updates: our own writes arrive instantly, other instances via the file watcher.
    watcher_ = new QFileSystemWatcher(this);
    const QString dir = QFileInfo(auditLogPath()).absolutePath();
    if (!QFileInfo::exists(dir) && QDir().mkpath(dir)) {
        // Same as auditWrite(): the log of the user's actions is private to them.
        QFile::setPermissions(dir, QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner);
    }
    watcher_->addPath(dir);
    connect(watcher_, &QFileSystemWatcher::directoryChanged, this, &ActivityTab::readNew);
    connect(watcher_, &QFileSystemWatcher::fileChanged, this, &ActivityTab::readNew);
    connect(&AuditLog::instance(), &AuditLog::written, this, &ActivityTab::readNew);

    connect(search_, &QLineEdit::textChanged, this, [this](const QString &text) {
        clearAction_->setVisible(!text.isEmpty());
        refresh();
    });
    connect(actionFilter_, &QComboBox::currentIndexChanged, this, &ActivityTab::refresh);
    connect(timeFilter_, &QComboBox::currentIndexChanged, this, &ActivityTab::refresh);
    connect(&Theme::instance(), &Theme::changed, this, &ActivityTab::applyTheme);

    applyTheme();
    readNew();
}

void ActivityTab::showEvent(QShowEvent *event) {
    QWidget::showEvent(event);
    readNew();
    refresh(); // "Last hour" etc. move with the clock
}

void ActivityTab::applyTheme() {
    const ThemeColors &c = Theme::colors();
    searchIcon_->setIcon(Theme::glyph(Theme::Glyph::Search, c.muted));
    clearAction_->setIcon(Theme::glyph(Theme::Glyph::Clear, c.muted));
    outcomeIcons_[Ok] = dotIcon(c.good);
    outcomeIcons_[Cancelled] = dotIcon(c.muted);
    outcomeIcons_[Blocked] = dotIcon(c.hot);
    outcomeIcons_[Failed] = dotIcon(c.hot);
    setStyleSheet(QString("QComboBox { background: %1; border: 1px solid %2; border-radius: 8px;"
                          "            padding: 6px 30px 6px 10px; min-width: 110px; }"
                          "QComboBox:focus, QComboBox:on { border: 1px solid %3; }"
                          "QComboBox::drop-down { border: none; width: 28px; }"
                          "QComboBox::down-arrow { image: none; width: 0px; height: 0px; }"
                          "QComboBox QAbstractItemView { background: %1; border: 1px solid %2; outline: 0;"
                          "            selection-background-color: %4; selection-color: %5; }"
                          "QLabel#emptyState { background: %1; border: 1px solid %2; border-radius: 10px;"
                          "            color: %6; padding: 24px; }")
                      .arg(c.surface.name(), c.border.name(), c.accent.name(), c.selection.name(),
                           c.text.name(), c.muted.name()));
    if (loaded_) {
        refresh();
    }
}

void ActivityTab::readNew() {
    const QString path = auditLogPath();
    if (QFileInfo::exists(path) && !watcher_->files().contains(path)) {
        watcher_->addPath(path); // re-added after rotation or first creation
    }

    bool changed = false;
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        changed = !entries_.isEmpty();
        entries_.clear();
        readPos_ = 0;
    } else {
        if (file.size() < readPos_) { // rotated or truncated: start over
            entries_.clear();
            readPos_ = 0;
            changed = true;
        }
        if (file.size() > readPos_ && file.seek(readPos_)) {
            const QByteArray chunk = file.readAll();
            const int end = int(chunk.lastIndexOf('\n'));
            if (end >= 0) { // only complete lines; a half-written one waits for the next change
                for (const QByteArray &line : chunk.left(end).split('\n')) {
                    AuditEntry entry;
                    if (parseAuditLine(line, entry)) {
                        entries_.append(entry);
                    }
                }
                readPos_ += end + 1;
                changed = true;
                if (entries_.size() > MaxEntries) {
                    entries_.remove(0, entries_.size() - MaxEntries);
                }
            }
        }
    }

    if (changed || !loaded_) {
        loaded_ = true;
        refresh();
    }
}

QTreeWidgetItem *ActivityTab::makeItem(const AuditEntry &e) const {
    auto *item = new QTreeWidgetItem;
    item->setText(0, formatTime(e.time));
    item->setToolTip(0, QLocale().toString(e.time.toLocalTime(), QLocale::LongFormat));
    item->setText(1, e.user.isEmpty() ? QString::fromUtf8("—") : e.user);
    item->setText(2, actionLabel(e.action));
    item->setToolTip(2, e.action);
    const QString name = e.name.isEmpty() ? QString("unknown") : e.name;
    item->setText(3, e.pid > 0 ? QString("%1 (%2)").arg(name, QString::number(e.pid)) : name);
    item->setText(4, e.result.isEmpty() ? QString::fromUtf8("—") : e.result);
    item->setToolTip(4, e.result);
    item->setIcon(4, outcomeIcons_[outcomeOf(e.result)]);
    item->setSizeHint(0, QSize(0, 30));
    return item;
}

void ActivityTab::refresh() {
    for (const AuditEntry &e : entries_) {
        if (!actions_.contains(e.action)) { // e.g. a new action Part B adds later
            actions_.insert(e.action);
            actionFilter_->addItem(actionLabel(e.action), e.action);
        }
    }

    const QString action = actionFilter_->currentData().toString();
    const int seconds = timeFilter_->currentData().toInt();
    const QDateTime since = seconds > 0 ? QDateTime::currentDateTime().addSecs(-seconds) : QDateTime();
    const QString text = search_->text().trimmed();
    bool isPid = false;
    const int pid = text.toInt(&isPid);

    QList<QTreeWidgetItem *> items;
    for (int i = int(entries_.size()) - 1; i >= 0; --i) { // newest first
        const AuditEntry &e = entries_[i];
        if (!action.isEmpty() && e.action != action) continue;
        if (since.isValid() && e.time < since) continue;
        if (!text.isEmpty()) {
            const bool hit = (isPid && e.pid == pid) || e.name.contains(text, Qt::CaseInsensitive) ||
                             e.user.contains(text, Qt::CaseInsensitive) ||
                             e.result.contains(text, Qt::CaseInsensitive) ||
                             actionLabel(e.action).contains(text, Qt::CaseInsensitive);
            if (!hit) continue;
        }
        items.append(makeItem(e));
    }

    table_->setUpdatesEnabled(false);
    table_->clear();
    table_->addTopLevelItems(items);
    table_->setUpdatesEnabled(true);

    QString shownPath = auditLogPath();
    shownPath.replace(QDir::homePath(), "~");
    const QLocale locale;
    if (entries_.isEmpty()) {
        empty_->setText("No actions recorded yet.\n\nWhen you stop, pause, resume, renice or signal a process,\n"
                        "the action and its result are listed here.");
        status_->setText("Saved to " + shownPath);
    } else {
        empty_->setText("No entries match these filters.");
        status_->setText(QString("%1 of %2 entries  ·  saved to %3")
                             .arg(locale.toString(int(items.size())), locale.toString(int(entries_.size())), shownPath));
    }
    stack_->setCurrentWidget(items.isEmpty() ? static_cast<QWidget *>(empty_) : table_);
}
