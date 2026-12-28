#include "KeyboardView.h"

#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <algorithm>

namespace {
constexpr double MARGIN = 8;
constexpr double GAP = 0.12;  // between keys, in keys
}  // namespace

KeyboardView::KeyboardView(QWidget* parent) : QWidget(parent)
{
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    setMouseTracking(true);
}

void KeyboardView::setKeyboard(const rl::Layout& layout)
{
    m_layout = layout;
    m_colors.assign(layout.ledCount, rl::OFF);
    m_hoverRow = -1;
    updateGeometry();
    update();
}

void KeyboardView::setColors(const std::vector<rl::Rgb>& colors)
{
    m_colors = colors;
    m_colors.resize(m_layout.ledCount, rl::OFF);
    update();
}

void KeyboardView::setOutlined(const std::vector<int>& leds)
{
    m_outlined = leds;
    update();
}

void KeyboardView::setPicking(bool picking)
{
    m_picking = picking;
    m_hoverRow = -1;
    setCursor(picking ? Qt::PointingHandCursor : Qt::ArrowCursor);
    update();
}

// Small enough to keep the effects list in view below it.
QSize KeyboardView::sizeHint() const
{
    const double rows = m_layout.height > 0 ? m_layout.height : 6;
    const double columns = m_layout.width > 0 ? m_layout.width : 22;
    return QSize(int(std::clamp(columns * 26 + 2 * MARGIN, 80.0, 560.0)),
                 int(std::clamp(rows * 26 + 2 * MARGIN, 80.0, 200.0)));
}

// A single light can be small; a keyboard needs room for its keys.
QSize KeyboardView::minimumSizeHint() const
{
    return QSize(std::min(280, sizeHint().width()), sizeHint().height());
}

double KeyboardView::unit() const
{
    if (m_layout.width <= 0 || m_layout.height <= 0)
        return 0;
    return std::min((width() - 2 * MARGIN) / m_layout.width,
                    (height() - 2 * MARGIN) / m_layout.height);
}

QPointF KeyboardView::origin() const
{
    const double u = unit();
    return QPointF((width() - u * m_layout.width) / 2, (height() - u * m_layout.height) / 2);
}

QRectF KeyboardView::keyRect(int led) const
{
    const double u = unit();
    const QPointF centre = origin() + m_layout.pos[led] * u;
    const double size = u * (1 - GAP);
    return QRectF(centre.x() - size / 2, centre.y() - size / 2, size, size);
}

int KeyboardView::ledAt(const QPointF& point) const
{
    for (int led = 0; led < m_layout.ledCount; led++)
        if (m_layout.placed(led) && keyRect(led).contains(point))
            return led;
    return -1;
}

void KeyboardView::paintEvent(QPaintEvent*)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    const double u = unit();
    if (u <= 0)
        return;
    QFont font = p.font();
    font.setPixelSize(std::max(7, int(u * 0.3)));
    p.setFont(font);
    const QColor frame = palette().color(QPalette::Mid);
    const QColor highlight = palette().color(QPalette::Highlight);

    for (int led = 0; led < m_layout.ledCount; led++) {
        if (!m_layout.placed(led))
            continue;
        const QRectF r = keyRect(led);
        const rl::Rgb c = m_colors[led];
        const QColor color((c >> 16) & 0xFF, (c >> 8) & 0xFF, c & 0xFF);
        p.setPen(QPen(frame, 1));
        p.setBrush(color);
        p.drawRoundedRect(r, u * 0.12, u * 0.12);
        const QString& label = m_layout.labels.value(led);
        if (!label.isEmpty()) {
            // Dark text on light keys, light text on dark ones.
            const double light = 0.299 * color.red() + 0.587 * color.green() + 0.114 * color.blue();
            p.setPen(light > 140 ? QColor(20, 20, 20) : QColor(235, 235, 235));
            p.drawText(r, Qt::AlignCenter, label);
        }
    }

    auto outline = [&](const std::vector<int>& leds, const QColor& color, Qt::PenStyle style) {
        QPen pen(color, std::max(1.5, u * 0.07), style);
        p.setPen(pen);
        p.setBrush(Qt::NoBrush);
        for (int led : leds)
            if (m_layout.placed(led))
                p.drawRoundedRect(keyRect(led).adjusted(-1, -1, 1, 1), u * 0.14, u * 0.14);
    };
    outline(m_outlined, highlight, Qt::DashLine);
    if (m_picking && m_hoverRow >= 0 && m_hoverRow < int(m_layout.rows.size()))
        outline(m_layout.rows[m_hoverRow], highlight, Qt::SolidLine);
}

void KeyboardView::mousePressEvent(QMouseEvent* event)
{
    if (!m_picking || event->button() != Qt::LeftButton)
        return;
    const int led = ledAt(event->pos());
    if (led < 0)
        return;
    const int row = m_layout.rowOf(led);
    setPicking(false);
    if (row >= 0)
        Q_EMIT rowPicked(row);
}

void KeyboardView::mouseMoveEvent(QMouseEvent* event)
{
    if (!m_picking)
        return;
    const int led = ledAt(event->pos());
    const int row = led >= 0 ? m_layout.rowOf(led) : -1;
    if (row != m_hoverRow) {
        m_hoverRow = row;
        update();
    }
}

void KeyboardView::leaveEvent(QEvent*)
{
    if (m_hoverRow >= 0) {
        m_hoverRow = -1;
        update();
    }
}
