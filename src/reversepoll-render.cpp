#include "reversepoll-render.hpp"

#include <QFont>
#include <QPainter>
#include <QTextLayout>
#include <QTextCharFormat>
#include <QPainterPath>
#include <cmath>
#include <algorithm>

static const QImage& reactionIcon(QString emoji)
{
    // Ignore text/emoji presentation selectors, without changing server keys.
    emoji.remove(QChar(0xfe0e));
    emoji.remove(QChar(0xfe0f));
    static const QImage heart(":/reversepoll/reactions/heart.png");
    static const QImage up(":/reversepoll/reactions/thumbs-up.png");
    static const QImage down(":/reversepoll/reactions/thumbs-down.png");
    static const QImage fire(":/reversepoll/reactions/fire.png");
    static const QImage laugh(":/reversepoll/reactions/laugh.png");
    static const QImage moai(":/reversepoll/reactions/moai.png");
    static const QImage angry(":/reversepoll/reactions/angry.png");
    static const QImage missing;
    if (emoji == QString::fromUtf8("❤")) return heart;
    if (emoji == QString::fromUtf8("👍")) return up;
    if (emoji == QString::fromUtf8("👎")) return down;
    if (emoji == QString::fromUtf8("🔥")) return fire;
    if (emoji == QString::fromUtf8("😂")) return laugh;
    if (emoji == QString::fromUtf8("🗿")) return moai;
    if (emoji == QString::fromUtf8("😡")) return angry;
    return missing;
}

QString reversePollCompactNumber(qint64 value)
{
    // Native compact units from frontend/src/utils/compactNumber.js; keep one
    // decimal below 100 units as required for overlay counters (12.4K).
    if (value < 1000) return QString::number(value);
    const double divisor = value >= 1000000000 ? 1e9 : value >= 1000000 ? 1e6 : 1e3;
    double scaled = value / divisor;
    const int precision = scaled < 100 ? 1 : 0;
    if (divisor == 1e3 && precision) scaled = std::floor(scaled * 10) / 10;
    QString number = QString::number(scaled, 'f', precision);
    if (number.endsWith(".0")) number.chop(2);
    return number + (divisor == 1e9 ? "B" : divisor == 1e6 ? "M" : "K");
}

namespace {
struct RenderedCard { QString id; QImage image; int y; };
QFont overlayFont(int pixels, QFont::Weight weight)
{
    QFont font;
    font.setFamilies({"Inter", "Segoe UI", "Noto Sans", "Sans Serif"});
    font.setPixelSize(pixels);
    font.setWeight(weight);
    return font;
}

QVector<RenderedCard> layoutCards(const ReversePollSnapshot& s, int width, int height)
{
    QVector<RenderedCard> cards;
    const int margin = 6, padding = s.cardPadding;
    const int cardWidth = width - 2 * margin, contentWidth = cardWidth - 2 * padding;
    if (contentWidth < 32 || height < 48) return cards;
    const QFont nameFont = overlayFont(s.fontSize - 1, QFont::DemiBold);
    const QFont textFont = overlayFont(s.fontSize, QFont::Bold);
    const QFont reactionFont = overlayFont(qMax(10, s.fontSize - 3), QFont::Medium);
    const QFontMetrics counts(reactionFont);
    int y = margin;
    QVector<ReversePollQuestion> visible;
    // The selected question stays at the top, independent of the scroll position.
    for (const auto& q : s.questions)
        if (q.status == "picked_for_answer") visible.push_back(q);
    int index = 0;
    for (const auto& q : s.questions)
        if (q.status != "picked_for_answer" && index++ >= s.overlayScroll) visible.push_back(q);
    for (const auto& q : visible) {
        const bool picked = q.status == "picked_for_answer";
        // Wrap whole reaction units onto additional rows; never discard types.
        struct Reaction { QString label; QImage icon; QRect rect; };
        QVector<Reaction> reactions;
        int rx = 0, ry = 0;
        if (s.showReactions) for (auto it = q.reactions.cbegin(); it != q.reactions.cend(); ++it) {
            if (it.value() <= 0) continue;
            const auto& icon = reactionIcon(it.key());
            QString label = (icon.isNull() ? it.key() + " " : QString()) + reversePollCompactNumber(it.value());
            const int iw = icon.isNull() ? 0 : 25;
            label = counts.elidedText(label, Qt::ElideRight, contentWidth - iw);
            const int w = qMin(contentWidth, iw + counts.horizontalAdvance(label));
            if (rx && rx + w > contentWidth) { rx = 0; ry += 24; }
            reactions.push_back({label, icon, QRect(rx, ry, w, 24)});
            rx += w + 12;
        }
        const int reactionHeight = reactions.isEmpty() ? 0 : ry + 24 + 8;
        const int textTop = padding;
        const int available = height - margin - y - textTop - reactionHeight - padding;
        const int lineHeight = qCeil(s.fontSize * 1.4);
        if (available < lineHeight) break;
        const QString prefix = s.showUsername && !q.username.isEmpty() ? q.username + ": " : QString();
        const QString content = prefix + q.message;
        QTextLayout text(content, textFont);
        if (!prefix.isEmpty()) {
            QTextLayout::FormatRange nameRange;
            nameRange.start = 0;
            nameRange.length = prefix.size();
            nameRange.format.setFont(nameFont);
            nameRange.format.setForeground(Qt::white);
            text.setFormats({nameRange});
        }
        QTextOption option;
        option.setWrapMode(QTextOption::WrapAtWordBoundaryOrAnywhere);
        text.setTextOption(option);
        text.beginLayout();
        int lines = 0;
        bool truncated = false;
        while (true) {
            auto line = text.createLine();
            if (!line.isValid()) break;
            line.setLineWidth(contentWidth);
            line.setPosition(QPointF(0, lines * lineHeight));
            ++lines;
            if ((lines + 1) * lineHeight > available) {
                truncated = line.textStart() + line.textLength() < content.size();
                break;
            }
        }
        text.endLayout();
        const int cardHeight = textTop + qMax(1, lines) * lineHeight + reactionHeight + padding;
        QImage image(cardWidth + 12, cardHeight + 12, QImage::Format_RGBA8888);
        image.fill(Qt::transparent);
        QPainter p(&image);
        p.setRenderHints(QPainter::Antialiasing | QPainter::SmoothPixmapTransform);
        p.translate(6, 0);
        const QRectF rect(0.5, 0.5, cardWidth - 1, cardHeight - 1);
        // Small layered shadow, confined to each card (no list background).
        p.save();
        QPainterPath outside; outside.addRect(QRectF(-6, -6, cardWidth + 12, cardHeight + 12));
        QPainterPath inside; inside.addRoundedRect(rect, s.cardRadius, s.cardRadius);
        p.setClipPath(outside.subtracted(inside));
        if (s.backgroundAlpha) for (int spread = 3; spread >= 1; --spread) {
            p.setPen(Qt::NoPen);
            p.setBrush(QColor(0, 0, 0, 4 * s.backgroundAlpha / 255));
            p.drawRoundedRect(rect.adjusted(-spread, 2 - spread, spread, 2 + spread), s.cardRadius + spread, s.cardRadius + spread);
        }
        p.restore();
        // sRGB equivalent of --color-rp-gold-400 in frontend/src/tailwind.css.
        const QColor gold("#FDC700");
        p.setPen(QPen(picked ? gold : QColor(255, 255, 255, 20), picked ? 3 : 1));
        p.setBrush(QColor(20, 22, 28, s.backgroundAlpha));
        p.drawRoundedRect(rect, s.cardRadius, s.cardRadius);
        if (picked) {
            p.save();
            QPainterPath clip; clip.addRoundedRect(rect, s.cardRadius, s.cardRadius);
            p.setClipPath(clip);
            p.fillRect(QRectF(0, 0, 3, cardHeight), gold);
            p.restore();
        }
        p.save();
        p.setClipRect(QRect(padding, textTop, contentWidth, lines * lineHeight));
        p.setPen(QColor("#E5E7EB"));
        text.draw(&p, QPointF(padding, textTop));
        if (truncated) {
            p.setFont(textFont);
            const QRect ellipsis(padding + contentWidth - 22, textTop + (lines - 1) * lineHeight, 22, lineHeight);
            p.fillRect(ellipsis, QColor(20, 22, 28, s.backgroundAlpha));
            p.drawText(ellipsis, Qt::AlignCenter, QString::fromUtf8("…"));
        }
        p.restore();
        p.setFont(reactionFont); p.setPen(QColor("#D1D5DB"));
        const int reactionTop = textTop + qMax(1, lines) * lineHeight + 8;
        for (const auto& reaction : reactions) {
            QRect r = reaction.rect.translated(padding, reactionTop);
            if (!reaction.icon.isNull()) {
                p.drawImage(QRect(r.x(), r.y() + 1, 22, 22), reaction.icon);
                r.adjust(25, 0, 0, 0);
            }
            p.drawText(r, Qt::AlignLeft | Qt::AlignVCenter, reaction.label);
        }
        cards.push_back({q.id, image, y});
        y += cardHeight + s.cardSpacing;
    }
    return cards;
}
qreal progress(qint64 now, qint64 started, int duration)
{
    const qreal t = qBound(0.0, (now - started) / double(duration), 1.0);
    return 1 - std::pow(1 - t, 3);
}
}

QImage renderReversePoll(const ReversePollSnapshot& s, int width, int height)
{
    QImage image(width, height, QImage::Format_RGBA8888);
    image.fill(Qt::transparent);
    QPainter p(&image);
    for (const auto& card : layoutCards(s, width, height)) p.drawImage(0, card.y, card.image);
    return image;
}

QImage ReversePollAnimator::render(const ReversePollSnapshot& s, int width, int height, qint64 now)
{
    if (m_scroll != s.overlayScroll) {
        m_cards.clear(); m_revision = 0; m_active = false;
        m_scroll = s.overlayScroll;
        // Scrolling is direct manipulation: do not animate cards across the pinned card.
        if (s.animations) {
            for (const auto& card : layoutCards(s, width, height))
                m_cards.push_back({card.id, card.image, qreal(card.y), qreal(card.y), 1, 1, now, false});
            m_revision = s.revision; m_width = width; m_height = height;
        }
        return renderReversePoll(s, width, height);
    }
    if (!s.animations) {
        m_cards.clear(); m_revision = 0; m_active = false;
        return renderReversePoll(s, width, height);
    }
    if (s.revision != m_revision || width != m_width || height != m_height) {
        const auto layout = layoutCards(s, width, height);
        // Retarget from the current visual position, including interrupted moves.
        for (auto& card : m_cards) {
            const qreal t = progress(now, card.started, card.removing ? 180 : card.fromAlpha < 1 ? 240 : 300);
            card.fromY += (card.targetY - card.fromY) * t;
            card.fromAlpha += (card.targetAlpha - card.fromAlpha) * t;
            card.targetAlpha = 0; card.removing = true; card.started = now;
        }
        for (const auto& target : layout) {
            auto it = std::find_if(m_cards.begin(), m_cards.end(), [&](const Card& c) { return c.id == target.id; });
            if (it == m_cards.end()) {
                m_cards.push_back({target.id, target.image, qreal(target.y + 8), qreal(target.y), 0, 1, now, false});
            } else {
                it->previousImage = it->image;
                it->image = target.image; it->targetY = target.y;
                it->targetAlpha = 1; it->removing = false;
            }
        }
        m_revision = s.revision; m_width = width; m_height = height;
    }
    QImage image(width, height, QImage::Format_RGBA8888); image.fill(Qt::transparent);
    QPainter p(&image);
    m_active = false;
    for (auto& card : m_cards) {
        const int duration = card.removing ? 180 : card.fromAlpha < 1 ? 240 : 300;
        const qreal t = progress(now, card.started, duration);
        const qreal alpha = card.fromAlpha + (card.targetAlpha - card.fromAlpha) * t;
        const QPointF position(0, card.fromY + (card.targetY - card.fromY) * t);
        if (!card.previousImage.isNull() && card.previousImage != card.image && t < 1) {
            // Blend updated counters/content without blinking the whole card.
            QImage blended(card.image.size().expandedTo(card.previousImage.size()), QImage::Format_ARGB32_Premultiplied);
            blended.fill(Qt::transparent);
            QPainter blend(&blended);
            blend.setOpacity(1 - t);
            blend.drawImage(0, 0, card.previousImage);
            blend.setCompositionMode(QPainter::CompositionMode_Plus);
            blend.setOpacity(t);
            blend.drawImage(0, 0, card.image);
            blend.end();
            p.setOpacity(alpha);
            p.drawImage(position, blended);
            m_active = true;
        } else {
            p.setOpacity(alpha);
            p.drawImage(position, card.image);
        }
        if (t < 1 && (card.fromY != card.targetY || card.fromAlpha != card.targetAlpha)) m_active = true;
    }
    m_cards.erase(std::remove_if(m_cards.begin(), m_cards.end(), [&](const Card& c) {
        return c.removing && now - c.started >= 180;
    }), m_cards.end());
    return image;
}
