// From Button Designer (InterState-666/button-designer, src/app/Section.h), the same look in RE Create
#pragma once

#include <QAbstractButton>
#include <QWidget>

class QLabel;
class QPropertyAnimation;

// An on/off switch (Tab focus, Space toggles).
class ToggleSwitch : public QAbstractButton {
    Q_OBJECT
public:
    explicit ToggleSwitch(QWidget* parent = nullptr);
    QSize sizeHint() const override { return {38, 22}; }

protected:
    void paintEvent(QPaintEvent*) override;
};

// The fold arrow in a section's title bar: the same height as the switch.
class ChevronButton : public QAbstractButton {
    Q_OBJECT
public:
    explicit ChevronButton(QWidget* parent = nullptr);
    QSize sizeHint() const override { return {22, 22}; }
    void setOpen(bool open) { m_open = open; update(); }

protected:
    void paintEvent(QPaintEvent*) override;

private:
    bool m_open = true;
};

// A panel section with a title bar. Sections with an on/off switch collapse to the bar when
// off; any section can be folded by clicking its bar (remembered between runs).
class Section : public QWidget {
    Q_OBJECT
public:
    Section(const QString& title, bool hasSwitch, const QString& settingsKey, QWidget* parent = nullptr);

    QWidget* body() const { return m_body; }
    ToggleSwitch* toggle() const { return m_switch; }
    bool hasSwitch() const { return m_switch != nullptr; }
    bool isOn() const { return !m_switch || m_switch->isChecked(); }
    void setOn(bool on);                 // from the bound value (no signal)
    void setFolded(bool folded, bool animate = true);
    bool folded() const { return m_folded; }
    // RE Create: the title can change (e.g. a count), and a section can be always open (no chevron)
    void setTitle(const QString& title);
    QString title() const;
    void setFoldable(bool foldable);
    // a card without its title bar (e.g. the only section of a tab named like it)
    void setHeaderVisible(bool visible);

signals:
    void switched(bool on);              // the user flipped the switch

protected:
    void paintEvent(QPaintEvent*) override;
    bool eventFilter(QObject* o, QEvent* e) override;

private:
    void updateBody(bool animate);

    QWidget* m_header = nullptr;
    QLabel* m_title = nullptr;
    ChevronButton* m_chevron = nullptr;
    ToggleSwitch* m_switch = nullptr;
    QWidget* m_body = nullptr;
    QPropertyAnimation* m_anim = nullptr;
    QString m_key;
    bool m_folded = false;
    bool m_foldable = true;
};
