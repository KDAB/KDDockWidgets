/*
  This file is part of KDDockWidgets.

  SPDX-FileCopyrightText: 2019 Klarälvdalens Datakonsult AB, a KDAB Group company <info@kdab.com>
  Author: Sérgio Martins <sergio.martins@kdab.com>

  SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

  Contact KDAB at <info@kdab.com> for commercial licensing options.
*/

/// @file
/// @brief Here lives the tests that only apply to QtQuick

#define NOMINMAX

#include "kddockwidgets/KDDockWidgets.h"
#include "qtquick/Platform.h"
#include "qtquick/views/TitleBar.h"
#include "qtquick/views/DockWidget.h"
#include "qtquick/views/MainWindow.h"
#include "qtquick/views/FloatingWindow.h"
#include "core/MDILayout.h"
#include "core/layouting/Item_p.h"
#include "core/views/MainWindowViewInterface.h"
#include "core/MainWindow.h"
#include "core/Window_p.h"
#include "core/Platform.h"
#include "core/DockWidget.h"
#include "qtquick/MainWindowInstantiator.h"
#include "LayoutSaver.h"
#include "core/DockRegistry.h"

#include "../utils.h"

#ifdef KDDW_HAS_SPDLOG
#include "../fatal_logger.h"
#endif

#include <QPointer>
#include <QtTest/QTest>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <algorithm>
#include <QSignalSpy>

using namespace KDDockWidgets;
using namespace KDDockWidgets::Tests;
using namespace KDDockWidgets::Core;

class TestQtQuick : public QObject
{
    Q_OBJECT

public Q_SLOTS:
    void initTestCase();
    void cleanupTestCase();

private Q_SLOTS:
    void tst_restoreRestoresMainWindowPosition();

    /// The MainWindow view must track its host QWindow's normalGeometry, otherwise
    /// a layout saved while maximized/fullscreen restores the window to 0x0.
    void tst_mainWindowNormalGeometry();

    void tst_hoverShowsDropIndicators();

    /// ApplicationWindow's popup overlay covers the whole window and mustn't hide the drop area
    void tst_hoverShowsDropIndicatorsWithOverlay();
    void tst_titlebarNumDockWidgetsChanged();
    void tst_effectiveVisibilityBug();

    /// Tests a situation where DockWidgetInstantiator::isFloatingChanged wasn't being emitted (#350)
    void tst_isFloatingIsEmitted();

    void tst_shutdownCrash();
    void tst_childQmlContext();

    void tst_focusBetweenTabs();
    void tst_setPersistentCentralView();

    /// QML bindings on DockingArea.persistentCentralItemFileName need the right NOTIFY signal
    void tst_persistentCentralItemFileNameNotify();

    void tst_mdiFixedSize();
    void tst_mdiInitialSizeFromQml();
    void tst_affinities();
    void tst_mdiAffinities();

    void tst_deleteDockWidget();

    /// A native close of a floating window's QWindow (Alt+F4, taskbar,
    /// QWindow::close()) must close the contained dock widgets, honouring
    /// DockWidgetOption_DeleteOnClose, instead of just hiding the window.
    void tst_floatingWindowNativeClose();

    /// Same as tst_floatingWindowNativeClose, but for the application-owned
    /// window hosting a MainWindow: closing it must close the docked widgets.
    void tst_mainWindowNativeClose();
    void tst_setViewFactory();
    void tst_quickWindowCreationCallback();

    /// Tests that DockWidget.floatingWindowFlags set from QML is honoured, using
    /// FloatingWindowFlag_TitleBarHasMinimizeButton as the observable case.
    void tst_floatingWindowFlagsFromQml();

    /// Calls the API of the DockWidget and DockingArea QML types
    void tst_instantiators();

    /// Tests Config.dockWidgetFactoryFunc, as used from QML
    void tst_dockWidgetFactoryFunc();

    /// Calls the side bar and tab forwarders of the DockingArea QML type
    void tst_mainWindowInstantiatorForwarders();

    /// Calls the DockWidget QML type's source, options, title bar and side bar API
    void tst_dockWidgetInstantiatorExtras();
    void tst_persistentCentralItemFileName();
    void tst_setPersistentCentralViewItem();
    void tst_persistentCentralItemComponent();

    /// Which central item is shown for each combination of file name, component and options
    void tst_persistentCentralItemAtStartup_data();
    void tst_persistentCentralItemAtStartup();

    /// Setting and clearing the file name and the component, after the main window exists
    void tst_persistentCentralItemBothSet();
};


void TestQtQuick::initTestCase()
{
    KDDockWidgets::Core::Platform::instance()->installMessageHandler();
}

void TestQtQuick::cleanupTestCase()
{
    KDDockWidgets::Core::Platform::instance()->uninstallMessageHandler();
}

void TestQtQuick::tst_restoreRestoresMainWindowPosition()
{
    // Tests the ApplicationWindow {} case

    QQmlApplicationEngine engine(":/main2.qml");

    const auto mainWindows = DockRegistry::self()->mainwindows();
    QCOMPARE(mainWindows.size(), 1);
    MainWindow *mainWindow = mainWindows.first();
    QVERIFY(mainWindow->isVisible());

    QCOMPARE(mainWindow->pos(), QPoint(0, 0));

    Window::Ptr window = mainWindow->view()->window();

    LayoutSaver saver;
    const QByteArray saved = saver.serializeLayout();

    const QPoint originalPos = window->framePosition();

    const QPoint newPos = originalPos + QPoint(200, 200);
    window->setFramePosition(newPos);
    QCOMPARE(window->framePosition(), newPos);

    QVERIFY(saver.restoreLayout(saved));

    QCOMPARE(window->framePosition(), originalPos);

    delete mainWindow;
}

void TestQtQuick::tst_mainWindowNormalGeometry()
{
    EnsureTopLevelsDeleted e;
    QQmlApplicationEngine engine(":/main2.qml");

    const auto mainWindows = DockRegistry::self()->mainwindows();
    QCOMPARE(mainWindows.size(), 1);
    MainWindow *m = mainWindows.first();

    Window::Ptr window = m->view()->window();
    QVERIFY(window);

    const QRect normalGeometry(200, 200, 600, 500);
    window->setGeometry(normalGeometry);
    QCOMPARE(window->geometry(), normalGeometry);

    // The host QWindow's resize/move events must reach View::eventFilter(), which is
    // what caches normalGeometry. The MainWindow view is an item inside an
    // application-owned QWindow, so it only sees them if it filters that window.
    QTRY_COMPARE(m->view()->normalGeometry(), normalGeometry);

    window->setWindowState(WindowState::Maximized);
    QTRY_COMPARE(window->windowState(), WindowState::Maximized);
    QCOMPARE(m->view()->normalGeometry(), normalGeometry);

    LayoutSaver saver;
    const QByteArray saved = saver.serializeLayout();

    window->setWindowState(WindowState::None);
    QTRY_COMPARE(window->windowState(), WindowState::None);
    window->setGeometry(QRect(50, 50, 300, 300));

    QVERIFY(saver.restoreLayout(saved));

    // Restoring a non-normal window state restores saved.normalGeometry, not
    // saved.geometry. An uncached normalGeometry restores the window to 0x0.
    QTRY_COMPARE(window->windowState(), WindowState::Maximized);
    QCOMPARE(m->view()->normalGeometry(), normalGeometry);
}

void TestQtQuick::tst_hoverShowsDropIndicators()
{
    // For QtQuick on Windows, there was a bug where drop indicators wouldn't be shown if
    // MainWindowBase wasn't the root item.

    EnsureTopLevelsDeleted e;
    QQmlApplicationEngine engine(":/main2.qml");

    const auto mainWindows = DockRegistry::self()->mainwindows();
    QCOMPARE(mainWindows.size(), 1);
    MainWindow *m = mainWindows.first();

    m->window()->window()->setFramePosition(QPoint(500, 800));

    auto dock0 = createDockWidget(
        "dock0", Platform::instance()->tests_createView({ true, { }, QSize(400, 400) }));

    auto floatingDockWidget =
        createDockWidget("floatingDockWidget",
                         Platform::instance()->tests_createView({ true, { }, QSize(400, 400) }));

    m->addDockWidget(dock0, Location_OnLeft);

    const QPoint mainWindowCenterPos = m->mapToGlobal(m->geometry().center());

    QTest::qWait(100);

    auto fw = floatingDockWidget->floatingWindow();
    dragFloatingWindowTo(fw, mainWindowCenterPos);

    QCOMPARE(dock0->dptr()->group()->dockWidgetCount(), 2);
}

void TestQtQuick::tst_hoverShowsDropIndicatorsWithOverlay()
{
    EnsureTopLevelsDeleted e;
    QQmlApplicationEngine engine;
    // An open popup makes the overlay visible over the whole window.
    // Not a Drawer: its destruction hits UB inside Qt, which fails sanitizer builds.
    engine.loadData(R"(
        import QtQuick
        import QtQuick.Controls
        import com.kdab.dockwidgets 2.0 as KDDW
        ApplicationWindow {
            visible: true
            width: 1000
            height: 800
            Popup {
                visible: true
                width: 50
                height: 50
                closePolicy: Popup.NoAutoClose
            }
            KDDW.DockingArea {
                anchors.fill: parent
                uniqueName: "overlayWindow"
            }
        }
    )");
    QVERIFY(!engine.rootObjects().isEmpty());

    auto window = qobject_cast<QQuickWindow *>(engine.rootObjects().constFirst());
    QVERIFY(window);
    auto overlayVisible = [window] {
        const auto children = window->contentItem()->childItems();
        return std::any_of(children.cbegin(), children.cend(), [](QQuickItem *item) {
            return item->inherits("QQuickOverlay") && item->isVisible();
        });
    };
    QTRY_VERIFY(overlayVisible());

    MainWindow *m = DockRegistry::self()->mainWindowByName("overlayWindow");
    QVERIFY(m);
    m->window()->window()->setFramePosition(QPoint(500, 800));

    auto dock0 = createDockWidget(
        "dock0", Platform::instance()->tests_createView({ true, { }, QSize(400, 400) }));
    auto floatingDockWidget =
        createDockWidget("floatingDockWidget",
                         Platform::instance()->tests_createView({ true, { }, QSize(400, 400) }));
    m->addDockWidget(dock0, Location_OnLeft);

    const QPoint mainWindowCenterPos = m->mapToGlobal(m->geometry().center());
    QTest::qWait(100);

    dragFloatingWindowTo(floatingDockWidget->floatingWindow(), mainWindowCenterPos);
    QCOMPARE(dock0->dptr()->group()->dockWidgetCount(), 2);
}

void TestQtQuick::tst_titlebarNumDockWidgetsChanged()
{
    EnsureTopLevelsDeleted e;
    QQmlApplicationEngine engine(":/main2.qml");

    auto dock0 = createDockWidget(
        "dock0", Platform::instance()->tests_createView({ true, { }, QSize(400, 400) }));
    const auto mainWindows = DockRegistry::self()->mainwindows();
    MainWindow *m = mainWindows.first();
    m->window()->window()->setFramePosition(QPoint(500, 800));
    m->addDockWidget(dock0, Location_OnLeft);

    auto tb = dock0->titleBar();
    auto tbView = static_cast<QtQuick::TitleBar *>(tb->view());

    int numSignalEmittions = 0;
    connect(tbView, &QtQuick::TitleBar::numDockWidgetsChanged,
            [&numSignalEmittions] { numSignalEmittions++; });

    auto dock1 = createDockWidget(
        "dock1", Platform::instance()->tests_createView({ true, { }, QSize(400, 400) }));

    dock0->addDockWidgetAsTab(dock1);

    QVERIFY(numSignalEmittions > 0);
}

void TestQtQuick::tst_isFloatingIsEmitted()
{
    {
        EnsureTopLevelsDeleted e;
        QQmlApplicationEngine engine(":/main350.qml");

        auto dw4 = DockRegistry::self()->dockByName("dock4");
        auto dw5 = DockRegistry::self()->dockByName("dock5");
        QVERIFY(dw4);
        QVERIFY(dw5);

        dw4->setFloating(true);
        dw5->addDockWidgetToContainingWindow(dw4, KDDockWidgets::Location_OnLeft);
        dw4->titleBar()->onFloatClicked();

        QVERIFY(dw4->isFloating());
        auto mw = DockRegistry::self()->mainWindowByName("MyWindowName-1");
        QVERIFY(mw);

        auto floatingDropArea = dw4->floatingWindow()->multiSplitter();
        QVERIFY(floatingDropArea);

        // Add to main window again and make sure signal was emitted

        bool signalReceived = false;
        dw4->d->isFloatingChanged.connect([&signalReceived] {
            signalReceived = true;
        });

        QVERIFY(dw4->isFloating());
        QVERIFY(dw4->floatAction()->isChecked());
        mw->dropArea()->addMultiSplitter(floatingDropArea, KDDockWidgets::Location_OnLeft);
        QVERIFY(!dw4->isFloating());
        QVERIFY(!dw4->floatAction()->isChecked());

        QVERIFY(signalReceived);
    }

    // 1 event loop for DelayedDelete. Avoids LSAN warnings.
    QTest::qWait(1);
}

void TestQtQuick::tst_shutdownCrash()
{
    // Currently failing only on Windows.

    // Tests a crash where Core::DockWidget would be referenced while being destroyed

    // EnsureTopLevelsDeleted e;
    // QQmlApplicationEngine engine(":/main2.qml");
    // auto guestView = Platform::instance()->tests_createView({ true, {}, QSize(400, 400) });
    // auto dock1 = createDockWidget("dock1", guestView);

    // QQuickItem *dockWidgeItem = QtCommon::View_qt::asQQuickItem(dock1->view());
    // QVERIFY(dockWidgeItem);
    // Core::Group *group = dock1->dptr()->group();
    // delete dockWidgeItem;
    // delete group;

    // // 1 event loop for DelayedDelete. Avoids LSAN warnings.
    // Platform::instance()->tests_wait(1);
}

void TestQtQuick::tst_childQmlContext()
{
    // Tests that guest items can have a separate QML context
    EnsureTopLevelsDeleted e;

    {
        QQmlApplicationEngine engine(":/main2.qml");
        auto dock1 = new QtQuick::DockWidget("dock1");
        auto dock2 = new QtQuick::DockWidget("dock2");
        auto dock3 = new QtQuick::DockWidget("dock3");
        auto dock4 = new QtQuick::DockWidget("dock4");

        const auto defaultPropertyValue = QVariant(0);
        const auto overriddenPropertyValue = QVariant(1);

        QQmlContext *rootContext = plat()->qmlEngine()->rootContext();
        rootContext->setContextProperty("_ctxProperty", defaultPropertyValue);

        auto mw = DockRegistry::self()->mainWindowByName("MyWindowName-1");
        QVERIFY(mw);
        mw->addDockWidget(dock1->asDockWidgetController(), KDDockWidgets::Location_OnRight);
        mw->addDockWidget(dock2->asDockWidgetController(), KDDockWidgets::Location_OnRight);
        mw->addDockWidget(dock3->asDockWidgetController(), KDDockWidgets::Location_OnRight);
        mw->addDockWidget(dock4->asDockWidgetController(), KDDockWidgets::Location_OnRight);

        auto guestItem1 = new QQuickItem(dock1);
        dock1->setGuestItem(guestItem1);
        dock2->setGuestItem(":/MyRectangle.qml");
        dock3->setGuestItem(":/MyRectangle.qml");

        QQmlContext subContext(rootContext);
        subContext.setContextProperty("_ctxProperty", overriddenPropertyValue);
        dock4->setGuestItem(":/MyRectangle.qml", &subContext);

        QVERIFY(dock2->dockWidget()->guestView().get());
        auto guestItem2 = dock2->guestItem();
        QVERIFY(guestItem2);
        auto guestItem3 = dock3->guestItem();
        QVERIFY(guestItem3);
        auto guestItem4 = dock4->guestItem();
        QVERIFY(guestItem4);

        QQmlContext *guestContext1 = QtQuick::qmlContextFor(guestItem1);
        QQmlContext *guestContext2 = QtQuick::qmlContextFor(guestItem2);
        QQmlContext *guestContext3 = QtQuick::qmlContextFor(guestItem3);
        QQmlContext *guestContext4 = QtQuick::qmlContextFor(guestItem4);

        QVERIFY(guestContext1);
        QVERIFY(guestContext2);
        QVERIFY(guestContext3);
        QVERIFY(guestContext4);
        QVERIFY(guestContext1 != guestContext2);
        QVERIFY(guestContext1 != guestContext3);
        QVERIFY(guestContext2 != guestContext3);
        QCOMPARE(guestContext4->parentContext(), &subContext);
        QVERIFY(rootContext != guestContext1);
        QVERIFY(rootContext != guestContext2);
        QVERIFY(guestContext1->parentContext() == rootContext);
        QVERIFY(guestContext2->parentContext() == rootContext);
        QVERIFY(guestContext3->parentContext() == rootContext);

        QCOMPARE(guestItem3->property("someValue"), defaultPropertyValue);
        QCOMPARE(guestItem4->property("someValue"), overriddenPropertyValue);

        delete dock1->dockWidget()->dptr()->group();
        delete dock2->dockWidget()->dptr()->group();
        delete dock3->dockWidget()->dptr()->group();
        delete dock4->dockWidget()->dptr()->group();
    }

    // 1 event loop for DelayedDelete. Avoids LSAN warnings.
    QTest::qWait(1);
}

void TestQtQuick::tst_focusBetweenTabs()
{
    EnsureTopLevelsDeleted e;
    KDDockWidgets::Config::self().setFlags(KDDockWidgets::Config::Flag_TitleBarIsFocusable);
    QQmlApplicationEngine engine;
    engine.rootContext()->setContextProperty("_kddwDockRegistry", DockRegistry::self());
    engine.load(":/main_tst_focusBetweenTabs.qml");

    auto dock1 = DockRegistry::self()->dockByName("dock1");
    auto dock2 = DockRegistry::self()->dockByName("dock2");
    auto dock3 = DockRegistry::self()->dockByName("dock3");
    auto floatingDock = DockRegistry::self()->dockByName("floatingDock");

    dock1->view()->rootView()->activateWindow();
    QTest::qWait(2000);
    dock1->dptr()->group()->focus();

    QVERIFY(dock1->isFocused());
    QVERIFY(!dock2->isFocused());
    QVERIFY(!dock3->isFocused());
    QVERIFY(!floatingDock->isFocused());

    auto view1 = QtCommon::View_qt::asQQuickItem(dock1->view());
    auto view2 = QtCommon::View_qt::asQQuickItem(dock2->view());
    auto view3 = QtCommon::View_qt::asQQuickItem(dock3->view());
    auto floatingDockView = QtCommon::View_qt::asQQuickItem(floatingDock->view());

    // Refocus these, as they were unfocused due to reparenting:
    auto field1 = view1->findChild<QQuickItem *>("field1");
    auto field2 = view2->findChild<QQuickItem *>("field2");
    auto field3 = view3->findChild<QQuickItem *>("field3");
    auto floatingDockField = floatingDockView->findChild<QQuickItem *>("floatingDockField");
    field2->setFocus(true);
    field3->setFocus(true);
    floatingDockField->setFocus(true);

    QVERIFY(dock1->isFocused());
    QVERIFY(!dock2->isFocused());
    QVERIFY(!dock3->isFocused());

    // All 4 have focus, but only #1 has active focus
    QVERIFY(field1->hasActiveFocus());
    QVERIFY(!field2->hasActiveFocus());
    QVERIFY(!field3->hasActiveFocus());
    QVERIFY(!floatingDockField->hasActiveFocus());
    QVERIFY(field1->hasFocus());
    QVERIFY(field2->hasFocus());
    QVERIFY(field3->hasFocus());
    QVERIFY(floatingDockField->hasFocus());

    dock2->dptr()->group()->focus();

    // Dock3, the current tab, has focus now
    QVERIFY(!field1->hasActiveFocus());
    QVERIFY(!field2->hasActiveFocus());
    QVERIFY(field3->hasActiveFocus());
    QVERIFY(field1->hasFocus());
    QVERIFY(field2->hasFocus());
    QVERIFY(field3->hasFocus());

    // A mouse event instead of these 2 lines would do as well
    dock2->setAsCurrentTab();
    dock2->dptr()->group()->focus();

    QVERIFY(field1->hasFocus());
    QVERIFY(field2->hasFocus());
    QVERIFY(field3->hasFocus());
    QVERIFY(!field1->hasActiveFocus());
    QVERIFY(field2->hasActiveFocus());
    QVERIFY(!field3->hasActiveFocus());

    // Now test if clicking on the dock1 titlebar also forwards focus
    auto tb = dock1->titleBar()->view();
    Tests::clickOn(tb->mapToGlobal({ 10, 10 }), tb);
    QVERIFY(field1->hasFocus());
    QVERIFY(field2->hasFocus());
    QVERIFY(field3->hasFocus());
    QVERIFY(field1->hasActiveFocus());
    QVERIFY(!field2->hasActiveFocus());
    QVERIFY(!field3->hasActiveFocus());

    // Now test titlebar of a floating window
    floatingDock->view()->rootView()->activateWindow();
    QVERIFY(Platform::instance()->tests_waitForWindowActive(floatingDock->view()->window(), 1000));
    auto floatingTb = floatingDock->titleBar()->view();
    Tests::clickOn(floatingTb->mapToGlobal({ 10, 10 }), floatingTb);

    Platform::instance()->tests_wait(1000);

    QVERIFY(field1->hasFocus());
    QVERIFY(field2->hasFocus());
    QVERIFY(field3->hasFocus());
    QVERIFY(floatingDockField->hasFocus());

    QVERIFY(floatingDockField->hasActiveFocus());

    // 1 event loop for DelayedDelete. Avoids LSAN warnings.
    Platform::instance()
        ->tests_wait(1);
}

void TestQtQuick::tst_setPersistentCentralView()
{
    EnsureTopLevelsDeleted e;
    QQmlApplicationEngine engine(":/main_persistentCentralWidget.qml");
    const auto mainWindows = DockRegistry::self()->mainwindows();
    QCOMPARE(mainWindows.size(), 1);
    auto mainWindow = mainWindows.first();
    static_cast<QtQuick::MainWindow *>(mainWindow->view())->setPersistentCentralView(":/MyRectangle2.qml");

    Core::Layout *layout = mainWindow->layout();
    auto rootItem = layout->rootItem();
    QCOMPARE(rootItem->count_recursive(), 1);
    QCOMPARE(mainWindow->size(), rootItem->size());
}

void TestQtQuick::tst_setPersistentCentralViewItem()
{
    EnsureTopLevelsDeleted e;
    QQmlApplicationEngine engine(":/main_persistentCentralWidget.qml");
    auto mainWindow = DockRegistry::self()->mainWindowByName("MyWindowName-1");
    QVERIFY(mainWindow);
    auto mwView = static_cast<QtQuick::MainWindow *>(mainWindow->view());
    auto centralItem = [mainWindow] {
        return QtQuick::asQQuickItem(mainWindow->persistentCentralView().get());
    };

    QPointer<QQuickItem> a = new QQuickItem();
    QPointer<QQuickItem> b = new QQuickItem();
    mwView->setPersistentCentralView(a);
    QCOMPARE(centralItem(), a.data());

    // Replacing deletes the old item
    mwView->setPersistentCentralView(b);
    QCOMPARE(centralItem(), b.data());

    // The replaced item is pending deletion, so can't be set again
    {
        SetExpectedWarning ignoreWarning("already replaced");
        mwView->setPersistentCentralView(a);
    }
    QCOMPARE(centralItem(), b.data());

    QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    QVERIFY(!a);
    QCOMPARE(centralItem(), b.data());

    // nullptr removes it
    mwView->setPersistentCentralView(nullptr);
    QVERIFY(!mainWindow->persistentCentralView());
    QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    QVERIFY(!b);
}

void TestQtQuick::tst_mdiFixedSize()
{
    // Tests that the mdi group is fixed size if the dock widget is fixed size

    EnsureTopLevelsDeleted e;

    auto m = createMainWindow(Size(800, 500), MainWindowOption_MDI);
    const int fixedWidth = 201;
    auto dock0 = createDockWidget(
        "dock0", Platform::instance()->tests_createView({ true, { }, Size(fixedWidth, 400) }));
    dock0->view()->setFixedWidth(fixedWidth);
    m->layout()->asMDILayout()->addDockWidget(dock0, Point(0, 0), { });
    m->view()->resize(1000, 1000);

    QCOMPARE(dock0->view()->minimumWidth(), fixedWidth);
    QCOMPARE(dock0->view()->maxSizeHint().width(), fixedWidth);
    QVERIFY(dock0->isFixedWidth());
    Group *group = dock0->dptr()->group();
    QVERIFY(group->isMDI());
    QVERIFY(group->isFixedWidth());

    // 1 event loop for DelayedDelete. Avoids LSAN warnings.
    Platform::instance()
        ->tests_wait(1);
}

void TestQtQuick::tst_mdiInitialSizeFromQml()
{
    // Tests that MDIDockingArea.addDockWidget() can be given an initial size from QML,
    // without needing the workaround of setting dockWidget.width/height before adding it.

    EnsureTopLevelsDeleted e;
    QQmlApplicationEngine engine(":/main_mdiInitialSize.qml");

    auto mainWindow = DockRegistry::self()->mainWindowByName("mdiInitialSizeMainWindow");
    QVERIFY(mainWindow);

    auto dock1 = DockRegistry::self()->dockByName("mdiInitialSizeDock");
    QVERIFY(dock1);

    Core::Group *group = dock1->dptr()->group();
    QVERIFY(group);
    QVERIFY(group->isMDI());

    Core::Item *item = mainWindow->layout()->itemForGroup(group);
    QVERIFY(item);
    QCOMPARE(item->size(), Size(520, 800));
}

void TestQtQuick::tst_affinities()
{
    // Tests that the QML API for affinites works
    EnsureTopLevelsDeleted e;
    QQmlApplicationEngine engine(":/main465.qml");

    const auto dockingAreas = DockRegistry::self()->mainDockingAreas();
    QCOMPARE(dockingAreas.size(), 1);

    auto dockingArea = dockingAreas.first();
    QCOMPARE(dockingArea->affinities(), QVector<QString>({ "affinity_one", "affinity_two" }));

    auto dock1 = DockRegistry::self()->dockByName("dock1");
    auto dock2 = DockRegistry::self()->dockByName("dock2");
    QVERIFY(dock1);
    QVERIFY(dock2);

    QCOMPARE(dock1->affinities(), QVector<QString>({ "affinity_one", "affinity_two" }));
    QVERIFY(dock2->affinities().isEmpty());
}

void TestQtQuick::tst_mdiAffinities()
{
    EnsureTopLevelsDeleted e;
    QQmlApplicationEngine engine;
    engine.loadData(R"(
        import QtQuick
        import com.kdab.dockwidgets 2.0 as KDDW
        Window {
            visible: true
            width: 800
            height: 600
            KDDW.MDIDockingArea {
                objectName: "mdiArea"
                anchors.fill: parent
                uniqueName: "mdiAffinitiesWindow"
                affinities: ["editors"]
            }
        }
    )");
    QVERIFY(!engine.rootObjects().isEmpty());

    MainWindow *m = DockRegistry::self()->mainWindowByName("mdiAffinitiesWindow");
    QVERIFY(m);
    QVERIFY(m->isMDI());
    QCOMPARE(m->affinities(), QVector<QString>({ "editors" }));
    QCOMPARE(DockRegistry::self()->mainWindowsWithAffinity({ "editors" }), MainWindow::List({ m }));

    auto mdiArea = engine.rootObjects().constFirst()->findChild<QObject *>("mdiArea");
    QVERIFY(mdiArea);
    QCOMPARE(mdiArea->property("affinities").value<QVector<QString>>(), QVector<QString>({ "editors" }));
}

void TestQtQuick::tst_deleteDockWidget()
{
    // Tests that we can delete a dock widget directly
    EnsureTopLevelsDeleted e;
    QQmlApplicationEngine engine(":/main465.qml"); // or any other main.qml

    auto dock0 = createDockWidget(
        "dock0", Platform::instance()->tests_createView({ }));

    dock0->show();
    delete dock0->view();

    // 1 event loop iteration so we don't have memory leaks
    QTest::qWait(1);
}

void TestQtQuick::tst_floatingWindowNativeClose()
{
    EnsureTopLevelsDeleted e;
    QQmlApplicationEngine engine(":/main465.qml"); // or any other main.qml

    QPointer<Core::DockWidget> dock0 = createDockWidget(
        "dock0", Platform::instance()->tests_createView({ true, { }, QSize(400, 400) }),
        DockWidgetOption_DeleteOnClose);
    QVERIFY(dock0->isFloating());

    Core::FloatingWindow *fw = dock0->floatingWindow();
    QVERIFY(fw);

    QWindow *window = QtCommon::View_qt::asQQuickItem(fw->view())->window();
    QVERIFY(window);

    // Close the QWindow directly, like the window system would, rather than
    // going through KDDW's title bar.
    window->close();

    // DockWidgetOption_DeleteOnClose deletes via deleteLater().
    QTRY_VERIFY(dock0.isNull());
}

void TestQtQuick::tst_mainWindowNativeClose()
{
    EnsureTopLevelsDeleted e;
    QQmlApplicationEngine engine(":/main2.qml");

    const auto mainWindows = DockRegistry::self()->mainwindows();
    QCOMPARE(mainWindows.size(), 1);
    MainWindow *m = mainWindows.first();

    QPointer<Core::DockWidget> dock0 = createDockWidget(
        "dock0", Platform::instance()->tests_createView({ true, { }, QSize(400, 400) }),
        DockWidgetOption_DeleteOnClose);
    m->addDockWidget(dock0, Location_OnLeft);
    QVERIFY(!dock0->isFloating());

    QWindow *window = QtCommon::View_qt::asQQuickItem(m->view())->window();
    QVERIFY(window);

    // Close the host QWindow directly, like the window system would.
    window->close();

    // DockWidgetOption_DeleteOnClose deletes via deleteLater().
    QTRY_VERIFY(dock0.isNull());
}

void TestQtQuick::tst_effectiveVisibilityBug()
{
    // When saving layout state, we should not store QQuickItem::isVisible(), as that is not the real
    // "isVisible", as it might depend on the parent being visible or not.
    // The correct property to store is QQuickItemPrivate::explicitVisible, and not
    // QQuickItemPrivate::effectiveVisible;
    //
    // See issue #343

    QByteArray serialized;

    {
        EnsureTopLevelsDeleted e;
        // This main .qml has the DropArea wrapped into an Item with visible: false
        QQmlApplicationEngine engine(":/main343.qml");
        LayoutSaver saver;
        serialized = saver.serializeLayout();
        QVERIFY(!serialized.isEmpty());
    }

    EnsureTopLevelsDeleted e;
    // This main .qml has the DropArea wrapped into an Item with visible: true
    // restoring should restore the DropArea with visible true
    QQmlApplicationEngine engine(":/main343_2.qml");
    LayoutSaver restorer;
    QVERIFY(restorer.restoreLayout(serialized));

    const auto mainWindows = DockRegistry::self()->mainwindows();
    QCOMPARE(mainWindows.size(), 1);
    QVERIFY(mainWindows.first()->isVisible());
}

void TestQtQuick::tst_setViewFactory()
{
    // Tests that setting a view factory will refresh the context property
    EnsureTopLevelsDeleted e;
    QQmlApplicationEngine engine(":/main2.qml");
    QQmlContext *rootContext = plat()->qmlEngine()->rootContext();

    QCOMPARE(rootContext->contextProperty("_kddw_widgetFactory").value<QObject *>(), Config::self().viewFactory());

    // now change view factory:
    auto newFactory = Platform::instance()->createDefaultViewFactory();
    Config::self().setViewFactory(newFactory);
    QCOMPARE(rootContext->contextProperty("_kddw_widgetFactory").value<QObject *>(), newFactory);
}

void TestQtQuick::tst_quickWindowCreationCallback()
{
    EnsureTopLevelsDeleted e;
    QQmlApplicationEngine engine(":/main2.qml");

    int callCount = 0;
    auto onWindowCreated = [&](QQuickView *window, QtQuick::MainWindow *parent) -> void {
        Q_UNUSED(window);
        Q_UNUSED(parent);
        callCount++;
    };
    QtQuick::FloatingWindow::setQuickWindowCreationCallback(onWindowCreated);

    auto dock0 = createDockWidget(
        "dock0", Platform::instance()->tests_createView({ true, { }, QSize(400, 400) }));
    dock0->setFloating(true);

    QCOMPARE(callCount, 1);
    QtQuick::FloatingWindow::setQuickWindowCreationCallback(nullptr);
}

void TestQtQuick::tst_floatingWindowFlagsFromQml()
{
    EnsureTopLevelsDeleted e;
    QQmlApplicationEngine engine(":/main_titleBarHasMinimizeButton.qml");

    auto dock1 = DockRegistry::self()->dockByName("dock1");
    QVERIFY(dock1);

    QVERIFY(dock1->floatingWindowFlags() & FloatingWindowFlag::TitleBarHasMinimizeButton);

    QVERIFY(dock1->isFloating());
    auto fw = dock1->floatingWindow();
    QVERIFY(fw);

    QVERIFY(fw->titleBar()->supportsMinimizeButton());
}

void TestQtQuick::tst_instantiators()
{
    // DockWidgetInstantiator isn't exported, so go through the meta object, as QML does
    auto dockInvoke = [](QObject *dock, const char *method) {
        return QMetaObject::invokeMethod(dock, method);
    };

    auto dockClose = [](QObject *dock) {
        bool result = false;
        QMetaObject::invokeMethod(dock, "close", Q_RETURN_ARG(bool, result));
        return result;
    };

    auto dockItem = [](QObject *dock) {
        QtQuick::DockWidget *item = nullptr;
        QMetaObject::invokeMethod(dock, "dockWidget", Q_RETURN_ARG(KDDockWidgets::QtQuick::DockWidget *, item));
        return item;
    };

    EnsureTopLevelsDeleted e;
    QQmlApplicationEngine engine(":/main_instantiators.qml");
    QVERIFY(!engine.rootObjects().isEmpty());
    QObject *root = engine.rootObjects().constFirst();

    auto area = root->findChild<MainWindowInstantiator *>("area");
    auto dockA = root->findChild<QObject *>("dockA");
    auto dockB = root->findChild<QObject *>("dockB");
    auto dockC = root->findChild<QObject *>("dockC");
    QVERIFY(area);
    QVERIFY(dockA);
    QVERIFY(dockB);
    QVERIFY(dockC);

    // Main window getters
    QCOMPARE(area->uniqueName(), QString("instantiators-mw"));
    QVERIFY(!area->isMDI());
    QVERIFY(area->persistentCentralItemFileName().isEmpty());
    QVERIFY(area->affinities().isEmpty());
    QCOMPARE(area->options(), MainWindowOptions(MainWindowOption_None));

    // Dock widget getters
    QCOMPARE(dockA->property("uniqueName").toString(), QString("dockA"));
    QCOMPARE(dockA->property("title").toString(), QString("Dock A"));
    QVERIFY(dockItem(dockA));
    QVERIFY(dockA->property("affinities").value<QVector<QString>>().isEmpty());
    QVERIFY(!dockA->property("isOpen").toBool());
    QVERIFY(!dockA->property("isFocused").toBool());
    QVERIFY(dockA->property("lastCloseReason").isValid());
    QVERIFY(dockA->property("options").isValid());

    QVERIFY(dockA->setProperty("title", "New title"));
    QCOMPARE(dockA->property("title").toString(), QString("New title"));

    const QVariantMap userData = { { "key", 42 } };
    QVERIFY(dockA->setProperty("userData", userData));
    QCOMPARE(dockA->property("userData").toMap(), userData);

    QVERIFY(dockA->setProperty("floatingWindowFlags", QVariant::fromValue(FloatingWindowFlags(FloatingWindowFlag::TitleBarHasMinimizeButton))));
    QVERIFY(dockA->property("floatingWindowFlags").value<FloatingWindowFlags>() & FloatingWindowFlag::TitleBarHasMinimizeButton);

    // Docking
    area->addDockWidget(dockItem(dockA), Location_OnLeft);
    area->addDockWidget(dockItem(dockB), Location_OnRight, dockItem(dockA));
    QVERIFY(QMetaObject::invokeMethod(dockA, "addDockWidgetAsTab", Q_ARG(QQuickItem *, dockItem(dockC))));
    QVERIFY(dockA->property("isOpen").toBool());
    QVERIFY(dockB->property("isOpen").toBool());
    QVERIFY(dockC->property("isOpen").toBool());
    QVERIFY(!dockA->property("isFloating").toBool());

    QVERIFY(dockInvoke(dockA, "setAsCurrentTab"));
    QVERIFY(dockInvoke(dockC, "setAsCurrentTab"));
    QVERIFY(dockInvoke(dockA, "raise"));
    area->layoutEqually();
    area->layoutParentContainerEqually(dockItem(dockB));

    // Floating
    QVERIFY(dockB->setProperty("isFloating", true));
    QVERIFY(dockB->property("isFloating").toBool());
    QVERIFY(dockB->setProperty("isFloating", false));
    QVERIFY(!dockB->property("isFloating").toBool());

    // Closing and opening
    QVERIFY(dockClose(dockB));
    QVERIFY(!dockB->property("isOpen").toBool());
    QVERIFY(dockInvoke(dockB, "open"));
    QVERIFY(dockB->property("isOpen").toBool());
    QVERIFY(dockInvoke(dockB, "forceClose"));
    QVERIFY(!dockB->property("isOpen").toBool());
    QVERIFY(dockInvoke(dockB, "show"));
    QVERIFY(dockB->property("isOpen").toBool());

    // Docking into the window containing a dock widget
    QVERIFY(dockClose(dockB));
    QVERIFY(QMetaObject::invokeMethod(dockA, "addDockWidgetToContainingWindow",
                                      Q_ARG(QQuickItem *, dockItem(dockB)),
                                      Q_ARG(KDDockWidgets::Location, Location_OnBottom)));
    QVERIFY(dockB->property("isOpen").toBool());

    QVERIFY(area->closeDockWidgets(/*force=*/false));
    QVERIFY(!dockA->property("isOpen").toBool());
    QVERIFY(!dockB->property("isOpen").toBool());
    QVERIFY(!dockC->property("isOpen").toBool());

    // Delete the dock widgets while the engine is still alive
    QVERIFY(dockInvoke(dockC, "deleteDockWidget"));
    QVERIFY(dockInvoke(dockB, "deleteDockWidgetLater"));
    QTest::qWait(10);
}

void TestQtQuick::tst_dockWidgetFactoryFunc()
{
#ifndef KDDW_QML_MODULE
    QSKIP("The Config QML singleton is only registered when building as a QML module");
#endif
    EnsureTopLevelsDeleted e;
    QQmlApplicationEngine engine(":/main_dockWidgetFactoryFunc.qml");
    QVERIFY(!engine.rootObjects().isEmpty());
    QObject *root = engine.rootObjects().constFirst();
    auto mainWindow = DockRegistry::self()->mainWindowByName("factory-mw");
    QVERIFY(mainWindow);

    // Create a layout with two dock widgets, then delete them. The layout still references them.
    auto dock1 = createDockWidget("factoryDock1");
    auto dock2 = createDockWidget("factoryDock2");
    mainWindow->addDockWidget(dock1, Location_OnLeft);
    mainWindow->addDockWidget(dock2, Location_OnRight);

    LayoutSaver saver;
    const QByteArray serialized = saver.serializeLayout();
    delete dock1;
    delete dock2;
    QVERIFY(!DockRegistry::self()->containsDockWidget("factoryDock1"));

    auto requested = [root] { return root->property("requested").toStringList(); };

    // The factory creates the dock widgets
    QVERIFY(saver.restoreLayout(serialized));
    QVERIFY(requested().contains("factoryDock1"));
    QVERIFY(requested().contains("factoryDock2"));
    QVERIFY(DockRegistry::self()->dockByName("factoryDock1"));
    QVERIFY(DockRegistry::self()->dockByName("factoryDock2")->isOpen());

    // The factory returns null, restore doesn't create anything
    delete DockRegistry::self()->dockByName("factoryDock1");
    delete DockRegistry::self()->dockByName("factoryDock2");
    root->setProperty("mode", "null");
    root->setProperty("requested", QStringList());
    {
        SetExpectedWarning ignoreWarning("Couldn't find dock widget");
        saver.restoreLayout(serialized);
    }
    QVERIFY(requested().contains("factoryDock1"));
    QVERIFY(!DockRegistry::self()->containsDockWidget("factoryDock1"));

    // The factory returns something that isn't a DockWidget
    root->setProperty("mode", "wrongType");
    root->setProperty("requested", QStringList());
    {
        SetExpectedWarning ignoreWarning("did not return a valid DockWidgetInstantiator");
        saver.restoreLayout(serialized);
    }
    QVERIFY(requested().contains("factoryDock1"));
    QVERIFY(!DockRegistry::self()->containsDockWidget("factoryDock1"));

    // With no factory, nothing is requested
    root->setProperty("requested", QStringList());
    QVERIFY(QMetaObject::invokeMethod(root, "removeFactory"));
    QVERIFY(Config::self().dockWidgetFactoryFunc() == nullptr);
    {
        SetExpectedWarning ignoreWarning("Couldn't find dock widget");
        saver.restoreLayout(serialized);
    }
    QVERIFY(requested().isEmpty());
}

void TestQtQuick::tst_mainWindowInstantiatorForwarders()
{
    EnsureTopLevelsDeleted e;

    QQmlApplicationEngine engine(":/main_instantiatorsCentralGroup.qml");
    QVERIFY(!engine.rootObjects().isEmpty());
    QObject *root = engine.rootObjects().constFirst();
    auto area = root->findChild<MainWindowInstantiator *>("area");
    auto dockA = root->findChild<QObject *>("dockA");
    auto dockB = root->findChild<QObject *>("dockB");
    QVERIFY(area);
    QVERIFY(dockA);
    QVERIFY(dockB);

    auto dockItem = [](QObject *dock) {
        QtQuick::DockWidget *item = nullptr;
        QMetaObject::invokeMethod(dock, "dockWidget", Q_RETURN_ARG(KDDockWidgets::QtQuick::DockWidget *, item));
        return item;
    };

    auto dwA = DockRegistry::self()->dockByName("dockA");
    auto dwB = DockRegistry::self()->dockByName("dockB");
    QVERIFY(dwA && dwB);

    area->addDockWidget(dockItem(dockA), Location_OnLeft);
    area->addDockWidgetAsTab(dockItem(dockB));
    QVERIFY(dwA->isOpen());
    QVERIFY(dwB->isOpen());

    // QtQuick has no side bar view (Flag_AutoHideSupport crashes), so the
    // forwarders can only be exercised in their error paths
    QVERIFY(!area->sideBarIsVisible(SideBarLocation::West));
    {
        SetExpectedWarning ignoreWarning("Minimization supported");
        area->moveToSideBar(dockItem(dockA));
        area->moveToSideBar(dockItem(dockA), SideBarLocation::South);
    }
    QVERIFY(!dwA->isInSideBar());
    QVERIFY(dwA->isOpen());

    {
        SetExpectedWarning ignoreWarning("isn't in any sidebar");
        area->restoreFromSideBar(dockItem(dockA));
    }

    {
        SetExpectedWarning ignoreWarning("You need to add the dock widget to the sidebar");
        area->overlayOnSideBar(dockItem(dockA));
        area->toggleOverlayOnSideBar(dockItem(dockA));
    }
    area->clearSideBarOverlay();
    area->clearSideBarOverlay(/*deleteFrame=*/false);
    QVERIFY(!area->sideBarIsVisible(SideBarLocation::South));
}

void TestQtQuick::tst_persistentCentralItemFileName()
{
    EnsureTopLevelsDeleted e;
    QQmlApplicationEngine engine(":/main_persistentCentralWidget.qml");
    QVERIFY(!engine.rootObjects().isEmpty());
    auto area = engine.rootObjects().constFirst()->findChild<MainWindowInstantiator *>();
    QVERIFY(area);
    auto mainWindow = DockRegistry::self()->mainWindowByName("MyWindowName-1");
    QVERIFY(mainWindow);

    // Setting it after the main window was created
    QVERIFY(area->persistentCentralItemFileName().isEmpty());
    QVERIFY(!mainWindow->persistentCentralView());
    area->setPersistentCentralItemFileName(":/MyRectangle2.qml");
    QCOMPARE(area->persistentCentralItemFileName(), QString(":/MyRectangle2.qml"));
    QVERIFY(mainWindow->persistentCentralView());
    auto view = mainWindow->persistentCentralView();

    // Same value is a no-op
    area->setPersistentCentralItemFileName(":/MyRectangle2.qml");
    QVERIFY(mainWindow->persistentCentralView() == view);

    // Another file name replaces it, and the old item is deleted.
    // Same file, but the different spelling still loads a new item.
    QPointer<QQuickItem> oldItem = QtQuick::asQQuickItem(view.get());
    view.reset();
    area->setPersistentCentralItemFileName("qrc:/MyRectangle2.qml");
    QVERIFY(mainWindow->persistentCentralView());
    QVERIFY(QtQuick::asQQuickItem(mainWindow->persistentCentralView().get()) != oldItem);
    QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    QVERIFY(!oldItem);

    // Clearing it removes and deletes the item
    oldItem = QtQuick::asQQuickItem(mainWindow->persistentCentralView().get());
    area->setPersistentCentralItemFileName({ });
    QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    QVERIFY(!mainWindow->persistentCentralView());
    QVERIFY(!oldItem);
}

namespace {

/// The central item's objectName, "file" for MyRectangle2.qml, or "none"
QString centralItemName(Core::MainWindow *mainWindow)
{
    QQuickItem *item = QtQuick::asQQuickItem(mainWindow->persistentCentralView().get());
    if (!item)
        return QStringLiteral("none");
    if (!item->objectName().isEmpty())
        return item->objectName();
    QQmlContext *ctx = qmlContext(item);
    if (ctx && ctx->baseUrl().fileName() == QLatin1String("MyRectangle2.qml"))
        return QStringLiteral("file");
    return QStringLiteral("unknown");
}

/// Captures the warnings mentioning persistentCentralItem while in scope, so each step can check
/// exactly which ones were printed. Any other warning still reaches the fatal message handler.
class CentralItemWarnings
{
public:
    CentralItemWarnings()
    {
        s_current = this;
        m_previous = qInstallMessageHandler(handler);
    }

    ~CentralItemWarnings()
    {
        qInstallMessageHandler(m_previous);
        s_current = nullptr;
    }

    /// The captured warnings, each replaced by the first pattern it contains
    QStringList received(const QStringList &patterns) const
    {
        QStringList result;
        for (const QString &msg : m_messages) {
            auto it = std::find_if(patterns.cbegin(), patterns.cend(), [&msg](const QString &p) { return msg.contains(p); });
            result << (it == patterns.cend() ? msg : *it);
        }
        return result;
    }

private:
    static void handler(QtMsgType type, const QMessageLogContext &context, const QString &msg)
    {
        if (type == QtWarningMsg && msg.contains(QLatin1String("persistentCentralItem")))
            s_current->m_messages << msg;
        else
            s_current->m_previous(type, context, msg);
    }

    static CentralItemWarnings *s_current;
    QtMessageHandler m_previous = nullptr;
    QStringList m_messages;
    Q_DISABLE_COPY(CentralItemWarnings)
};

CentralItemWarnings *CentralItemWarnings::s_current = nullptr;

const QString s_bothSetWarning = QStringLiteral("Both persistentCentralItemComponent and persistentCentralItemFileName are set");

}

void TestQtQuick::tst_persistentCentralItemComponent()
{
    EnsureTopLevelsDeleted e;
    QQmlApplicationEngine engine(":/main_persistentCentralItemComponent.qml");
    QVERIFY(!engine.rootObjects().isEmpty());
    auto area = engine.rootObjects().constFirst()->findChild<MainWindowInstantiator *>();
    QVERIFY(area);
    auto mainWindow = DockRegistry::self()->mainWindowByName("MyWindowName-1");
    QVERIFY(mainWindow);
    QSignalSpy spy(area, &MainWindowInstantiator::persistentCentralItemComponentChanged);

    QQmlComponent *component = area->persistentCentralItemComponent();
    QVERIFY(component);
    QPointer<QQuickItem> central = QtQuick::asQQuickItem(mainWindow->persistentCentralView().get());
    QVERIFY(central);
    QCOMPARE(central->objectName(), QString("central-MyWindowName-1"));

    // Clearing it removes and deletes the item
    area->setPersistentCentralItemComponent(nullptr);
    QCOMPARE(spy.count(), 1);
    QVERIFY(!mainWindow->persistentCentralView());
    QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    QVERIFY(!central);

    // Setting it after the main window was created
    area->setPersistentCentralItemComponent(component);
    QCOMPARE(spy.count(), 2);
    central = QtQuick::asQQuickItem(mainWindow->persistentCentralView().get());
    QVERIFY(central);

    // Same value is a no-op
    area->setPersistentCentralItemComponent(component);
    QCOMPARE(spy.count(), 2);
    QCOMPARE(QtQuick::asQQuickItem(mainWindow->persistentCentralView().get()), central.data());
}

void TestQtQuick::tst_persistentCentralItemAtStartup_data()
{
    QTest::addColumn<bool>("setFile");
    QTest::addColumn<bool>("setComponent");
    QTest::addColumn<QString>("options");
    QTest::addColumn<QString>("expectedItem");
    QTest::addColumn<QStringList>("expectedWarnings");

    const QString central = QStringLiteral("MainWindowOption_HasCentralWidget");
    // HasCentralGroup alone shares bits with HasCentralWidget
    const QString group = QStringLiteral("MainWindowOption_HasCentralGroup");
    const QString mdi = QStringLiteral("MainWindowOption_MDI");
    const QString needsCentralWidget = QStringLiteral("require MainWindowOption_HasCentralWidget");
    const QString noMdi = QStringLiteral("aren't supported with MDI");

    QTest::newRow("neither") << false << false << central << "none" << QStringList();
    QTest::newRow("file") << true << false << central << "file" << QStringList();
    QTest::newRow("component") << false << true << central << "component1" << QStringList();
    QTest::newRow("both") << true << true << central << "component1" << QStringList { s_bothSetWarning };

    // A file alone was always silently ignored without HasCentralWidget
    QTest::newRow("file, no central widget") << true << false << group << "none" << QStringList();
    QTest::newRow("component, no central widget") << false << true << group << "none" << QStringList { needsCentralWidget };
    QTest::newRow("both, no central widget") << true << true << group << "none" << QStringList { s_bothSetWarning, needsCentralWidget };

    QTest::newRow("file, MDI") << true << false << mdi << "none" << QStringList();
    QTest::newRow("component, MDI") << false << true << mdi << "none" << QStringList { noMdi };
}

void TestQtQuick::tst_persistentCentralItemAtStartup()
{
    QFETCH(bool, setFile);
    QFETCH(bool, setComponent);
    QFETCH(QString, options);
    QFETCH(QString, expectedItem);
    QFETCH(QStringList, expectedWarnings);

    EnsureTopLevelsDeleted e;
    const QString qml = QStringLiteral(R"(
        import QtQuick
        import QtQuick.Controls
        import com.kdab.dockwidgets 2.0 as KDDW
        ApplicationWindow {
            visible: true
            width: 1000
            height: 800
            KDDW.DockingArea {
                anchors.fill: parent
                options: KDDW.KDDockWidgets.%1
                uniqueName: "startupWindow"
                %2
                %3
            }
        }
    )")
                            .arg(options,
                                 setFile ? QStringLiteral("persistentCentralItemFileName: \":/MyRectangle2.qml\"") : QString(),
                                 setComponent ? QStringLiteral("persistentCentralItemComponent: Rectangle { objectName: \"component1\" }") : QString());

    QQmlApplicationEngine engine;
    {
        CentralItemWarnings w;
        engine.loadData(qml.toUtf8());
        QCOMPARE(w.received(expectedWarnings), expectedWarnings);
    }
    QVERIFY(!engine.rootObjects().isEmpty());
    auto mainWindow = DockRegistry::self()->mainWindowByName("startupWindow");
    QVERIFY(mainWindow);
    QCOMPARE(centralItemName(mainWindow), expectedItem);
}

void TestQtQuick::tst_persistentCentralItemBothSet()
{
    EnsureTopLevelsDeleted e;
    QQmlApplicationEngine engine;
    engine.loadData(R"(
        import QtQuick
        import QtQuick.Controls
        import com.kdab.dockwidgets 2.0 as KDDW
        ApplicationWindow {
            visible: true
            width: 1000
            height: 800
            property Component component1: Rectangle { objectName: "component1" }
            property Component component2: Rectangle { objectName: "component2" }
            KDDW.DockingArea {
                anchors.fill: parent
                options: KDDW.KDDockWidgets.MainWindowOption_HasCentralWidget
                uniqueName: "bothSetWindow"
            }
        }
    )");
    QVERIFY(!engine.rootObjects().isEmpty());
    QObject *root = engine.rootObjects().constFirst();
    auto area = root->findChild<MainWindowInstantiator *>();
    QVERIFY(area);
    auto mainWindow = DockRegistry::self()->mainWindowByName("bothSetWindow");
    QVERIFY(mainWindow);
    auto component1 = root->property("component1").value<QQmlComponent *>();
    auto component2 = root->property("component2").value<QQmlComponent *>();
    QVERIFY(component1);
    QVERIFY(component2);

    auto currentItem = [mainWindow] {
        return QtQuick::asQQuickItem(mainWindow->persistentCentralView().get());
    };
    auto processDeletes = [] {
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    };
    const QStringList bothSet = { s_bothSetWarning };

    QCOMPARE(centralItemName(mainWindow), QString("none"));

    // File only
    area->setPersistentCentralItemFileName(":/MyRectangle2.qml");
    QCOMPARE(centralItemName(mainWindow), QString("file"));
    QPointer<QQuickItem> item = currentItem();

    // Setting a component while a file is set: the component wins, the file's item is deleted
    {
        CentralItemWarnings w;
        area->setPersistentCentralItemComponent(component1);
        QCOMPARE(w.received(bothSet), bothSet);
    }
    QCOMPARE(centralItemName(mainWindow), QString("component1"));
    processDeletes();
    QVERIFY(!item);
    item = currentItem();

    // Changing the file while a component is set: the component's item stays
    {
        CentralItemWarnings w;
        area->setPersistentCentralItemFileName("qrc:/MyRectangle2.qml");
        QCOMPARE(w.received(bothSet), bothSet);
    }
    QCOMPARE(currentItem(), item.data());

    // Clearing the file while a component is set: the component's item stays
    area->setPersistentCentralItemFileName({ });
    QCOMPARE(currentItem(), item.data());

    // Setting a file while a component is set: the component's item stays
    {
        CentralItemWarnings w;
        area->setPersistentCentralItemFileName(":/MyRectangle2.qml");
        QCOMPARE(w.received(bothSet), bothSet);
    }
    QCOMPARE(currentItem(), item.data());

    // Changing the component while a file is set: the new component wins
    {
        CentralItemWarnings w;
        area->setPersistentCentralItemComponent(component2);
        QCOMPARE(w.received(bothSet), bothSet);
    }
    QCOMPARE(centralItemName(mainWindow), QString("component2"));
    processDeletes();
    QVERIFY(!item);
    item = currentItem();

    // Clearing the component while a file is set: the file is used again
    area->setPersistentCentralItemComponent(nullptr);
    QCOMPARE(centralItemName(mainWindow), QString("file"));
    processDeletes();
    QVERIFY(!item);
    item = currentItem();

    // Setting the same component again works, as there's no leftover state
    {
        CentralItemWarnings w;
        area->setPersistentCentralItemComponent(component2);
        QCOMPARE(w.received(bothSet), bothSet);
    }
    QCOMPARE(centralItemName(mainWindow), QString("component2"));
    processDeletes();
    QVERIFY(!item);
    item = currentItem();

    // Clearing the file and then the component leaves no central item
    area->setPersistentCentralItemFileName({ });
    QCOMPARE(currentItem(), item.data());
    area->setPersistentCentralItemComponent(nullptr);
    QCOMPARE(centralItemName(mainWindow), QString("none"));
    processDeletes();
    QVERIFY(!item);

    // Component only: changing it replaces the item, without warnings
    area->setPersistentCentralItemComponent(component1);
    item = currentItem();
    QCOMPARE(centralItemName(mainWindow), QString("component1"));
    area->setPersistentCentralItemComponent(component2);
    QCOMPARE(centralItemName(mainWindow), QString("component2"));
    processDeletes();
    QVERIFY(!item);
}

void TestQtQuick::tst_dockWidgetInstantiatorExtras()
{
    EnsureTopLevelsDeleted e;
    QQmlApplicationEngine engine(":/main_instantiators.qml");
    QVERIFY(!engine.rootObjects().isEmpty());
    QObject *root = engine.rootObjects().constFirst();
    auto area = root->findChild<MainWindowInstantiator *>("area");
    auto dockA = root->findChild<QObject *>("dockA");
    QVERIFY(area);
    QVERIFY(dockA);

    auto dw = DockRegistry::self()->dockByName("dockA");
    QVERIFY(dw);

    QtQuick::DockWidget *item = nullptr;
    QVERIFY(QMetaObject::invokeMethod(dockA, "dockWidget", Q_RETURN_ARG(KDDockWidgets::QtQuick::DockWidget *, item)));
    QCOMPARE(item, static_cast<QtQuick::DockWidget *>(dw->view()));

    // The source is only used at creation, but the property is still readable and writable
    QVERIFY(dockA->property("source").toString().isEmpty());
    QVERIFY(dockA->setProperty("source", ":/MyRectangle2.qml"));
    QCOMPARE(dockA->property("source").toString(), QString(":/MyRectangle2.qml"));

    // Options
    QVERIFY(dockA->setProperty("options", QVariant::fromValue(DockWidgetOptions(DockWidgetOption_NotClosable))));
    QCOMPARE(dw->options(), DockWidgetOptions(DockWidgetOption_NotClosable));
    QCOMPARE(dockA->property("options").value<DockWidgetOptions>(), DockWidgetOptions(DockWidgetOption_NotClosable));

    // The title bar is only available once docked
    area->addDockWidget(item, Location_OnLeft);
    QVERIFY(dockA->property("actualTitleBar").value<QObject *>());

    // QtQuick doesn't support side bars, so this is the error path of the forwarder
    {
        SetExpectedWarning ignoreWarning("Minimization supported");
        QVERIFY(QMetaObject::invokeMethod(dockA, "moveToSideBar"));
    }
    QVERIFY(!dw->isInSideBar());
}

int main(int argc, char *argv[])
{
#ifdef KDDW_HAS_SPDLOG
    FatalLogger::create();
#endif

    // Might be disabled by env var
    const auto frontends = Platform::frontendTypes();
    if (std::find(frontends.cbegin(), frontends.cend(), FrontendType::QtQuick) == frontends.cend())
        return 0;

    Core::Platform::tests_initPlatform(argc, argv, KDDockWidgets::FrontendType::QtQuick);

    TestQtQuick test;
    const int exitCode = QTest::qExec(&test, argc, argv);
    Core::Platform::tests_deinitPlatform();

    return exitCode;
}

void TestQtQuick::tst_persistentCentralItemFileNameNotify()
{
    const QMetaObject *mo = &MainWindowInstantiator::staticMetaObject;
    const QMetaProperty prop = mo->property(mo->indexOfProperty("persistentCentralItemFileName"));
    QVERIFY(prop.isValid());
    QCOMPARE(prop.notifySignal().name(), QByteArray("persistentCentralItemFileNameChanged"));
}

#include "tst_qtquick.moc"
