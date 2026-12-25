#include "app/application_controller.h"
#include "app/command_line.h"
#include "app/runtime_settings.h"
#include "core/command/argument_parser.h"
#include "core/config/config_store.h"
#include "core/history/screenshot_history.h"
#include "platform/windows/single_instance.h"
#include "platform/windows/capture_target.h"
#include "ui/paste/paste_window.h"
#include "ui/annotation/annotation_canvas.h"
#include "ui/annotation/annotation_dialog.h"
#include "ui/preferences/preferences_dialog.h"
#include "ui/snip/snip_overlay.h"
#include "ui/snip/scroll_capture_session.h"
#include "ui/translation/translation_popup.h"

#include <QApplication>
#include <QAction>
#include <QCheckBox>
#include <QColorDialog>
#include <QDialog>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QElapsedTimer>
#include <QInputDialog>
#include <QMessageBox>
#include <QMenu>
#include <QProcess>
#include <QScreen>
#include <QStandardPaths>
#include <QSignalSpy>
#include <QScopeGuard>
#include <QThreadPool>
#include <QSpinBox>
#include <QTemporaryDir>
#include <QTest>
#include <QTimer>
#include <QToolButton>
#include <QWindow>

#ifdef Q_OS_WIN
#include <windows.h>
#endif

using namespace snipaste;

namespace
{
void configureTest(core::ConfigStore &config, const QString &directory)
{
    config.load();
    config.setValue(QStringLiteral("general/history_dir"), directory + QStringLiteral("/history"));
    config.setValue(QStringLiteral("capture/autoSave"), false);
    config.setValue(QStringLiteral("paste/flashNew"), false);
    config.setValue(QStringLiteral("paste/activateNew"), false);
    config.setValue(QStringLiteral("paste/virtualDesktop"), false);
    config.setValue(QStringLiteral("update/checkAtStartup"), false);
    for (const char *name :
         {"snip", "copy", "paste", "custom", "toggleImages", "switchGroup", "clickThrough"})
        config.setValue(QStringLiteral("hotkeys/") + QString::fromLatin1(name), QString());
}

QList<ui::PasteWindow *> pins()
{
    QList<ui::PasteWindow *> result;
    for (auto *widget : QApplication::topLevelWidgets())
        if (auto *pin = qobject_cast<ui::PasteWindow *>(widget))
            result.append(pin);
    return result;
}
} // namespace

class ApplicationControllerTest final : public QObject
{
    Q_OBJECT
  private slots:
    void initTestCase()
    {
        QStandardPaths::setTestModeEnabled(true);
        QCoreApplication::setOrganizationName(QStringLiteral("snipaste-tests"));
        QCoreApplication::setApplicationName(QStringLiteral("application-controller-tests"));
    }
    void pasteSettingsPreserveExistingWindowOverrides()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        core::ConfigStore config(directory.filePath(QStringLiteral("config.ini")));
        configureTest(config, directory.path());
        ui::PreferencesDialog preferences(config);
        const auto *shadowCheck = preferences.findChild<QCheckBox *>(QStringLiteral("pasteShadowCheck"));
        QVERIFY(shadowCheck);
        QCOMPARE(shadowCheck->isChecked(), core::defaultPasteShadowEnabled);

        config.setValue("paste/shadow", true);
        config.setValue("paste/opacity", 0.8);
        ui::PasteManager manager;
        app::applyPasteSettings(config, manager);
        QImage image(64, 64, QImage::Format_RGB32);
        image.fill(Qt::white);
        auto *first = manager.createPaste(image);
        QVERIFY(first);
        QVERIFY(qAbs(first->windowOpacity() - 0.8) < 0.01);
        first->setShadowEnabled(false);
        first->setWindowOpacity(0.5);
        config.setValue("paste/opacity", 80);
        app::applyPasteSettings(config, manager);
        QVERIFY(!first->shadowEnabled());
        config.setValue("paste/opacity", 65);
        config.setValue("paste/helpKeys", true);
        config.setValue("paste/closeConfirm", false);
        app::applyPasteSettings(config, manager);
        QVERIFY(!first->shadowEnabled());
        QVERIFY(qAbs(first->windowOpacity() - 0.5) < 0.01);
        auto *second = manager.createPaste(image);
        QVERIFY(second && second->shadowEnabled());
        QVERIFY(qAbs(second->windowOpacity() - 0.65) < 0.01);
        config.setValue("paste/shadow", false);
        app::applyPasteSettings(config, manager);
        QVERIFY(!second->shadowEnabled());
    }

    void unrelatedPreferencesKeepScreenshotTranslationOpen()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        core::ConfigStore config(directory.filePath(QStringLiteral("config.ini")));
        configureTest(config, directory.path());
        config.setValue("translation/provider", "ai");
        core::CommandRegistry commands;
        app::TranslationController controller(config, commands);
        controller.applySettings();
        ui::SnipOverlay overlay(QGuiApplication::primaryScreen(), false, false, QRect(50, 50, 160, 80));
        overlay.setExitOnFocusLoss(false);
        overlay.show();
        QImage image(160, 80, QImage::Format_RGB32);
        image.fill(Qt::white);
        controller.translateScreenshot(&overlay, image);
        auto *popup = overlay.findChild<ui::TranslationPopup *>();
        QVERIFY(popup && popup->isVisible());
        config.setValue("output/clipboardScreenshot", false);
        config.setValue("translation/targetLanguage", "zh-en");
        controller.applySettings();
        QVERIFY(popup->isVisible());
        config.setValue("translation/provider", "bing");
        controller.applySettings();
        QVERIFY(!popup->isVisible());
    }

    void startupAndForwardedCommandsShareBehavior()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        core::ConfigStore config(directory.filePath(QStringLiteral("config.ini")));
        configureTest(config, directory.path());
        platform::SingleInstance instance;
        auto &application = *static_cast<QApplication *>(qApp);
        {
            app::ApplicationController controller(application, config, instance);
            const QStringList arguments{QStringLiteral("paste"), QStringLiteral("--plain"),
                                        QStringLiteral("shared routing"), QStringLiteral("--pos"),
                                        QStringLiteral("37,59")};
            QVERIFY(controller.dispatchArguments(arguments, false));
            QCOMPARE(pins().size(), 1);
            const QImage direct = pins().first()->sourceImage();
            QCOMPARE(pins().first()->pos(), QPoint(37, 59));
            instance.messageReceivedWithSocket(arguments, nullptr);
            QCOMPARE(pins().size(), 2);
            for (const auto *pin : pins())
            {
                QCOMPARE(pin->sourceImage(), direct);
                QCOMPARE(pin->pos(), QPoint(37, 59));
            }
            QVERIFY(controller.dispatchArguments({QStringLiteral("--paste"), QStringLiteral("--plain"),
                                                  QStringLiteral("shared routing"), QStringLiteral("--pos"),
                                                  QStringLiteral("37,59")},
                                                 false));
            QCOMPARE(pins().size(), 3);
            for (const auto *pin : pins())
                QCOMPARE(pin->sourceImage(), direct);
            QVERIFY(controller.dispatchArguments({QStringLiteral("--hide-images")}, false));
            for (const auto *pin : pins())
                QVERIFY(!pin->isVisible());
            instance.messageReceivedWithSocket({QStringLiteral("show-images")}, nullptr);
            for (const auto *pin : pins())
                QVERIFY(pin->isVisible());
            QVERIFY(!controller.dispatchArguments({QStringLiteral("--unknown-option")}, false));
            QCOMPARE(pins().size(), 3);
        }
        QVERIFY(pins().isEmpty());
    }
    void annotationPreferencesSurviveRestart()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        const QString configPath = directory.filePath(QStringLiteral("config.ini"));
        const QStringList arguments{QStringLiteral("snip"), QStringLiteral("--area"),
                                    QStringLiteral("40,70,280,200")};
        platform::SingleInstance instance;
        auto &application = *static_cast<QApplication *>(qApp);
        {
            core::ConfigStore config(configPath);
            configureTest(config, directory.path());
            app::ApplicationController controller(application, config, instance);
            QVERIFY(controller.dispatchArguments(arguments, false));
            ui::SnipOverlay *overlay = nullptr;
            for (auto *widget : QApplication::topLevelWidgets())
                if (auto *candidate = qobject_cast<ui::SnipOverlay *>(widget); candidate && candidate->isVisible())
                    overlay = candidate;
            QVERIFY(overlay);
            auto *canvas = overlay->findChild<ui::AnnotationCanvas *>();
            auto *lines = overlay->findChild<QToolButton *>(QStringLiteral("线条"));
            QVERIFY(canvas && lines);
            lines->click();
            QCOMPARE(canvas->tool(), core::AnnotationTool::Arrow);
            canvas->setPenColor(QColor(20, 80, 200, 180));
            canvas->setPenWidth(7);
            canvas->setPenStyle(Qt::DashLine);
            canvas->setStartArrowHead(core::ArrowHead::Circle);
            canvas->setEndArrowHead(core::ArrowHead::Stealth);
            canvas->setTextBold(true);
            canvas->setTextFontSize(32);
            canvas->setTool(core::AnnotationTool::Marker);
            canvas->setPenColor(Qt::green);
            canvas->setPenWidth(24);
            overlay->close(); // Cancelling the screenshot must still remember tool settings.
        }
        {
            core::ConfigStore config(configPath);
            QVERIFY(config.load());
            app::ApplicationController controller(application, config, instance);
            for (int capture = 0; capture < 2; ++capture)
            {
                QVERIFY(controller.dispatchArguments(arguments, false));
                ui::SnipOverlay *overlay = nullptr;
                for (auto *widget : QApplication::topLevelWidgets())
                    if (auto *candidate = qobject_cast<ui::SnipOverlay *>(widget); candidate && candidate->isVisible())
                        overlay = candidate;
                QVERIFY(overlay);
                auto *canvas = overlay->findChild<ui::AnnotationCanvas *>();
                QVERIFY(canvas);
                overlay->findChild<QToolButton *>(QStringLiteral("线条"))->click();
                QCOMPARE(canvas->tool(), core::AnnotationTool::Arrow);
                QCOMPARE(canvas->penColor(), QColor(20, 80, 200, 180));
                QCOMPARE(canvas->penWidth(), 7.0);
                QCOMPARE(canvas->annotationStyle().penStyle, Qt::DashLine);
                QCOMPARE(canvas->startArrowHead(), core::ArrowHead::Circle);
                QCOMPARE(canvas->endArrowHead(), core::ArrowHead::Stealth);
                QVERIFY(canvas->annotationStyle().textBold);
                QCOMPARE(canvas->annotationStyle().fontSize, 32.0);
                overlay->findChild<QToolButton *>(QStringLiteral("荧光笔"))->click();
                QCOMPARE(canvas->penColor(), QColor(Qt::green));
                QCOMPARE(canvas->penWidth(), 24.0);
                if (capture == 1)
                {
                    auto *lines = overlay->findChild<QToolButton *>(QStringLiteral("线条"));
                    auto *lineAction = lines->menu()->findChild<QAction *>(QStringLiteral("直线"));
                    QVERIFY(lineAction);
                    lineAction->trigger();
                    QCOMPARE(canvas->tool(), core::AnnotationTool::Line);
                }
                overlay->close();
            }
        }
        {
            core::ConfigStore config(configPath);
            QVERIFY(config.load());
            app::ApplicationController controller(application, config, instance);
            QVERIFY(controller.dispatchArguments(arguments, false));
            ui::SnipOverlay *overlay = nullptr;
            for (auto *widget : QApplication::topLevelWidgets())
                if (auto *candidate = qobject_cast<ui::SnipOverlay *>(widget); candidate && candidate->isVisible())
                    overlay = candidate;
            QVERIFY(overlay);
            overlay->findChild<QToolButton *>(QStringLiteral("线条"))->click();
            QCOMPARE(overlay->findChild<ui::AnnotationCanvas *>()->tool(), core::AnnotationTool::Line);
            overlay->close();
        }
    }
    void historyClearBeforeLazyLoadIsPersistent()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        core::ConfigStore config(directory.filePath(QStringLiteral("config.ini")));
        configureTest(config, directory.path());
        const auto path = directory.filePath(QStringLiteral("history"));
        QImage image(40, 30, QImage::Format_RGB32);
        image.fill(Qt::green);
        core::ScreenshotHistory old;
        old.add(image);
        QVERIFY(old.saveToDirectory(path));
        {
            app::ScreenshotHistoryService history(config);
            history.clear();
            QVERIFY(history.history().images().isEmpty());
        }
        core::ScreenshotHistory reloaded;
        reloaded.loadFromDirectory(path);
        QVERIFY(reloaded.images().isEmpty());
    }
    void dialogDefaultsDoNotBlockTheApplication()
    {
        QTemporaryDir directory;
        core::ConfigStore config(directory.filePath(QStringLiteral("config.ini")));
        configureTest(config, directory.path());
        platform::SingleInstance instance;
        app::ApplicationController controller(*static_cast<QApplication *>(qApp), config, instance);

        // Check before show(): native file/color dialogs consume these settings
        // before the QWidget receives polish or show events.
        QDialog dialog;
        QMessageBox message;
        QInputDialog input;
        QFileDialog file;
        QColorDialog color;
        for (const auto *window : QList<QDialog *>{&dialog, &message, &input, &file, &color})
        {
#ifdef Q_OS_MACOS
            QCOMPARE(window->windowModality(), Qt::ApplicationModal);
#else
            QCOMPARE(window->windowModality(), Qt::WindowModal);
#endif
            QVERIFY(window->windowFlags().testFlag(Qt::WindowStaysOnTopHint));
        }
        QWidget owner;
        QDialog ownedDialog(&owner);
        QMessageBox ownedMessage(&owner);
        QInputDialog ownedInput(&owner);
        QFileDialog ownedFile(&owner);
        QColorDialog ownedColor(&owner);
        for (const auto *window : QList<QDialog *>{&ownedDialog, &ownedMessage, &ownedInput, &ownedFile, &ownedColor})
            QCOMPARE(window->windowModality(), Qt::WindowModal);
        ui::PreferencesDialog preferences(config);
        QCOMPARE(preferences.windowModality(), Qt::NonModal);
    }
    void standaloneNativeWarningCanRunModally()
    {
#ifndef Q_OS_MACOS
        QSKIP("Native warning regression requires Cocoa.");
#else
        if (QGuiApplication::platformName() != QStringLiteral("cocoa"))
            QSKIP("Native warning regression requires Cocoa.");
        QTemporaryDir directory;
        core::ConfigStore config(directory.filePath(QStringLiteral("config.ini")));
        configureTest(config, directory.path());
        platform::SingleInstance instance;
        app::ApplicationController controller(*static_cast<QApplication *>(qApp), config, instance);
        QMessageBox message(QMessageBox::Warning, QStringLiteral("Native modal regression"),
                            QStringLiteral("This test closes its own warning automatically."), QMessageBox::Ok);
        QCOMPARE(message.windowModality(), Qt::ApplicationModal);
        QVERIFY(!message.testOption(QMessageBox::Option::DontUseNativeDialog));
        bool closed = false;
        QTimer::singleShot(50, &message, [&] {
            closed = true;
            message.done(QMessageBox::Ok);
        });
        QCOMPARE(message.exec(), int(QMessageBox::Ok));
        QVERIFY(closed);
#endif
    }
    void dialogsKeepUnrelatedPinsInteractive_data()
    {
        QTest::addColumn<bool>("parented");
        QTest::newRow("standalone-dialog") << false;
        QTest::newRow("pin-dialog") << true;
    }
    void dialogsKeepUnrelatedPinsInteractive()
    {
        QFETCH(bool, parented);
        QTemporaryDir directory;
        core::ConfigStore config(directory.filePath(QStringLiteral("config.ini")));
        configureTest(config, directory.path());
        platform::SingleInstance instance;
        app::ApplicationController controller(*static_cast<QApplication *>(qApp), config, instance);
        QImage image(240, 160, QImage::Format_RGB32);
        image.fill(Qt::yellow);
        ui::PasteWindow owner(image);
        owner.showAtPosition(QPoint(100, 100));
        ui::PasteWindow pin(image);
        pin.showAtPosition(QPoint(400, 100));
        QVERIFY(QTest::qWaitForWindowExposed(&owner));
        QVERIFY(QTest::qWaitForWindowExposed(&pin));
        const QPoint ownerPosition = owner.pos();
        const QPoint pinPosition = pin.pos();
        const QPoint hit(40, 40);
        const QPoint delta(30, 30);
        auto drag = [&](ui::PasteWindow &window) {
            // QWidget overloads bypass Qt's modal input filtering.
            const QPoint end = window.mapToGlobal(hit) + delta;
            QTest::mousePress(window.windowHandle(), Qt::LeftButton, Qt::NoModifier, hit);
            QTest::mouseMove(window.windowHandle(), hit + delta);
            QTest::mouseRelease(window.windowHandle(), Qt::LeftButton, Qt::NoModifier,
                                window.mapFromGlobal(end));
        };
        QDialog dialog(parented ? &owner : nullptr);
        dialog.resize(160, 100);
        dialog.move(pinPosition + QPoint(20, 20));
        bool exercised = false;
        bool abovePin = true;
        QTimer::singleShot(0, &dialog, [&] {
            exercised = true;
            if (QGuiApplication::platformName() == QStringLiteral("windows"))
                abovePin = QApplication::widgetAt(dialog.mapToGlobal(dialog.rect().center())) == &dialog;
            drag(pin);
            drag(owner);
            dialog.accept();
        });
        QCOMPARE(dialog.exec(), int(QDialog::Accepted));
        QVERIFY(exercised);
        QVERIFY(abovePin);
#ifdef Q_OS_MACOS
        QCOMPARE(pin.pos(), parented ? pinPosition + delta : pinPosition);
        QCOMPARE(owner.pos(), ownerPosition);
#else
        QCOMPARE(pin.pos(), pinPosition + delta);
        QCOMPARE(owner.pos(), parented ? ownerPosition : ownerPosition + delta);
#endif
        const QPoint restoredPosition = owner.pos();
        drag(owner);
        QCOMPARE(owner.pos(), restoredPosition + delta);
    }
    void preferencesOpenWhenLaunchedHidden()
    {
        runWithHiddenStartup(QStringLiteral("preferencesOpenFromFirstTrayMenu"));
    }
    void scrollEditorOpensWhenLaunchedHidden()
    {
        runWithHiddenStartup(QStringLiteral("scrollEditorAllowsNextCapture"));
    }
    void saveReportsOnlySuccessfulOutputs()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        const bool nativeDisabled = QCoreApplication::testAttribute(Qt::AA_DontUseNativeDialogs);
        QCoreApplication::setAttribute(Qt::AA_DontUseNativeDialogs);
        const auto restore = qScopeGuard([nativeDisabled] {
            QCoreApplication::setAttribute(Qt::AA_DontUseNativeDialogs, nativeDisabled);
        });
        std::unique_ptr<ui::SnipOverlay> overlay(ui::SnipOverlay::createPrepared(QGuiApplication::primaryScreen()));
        QSignalSpy completed(overlay.get(), &ui::SnipOverlay::screenshotCaptured);
        QSignalSpy history(overlay.get(), &ui::SnipOverlay::screenshotCapturedWithBackground);
        QSignalSpy unsaved(overlay.get(), &ui::SnipOverlay::unsavedScreenshotCaptured);
        QSignalSpy quick(overlay.get(), &ui::SnipOverlay::quickSaveCompleted);
        const auto begin = [&] {
            overlay->beginCapture(QGuiApplication::primaryScreen(), false, false, QRect(40, 40, 120, 80));
            overlay->setExitOnFocusLoss(false);
            overlay->setIncludeUnsavedHistory(true);
            overlay->setHideOnFileDialog(true);
            overlay->setQuickSaveNotification(false);
            overlay->show();
        };
        const auto choosePath = [&](const QString &path) {
            // Give the dialog its path before it opens. Changing a focused file
            // name with selectFile() can leave the previous suggestion in place.
            overlay->setOutputFileNamePattern(path);
            QTimer::singleShot(0, overlay.get(), [path] {
                auto *dialog = qobject_cast<QFileDialog *>(QApplication::activeModalWidget());
                QVERIFY(dialog);
                if (path.isEmpty())
                    dialog->reject();
                else {
                    const auto selected = dialog->selectedFiles().value(0);
                    static_cast<QDialog *>(dialog)->accept();
                    QCOMPARE(QFileInfo(selected).fileName(), QFileInfo(path).fileName());
                }
            });
        };
        const auto save = [&](const QString &path) {
            choosePath(path);
            overlay->saveSelection(false);
            QVERIFY(overlay->isVisible());
        };
        begin();
        save({});
        QCOMPARE(completed.count(), 0);
        QCOMPARE(history.count(), 0);
        overlay->close();
        QCOMPARE(unsaved.count(), 1);
        begin();
        save(directory.filePath("bad.unsupported"));
        QCOMPARE(completed.count(), 0);
        const QString good = directory.filePath("good.png");
        save(good);
        QVERIFY(!QImage(good).isNull());
        QCOMPARE(completed.count(), 1);
        QCOMPARE(history.count(), 1);
        overlay->close();
        QCOMPARE(unsaved.count(), 1);
        begin();
        overlay->setOutputFileNamePattern("quick.png");
        overlay->setQuickSaveDirectory(good);
        overlay->quickSaveSelection(false);
        QCOMPARE(quick.count(), 0);
        QCOMPARE(completed.count(), 1);
        overlay->setQuickSaveDirectory(directory.path());
        overlay->quickSaveSelection(false);
        QCOMPARE(quick.count(), 1);
        QCOMPARE(completed.count(), 2);
        QCOMPARE(history.count(), 2);
        overlay->close();
        QCOMPARE(unsaved.count(), 1);

        begin();
        overlay->m_scroll = std::make_unique<ui::ScrollCaptureSession>();
        QImage stitched(120, 420, QImage::Format_RGB32);
        stitched.fill(Qt::darkCyan);
        QVERIFY(overlay->m_scroll->stitcher.append(stitched));
        for (const auto &path : {QString(), directory.filePath("bad.unsupported")}) {
            choosePath(path);
            overlay->saveScrollCapture();
            QVERIFY(overlay->m_scroll);
            QCOMPARE(overlay->m_scroll->stitcher.image(), stitched);
            QCOMPARE(completed.count(), 2);
        }
        const auto scrollPath = directory.filePath("scroll.png");
        choosePath(scrollPath);
        overlay->saveScrollCapture();
        QVERIFY(!overlay->m_scroll);
        QCOMPARE(QImage(scrollPath), stitched);
        QCOMPARE(completed.count(), 3);
        QCOMPARE(history.count(), 3);
        QCOMPARE(unsaved.count(), 1);
    }

    void queuedAutoCopyCannotCloseNextCapture()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        core::ConfigStore config(directory.filePath("config.ini"));
        configureTest(config, directory.path());
        config.setValue("capture/exitOnFocus", false);
        ui::PasteManager pastes;
        app::ScreenshotHistoryService history(config);
        app::ScreenshotOutput output(config, pastes);
        app::CaptureController capture(config, history, output, pastes);
        const QRect selection(40, 70, 280, 200);
        capture.start({.autoCopy = true, .selection = selection});
        QVERIFY(capture.overlay());
        capture.overlay()->close();
        capture.start({.selection = selection});
        QVERIFY(capture.overlay());
        QSignalSpy copied(capture.overlay(), &ui::SnipOverlay::screenshotCaptured);
        QCoreApplication::processEvents();
        QCOMPARE(copied.count(), 0);
        QVERIFY(capture.overlay() && capture.overlay()->isVisible());
        capture.overlay()->close();
    }

    void scrollEditorRespectsNoAutoSave()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        core::ConfigStore config(directory.filePath("config.ini"));
        configureTest(config, directory.path());
        config.setValue("capture/autoSave", true);
        config.setValue("capture/includeUnsaved", true);
        config.setValue("output/autoSaveDirectory", directory.path());
        config.setValue("output/fileNamePattern", "annotation.png");
        ui::PasteManager pastes;
        app::ScreenshotHistoryService history(config);
        app::ScreenshotOutput output(config, pastes);
        app::CaptureController capture(config, history, output, pastes);
        for (bool suppress : {true, false}) {
            capture.start({.selection = QRect(40, 70, 280, 200), .noAutoSave = suppress});
            auto *overlay = capture.overlay();
            QVERIFY(overlay);
            QImage image(280, 600, QImage::Format_RGB32);
            image.fill(suppress ? Qt::red : Qt::blue);
            QTimer inspect;
            connect(&inspect, &QTimer::timeout, &inspect, [] {
                for (auto *widget : QApplication::topLevelWidgets())
                    if (auto *dialog = qobject_cast<ui::AnnotationDialog *>(widget); dialog && dialog->isVisible())
                        dialog->accept();
            });
            inspect.start(10);
            overlay->m_scroll = std::make_unique<ui::ScrollCaptureSession>();
            overlay->m_scroll->globalSelection = overlay->globalSelection();
            QVERIFY(overlay->m_scroll->stitcher.append(image));
            QSignalSpy unsaved(overlay, &ui::SnipOverlay::unsavedScreenshotCaptured);
            overlay->editScrollCapture();
            QCOMPARE(unsaved.count(), 0);
            QVERIFY(QThreadPool::globalInstance()->waitForDone(5000));
            QCOMPARE(QFile::exists(directory.filePath("annotation.png")), !suppress);
        }
    }

    void cancelledScrollSessionDropsPendingFrames()
    {
        auto session = std::make_unique<ui::ScrollCaptureSession>();
        session->busy = true;
        session->scheduleManualFrame(-1);
        QVERIFY(session->inputPending);
        QCOMPARE(session->pendingDirection, -1);
        QVERIFY(!session->manualTimer.isActive());
        session->busy = false;
        session->scheduleManualFrame(1);
        QVERIFY(session->manualTimer.isActive());
        bool called = false;
        QTimer::singleShot(0, session.get(), [&] { called = true; });
        session = std::make_unique<ui::ScrollCaptureSession>();
        QCoreApplication::processEvents();
        QVERIFY(!called);
        QVERIFY(!session->manualTimer.isActive());
        QVERIFY(!session->inputPending);
    }

    void scrollEditorAllowsNextCapture()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        core::ConfigStore config(directory.filePath(QStringLiteral("config.ini")));
        configureTest(config, directory.path());
        ui::PasteManager pastes;
        app::ScreenshotHistoryService history(config);
        app::ScreenshotOutput output(config, pastes);
        app::CaptureController capture(config, history, output, pastes);
        const app::CaptureRequest request{.selection = QRect(40, 70, 280, 200)};
        capture.start(request);
        auto *overlay = capture.overlay();
        QVERIFY(overlay);

        // Supply a stitched image without depending on a scrollable desktop window.
        QImage image(280, 1800, QImage::Format_RGB32);
        image.fill(Qt::green);
        overlay->m_scroll = std::make_unique<ui::ScrollCaptureSession>();
        QPointer<ui::ScrollCaptureSession> session(overlay->m_scroll.get());
        overlay->m_scroll->globalSelection = request.selection;
        QVERIFY(overlay->m_scroll->stitcher.append(image));

        bool exposed = false;
        bool correctImage = false;
        QTimer inspect;
        inspect.setSingleShot(true);
        connect(&inspect, &QTimer::timeout, &inspect, [&] {
            for (auto *widget : QApplication::topLevelWidgets())
                if (auto *editor = qobject_cast<ui::AnnotationDialog *>(widget))
                {
                    exposed = !overlay->isVisible() && QTest::qWaitForWindowExposed(editor, 1500);
                    correctImage = editor->resultImage() == image;
                    editor->reject();
                    return;
                }
        });
        inspect.start(0);
        overlay->editScrollCapture();
        QVERIFY(!session);
        QVERIFY(exposed);
        QVERIFY(correctImage);
        QVERIFY(!capture.active());
        capture.start(request);
        QVERIFY(capture.overlay() && capture.overlay()->isVisible());
        capture.overlay()->close();
    }

    void analysisActionsRecordScreenshotHistory()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        core::ConfigStore config(directory.filePath(QStringLiteral("config.ini")));
        configureTest(config, directory.path());
        ui::PasteManager pastes;
        app::ScreenshotHistoryService history(config);
        app::ScreenshotOutput output(config, pastes);
        app::CaptureController capture(config, history, output, pastes);

        const app::CaptureRequest request{.selection = QRect(40, 70, 280, 200)};
        capture.start(request);
        auto *overlay = capture.overlay();
        QVERIFY(overlay);
        auto *ai = overlay->findChild<QToolButton *>(QStringLiteral("AI"));
        QVERIFY(ai);
        QTest::mouseClick(ai, Qt::LeftButton);
        QCOMPARE(history.history().size(), 1);
        overlay->close();
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);

        capture.start(request);
        overlay = capture.overlay();
        QVERIFY(overlay);
        auto *ocr = overlay->findChild<QToolButton *>(QStringLiteral("文字识别"));
        QVERIFY(ocr);
        QTest::mouseClick(ocr, Qt::LeftButton);
        QCOMPARE(history.history().size(), 2);
        overlay->close();
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    }

  private:
    static void runWithHiddenStartup(const QString &testName)
    {
#ifndef Q_OS_WIN
        Q_UNUSED(testName);
        QSKIP("Windows startup window visibility regression.");
#else
        if (QGuiApplication::platformName() != QStringLiteral("windows"))
            QSKIP("Requires the Windows desktop platform.");
        QProcess child;
        child.setCreateProcessArgumentsModifier([](QProcess::CreateProcessArguments *arguments) {
            arguments->startupInfo->dwFlags |= STARTF_USESHOWWINDOW;
            arguments->startupInfo->wShowWindow = SW_HIDE;
        });
        child.start(QCoreApplication::applicationFilePath(),
                    {testName, QStringLiteral("-o"), QStringLiteral("-,txt")});
        QVERIFY(child.waitForStarted());
        QVERIFY(child.waitForFinished(15000));
        const QByteArray output = child.readAllStandardOutput() + child.readAllStandardError();
        QCOMPARE(child.exitStatus(), QProcess::NormalExit);
        QVERIFY2(child.exitCode() == 0, output.constData());
#endif
    }

  private slots:
    void preferencesOpenFromFirstTrayMenu()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        core::ConfigStore config(directory.filePath(QStringLiteral("config.ini")));
        configureTest(config, directory.path());
        platform::SingleInstance instance;
        app::ApplicationController controller(*static_cast<QApplication *>(qApp), config, instance);
        QVERIFY(controller.dispatchArguments({QStringLiteral("show-tray-menu")}, false));
        auto *menu = qobject_cast<QMenu *>(QApplication::activePopupWidget());
        QVERIFY(menu);
        QAction *openPreferences = nullptr;
        for (auto *action : menu->actions())
            if (action->text() == QStringLiteral("首选项…"))
                openPreferences = action;
        QVERIFY(openPreferences);
        QVERIFY(QTest::qWaitForWindowExposed(menu));
        QTest::mouseClick(menu->windowHandle(), Qt::LeftButton, Qt::NoModifier,
                          menu->actionGeometry(openPreferences).center());
        QVERIFY(!menu->isVisible());
        QPointer<ui::PreferencesDialog> preferences;
        for (auto *widget : QApplication::topLevelWidgets())
            if (auto *dialog = dynamic_cast<ui::PreferencesDialog *>(widget))
                preferences = dialog;
        QVERIFY(preferences);
        QVERIFY(QTest::qWaitForWindowExposed(preferences));
        if (QGuiApplication::platformName() == QStringLiteral("windows"))
            QVERIFY(QTest::qWaitForWindowActive(preferences));
        QTest::qWait(100);
        QVERIFY(preferences->isVisible());
        QVERIFY(!QApplication::activeModalWidget());
    }
    void preferencesAllowCaptureWithoutBlockingInput()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        core::ConfigStore config(directory.filePath(QStringLiteral("config.ini")));
        configureTest(config, directory.path());
        config.setValue(QStringLiteral("capture/autoDetectWindow"), false);
        config.setValue(QStringLiteral("capture/autoDetectElements"), false);
        config.setValue(QStringLiteral("capture/soundEnabled"), false);
        platform::SingleInstance instance;
        QPointer<ui::PreferencesDialog> preferences;
        {
            app::ApplicationController controller(*static_cast<QApplication *>(qApp), config, instance);
            // Unwind a regressed exec() instead of hanging the test in its nested loop.
            bool enteredNestedLoop = false;
            QTimer nestedLoopGuard;
            QObject::connect(&nestedLoopGuard, &QTimer::timeout, &nestedLoopGuard, [&] {
                enteredNestedLoop = true;
                for (auto *widget : QApplication::topLevelWidgets())
                    if (auto *dialog = dynamic_cast<ui::PreferencesDialog *>(widget))
                        dialog->close();
            });
            nestedLoopGuard.start(0);
            const bool opened = controller.dispatchArguments({QStringLiteral("open-preferences")}, false);
            nestedLoopGuard.stop();
            QVERIFY(opened);
            QVERIFY2(!enteredNestedLoop, "Preferences must not run a nested modal event loop");
            for (auto *widget : QApplication::topLevelWidgets())
                if (auto *dialog = dynamic_cast<ui::PreferencesDialog *>(widget))
                    preferences = dialog;
            QVERIFY(preferences);
            QVERIFY(preferences->isVisible());
            QCOMPARE(preferences->windowModality(), Qt::NonModal);
            QVERIFY(!QApplication::activeModalWidget());
            auto *border = preferences->findChild<QSpinBox *>(QStringLiteral("captureBorderWidth"));
            QVERIFY(border);
            border->setValue(7);
            QVERIFY(controller.dispatchArguments({QStringLiteral("open-preferences")}, false));
            int visiblePreferences = 0;
            for (auto *widget : QApplication::topLevelWidgets())
                if (dynamic_cast<ui::PreferencesDialog *>(widget) && widget->isVisible())
                    ++visiblePreferences;
            QCOMPARE(visiblePreferences, 1);
            QCOMPARE(border->value(), 7);
            for (int cycle = 0; cycle < 2; ++cycle)
            {
                QVERIFY(controller.dispatchArguments({QStringLiteral("snip")}, false));
                ui::SnipOverlay *overlay = nullptr;
                for (auto *widget : QApplication::topLevelWidgets())
                    if (auto *candidate = qobject_cast<ui::SnipOverlay *>(widget); candidate && candidate->isVisible())
                        overlay = candidate;
                QVERIFY(overlay);
                QVERIFY(!QApplication::activeModalWidget());
                QTest::mousePress(overlay, Qt::LeftButton, Qt::NoModifier, QPoint(40, 40));
                QTest::mouseRelease(overlay, Qt::LeftButton, Qt::NoModifier, QPoint(240, 180));
                QVERIFY(!overlay->captureGeometry().region.isEmpty());
                QTest::keyClick(overlay, Qt::Key_Escape);
                QVERIFY(!overlay->isVisible());
                QVERIFY(preferences->isVisible());
                QCOMPARE(border->value(), 7);
            }
            preferences->close();
            QVERIFY(!preferences->isVisible());
            QCOMPARE(config.value(QStringLiteral("capture/borderWidth")).toInt(), 7);
            QTRY_VERIFY(!preferences);
            QVERIFY(controller.dispatchArguments({QStringLiteral("open-preferences")}, false));
            for (auto *widget : QApplication::topLevelWidgets())
                if (auto *dialog = dynamic_cast<ui::PreferencesDialog *>(widget); dialog && dialog->isVisible())
                    preferences = dialog;
            QVERIFY(preferences);
            QVERIFY(preferences->isVisible());
            QCOMPARE(preferences->findChild<QSpinBox *>(QStringLiteral("captureBorderWidth"))->value(), 7);
            preferences->close();
            QVERIFY(controller.dispatchArguments({QStringLiteral("open-preferences")}, false));
            QVERIFY(!preferences);
            for (auto *widget : QApplication::topLevelWidgets())
                if (auto *dialog = dynamic_cast<ui::PreferencesDialog *>(widget); dialog && dialog->isVisible())
                    preferences = dialog;
            QVERIFY(preferences);
            QCoreApplication::sendPostedEvents(nullptr, QEvent::MetaCall);
            QVERIFY(preferences);
            QVERIFY(preferences->isVisible());
        }
        QVERIFY(!preferences);
    }
    void ownPreferencesElementDetectionRemainsResponsive()
    {
#ifndef Q_OS_WIN
        QSKIP("Windows native accessibility regression.");
#else
        if (QGuiApplication::platformName() != QStringLiteral("windows"))
            QSKIP("Requires the Windows desktop platform.");
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        core::ConfigStore config(directory.filePath(QStringLiteral("config.ini")));
        configureTest(config, directory.path());
        ui::PreferencesDialog preferences(config);
        preferences.setModal(false);
        preferences.show();
        QVERIFY(QTest::qWaitForWindowExposed(&preferences));
        const QRect screen = preferences.screen()->geometry();
        QWidget anchor;
        anchor.setGeometry(screen);
        const QPoint point = preferences.mapToGlobal(QPoint(80, 80)) - screen.topLeft();
        quintptr nativeWindow = 0;
        QElapsedTimer timer;
        timer.start();
        const auto targets = platform::captureTargetHierarchyAt(
            point, screen.size(), anchor.winId(), true, {}, {}, &nativeWindow);
        QVERIFY2(timer.elapsed() < 1000, "Detecting our own preferences must not wait for accessibility RPC");
        QCOMPARE(nativeWindow, quintptr(preferences.winId()));
        QVERIFY(!targets.isEmpty());
        QVERIFY(targets.first().contains(point));
#endif
    }
    void outputTargetsReportIndependentResults()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        core::ConfigStore config(directory.filePath("config.ini"));
        configureTest(config, directory.path());
        config.setValue("output/saveDirectory", directory.path());
        ui::PasteManager pastes;
        app::ScreenshotOutput output(config, pastes);
        QImage image(40, 40, QImage::Format_RGB32);
        image.fill(Qt::red);
        const auto before = pins().size();
        const auto results = output.execute(image, "good.png;bad.unsupported;pin; pin ;no-auto-save");
        QCOMPARE(results.size(), 3);
        QCOMPARE(results.value("bad.unsupported"), ui::OutputResult::Failed);
        QCOMPARE(results.value("good.png"), ui::OutputResult::Success);
        QCOMPARE(results.value("pin"), ui::OutputResult::Success);
        QVERIFY(QFile::exists(directory.filePath("good.png")));
        QCOMPARE(pins().size(), before + 1);
    }

    void fullScreenOutputRunsOnceWithoutExtraPin()
    {
#ifdef Q_OS_MACOS
        QSKIP("A native screen capture requires macOS permission and an interactive session.");
#endif
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        core::ConfigStore config(directory.filePath(QStringLiteral("config.ini")));
        configureTest(config, directory.path());
        config.setValue(QStringLiteral("output/saveDirectory"), directory.path());
        platform::SingleInstance instance;
        {
            app::ApplicationController controller(*static_cast<QApplication *>(qApp), config, instance);
            QVERIFY(controller.dispatchArguments({QStringLiteral("snip"), QStringLiteral("--full-screen"),
                                                  QStringLiteral("--output"),
                                                  QStringLiteral("capture.png;no-auto-save;success")},
                                                 false));
            QVERIFY(pins().isEmpty());
            QVERIFY(QFile::exists(directory.filePath(QStringLiteral("capture.png"))));
            QVERIFY(!QFile::exists(directory.filePath(QStringLiteral("success.png"))));
        }
        core::ScreenshotHistory history;
        history.loadFromDirectory(directory.filePath(QStringLiteral("history")));
        QCOMPARE(history.images().size(), 1);
    }
    void delayedCaptureAndOwnerDestruction()
    {
        QTemporaryDir directory;
        core::ConfigStore config(directory.filePath(QStringLiteral("config.ini")));
        configureTest(config, directory.path());
        ui::PasteManager pastes;
        app::ScreenshotHistoryService history(config);
        app::ScreenshotOutput output(config, pastes);
        {
            app::CaptureController capture(config, history, output, pastes);
            capture.schedule({}, 2000);
            QVERIFY(capture.active());
            QVERIFY(!capture.overlay());
        }
        QCoreApplication::processEvents();
        for (auto *widget : QApplication::topLevelWidgets())
            QVERIFY(!qobject_cast<ui::SnipOverlay *>(widget));
    }
};

QTEST_MAIN(ApplicationControllerTest)
#include "application_controller_test.moc"
