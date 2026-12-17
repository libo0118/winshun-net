#include "net/UnifiedTheme.h"

#include <algorithm>
#include <tuple>

namespace net {
namespace {

auto themeTuple(const ThemeData& d)
{
    return std::tie(
        d.dark, d.rounded, d.rememberWindowSize, d.locale,
        d.cardRadius, d.controlRadius,
        d.background, d.layer, d.page, d.windowEdge, d.divider,
        d.text, d.subtext, d.faint, d.hover, d.pressed,
        d.control, d.controlHover, d.controlBorder, d.inputFocused,
        d.menuBackground, d.menuHover,
        d.accent, d.accentFill, d.accentText, d.danger);
}

} // namespace

UnifiedTheme::UnifiedTheme(QObject* parent)
    : QObject(parent)
{
}

void UnifiedTheme::update(const ThemeData& data)
{
    if (themeTuple(m_data) == themeTuple(data)) {
        return;
    }
    m_data = data;
    emit changed();
}

void UnifiedTheme::updateFromAppearance(const QString& localeStr, const QString& themeStr, const QJsonObject& app)
{
    update(ThemeData::fromAppearance(localeStr, themeStr, app));
}

QColor UnifiedTheme::withAlpha(const QColor& color, qreal alpha) const
{
    QColor copy = color;
    const double factor = std::clamp(static_cast<double>(alpha), 0.0, 1.0);
    copy.setAlphaF(std::clamp(copy.alphaF() * factor, 0.0, 1.0));
    return copy;
}

QColor UnifiedTheme::meshAccent() const
{
    return QColor(m_data.dark ? QStringLiteral("#FF2DD4BF") : QStringLiteral("#FF0D9488"));
}

QColor UnifiedTheme::meshAccentText() const
{
    return QColor(m_data.dark ? QStringLiteral("#FF062A27") : QStringLiteral("#FFFFFFFF"));
}

QColor UnifiedTheme::meshAccentSoft() const
{
    return QColor(m_data.dark ? QStringLiteral("#292DD4BF") : QStringLiteral("#1C0D9488"));
}

QColor UnifiedTheme::meshBlob() const
{
    return QColor(m_data.dark ? QStringLiteral("#242DD4BF") : QStringLiteral("#1A0D9488"));
}

QColor UnifiedTheme::surface() const
{
    return QColor(m_data.dark ? QStringLiteral("#FF1D2026") : QStringLiteral("#FFFFFFFF"));
}

QColor UnifiedTheme::sidebarBackground() const
{
    return QColor(m_data.dark ? QStringLiteral("#FF16181D") : QStringLiteral("#FFE4E8F0"));
}

QColor UnifiedTheme::cardSurface() const
{
    return QColor(m_data.dark ? QStringLiteral("#FF262A32") : QStringLiteral("#FFF2F5F9"));
}

QColor UnifiedTheme::insetSurface() const
{
    return QColor(m_data.dark ? QStringLiteral("#FF303540") : QStringLiteral("#FFE6EBF2"));
}

QColor UnifiedTheme::hairline() const
{
    return m_data.dark ? QColor(255, 255, 255, 20) : QColor(15, 23, 42, 19);
}

QColor UnifiedTheme::cardBorder() const
{
    return m_data.dark ? QColor(255, 255, 255, 15) : QColor(15, 23, 42, 14);
}

QColor UnifiedTheme::accentSoft() const
{
    return QColor(m_data.dark ? QStringLiteral("#294E8CFF") : QStringLiteral("#1C1D68F5"));
}

QColor UnifiedTheme::cardShadow() const
{
    return m_data.dark ? QColor(0, 0, 0, 56) : QColor(15, 23, 42, 15);
}

QColor UnifiedTheme::delayGood() const
{
    return QColor(m_data.dark ? QStringLiteral("#FF22C55E") : QStringLiteral("#FF16A34A"));
}

QColor UnifiedTheme::delayWarn() const
{
    return QColor(m_data.dark ? QStringLiteral("#FFF59E0B") : QStringLiteral("#FFD97706"));
}

QColor UnifiedTheme::delayBad() const
{
    return QColor(m_data.dark ? QStringLiteral("#FFF87171") : QStringLiteral("#FFDC2626"));
}

QColor UnifiedTheme::softBorder() const
{
    return hairline();
}

QColor UnifiedTheme::tonalContainer() const
{
    return surface();
}

QColor UnifiedTheme::tonalBlob() const
{
    return QColor(m_data.dark ? QStringLiteral("#244E8CFF") : QStringLiteral("#1A1D68F5"));
}

QColor UnifiedTheme::navActiveBg() const
{
    return hover();
}

QColor UnifiedTheme::successBg() const
{
    return QColor(m_data.dark ? QStringLiteral("#2422C55E") : QStringLiteral("#1A16A34A"));
}

QColor UnifiedTheme::successBorder() const
{
    return QColor(m_data.dark ? QStringLiteral("#4D22C55E") : QStringLiteral("#3D16A34A"));
}

QColor UnifiedTheme::successText() const
{
    return delayGood();
}

QColor UnifiedTheme::warningBg() const
{
    return QColor(m_data.dark ? QStringLiteral("#24F59E0B") : QStringLiteral("#1AD97706"));
}

QColor UnifiedTheme::warningBorder() const
{
    return QColor(m_data.dark ? QStringLiteral("#4DF59E0B") : QStringLiteral("#3DD97706"));
}

QColor UnifiedTheme::warningText() const
{
    return delayWarn();
}

QColor UnifiedTheme::infoBg() const
{
    return accentSoft();
}

QColor UnifiedTheme::infoBorder() const
{
    return QColor(m_data.dark ? QStringLiteral("#4D4E8CFF") : QStringLiteral("#3D1D68F5"));
}

QColor UnifiedTheme::infoText() const
{
    return accent();
}

QColor UnifiedTheme::activeCardBg() const
{
    return surface();
}

QColor UnifiedTheme::activeCardBorder() const
{
    return accent();
}

QColor UnifiedTheme::badgeNeutralBg() const
{
    return cardSurface();
}

QColor UnifiedTheme::badgeNeutralText() const
{
    return subtext();
}

QColor UnifiedTheme::chartUpload() const
{
    return QColor(m_data.dark ? QStringLiteral("#FF4E8CFF") : QStringLiteral("#FF1D68F5"));
}

QColor UnifiedTheme::chartDownload() const
{
    return meshAccent();
}

} // namespace net
