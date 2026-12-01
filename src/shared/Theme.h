#pragma once
#include <QColor>
#include <QIcon>
#include <QObject>
#include <QPixmap>

struct ThemeColors {
    QColor window, surface, surfaceAlt, border, text, muted;
    QColor accent, selection, hover;
    QColor good, warm, hot, info, violet, rose;
};

// App-wide light/dark theme (palette + stylesheet). Everyone reads colors from here.
class Theme : public QObject {
    Q_OBJECT
public:
    enum class Mode { Light, Dark };
    enum class Glyph { Search, Clear, Sun, Moon, Plus, Minus, Home };

    static Theme &instance();
    static const ThemeColors &colors();
    static Mode mode();
    static bool isDark() { return mode() == Mode::Dark; }

    static void loadFont(); // bundled Inter, fixed pixel size
    static void apply(Mode mode); // also saves the choice
    static void loadSaved();
    static void toggle();

    static QColor tagColor(const QString &name); // stable color per name
    static QColor ownerColor(const QString &user); // root = blue, users = tag colors
    static QIcon glyph(Glyph glyph, const QColor &color, int size = 16);
    static QPixmap logo(int size, const QColor &color);
    static QIcon appIcon();

signals:
    void changed();

private:
    Theme() = default;
    Mode mode_ = Mode::Light;
    ThemeColors colors_;
};
