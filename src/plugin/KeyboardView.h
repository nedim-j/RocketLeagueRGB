// A picture of the keyboard, in the colours it shows (or will show).
#pragma once

#include "Layout.h"
#include "Paint.h"

#include <QWidget>
#include <optional>

class KeyboardView : public QWidget {
    Q_OBJECT
public:
    explicit KeyboardView(QWidget* parent = nullptr);

    void setKeyboard(const rl::Layout& layout);
    void setColors(const std::vector<rl::Rgb>& colors);  // one per LED
    void setOutlined(const std::vector<int>& leds);  // e.g. the boost bar
    void setPicking(bool picking);  // a click then picks a row
    bool picking() const { return m_picking; }

    QSize sizeHint() const override;
    QSize minimumSizeHint() const override;

Q_SIGNALS:
    void rowPicked(int row);

protected:
    void paintEvent(QPaintEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void leaveEvent(QEvent* event) override;

private:
    QRectF keyRect(int led) const;
    int ledAt(const QPointF& point) const;
    double unit() const;
    QPointF origin() const;

    rl::Layout m_layout;
    std::vector<rl::Rgb> m_colors;
    std::vector<int> m_outlined;
    bool m_picking = false;
    int m_hoverRow = -1;
};
