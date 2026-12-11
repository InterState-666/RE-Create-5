// From Button Designer (InterState-666/button-designer, src/app/BigIndicatorStyle.h), the same look in RE Create
#pragma once

#include <QPainter>
#include <QPixmap>
#include <QProxyStyle>
#include <QStyleOption>
#include <QWidget>
#include <cmath>

// Makes check boxes and radio buttons larger (easier to click) while keeping the native look:
// the platform draws the indicator at its own size into a high-resolution pixmap, which is then
// drawn into the larger box.
class BigIndicatorStyle : public QProxyStyle {
public:
    static constexpr int kSize = 20;
    using QProxyStyle::QProxyStyle;

    int pixelMetric(PixelMetric m, const QStyleOption* opt, const QWidget* w) const override
    {
        switch (m) {
        case PM_IndicatorWidth:
        case PM_IndicatorHeight:
        case PM_ExclusiveIndicatorWidth:
        case PM_ExclusiveIndicatorHeight:
            return kSize;
        case PM_CheckBoxLabelSpacing:
        case PM_RadioButtonLabelSpacing:
            return 7;
        default:
            return QProxyStyle::pixelMetric(m, opt, w);
        }
    }

    QRect subElementRect(SubElement e, const QStyleOption* opt, const QWidget* w) const override
    {
        const bool check = e == SE_CheckBoxIndicator || e == SE_CheckBoxContents ||
                           e == SE_CheckBoxClickRect || e == SE_CheckBoxFocusRect;
        const bool radio = e == SE_RadioButtonIndicator || e == SE_RadioButtonContents ||
                           e == SE_RadioButtonClickRect || e == SE_RadioButtonFocusRect;
        if (!check && !radio)
            return QProxyStyle::subElementRect(e, opt, w);
        const QRect r = opt->rect;
        const QRect ind = visualRect(opt->direction, r,
                                     QRect(r.left() + 2, r.top() + (r.height() - kSize) / 2, kSize, kSize));
        const int gap = 7;
        const QRect text = visualRect(opt->direction, r,
                                      QRect(r.left() + 2 + kSize + gap, r.top(), r.width() - kSize - gap - 2, r.height()));
        switch (e) {
        case SE_CheckBoxIndicator:
        case SE_RadioButtonIndicator:
        case SE_CheckBoxFocusRect:
        case SE_RadioButtonFocusRect:
            return ind;
        case SE_CheckBoxContents:
        case SE_RadioButtonContents:
            return text;
        default:
            return r; // the whole row is clickable
        }
    }

    QRect subControlRect(ComplexControl cc, const QStyleOptionComplex* opt, SubControl sc,
                         const QWidget* w) const override
    {
        QRect r = QProxyStyle::subControlRect(cc, opt, sc, w);
        if (cc != CC_GroupBox)
            return r;
        const auto* gb = qstyleoption_cast<const QStyleOptionGroupBox*>(opt);
        if (!gb || !(gb->subControls & SC_GroupBoxCheckBox))
            return r;
        // A checkable section title: make room for the larger box and line the title up with it.
        const QRect label = QProxyStyle::subControlRect(cc, opt, SC_GroupBoxLabel, w);
        const int extra = std::max(0, kSize - label.height());
        switch (sc) {
        case SC_GroupBoxCheckBox:
            return QRect(r.left(), label.top(), kSize, kSize);
        case SC_GroupBoxLabel:
            return QRect(r.left(), label.top(), r.width(), std::max(r.height(), kSize));
        case SC_GroupBoxFrame:
        case SC_GroupBoxContents:
            return r.adjusted(0, extra, 0, 0);
        default:
            return r;
        }
    }

    QSize sizeFromContents(ContentsType t, const QStyleOption* opt, const QSize& size, const QWidget* w) const override
    {
        if (t == CT_CheckBox || t == CT_RadioButton) {
            // size is the label's size; add the indicator, spacing and a little height.
            return QSize(size.width() + kSize + 7 + 14, std::max(size.height(), kSize) + 6);
        }
        return QProxyStyle::sizeFromContents(t, opt, size, w);
    }

    void drawPrimitive(PrimitiveElement pe, const QStyleOption* opt, QPainter* p, const QWidget* w) const override
    {
        if (pe != PE_IndicatorCheckBox && pe != PE_IndicatorRadioButton) {
            QProxyStyle::drawPrimitive(pe, opt, p, w);
            return;
        }
        // The native indicator at its usual size, scaled up from a sharp, high-resolution copy.
        const bool radio = pe == PE_IndicatorRadioButton;
        const int nw = baseStyle()->pixelMetric(radio ? PM_ExclusiveIndicatorWidth : PM_IndicatorWidth, opt, w);
        const int nh = baseStyle()->pixelMetric(radio ? PM_ExclusiveIndicatorHeight : PM_IndicatorHeight, opt, w);
        const QRect target = opt->rect;
        if (nw <= 0 || nh <= 0 || target.width() <= nw) {
            QProxyStyle::drawPrimitive(pe, opt, p, w);
            return;
        }
        const qreal k = qreal(std::min(target.width(), target.height())) / std::max(nw, nh);
        const qreal dpr = (p->device() ? p->device()->devicePixelRatioF() : 1.0) * k;
        QPixmap pm(QSize(int(std::ceil(nw * dpr)), int(std::ceil(nh * dpr))));
        pm.setDevicePixelRatio(dpr);
        pm.fill(Qt::transparent);
        {
            QPainter pp(&pm);
            pp.setRenderHints(p->renderHints());
            QStyleOption* copy = nullptr;
            if (auto* b = qstyleoption_cast<const QStyleOptionButton*>(opt))
                copy = new QStyleOptionButton(*b);
            else
                copy = new QStyleOption(*opt);
            copy->rect = QRect(0, 0, nw, nh);
            baseStyle()->drawPrimitive(pe, copy, &pp, w);
            delete copy;
        }
        const QSizeF out(nw * k, nh * k);
        p->save();
        p->setRenderHint(QPainter::SmoothPixmapTransform);
        p->drawPixmap(QRectF(target.center().x() + 1 - out.width() / 2.0, target.center().y() + 1 - out.height() / 2.0,
                             out.width(), out.height()),
                      pm, QRectF(0, 0, pm.width(), pm.height()));
        p->restore();
    }
};
