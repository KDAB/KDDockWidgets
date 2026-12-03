/*
  This file is part of KDDockWidgets.

  SPDX-FileCopyrightText: 2019 Klarälvdalens Datakonsult AB, a KDAB Group company <info@kdab.com>
  Author: Sérgio Martins <sergio.martins@kdab.com>

  SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

  Contact KDAB at <info@kdab.com> for commercial licensing options.
*/

#include "TabBar.h"
#include "DockWidget.h"
#include "Stack.h"
#include "kddockwidgets/core/DockWidget.h"
#include "kddockwidgets/core/TabBar.h"
#include "kddockwidgets/core/Stack.h"
#include "core/Utils_p.h"
#include "core/TabBar_p.h"
#include "core/Logging_p.h"
#include "Config.h"
#include "qtwidgets/ViewFactory.h"
#include "kddockwidgets/core/DockRegistry.h"

#include <QMouseEvent>
#include <QApplication>
#include <QPointer>
#include <QResizeEvent>
#include <QStyle>

#if QT_CONFIG(style_stylesheet)
#include <QtWidgets/private/qstylesheetstyle_p.h>
#endif

using namespace KDDockWidgets;
using namespace KDDockWidgets::QtWidgets;

namespace KDDockWidgets {
namespace { // anonymous namespace to silence -Wweak-vtables

#if QT_CONFIG(style_stylesheet)
// QStyleSheetStyle's typeinfo isn't exported, so UBSan's vptr check fails to link on macOS
#if defined(__has_attribute)
#if __has_attribute(no_sanitize)
__attribute__((no_sanitize("vptr")))
#endif
#endif
QStyle *styleSheetBaseStyle(QStyle *styleSheetStyle)
{
    return static_cast<QStyleSheetStyle *>(styleSheetStyle)->base;
}
#endif

/// Forwards everything to the application's style, except the tab animation hint.
/// We don't use QProxyStyle, as without an explicit base style it creates a new instance of the
/// platform's default style instead of using QApplication::style(), which ignores
/// QApplication::setStyle() and custom QStyle subclasses (and would, for example, use windowsvista
/// on Windows 10 while the app is using Fusion).
class TabBarStyle : public QStyle
{
    Q_OBJECT
public:
    TabBarStyle()
    {
        setParent(qApp);
    }

    /// Returns the style we forward to.
    /// Don't cache it, as QApplication::setStyle() deletes the previous one.
    static QStyle *targetStyle(const QWidget *widget = nullptr)
    {
        QStyle *style = QApplication::style();
#if QT_CONFIG(style_stylesheet)
        // If the app has a stylesheet then QApplication::style() is a QStyleSheetStyle.
        // When QWidget::setStyle() has wrapped us in a QStyleSheetStyle as well, forward to the
        // app sheet's base style, so the rules aren't applied twice. Only the widgets created while
        // the app had a stylesheet are wrapped, the others keep getting the rules via
        // QApplication::style().
        // This replicates QStyleSheetStyle::baseStyle(), which isn't exported. inherits() is used
        // instead of qobject_cast for the same reason.
        if (widget && widget->style()->inherits("QStyleSheetStyle") && style->inherits("QStyleSheetStyle")) {
            if (QStyle *base = styleSheetBaseStyle(style))
                return base;
        }
#endif
        return style;
    }

    bool event(QEvent *e) override
    {
        switch (e->type()) {
        // Like QProxyStyle, as the Mac style relies on these events to set the focus frame
        case QEvent::FocusIn:
        case QEvent::FocusOut:
            return QApplication::sendEvent(targetStyle(), e);
        default:
            break;
        }

        return QStyle::event(e);
    }

    void polish(QWidget *widget) override
    {
        targetStyle(widget)->polish(widget);
    }

    void unpolish(QWidget *widget) override
    {
        targetStyle(widget)->unpolish(widget);
    }

    // The QApplication and QPalette polish() overloads are intentionally not forwarded,
    // they belong to the application style's lifecycle.

    QRect itemTextRect(const QFontMetrics &fm, const QRect &r, int flags, bool enabled,
                       const QString &text) const override
    {
        return targetStyle()->itemTextRect(fm, r, flags, enabled, text);
    }

    QRect itemPixmapRect(const QRect &r, int flags, const QPixmap &pixmap) const override
    {
        return targetStyle()->itemPixmapRect(r, flags, pixmap);
    }

    void drawItemText(QPainter *painter, const QRect &rect, int flags, const QPalette &pal,
                      bool enabled, const QString &text,
                      QPalette::ColorRole textRole = QPalette::NoRole) const override
    {
        targetStyle()->drawItemText(painter, rect, flags, pal, enabled, text, textRole);
    }

    void drawItemPixmap(QPainter *painter, const QRect &rect, int alignment,
                        const QPixmap &pixmap) const override
    {
        targetStyle()->drawItemPixmap(painter, rect, alignment, pixmap);
    }

    QPalette standardPalette() const override
    {
        return targetStyle()->standardPalette();
    }

    void drawPrimitive(PrimitiveElement pe, const QStyleOption *opt, QPainter *p,
                       const QWidget *w = nullptr) const override
    {
        targetStyle(w)->drawPrimitive(pe, opt, p, w);
    }

    void drawControl(ControlElement element, const QStyleOption *opt, QPainter *p,
                     const QWidget *w = nullptr) const override
    {
        targetStyle(w)->drawControl(element, opt, p, w);
    }

    QRect subElementRect(SubElement subElement, const QStyleOption *option,
                         const QWidget *widget = nullptr) const override
    {
        return targetStyle(widget)->subElementRect(subElement, option, widget);
    }

    void drawComplexControl(ComplexControl cc, const QStyleOptionComplex *opt, QPainter *p,
                            const QWidget *widget = nullptr) const override
    {
        targetStyle(widget)->drawComplexControl(cc, opt, p, widget);
    }

    SubControl hitTestComplexControl(ComplexControl cc, const QStyleOptionComplex *opt,
                                     const QPoint &pt, const QWidget *widget = nullptr) const override
    {
        return targetStyle(widget)->hitTestComplexControl(cc, opt, pt, widget);
    }

    QRect subControlRect(ComplexControl cc, const QStyleOptionComplex *opt, SubControl sc,
                         const QWidget *widget = nullptr) const override
    {
        return targetStyle(widget)->subControlRect(cc, opt, sc, widget);
    }

    int pixelMetric(PixelMetric metric, const QStyleOption *option = nullptr,
                    const QWidget *widget = nullptr) const override
    {
        return targetStyle(widget)->pixelMetric(metric, option, widget);
    }

    QSize sizeFromContents(ContentsType ct, const QStyleOption *opt, const QSize &contentsSize,
                           const QWidget *w = nullptr) const override
    {
        return targetStyle(w)->sizeFromContents(ct, opt, contentsSize, w);
    }

    int styleHint(StyleHint hint, const QStyleOption *option = nullptr,
                  const QWidget *widget = nullptr,
                  QStyleHintReturn *returnData = nullptr) const override
    {
        if (hint == QStyle::SH_Widget_Animation_Duration) {
            // QTabBar has a bug which causes the paint event to dereference a tab which was already
            // removed. Because, after the tab being removed, the d->pressedIndex is only reset
            // after the animation ends. So disable the animation. Crash can be repro by enabling
            // movable tabs, and detaching a tab quickly from a floating window containing two dock
            // widgets. Reproduced on Windows
            return 0;
        }
        return targetStyle(widget)->styleHint(hint, option, widget, returnData);
    }

    QPixmap standardPixmap(StandardPixmap standardPixmap, const QStyleOption *opt = nullptr,
                           const QWidget *widget = nullptr) const override
    {
        return targetStyle(widget)->standardPixmap(standardPixmap, opt, widget);
    }

    QIcon standardIcon(StandardPixmap standardIcon, const QStyleOption *option = nullptr,
                       const QWidget *widget = nullptr) const override
    {
        return targetStyle(widget)->standardIcon(standardIcon, option, widget);
    }

    QPixmap generatedIconPixmap(QIcon::Mode iconMode, const QPixmap &pixmap,
                                const QStyleOption *opt) const override
    {
        return targetStyle()->generatedIconPixmap(iconMode, pixmap, opt);
    }

    int layoutSpacing(QSizePolicy::ControlType control1, QSizePolicy::ControlType control2,
                      Qt::Orientation orientation, const QStyleOption *option = nullptr,
                      const QWidget *widget = nullptr) const override
    {
        return targetStyle(widget)->layoutSpacing(control1, control2, orientation, option, widget);
    }
};
}

static TabBarStyle *tabBarStyle()
{
    // QPointer, as it's parented to qApp, which can be recreated (tests do it)
    static QPointer<TabBarStyle> style;
    if (!style)
        style = new TabBarStyle;
    return style;
}

class QtWidgets::TabBar::Private
{
public:
    explicit Private(Core::TabBar *controller)
        : m_controller(controller)
    {
    }

    void onTabMoved(int from, int to);

    Core::TabBar *const m_controller;
    KDBindings::ScopedConnection m_currentDockWidgetChangedConnection;
};

}

TabBar::TabBar(Core::TabBar *controller, QWidget *parent)
    : View(controller, Core::ViewType::TabBar, parent)
    , TabBarViewInterface(controller)
    , d(new Private(controller))
{
    setShape(Config::self().tabsAtBottom() ? QTabBar::RoundedSouth : QTabBar::RoundedNorth);
    setStyle(tabBarStyle());
}

TabBar::~TabBar()
{
    delete d;
}

void TabBar::init()
{
    connect(this, &QTabBar::currentChanged, m_tabBar, &Core::TabBar::setCurrentIndex);
    connect(this, &QTabBar::tabMoved, this, [this](int from, int to) {
        d->onTabMoved(from, to);
    });

    d->m_currentDockWidgetChangedConnection = d->m_controller->dptr()->currentDockWidgetChanged.connect([this](KDDockWidgets::Core::DockWidget *dw) {
        Q_EMIT currentDockWidgetChanged(dw);
    });
}

int TabBar::tabAt(QPoint localPos) const
{
    return QTabBar::tabAt(localPos);
}

void TabBar::mousePressEvent(QMouseEvent *e)
{
    d->m_controller->onMousePress(e->pos());
    QTabBar::mousePressEvent(e);
}

void TabBar::mouseMoveEvent(QMouseEvent *e)
{
    if (count() > 1) {
        // Only allow to re-order tabs if we have more than 1 tab, otherwise it's just weird.
        QTabBar::mouseMoveEvent(e);
    }
}

void TabBar::mouseDoubleClickEvent(QMouseEvent *e)
{
    e->setAccepted(d->m_controller->onMouseDoubleClick(e->pos()));
}

bool TabBar::event(QEvent *ev)
{
    // Qt has a bug in QWidgetPrivate::deepestFocusProxy(), it doesn't honour visibility
    // of the focus scope. Once an hidden widget is focused the chain is broken and tab
    // stops working (#180)

    auto parent = parentWidget();
    if (!parent) {
        // NOLINTNEXTLINE(bugprone-parent-virtual-call)
        return QTabBar::event(ev);
    }

    // NOLINTNEXTLINE(bugprone-parent-virtual-call)
    const bool result = QTabBar::event(ev);

    if (ev->type() == QEvent::Show) {
        parent->setFocusProxy(this);
    } else if (ev->type() == QEvent::Hide) {
        parent->setFocusProxy(nullptr);
    }

    return result;
}

QString TabBar::text(int index) const
{
    return tabText(index);
}

QRect TabBar::rectForTab(int index) const
{
    return QTabBar::tabRect(index);
}

void TabBar::moveTabTo(int from, int to)
{
    moveTab(from, to);
}

void TabBar::tabInserted(int index)
{
    QTabBar::tabInserted(index);
    Q_EMIT dockWidgetInserted(index);
    Q_EMIT countChanged();
}

void TabBar::tabRemoved(int index)
{
    QTabBar::tabRemoved(index);
    Q_EMIT dockWidgetRemoved(index);
    Q_EMIT countChanged();
}

void TabBar::setCurrentIndex(int index)
{
    QTabBar::setCurrentIndex(index);
}

QTabWidget *TabBar::tabWidget() const
{
    if (auto tw = dynamic_cast<Stack *>(d->m_controller->stack()->view()))
        return tw;

    qWarning() << Q_FUNC_INFO << "Unexpected null QTabWidget";
    return nullptr;
}

void TabBar::renameTab(int index, const QString &text)
{
    setTabText(index, text);
}

void TabBar::changeTabIcon(int index, const QIcon &icon)
{
    setTabIcon(index, icon);
}

void TabBar::removeDockWidget(Core::DockWidget *dw)
{
    auto tabWidget = static_cast<QTabWidget *>(View_qt::asQWidget(m_tabBar->stack()));
    tabWidget->removeTab(m_tabBar->indexOfDockWidget(dw));
}

void TabBar::insertDockWidget(int index, Core::DockWidget *dw, const QIcon &icon,
                              const QString &title)
{
    auto tabWidget = static_cast<QTabWidget *>(View_qt::asQWidget(m_tabBar->stack()));
    tabWidget->insertTab(index, View_qt::asQWidget(dw), icon, title);
}

void TabBar::resetTabDragState()
{
    QMouseEvent moveEvent(QEvent::MouseMove, QPointF(), QPointF(), Qt::NoButton, Qt::NoButton, Qt::NoModifier);
    QTabBar::mouseMoveEvent(&moveEvent);

    QResizeEvent resizeEv(size(), size());
    resizeEvent(&resizeEv);

    update();
}

void TabBar::setTabsAreMovable(bool are)
{
    QTabBar::setMovable(are);
}

Core::TabBar *TabBar::tabBar() const
{
    return d->m_controller;
}

void TabBar::Private::onTabMoved(int from, int to)
{
    if (from == to || m_controller->isMovingTab())
        return;

    // !m_controller->isMovingTab() means the move was initiated by Qt
    // for example the user is reordering tabs with mouse
    // We need to tell the controller we got a new order.
    m_controller->dptr()->moveTabTo(from, to);
}

#include "TabBar.moc"
