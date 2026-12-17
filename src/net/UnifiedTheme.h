#pragma once

#include <QColor>
#include <QJsonObject>
#include <QObject>
#include <QString>
#include <QtMath>

#include <algorithm>

namespace net {

inline QString defaultPageBaseHex(bool dark)
{
    return dark ? QStringLiteral("#FF111317") : QStringLiteral("#FFEDF0F5");
}

inline QString formatOpaqueHex(const QColor& color)
{
    QColor c = color.isValid() ? color : QColor(Qt::black);
    c.setAlpha(255);
    return c.name(QColor::HexArgb).toUpper();
}

inline QColor blendColors(const QColor& fg, const QColor& bg, double fgWeight)
{
    const QColor safeBg = bg.isValid() ? bg : QColor(Qt::black);
    if (!fg.isValid()) {
        QColor out = safeBg;
        out.setAlpha(255);
        return out;
    }
    const double w = std::clamp(fgWeight, 0.0, 1.0);
    const int r = std::clamp(qRound(fg.red() * w + safeBg.red() * (1.0 - w)), 0, 255);
    const int g = std::clamp(qRound(fg.green() * w + safeBg.green() * (1.0 - w)), 0, 255);
    const int b = std::clamp(qRound(fg.blue() * w + safeBg.blue() * (1.0 - w)), 0, 255);
    return QColor(r, g, b, 255);
}

struct ThemeData {
    bool dark = true;
    bool rounded = true;
    bool rememberWindowSize = true;
    QString locale = QStringLiteral("zh");
    double cardRadius = 20.0;
    double controlRadius = 10.0;
    QString background = QStringLiteral("#FF111317");
    QString layer = QStringLiteral("#FF1D2026");
    QString page = QStringLiteral("#FF111317");
    QString windowEdge = QStringLiteral("#FF2A2E37");
    QString divider = QStringLiteral("#14FFFFFF");
    QString text = QStringLiteral("#FFECEFF4");
    QString subtext = QStringLiteral("#FF939AA6");
    QString faint = QStringLiteral("#FF68707D");
    QString hover = QStringLiteral("#0DFFFFFF");
    QString pressed = QStringLiteral("#1AFFFFFF");
    QString control = QStringLiteral("#FF262A32");
    QString controlHover = QStringLiteral("#FF303540");
    QString controlBorder = QStringLiteral("#14FFFFFF");
    QString inputFocused = QStringLiteral("#FF4E8CFF");
    QString menuBackground = QStringLiteral("#FF1D2026");
    QString menuHover = QStringLiteral("#0DFFFFFF");
    QString accent = QStringLiteral("#FF4E8CFF");
    QString accentFill = QStringLiteral("#FF4E8CFF");
    QString accentText = QStringLiteral("#FFFFFFFF");
    QString danger = QStringLiteral("#FFF87171");

    static ThemeData lightDefaults()
    {
        ThemeData t;
        t.dark = false;
        t.background = QStringLiteral("#FFEDF0F5");
        t.layer = QStringLiteral("#FFFFFFFF");
        t.page = QStringLiteral("#FFEDF0F5");
        t.windowEdge = QStringLiteral("#FFD5DCE6");
        t.divider = QStringLiteral("#130F172A");
        t.text = QStringLiteral("#FF181B20");
        t.subtext = QStringLiteral("#FF636B78");
        t.faint = QStringLiteral("#FF8C94A2");
        t.hover = QStringLiteral("#0C181B20");
        t.pressed = QStringLiteral("#16181B20");
        t.control = QStringLiteral("#FFF2F5F9");
        t.controlHover = QStringLiteral("#FFE6EBF2");
        t.controlBorder = QStringLiteral("#130F172A");
        t.inputFocused = QStringLiteral("#FF1D68F5");
        t.menuBackground = QStringLiteral("#FFFFFFFF");
        t.menuHover = QStringLiteral("#0C181B20");
        t.accent = QStringLiteral("#FF1D68F5");
        t.accentFill = QStringLiteral("#FF1D68F5");
        t.accentText = QStringLiteral("#FFFFFFFF");
        t.danger = QStringLiteral("#FFDC2626");
        return t;
    }

    static ThemeData fromAppearance(const QString& localeStr, const QString& themeStr, const QJsonObject& app)
    {
        const QJsonObject look = app.value(QStringLiteral("nativeLook")).toObject();
        const bool isDark = look.contains(QStringLiteral("dark"))
            ? look.value(QStringLiteral("dark")).toBool(true)
            : (themeStr != QLatin1String("light"));
        ThemeData t = isDark ? ThemeData{} : lightDefaults();
        t.dark = isDark;
        if (!localeStr.isEmpty()) {
            t.locale = localeStr;
        }
        if (app.contains(QStringLiteral("locale"))) {
            t.locale = app.value(QStringLiteral("locale")).toString(t.locale);
        }
        t.rememberWindowSize = app.value(QStringLiteral("rememberWindowSize")).toBool(true);
        if (look.isEmpty()) {
            const QString corners = app.value(QStringLiteral("corners")).toString();
            if (corners == QLatin1String("square")) {
                t.rounded = false;
                t.cardRadius = 0.0;
                t.controlRadius = 0.0;
            }
        } else {
            t.rounded = look.value(QStringLiteral("rounded")).toBool(true);
            t.cardRadius = t.rounded ? std::max(16.0, look.value(QStringLiteral("cardRadius")).toDouble(20.0)) : 0.0;
            t.controlRadius = t.rounded ? std::max(8.0, look.value(QStringLiteral("controlRadius")).toDouble(10.0)) : 0.0;
        }
        return t;
    }
};

class UnifiedTheme : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool dark READ dark NOTIFY changed)
    Q_PROPERTY(bool rounded READ rounded NOTIFY changed)
    Q_PROPERTY(bool rememberWindowSize READ rememberWindowSize NOTIFY changed)
    Q_PROPERTY(QString locale READ locale NOTIFY changed)
    Q_PROPERTY(double cardRadius READ cardRadius NOTIFY changed)
    Q_PROPERTY(double controlRadius READ controlRadius NOTIFY changed)
    Q_PROPERTY(int fontSizeHero READ fontSizeHero NOTIFY changed)
    Q_PROPERTY(int fontSizeTitle READ fontSizeTitle NOTIFY changed)
    Q_PROPERTY(int fontSizeSection READ fontSizeSection NOTIFY changed)
    Q_PROPERTY(int fontSizeBody READ fontSizeBody NOTIFY changed)
    Q_PROPERTY(int fontSizeSmall READ fontSizeSmall NOTIFY changed)
    Q_PROPERTY(int fontSizeCaption READ fontSizeCaption NOTIFY changed)
    Q_PROPERTY(QColor background READ background NOTIFY changed)
    Q_PROPERTY(QColor layer READ layer NOTIFY changed)
    Q_PROPERTY(QColor page READ page NOTIFY changed)
    Q_PROPERTY(QColor windowEdge READ windowEdge NOTIFY changed)
    Q_PROPERTY(QColor divider READ divider NOTIFY changed)
    Q_PROPERTY(QColor text READ text NOTIFY changed)
    Q_PROPERTY(QColor subtext READ subtext NOTIFY changed)
    Q_PROPERTY(QColor faint READ faint NOTIFY changed)
    Q_PROPERTY(QColor hover READ hover NOTIFY changed)
    Q_PROPERTY(QColor pressed READ pressed NOTIFY changed)
    Q_PROPERTY(QColor control READ control NOTIFY changed)
    Q_PROPERTY(QColor controlHover READ controlHover NOTIFY changed)
    Q_PROPERTY(QColor controlBorder READ controlBorder NOTIFY changed)
    Q_PROPERTY(QColor inputFocused READ inputFocused NOTIFY changed)
    Q_PROPERTY(QColor menuBackground READ menuBackground NOTIFY changed)
    Q_PROPERTY(QColor menuHover READ menuHover NOTIFY changed)
    Q_PROPERTY(QColor accent READ accent NOTIFY changed)
    Q_PROPERTY(QColor accentFill READ accentFill NOTIFY changed)
    Q_PROPERTY(QColor accentText READ accentText NOTIFY changed)
    Q_PROPERTY(QColor meshAccent READ meshAccent NOTIFY changed)
    Q_PROPERTY(QColor meshAccentText READ meshAccentText NOTIFY changed)
    Q_PROPERTY(QColor meshAccentSoft READ meshAccentSoft NOTIFY changed)
    Q_PROPERTY(QColor meshBlob READ meshBlob NOTIFY changed)
    Q_PROPERTY(QColor danger READ danger NOTIFY changed)
    Q_PROPERTY(QColor surface READ surface NOTIFY changed)
    Q_PROPERTY(QColor sidebarBackground READ sidebarBackground NOTIFY changed)
    Q_PROPERTY(QColor cardSurface READ cardSurface NOTIFY changed)
    Q_PROPERTY(QColor insetSurface READ insetSurface NOTIFY changed)
    Q_PROPERTY(QColor hairline READ hairline NOTIFY changed)
    Q_PROPERTY(QColor cardBorder READ cardBorder NOTIFY changed)
    Q_PROPERTY(QColor accentSoft READ accentSoft NOTIFY changed)
    Q_PROPERTY(QColor cardShadow READ cardShadow NOTIFY changed)
    Q_PROPERTY(QColor delayGood READ delayGood NOTIFY changed)
    Q_PROPERTY(QColor delayWarn READ delayWarn NOTIFY changed)
    Q_PROPERTY(QColor delayBad READ delayBad NOTIFY changed)
    Q_PROPERTY(QColor softBorder READ softBorder NOTIFY changed)
    Q_PROPERTY(QColor tonalContainer READ tonalContainer NOTIFY changed)
    Q_PROPERTY(QColor tonalBlob READ tonalBlob NOTIFY changed)
    Q_PROPERTY(QColor navActiveBg READ navActiveBg NOTIFY changed)
    Q_PROPERTY(QColor successBg READ successBg NOTIFY changed)
    Q_PROPERTY(QColor successBorder READ successBorder NOTIFY changed)
    Q_PROPERTY(QColor successText READ successText NOTIFY changed)
    Q_PROPERTY(QColor warningBg READ warningBg NOTIFY changed)
    Q_PROPERTY(QColor warningBorder READ warningBorder NOTIFY changed)
    Q_PROPERTY(QColor warningText READ warningText NOTIFY changed)
    Q_PROPERTY(QColor infoBg READ infoBg NOTIFY changed)
    Q_PROPERTY(QColor infoBorder READ infoBorder NOTIFY changed)
    Q_PROPERTY(QColor infoText READ infoText NOTIFY changed)
    Q_PROPERTY(QColor activeCardBg READ activeCardBg NOTIFY changed)
    Q_PROPERTY(QColor activeCardBorder READ activeCardBorder NOTIFY changed)
    Q_PROPERTY(QColor badgeNeutralBg READ badgeNeutralBg NOTIFY changed)
    Q_PROPERTY(QColor badgeNeutralText READ badgeNeutralText NOTIFY changed)
    Q_PROPERTY(QColor chartUpload READ chartUpload NOTIFY changed)
    Q_PROPERTY(QColor chartDownload READ chartDownload NOTIFY changed)

public:
    explicit UnifiedTheme(QObject* parent = nullptr);

    void update(const ThemeData& data);
    void updateFromAppearance(const QString& localeStr, const QString& themeStr, const QJsonObject& app);
    const ThemeData& data() const { return m_data; }

    bool dark() const { return m_data.dark; }
    bool rounded() const { return m_data.rounded; }
    bool rememberWindowSize() const { return m_data.rememberWindowSize; }
    QString locale() const { return m_data.locale; }
    double cardRadius() const { return m_data.cardRadius; }
    double controlRadius() const { return m_data.controlRadius; }
    int fontSizeHero() const { return 26; }
    int fontSizeTitle() const { return 20; }
    int fontSizeSection() const { return 15; }
    int fontSizeBody() const { return 14; }
    int fontSizeSmall() const { return 13; }
    int fontSizeCaption() const { return 12; }
    QColor background() const { return QColor(m_data.background); }
    QColor layer() const { return QColor(m_data.layer); }
    QColor page() const { return QColor(m_data.page); }
    QColor windowEdge() const { return QColor(m_data.windowEdge); }
    QColor divider() const { return QColor(m_data.divider); }
    QColor text() const { return QColor(m_data.text); }
    QColor subtext() const { return QColor(m_data.subtext); }
    QColor faint() const { return QColor(m_data.faint); }
    QColor hover() const { return QColor(m_data.hover); }
    QColor pressed() const { return QColor(m_data.pressed); }
    QColor control() const { return QColor(m_data.control); }
    QColor controlHover() const { return QColor(m_data.controlHover); }
    QColor controlBorder() const { return QColor(m_data.controlBorder); }
    QColor inputFocused() const { return QColor(m_data.inputFocused); }
    QColor menuBackground() const { return QColor(m_data.menuBackground); }
    QColor menuHover() const { return QColor(m_data.menuHover); }
    QColor accent() const { return QColor(m_data.accent); }
    QColor accentFill() const { return QColor(m_data.accentFill); }
    QColor accentText() const { return QColor(m_data.accentText); }
    QColor meshAccent() const;
    QColor meshAccentText() const;
    QColor meshAccentSoft() const;
    QColor meshBlob() const;
    QColor danger() const { return QColor(m_data.danger); }
    QColor surface() const;
    QColor sidebarBackground() const;
    QColor cardSurface() const;
    QColor insetSurface() const;
    QColor hairline() const;
    QColor cardBorder() const;
    QColor accentSoft() const;
    QColor cardShadow() const;
    QColor delayGood() const;
    QColor delayWarn() const;
    QColor delayBad() const;
    QColor softBorder() const;
    QColor tonalContainer() const;
    QColor tonalBlob() const;
    QColor navActiveBg() const;
    QColor successBg() const;
    QColor successBorder() const;
    QColor successText() const;
    QColor warningBg() const;
    QColor warningBorder() const;
    QColor warningText() const;
    QColor infoBg() const;
    QColor infoBorder() const;
    QColor infoText() const;
    QColor activeCardBg() const;
    QColor activeCardBorder() const;
    QColor badgeNeutralBg() const;
    QColor badgeNeutralText() const;
    QColor chartUpload() const;
    QColor chartDownload() const;

    Q_INVOKABLE QColor withAlpha(const QColor& color, qreal alpha) const;

signals:
    void changed();

private:
    ThemeData m_data;
};

} // namespace net
