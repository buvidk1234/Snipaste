#include "app/runtime_settings.h"
#include "app/screenshot_output.h"
#include "core/config/config_store.h"
#include "core/paste/paste_state_store.h"
#include "core/recognition/barcode_service.h"
#include "platform/desktop_integration.h"
#include "platform/macos/capture.h"
#include "platform/macos/vision_ocr.h"
#include "platform/speech.h"
#include "platform/windows/selection_monitor.h"
#include "ui/paste/paste_manager.h"
#include "ui/paste/paste_window.h"
#include "ui/preferences/preferences_dialog.h"
#include "ui/snip/scroll_capture_panel.h"
#include "ui/snip/scroll_capture_preview.h"
#include "ui/snip/scroll_capture_session.h"
#include "ui/snip/snip_overlay.h"

#include <QApplication>
#include <QClipboard>
#include <QColorDialog>
#include <QKeySequenceEdit>
#include <QLabel>
#include <QMimeData>
#include <QPainter>
#include <QProcess>
#include <QPushButton>
#include <QRandomGenerator>
#include <QSignalSpy>
#include <QStandardPaths>
#include <QTabWidget>
#include <QTemporaryDir>
#include <QTest>
#include <QThreadPool>
#include <QToolButton>
#import <CoreImage/CoreImage.h>

namespace snipin::ui {

class MacFunctionalTest final : public QObject
{
    Q_OBJECT
private slots:
    void initTestCase()
    {
        QCOMPARE(QGuiApplication::platformName(), QStringLiteral("offscreen"));
        QStandardPaths::setTestModeEnabled(true);
        QApplication::setQuitOnLastWindowClosed(false);
    }

    void simultaneousSavesKeepEveryImage()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        core::ConfigStore config(dir.filePath("test.ini"));
        config.load();
        config.setValue("capture/autoSave", true);
        config.setValue("output/autoSaveDirectory", dir.path());
        config.setValue("output/saveDirectory", dir.path());
        config.setValue("output/quickSaveNotification", false);
        config.setValue("output/fileNamePattern", "同名.png");
        PasteManager pins;
        app::ScreenshotOutput output(config, pins);
        QImage image(100, 48, QImage::Format_RGB32);
        for (int i = 0; i < 20; ++i) {
            image.fill(QColor(i, 50, 200));
            if (i % 2)
                output.autoSave(image);
            else
                QCOMPARE(output.execute(image, "quick-save").value("quick-save"), OutputResult::Success);
        }
        QVERIFY(QThreadPool::globalInstance()->waitForDone(5000));
        QSet<int> seen;
        const auto files = QDir(dir.path()).entryList({"*.png"}, QDir::Files);
        QCOMPARE(files.size(), 20);
        for (const auto &file : files) {
            QImage saved(dir.filePath(file));
            QCOMPARE(saved.size(), image.size());
            seen.insert(saved.pixelColor(0, 0).red());
        }
        QCOMPARE(seen.size(), 20);
    }

    void pinsRespectGroupAndRememberFullScale()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        QImage image(240, 146, QImage::Format_RGB32);
        image.fill(Qt::green);
        PasteManager pins;
        auto *first = pins.createPaste(image);
        first->setClickThrough(true);
        pins.switchGroup(pins.createGroup("B"));
        auto *second = pins.createPaste(image);
        pins.selectAllVisible();
        pins.toggleSolo();
        pins.toggleSolo();
        QVERIFY(!first->isVisible());
        pins.disableClickThroughAll();
        QVERIFY(!first->isVisible());
        QVERIFY(!first->clickThrough());
        second->scaleBy(1.5);
        const auto original = second->scale();
        second->setThumbnailMode(true);
        pins.saveState(dir.path());
        PasteManager restored;
        restored.loadState(dir.path());
        QCOMPARE(restored.windowsInGroup(1).size(), 1);
        auto *pin = restored.windowsInGroup(1).first();
        QVERIFY(pin->thumbnailMode());
        pin->setThumbnailMode(false);
        QCOMPARE(pin->scale(), original);
    }

    void soloThenChangeVisibility_data()
    {
        QTest::addColumn<QString>("action");
        for (const char *action : {"cycle", "switch", "hide", "toggle", "move"})
            QTest::newRow(action) << QString::fromLatin1(action);
    }

    void soloThenChangeVisibility()
    {
        QFETCH(QString, action);
        PasteManager pins;
        QImage image(180, 126, QImage::Format_RGB32);
        image.fill(Qt::green);
        const int group = pins.createGroup("B");
        auto *first = pins.createPaste(image);
        pins.selectAllVisible();
        auto *other = pins.createPaste(image);
        pins.toggleSolo();
        QVERIFY(first->isVisible());
        QVERIFY(other->isSoloHidden());
        if (action == "cycle")
            pins.switchGroup();
        else if (action == "switch")
            pins.switchGroup(group);
        else if (action == "hide")
            pins.hideAll();
        else if (action == "toggle")
            pins.toggleAll();
        else
            pins.moveWindowToGroup(other, group);
        pins.clearSelection();
        QVERIFY(!other->isVisible());
        QVERIFY(!other->isSoloHidden());
        QCOMPARE(first->isVisible(), action == "move");
    }

    void preferencesReachTheActiveTools()
    {
        QTemporaryDir dir;
        core::ConfigStore config(dir.filePath("test.ini"));
        config.load();
        const QColor color(12, 48, 86, 127);
        const QKeySequence sequence("Ctrl+Shift+P");
        {
            PreferencesDialog dialog(config);
            dialog.show();
            auto *tabs = dialog.findChild<QTabWidget *>("controlTabs");
            QVERIFY(tabs);
            auto *print = tabs->widget(1)->findChild<QKeySequenceEdit *>();
            QVERIFY(print);
            print->setKeySequence(sequence);
            auto *button = dialog.findChild<QPushButton *>("pasteShadowColor");
            QVERIFY(button);
            button->click();
            auto *picker = dialog.findChild<QColorDialog *>();
            QVERIFY(picker);
            picker->setCurrentColor(color);
            picker->accept();
            dialog.close();
        }
        core::ConfigStore saved(config.filePath());
        QVERIFY(saved.load());
        QCOMPARE(QColor(saved.value("paste/shadowColor").toString()), color);
        PasteManager pins;
        QImage image(150, 110, QImage::Format_RGB32);
        image.fill(Qt::yellow);
        pins.createPaste(image);
        app::applyPasteSettings(saved, pins);
        pins.createPaste(image);
        pins.saveState(dir.path());
        const auto session = core::PasteStateStore::load(dir.path());
        QVERIFY(session && !session->groups.isEmpty());
        QCOMPARE(session->groups.first().windows.size(), 2);
        for (const auto &pin : session->groups.first().windows)
            QCOMPARE(QColor(pin.options.value("shadowColor").toString()), color);
        QCOMPARE(QKeySequence(saved.value("hotkeys/print").toString()), sequence);
        QVERIFY(platform::parseHotkey("Ctrl+Shift+,").valid);
        QVERIFY(platform::parseHotkey("Ctrl+Shift+/").valid);
        SnipOverlay overlay(QGuiApplication::primaryScreen(), nullptr, true);
        overlay.m_background = QImage(overlay.size(), QImage::Format_RGB32);
        overlay.m_background.fill(Qt::blue);
        overlay.m_selection = QRect(20, 20, 100, 70);
        overlay.m_selectionConfirmed = true;
        overlay.setPrintShortcut(sequence);
        QSignalSpy print(&overlay, &SnipOverlay::printRequested);
        QTest::keyClick(&overlay, Qt::Key_P, Qt::ControlModifier);
        QCOMPARE(print.count(), 0);
        QTest::keyClick(&overlay, Qt::Key_P, Qt::ControlModifier | Qt::ShiftModifier);
        QCOMPARE(print.count(), 1);
    }

    void qrWithoutExternalPrograms()
    {
        auto *filter = [CIFilter filterWithName:@"CIQRCodeGenerator"];
        [filter setValue:[@"snipin-qa" dataUsingEncoding:NSUTF8StringEncoding] forKey:@"inputMessage"];
        CIImage *image = [filter.outputImage imageByApplyingTransform:CGAffineTransformMakeScale(8, 8)];
        auto *context = [CIContext contextWithOptions:@{kCIContextUseSoftwareRenderer: @YES}];
        CGImageRef cg = [context createCGImage:image fromRect:image.extent];
        QVERIFY(cg);
        auto qr = platform::imageFromMacCGImage(cg);
        CGImageRelease(cg);
        QImage white(qr.size() + QSize(80, 80), QImage::Format_RGB32);
        white.fill(Qt::white);
        QVERIFY(!core::BarcodeService::recognize(white).success);
        QPainter(&white).drawImage(40, 40, qr);
        const auto decoded = core::BarcodeService::recognize(white);
        QVERIFY2(decoded.success, qPrintable(decoded.error));
        QCOMPARE(decoded.text, QString("snipin-qa"));
        for (const auto format : {QImage::Format_Grayscale8, QImage::Format_Indexed8, QImage::Format_RGBA8888})
            QCOMPARE(core::BarcodeService::recognize(white.convertToFormat(format)).text, decoded.text);
    }

    void selectionAndWordBoxes()
    {
        platform::SelectionMonitor monitor;
        monitor.start(true, false);
        QVERIFY(monitor.isActive());
        monitor.start(false, true);
        QVERIFY(monitor.isActive());
        monitor.stop();
        QVERIFY(!monitor.isActive());
        QImage image(580, 100, QImage::Format_RGB32);
        image.fill(Qt::white);
        QPainter painter(&image);
        QFont font("Helvetica");
        font.setPixelSize(44);
        painter.setFont(font);
        painter.drawText(25, 65, "Hello world");
        painter.end();
        const auto words = platform::recognizeWithMacVision(image, "en", true);
        QVERIFY2(words.success, qPrintable(words.error));
        QCOMPARE(words.textAt(QPointF(60, 50)), QString("Hello"));
        QCOMPARE(words.textAt(QPointF(190, 50)), QString("world"));
        QVERIFY(words.textAt(QPointF(480, 50)).isEmpty());
    }

    void speechRendersWithoutAudioPlayback()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        for (const QString &dialect : {QStringLiteral("英式"), QStringLiteral("美式"), QString()}) {
            QProcess process;
            QFile file(dir.filePath(dialect + "speech.aiff"));
            platform::startMacSpeech(process, dialect.isEmpty() ? "你好世界" : "Hello world", dialect, file.fileName());
            QVERIFY(process.waitForFinished(6000));
            QCOMPARE(process.exitStatus(), QProcess::NormalExit);
            QCOMPARE(process.exitCode(), 0);
            QVERIFY(file.open(QIODevice::ReadOnly));
            const QByteArray audio = file.readAll();
            QVERIFY(audio.startsWith("FORM"));
            const auto samples = audio.indexOf("SSND");
            QVERIFY(samples > 0);
            const QByteArray data = audio.mid(samples + 16);
            QVERIFY(data.size() - data.count('\0') > 4000);
        }
    }

    void delayedScrollCannotReplaceCompletedOutput()
    {
        std::unique_ptr<SnipOverlay> overlay(SnipOverlay::createPrepared(QGuiApplication::primaryScreen()));
        overlay->m_scroll = std::make_unique<ScrollCaptureSession>();
        auto *panel = new ScrollCapturePanel;
        auto *preview = new ScrollCapturePreview;
        overlay->m_scrollPanel = panel;
        overlay->m_scrollPreview = preview;
        connect(panel, &ScrollCapturePanel::statusChanged, preview, &ScrollCapturePreview::setStatus);
        auto *finish = panel->findChild<QToolButton *>("scrollCaptureFinish");
        QVERIFY(finish);
        overlay->completeScrollCaptureFrame({}, true);
        QVERIFY(!finish->isEnabled());
        QVERIFY(!preview->findChild<QLabel *>("scrollCaptureStatus")->isHidden());
        auto *retry = panel->findChild<QToolButton *>("scrollCaptureCurrent");
        QVERIFY(retry && !retry->isHidden() && retry->isEnabled());
        QSignalSpy retried(panel, &ScrollCapturePanel::captureRequested);
        retry->click();
        QCOMPARE(retried.count(), 1);
        QSignalSpy attempts(panel, &ScrollCapturePanel::finishRequested);
        QTest::keyClick(panel, Qt::Key_Return);
        QCOMPARE(attempts.count(), 0);

        QImage page(320, 300, QImage::Format_RGB32);
        QRandomGenerator random(903);
        for (int y = 0; y < page.height(); ++y) {
            auto *pixels = reinterpret_cast<QRgb *>(page.scanLine(y));
            for (int x = 0; x < page.width(); ++x)
                pixels[x] = random.generate() | 0xff000000u;
        }
        overlay->completeScrollCaptureFrame(page.copy(0, 0, 320, 200), true);
        QVERIFY(finish->isEnabled());
        overlay->m_scroll->busy = true;
        QVERIFY(QMetaObject::invokeMethod(overlay.get(), "scheduleManualScrollCapture",
                                          Qt::QueuedConnection, Q_ARG(int, 1)));
        QCoreApplication::sendPostedEvents(overlay.get(), QEvent::MetaCall);
        QVERIFY(overlay->m_scroll->inputPending);
        overlay->completeScrollCaptureFrame({}, false);
        QVERIFY(overlay->m_scroll->manualTimer.isActive());
        QVERIFY(!finish->isEnabled());
        overlay->finishScrollCapture();
        QVERIFY(overlay->m_scroll);

        auto &s = *overlay->m_scroll;
        s.manualTimer.stop();
        s.inputPending = false;
        overlay->completeScrollCaptureFrame(page.copy(0, 100, 320, 200), true);
        QCOMPARE(preview->imageSize(), page.size());
        QCOMPARE(s.stitcher.image(), page);
        QVERIFY(finish->isEnabled());
        overlay->setClipboardOutputHandled(true);
        connect(overlay.get(), &SnipOverlay::screenshotCaptured, [] {
            QApplication::clipboard()->setText("recognized");
        });
        overlay->finishScrollCapture();
        QCOMPARE(QApplication::clipboard()->text(), QString("recognized"));
        QVERIFY(!overlay->m_scroll);
    }
};

} // namespace snipin::ui

QTEST_MAIN(snipin::ui::MacFunctionalTest)
#include "macos_functional_test.moc"
