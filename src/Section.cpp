// From Button Designer (InterState-666/button-designer, src/app/Section.cpp), the same look in RE Create
#include "Section.h"

#include <QEvent>
#include <QHBoxLayout>
#include <QLabel>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPropertyAnimation>
#include <QSettings>
#include <QVBoxLayout>

namespace {
QColor mix(const QColor& a, const QColor& b, qreal t)
{
    return QColor::fromRgbF(float(a.redF() + (b.redF() - a.redF()) * t), float(a.greenF() + (b.greenF() - a.greenF()) * t),
                            float(a.blueF() + (b.blueF() - a.blueF()) * t));
}
} // namespace

// ---------------------------------------------------------------- switch

ToggleSwitch::ToggleSwitch(QWidget* parent) : QAbstractButton(parent)
{
    setCheckable(true);
    setFocusPolicy(Qt::StrongFocus);
    setCursor(Qt::PointingHandCursor);
    setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
}

void ToggleSwitch::paintEvent(QPaintEvent*)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    const QRectF r = QRectF(rect()).adjusted(2, 2, -2, -2);
    const QPalette& pal = palette();
    const QColor green(0x22, 0xc5, 0x5e);
    const QColor off = mix(pal.color(QPalette::Window), pal.color(QPalette::WindowText), 0.28);
    // A soft green track when on, so the bright green dot stands out.
    const QColor on = mix(off, green, 0.35);
    p.setPen(Qt::NoPen);
    p.setBrush(isChecked() ? on : off);
    p.drawRoundedRect(r, r.height() / 2, r.height() / 2);
    const qreal d = r.height() - 4;
    const qreal x = isChecked() ? r.right() - 2 - d : r.left() + 2;
    p.setBrush(isChecked() ? green : QColor(Qt::white));
    p.setPen(isChecked() ? QPen(green.darker(130), 1) : Qt::NoPen);
    p.drawEllipse(QRectF(x, r.top() + 2, d, d));
    const QColor accentOn = green;
    if (hasFocus()) {
        p.setBrush(Qt::NoBrush);
        p.setPen(QPen(accentOn.lighter(120), 1.5));
        p.drawRoundedRect(QRectF(rect()).adjusted(0.75, 0.75, -0.75, -0.75), height() / 2.0, height() / 2.0);
    }
}

// ---------------------------------------------------------------- chevron

ChevronButton::ChevronButton(QWidget* parent) : QAbstractButton(parent)
{
    setFocusPolicy(Qt::StrongFocus);
    setCursor(Qt::PointingHandCursor);
    setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
    setToolTip(tr("Fold or open this section"));
}

void ChevronButton::paintEvent(QPaintEvent*)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    const QPalette& pal = palette();
    const QColor window = pal.color(QPalette::Window), text = pal.color(QPalette::WindowText);
    const QRectF r = QRectF(rect()).adjusted(2, 2, -2, -2);
    p.setPen(Qt::NoPen);
    p.setBrush(mix(window, text, underMouse() ? 0.30 : 0.20));
    p.drawRoundedRect(r, 5, 5);
    // A clear chevron: pointing down when open, right when folded.
    const QPointF c = r.center();
    const qreal a = r.height() * 0.22;
    QPainterPath v;
    if (m_open) {
        v.moveTo(c + QPointF(-a, -a / 2));
        v.lineTo(c + QPointF(0, a / 2));
        v.lineTo(c + QPointF(a, -a / 2));
    } else {
        v.moveTo(c + QPointF(-a / 2, -a));
        v.lineTo(c + QPointF(a / 2, 0));
        v.lineTo(c + QPointF(-a / 2, a));
    }
    p.setBrush(Qt::NoBrush);
    p.setPen(QPen(text, 2, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    p.drawPath(v);
    if (hasFocus()) {
        p.setPen(QPen(pal.color(QPalette::Highlight), 1.5));
        p.drawRoundedRect(QRectF(rect()).adjusted(0.75, 0.75, -0.75, -0.75), 6, 6);
    }
}

// ---------------------------------------------------------------- section

Section::Section(const QString& title, bool hasSwitch, const QString& settingsKey, QWidget* parent)
    : QWidget(parent), m_key(settingsKey)
{
    auto* v = new QVBoxLayout(this);
    v->setContentsMargins(0, 0, 0, 0);
    v->setSpacing(0);

    m_header = new QWidget;
    m_header->setCursor(Qt::PointingHandCursor);
    m_header->setFixedHeight(32);
    m_header->installEventFilter(this);
    auto* h = new QHBoxLayout(m_header);
    h->setContentsMargins(10, 0, 8, 0);
    h->setSpacing(8);
    m_chevron = new ChevronButton;
    connect(m_chevron, &ChevronButton::clicked, this, [this] {
        if (m_switch && !m_switch->isChecked())
            m_switch->setChecked(true);
        else
            setFolded(!m_folded);
    });
    m_title = new QLabel(title);
    QFont f = m_title->font();
    f.setBold(true);
    m_title->setFont(f);
    h->addWidget(m_chevron);
    h->addWidget(m_title, 1);
    if (hasSwitch) {
        m_switch = new ToggleSwitch;
        m_switch->setToolTip(tr("Turn %1 on or off").arg(title));
        h->addWidget(m_switch);
        connect(m_switch, &ToggleSwitch::toggled, this, [this](bool on) {
            if (on)
                m_folded = false; // switching on shows the options
            updateBody(true);
            emit switched(on);
        });
    }
    v->addWidget(m_header);

    m_body = new QWidget;
    m_body->setObjectName(QStringLiteral("sectionBody"));
    v->addWidget(m_body);
    m_anim = new QPropertyAnimation(m_body, "maximumHeight", this);
    m_anim->setDuration(140);
    m_anim->setEasingCurve(QEasingCurve::OutCubic);
    connect(m_anim, &QPropertyAnimation::finished, this, [this] {
        if (m_body->maximumHeight() > 0)
            m_body->setMaximumHeight(QWIDGETSIZE_MAX); // let it grow when rows appear later
        else
            m_body->hide();
    });

    if (!m_key.isEmpty())
        m_folded = QSettings().value(QStringLiteral("sections/") + m_key, false).toBool();
    updateBody(false);
}

void Section::setTitle(const QString& title) { m_title->setText(title); }

QString Section::title() const { return m_title->text(); }

void Section::setFoldable(bool foldable)
{
    m_foldable = foldable;
    m_chevron->setVisible(foldable);
    m_header->setCursor(foldable ? Qt::PointingHandCursor : Qt::ArrowCursor);
    if (!foldable && m_folded)
        setFolded(false, false);
}

void Section::setHeaderVisible(bool visible)
{
    m_header->setVisible(visible);
    update();
}

void Section::setOn(bool on)
{
    if (!m_switch)
        return;
    const QSignalBlocker b(m_switch);
    m_switch->setChecked(on);
    updateBody(false);
}

void Section::setFolded(bool folded, bool animate)
{
    m_folded = folded;
    if (!m_key.isEmpty())
        QSettings().setValue(QStringLiteral("sections/") + m_key, folded);
    updateBody(animate);
}

void Section::updateBody(bool animate)
{
    const bool open = isOn() && (!m_folded || !m_foldable);
    m_chevron->setOpen(open);
    m_anim->stop();
    if (!animate || !isVisible()) {
        m_body->setVisible(open);
        m_body->setMaximumHeight(open ? QWIDGETSIZE_MAX : 0);
        update();
        return;
    }
    if (open) {
        m_body->setMaximumHeight(0);
        m_body->show();
        m_anim->setStartValue(0);
        m_anim->setEndValue(std::max(1, m_body->sizeHint().height()));
    } else {
        m_anim->setStartValue(m_body->height());
        m_anim->setEndValue(0);
    }
    m_anim->start();
    update();
}

bool Section::eventFilter(QObject* o, QEvent* e)
{
    if (o == m_header && e->type() == QEvent::MouseButtonRelease) {
        auto* me = static_cast<QMouseEvent*>(e);
        if (m_foldable && me->button() == Qt::LeftButton && m_header->rect().contains(me->position().toPoint())) {
            if (m_switch && !m_switch->isChecked())
                m_switch->setChecked(true); // clicking the bar of an off section turns it on
            else
                setFolded(!m_folded);
            return true;
        }
    }
    return QWidget::eventFilter(o, e);
}

void Section::paintEvent(QPaintEvent*)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    const QPalette& pal = palette();
    const QColor window = pal.color(QPalette::Window), text = pal.color(QPalette::WindowText);
    const QColor accent(0x22, 0xc5, 0x5e);
    const bool open = m_body->isVisible() && m_body->maximumHeight() > 0;
    const QRectF all = QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5);
    const qreal r = 8;

    // Card behind the options.
    QPainterPath card;
    card.addRoundedRect(all, r, r);
    p.fillPath(card, mix(window, text, 0.04));
    p.setPen(QPen(mix(window, text, 0.14), 1));
    p.drawPath(card);

    if (m_header->isHidden())
        return;
    // Title bar: tinted when the section is on.
    const QRectF bar(all.left(), all.top(), all.width(), m_header->height());
    QPainterPath head;
    if (open) {
        head.moveTo(bar.left(), bar.bottom());
        head.lineTo(bar.left(), bar.top() + r);
        head.arcTo(QRectF(bar.left(), bar.top(), 2 * r, 2 * r), 180, -90);
        head.lineTo(bar.right() - r, bar.top());
        head.arcTo(QRectF(bar.right() - 2 * r, bar.top(), 2 * r, 2 * r), 90, -90);
        head.lineTo(bar.right(), bar.bottom());
        head.closeSubpath();
    } else {
        head.addRoundedRect(bar, r, r);
    }
    const bool active = m_switch && m_switch->isChecked();
    p.fillPath(head, active ? mix(mix(window, text, 0.10), accent, 0.12) : mix(window, text, 0.10));
    if (active) {
        // Accent stripe on the left of an active section.
        p.save();
        p.setClipPath(head);
        p.fillRect(QRectF(bar.left(), bar.top(), 4, bar.height()), accent);
        p.restore();
    }
    if (open) {
        p.setPen(QPen(mix(window, text, 0.14), 1));
        p.drawLine(QPointF(bar.left(), bar.bottom()), QPointF(bar.right(), bar.bottom()));
    }
}
