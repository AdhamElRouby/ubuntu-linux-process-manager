#include "shared/Theme.h"

#include <QApplication>
#include <QFontDatabase>
#include <QPainter>
#include <QPainterPath>
#include <QPalette>
#include <QSettings>
#include <QtMath>

namespace {

QColor mix(const QColor &a, const QColor &b, double t) {
    return QColor::fromRgbF(a.redF() + (b.redF() - a.redF()) * t,
                            a.greenF() + (b.greenF() - a.greenF()) * t,
                            a.blueF() + (b.blueF() - a.blueF()) * t);
}

ThemeColors lightColors() {
    ThemeColors c;
    c.window = QColor("#F4F5F7");
    c.surface = QColor("#FFFFFF");
    c.surfaceAlt = QColor("#F7F8FA");
    c.border = QColor("#E3E6EB");
    c.text = QColor("#1C2129");
    c.muted = QColor("#6B7380");
    c.accent = QColor("#0E8C7F");
    c.hover = QColor("#F2F4F6");
    c.selection = mix(c.surface, c.accent, 0.12);
    c.good = QColor("#1E9E5A");
    c.warm = QColor("#C27400");
    c.hot = QColor("#D92D20");
    c.info = QColor("#2E6BE6");
    c.violet = QColor("#7A5AF8");
    c.rose = QColor("#D9488B");
    return c;
}

ThemeColors darkColors() {
    ThemeColors c;
    c.window = QColor("#111316");
    c.surface = QColor("#171A1E");
    c.surfaceAlt = QColor("#1C2025");
    c.border = QColor("#2A2F36");
    c.text = QColor("#E6E8EB");
    c.muted = QColor("#8B94A1");
    c.accent = QColor("#34B8A8");
    c.hover = QColor("#1F2329");
    c.selection = mix(c.surface, c.accent, 0.18);
    c.good = QColor("#4CC38A");
    c.warm = QColor("#F0A330");
    c.hot = QColor("#F26B5E");
    c.info = QColor("#6EA1FF");
    c.violet = QColor("#A48AFB");
    c.rose = QColor("#EE7BAF");
    return c;
}

QPalette paletteFor(const ThemeColors &c) {
    QPalette p;
    p.setColor(QPalette::Window, c.window);
    p.setColor(QPalette::WindowText, c.text);
    p.setColor(QPalette::Base, c.surface);
    p.setColor(QPalette::AlternateBase, c.surfaceAlt);
    p.setColor(QPalette::Text, c.text);
    p.setColor(QPalette::Button, c.surface);
    p.setColor(QPalette::ButtonText, c.text);
    p.setColor(QPalette::Highlight, c.selection);
    p.setColor(QPalette::HighlightedText, c.text);
    p.setColor(QPalette::ToolTipBase, c.surface);
    p.setColor(QPalette::ToolTipText, c.text);
    p.setColor(QPalette::PlaceholderText, c.muted);
    p.setColor(QPalette::Link, c.accent);
    p.setColor(QPalette::Light, c.surface);
    p.setColor(QPalette::Midlight, c.border);
    p.setColor(QPalette::Mid, c.border);
    p.setColor(QPalette::Dark, c.border);
    p.setColor(QPalette::Shadow, c.border);
    for (auto role : {QPalette::WindowText, QPalette::Text, QPalette::ButtonText}) {
        p.setColor(QPalette::Disabled, role, c.muted);
    }
    return p;
}

QString styleSheetFor(const ThemeColors &c) {
    QString css = R"(
QMainWindow, QDialog { background: @window@; }

QTabWidget::pane { border: none; border-top: 1px solid @border@; background: @window@; }
QTabWidget::tab-bar { left: 4px; }
QTabBar { background: transparent; qproperty-drawBase: 0; }
QTabBar::tab { background: transparent; color: @muted@; border: none;
               border-bottom: 2px solid transparent; padding: 12px 14px 10px 14px; margin: 0 2px; font-weight: 600; }
QTabBar::tab:hover { color: @text@; }
QTabBar::tab:selected { color: @text@; border-bottom: 2px solid @accent@; }

QLabel#brand { font-size: 16px; font-weight: 700; }
QLabel#status { color: @muted@; }

QLineEdit { background: @surface@; border: 1px solid @border@; border-radius: 8px;
            padding: 7px 10px; selection-background-color: @selection@; selection-color: @text@; }
QLineEdit:focus { border: 1px solid @accent@; }

QPushButton[segment] { background: @surface@; color: @muted@; border: 1px solid @border@;
                       padding: 7px 14px; font-weight: 600; }
QPushButton[segment="left"] { border-top-left-radius: 8px; border-bottom-left-radius: 8px; border-right: none; }
QPushButton[segment="right"] { border-top-right-radius: 8px; border-bottom-right-radius: 8px; }
QPushButton[segment]:hover { color: @text@; }
QPushButton[segment]:checked { background: @selection@; color: @accent@; }

QToolButton#themeToggle { background: transparent; border: 1px solid transparent; border-radius: 8px; padding: 6px; }
QToolButton#themeToggle:hover { background: @hover@; border: 1px solid @border@; }
QToolButton#canvasButton { background: @surface@; border: 1px solid @border@; border-radius: 8px; padding: 5px; }
QToolButton#canvasButton:hover { background: @hover@; }

QTreeView, QListWidget, QGraphicsView { background: @surface@; border: 1px solid @border@; border-radius: 10px; }
QTreeView { outline: 0; padding: 2px; }
QHeaderView { background: @surface@; border: none; }
QHeaderView::section { background: @surface@; color: @muted@; border: none; border-bottom: 1px solid @border@;
                       padding: 0 10px; height: 38px; font-weight: 600; }

QScrollBar:vertical { background: transparent; width: 10px; margin: 2px; }
QScrollBar:horizontal { background: transparent; height: 10px; margin: 2px; }
QScrollBar::handle { background: @border@; border-radius: 3px; }
QScrollBar::handle:vertical { min-height: 32px; }
QScrollBar::handle:horizontal { min-width: 32px; }
QScrollBar::handle:hover { background: @muted@; }
QScrollBar::add-line, QScrollBar::sub-line { width: 0; height: 0; }
QScrollBar::add-page, QScrollBar::sub-page { background: transparent; }

QToolTip { background: @surface@; color: @text@; border: 1px solid @border@; padding: 4px 6px; }
)";
    const QList<QPair<QString, QColor>> tokens = {
        {"window", c.window}, {"surface", c.surface}, {"border", c.border}, {"text", c.text},
        {"muted", c.muted}, {"accent", c.accent}, {"selection", c.selection}, {"hover", c.hover},
    };
    for (const auto &token : tokens) {
        css.replace("@" + token.first + "@", token.second.name());
    }
    return css;
}

QColor withAlphaF(QColor color, double alpha) {
    color.setAlphaF(alpha);
    return color;
}

QPixmap tinted(QPixmap pixmap, const QColor &color) {
    QPainter p(&pixmap);
    p.setCompositionMode(QPainter::CompositionMode_SourceIn);
    p.fillRect(pixmap.rect(), color);
    return pixmap;
}

} // namespace

Theme &Theme::instance() {
    static Theme theme;
    return theme;
}

const ThemeColors &Theme::colors() { return instance().colors_; }
Theme::Mode Theme::mode() { return instance().mode_; }

void Theme::apply(Mode mode) {
    Theme &t = instance();
    t.mode_ = mode;
    t.colors_ = (mode == Mode::Dark) ? darkColors() : lightColors();
    qApp->setPalette(paletteFor(t.colors_));
    qApp->setStyleSheet(styleSheetFor(t.colors_));
    QSettings().setValue("theme", mode == Mode::Dark ? "dark" : "light");
    emit t.changed();
}

void Theme::loadFont() {
    QString family;
    for (const char *file : {"Regular", "SemiBold", "Bold", "Italic"}) {
        const int id = QFontDatabase::addApplicationFont(QString(":/fonts/Inter-%1.ttf").arg(file));
        if (id >= 0 && family.isEmpty()) {
            family = QFontDatabase::applicationFontFamilies(id).value(0);
        }
    }
    QFont font = qApp->font();
    if (!family.isEmpty()) {
        font.setFamily(family);
    }
    font.setPixelSize(13);                          // same size on every OS
    font.setHintingPreference(QFont::PreferNoHinting); // same shapes on every OS
    qApp->setFont(font);
}

void Theme::loadSaved() {
    apply(QSettings().value("theme").toString() == "dark" ? Mode::Dark : Mode::Light);
}

void Theme::toggle() {
    apply(isDark() ? Mode::Light : Mode::Dark);
}

QColor Theme::tagColor(const QString &name) {
    const ThemeColors &c = colors();
    const QColor palette[] = {c.accent, c.info, c.violet, c.warm, c.good, c.rose};
    return palette[qHash(name) % 6];
}

QColor Theme::ownerColor(const QString &user) {
    if (user == "root") {
        return colors().info;
    }
    const QColor tag = tagColor(user);
    return tag == colors().info ? colors().accent : tag;
}

QIcon Theme::glyph(Glyph glyph, const QColor &color, int size) {
    const qreal dpr = qApp->devicePixelRatio();
    QPixmap pm(QSize(size, size) * dpr);
    pm.setDevicePixelRatio(dpr);
    pm.fill(Qt::transparent);

    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(QPen(color, 1.6, Qt::SolidLine, Qt::RoundCap));
    const qreal s = size;
    const QPointF center(s / 2, s / 2);

    switch (glyph) {
        case Glyph::Search:
            p.drawEllipse(QRectF(s * 0.14, s * 0.14, s * 0.54, s * 0.54));
            p.drawLine(QPointF(s * 0.61, s * 0.61), QPointF(s * 0.86, s * 0.86));
            break;
        case Glyph::Clear:
            p.setPen(Qt::NoPen);
            p.setBrush(withAlphaF(color, 0.55));
            p.drawEllipse(center, s * 0.40, s * 0.40);
            p.setPen(QPen(Theme::colors().surface, 1.5, Qt::SolidLine, Qt::RoundCap));
            p.drawLine(QPointF(s * 0.36, s * 0.36), QPointF(s * 0.64, s * 0.64));
            p.drawLine(QPointF(s * 0.64, s * 0.36), QPointF(s * 0.36, s * 0.64));
            break;
        case Glyph::Plus:
            p.drawLine(QPointF(s * 0.5, s * 0.22), QPointF(s * 0.5, s * 0.78));
            p.drawLine(QPointF(s * 0.22, s * 0.5), QPointF(s * 0.78, s * 0.5));
            break;
        case Glyph::Minus:
            p.drawLine(QPointF(s * 0.22, s * 0.5), QPointF(s * 0.78, s * 0.5));
            break;
        case Glyph::Home: {
            QPainterPath house;
            house.moveTo(s * 0.18, s * 0.48);
            house.lineTo(s * 0.5, s * 0.2);
            house.lineTo(s * 0.82, s * 0.48);
            house.moveTo(s * 0.28, s * 0.4);
            house.lineTo(s * 0.28, s * 0.8);
            house.lineTo(s * 0.72, s * 0.8);
            house.lineTo(s * 0.72, s * 0.4);
            p.setPen(QPen(color, 1.6, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
            p.drawPath(house);
            break;
        }
        case Glyph::Sun:
            p.drawEllipse(center, s * 0.17, s * 0.17);
            for (int i = 0; i < 8; ++i) {
                const QPointF dir(qCos(i * M_PI / 4), qSin(i * M_PI / 4));
                p.drawLine(center + dir * s * 0.30, center + dir * s * 0.42);
            }
            break;
        case Glyph::Moon: {
            QPainterPath disc;
            disc.addEllipse(center, s * 0.34, s * 0.34);
            QPainterPath bite;
            bite.addEllipse(QPointF(s * 0.68, s * 0.34), s * 0.27, s * 0.27);
            p.setPen(Qt::NoPen);
            p.setBrush(color);
            p.drawPath(disc.subtracted(bite));
            break;
        }
    }
    return QIcon(pm);
}

QPixmap Theme::logo(int size, const QColor &color) {
    const qreal dpr = qApp->devicePixelRatio();
    QPixmap pm = QPixmap(":/lpm-logo.png")
                     .scaled(QSize(size, size) * dpr, Qt::KeepAspectRatio, Qt::SmoothTransformation);
    pm = tinted(pm, color);
    pm.setDevicePixelRatio(dpr);
    return pm;
}

QIcon Theme::appIcon() {
    QPixmap pm(256, 256);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(Qt::NoPen);
    p.setBrush(lightColors().accent);
    p.drawRoundedRect(QRectF(12, 12, 232, 232), 54, 54);
    const QPixmap symbol = tinted(QPixmap(":/lpm-logo.png").scaled(232, 232, Qt::KeepAspectRatio,
                                                                     Qt::SmoothTransformation),
                                  Qt::white);
    p.drawPixmap(12, 12, symbol);
    return QIcon(pm);
}
