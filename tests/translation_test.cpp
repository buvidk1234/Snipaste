#include "app/translation_controller.h"
#include "core/command/command_registry.h"
#include "core/config/config_store.h"
#include "core/recognition/ocr_result.h"
#include "core/translation/wordbook_repository.h"
#include "ui/translation/translation_bubble.h"
#include "ui/translation/translation_popup.h"
#include "platform/windows/selection_monitor.h"
#include "ui/wordbook/wordbook_dialog.h"

#include <QBackingStore>
#include <QClipboard>
#include <QComboBox>
#include <QContextMenuEvent>
#include <QDir>
#include <QFontDatabase>
#include <QMenu>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPushButton>
#include <QSignalSpy>
#include <QSqlQuery>
#include <QTabBar>
#include <QTemporaryDir>
#include <QTest>
#include <QTextEdit>
#include <QTimer>
#include <QToolButton>
#include <QWindow>

#ifdef Q_OS_WIN
#include <windows.h>
#endif

using namespace snipaste;

class TranslationTest : public QObject
{
    Q_OBJECT

    static QString storedTranslation(const QString &path)
    {
        for (const auto &name : QSqlDatabase::connectionNames())
        {
            const auto db = QSqlDatabase::database(name);
            if (db.databaseName() == path)
            {
                QSqlQuery query(db);
                if (query.exec("SELECT translation FROM entries") && query.next())
                    return query.value(0).toString();
            }
        }
        return "missing row";
    }

  private slots:
    void initTestCase()
    {
#ifdef Q_OS_WIN
        QFontDatabase::addApplicationFont(QDir(qEnvironmentVariable("WINDIR")).filePath("Fonts/segoeui.ttf"));
        const int font = QFontDatabase::addApplicationFont(
            QDir(qEnvironmentVariable("WINDIR")).filePath("Fonts/msyh.ttc"));
        if (font >= 0)
            QApplication::setFont(QFont(QFontDatabase::applicationFontFamilies(font).first(), 9));
#endif
    }

    void sqliteKeepsUniqueEntries()
    {
        QTemporaryDir dir;
        const QString path = dir.filePath("translation.sqlite3");
        {
            core::WordbookRepository repo(path);
            QVERIFY(repo.readable());
            QVERIFY(repo.entries().isEmpty());
            QVERIFY(repo.upsert({{}, "Look up", "查找", "en", "zh-Hans"}));
            QCOMPARE(repo.entries().size(), 1);
            const auto entry = repo.entries().first();
            QCOMPARE(entry.kind, "word");
            QVERIFY(repo.upsert({{}, "look   UP", "查阅", "en", "zh-Hans"}));
            QCOMPARE(repo.entries().size(), 1);
            QCOMPARE(repo.entries().first().id, entry.id);
            QCOMPARE(repo.entries().first().createdAt, entry.createdAt);
            QVERIFY(repo.remove({entry.id}));
        }
        core::WordbookRepository reopened(path);
        QVERIFY(reopened.readable());
        QVERIFY(reopened.entries().isEmpty());
    }

    void saveCompleteDictionaryEntry()
    {
        QTemporaryDir dir;
        const auto path = dir.filePath("translation.sqlite3");
        core::WordbookEntry entry{{}, "capture", "捕获", "en", "zh-Hans"};
        entry.pronunciations = {{"美式", "/ˈkæptʃər/"}};
        entry.definitions = {{"v", "捕获，记录"}};
        {
            core::WordbookRepository repo(path);
            QVERIFY(repo.upsert(entry));
        }
        core::WordbookRepository repo(path);
        const auto entries = repo.entries();
        QCOMPARE(entries.size(), 1);
        QCOMPARE(storedTranslation(path), "");
        QCOMPARE(entries.first().translatedText, "v. 捕获，记录");
        QCOMPARE(entries.first().definitions.size(), 1);
        QCOMPARE(entries.first().definitions.first().text, "捕获，记录");
        QCOMPARE(entries.first().pronunciations.size(), 1);
        QCOMPARE(entries.first().pronunciations.first().dialect, "美式");
        QVERIFY(repo.remove({entries.first().id}));
        QVERIFY(repo.entries().isEmpty());
        QVERIFY(repo.upsert({{}, "capture", "新译文", "en", "zh-Hans"}));
        QVERIFY(repo.restore(entries));
        QCOMPARE(repo.entries().size(), 1);
        QCOMPARE(repo.entries().first().translatedText, "新译文");
    }

    void selectionOnlyUsesThePointedWordOrDraggedLine()
    {
        core::OcrResult result;
        result.text = "first line\nexample translation";
        result.boxes = {{{0, 0, 65, 12}, 0, 5, 0}, {{0, 22, 53, 12}, 11, 7, 1},
                        {{61, 22, 90, 12}, 19, 11, 1}};
        QCOMPARE(result.textAt({80, 28}), "translation");
        QCOMPARE(result.textAt({59, 28}, 93), "translation");
        QCOMPARE(result.textAt({0, 28}, 150), "example translation");
        QVERIFY(result.textAt({58, 28}).isEmpty());
        QVERIFY(result.textAt({50, 45}, 100).isEmpty());
    }

    void tableDragExcludesOtherCellsAndJoinsChineseOcrCharacters()
    {
        core::OcrResult result;
        result.text = "常 规 翻 译   AI search";
        result.boxes = {{{191, 22, 30, 32}, 0, 1, 0}, {{221, 23, 32, 32}, 2, 1, 0},
                        {{253, 23, 31, 31}, 4, 1, 0}, {{284, 23, 31, 30}, 6, 1, 0},
                        {{440, 22, 30, 32}, 10, 2, 0}, {{480, 22, 90, 32}, 13, 6, 0}};
        QCOMPARE(result.textAt({192, 36}, 122), "常规翻译");
        QCOMPARE(result.textAt({252, 36}, 62), "翻译");
        QCOMPARE(result.textAt({438, 36}, 138), "AI search");
        QVERIFY(result.textAt({320, 36}, 110).isEmpty());
    }

    void wordbookWindowControls()
    {
        QTemporaryDir dir;
        core::WordbookRepository repo(dir.filePath("translation.sqlite3"));
        ui::WordbookDialog book(repo);
        QVERIFY(book.windowFlags().testFlag(Qt::WindowMinMaxButtonsHint));
        QVERIFY(book.windowFlags().testFlag(Qt::WindowCloseButtonHint));
        book.showNormal();
        QCoreApplication::processEvents();
        auto *pin = book.findChild<QToolButton *>("wordbookPin");
        QVERIFY(pin && pin->isVisible() && !pin->isChecked());
        const auto isTopmost = [&book] {
#ifdef Q_OS_WIN
            if (QGuiApplication::platformName() == "windows")
                return (GetWindowLongPtr(reinterpret_cast<HWND>(book.winId()), GWL_EXSTYLE) & WS_EX_TOPMOST) != 0;
#endif
            return book.windowHandle()->flags().testFlag(Qt::WindowStaysOnTopHint);
        };
        QVERIFY(!isTopmost());
        QSignalSpy visibility(book.windowHandle(), &QWindow::visibleChanged);
        const QRect geometry = book.geometry();
        pin->click();
        QVERIFY(pin->isChecked() && book.isVisible());
        QVERIFY(isTopmost());
        QCOMPARE(visibility.count(), 0);
        QCOMPARE(book.geometry(), geometry);
        book.showMaximized();
        QVERIFY(book.isMaximized());
        pin->click();
        QVERIFY(!pin->isChecked() && book.isVisible());
        QVERIFY(!isTopmost());
        QCOMPARE(visibility.count(), 0);
        QVERIFY(book.isMaximized());
        book.showMinimized();
        QVERIFY(book.isMinimized());
        book.showNormal();
        QVERIFY(!book.isMinimized() && !book.isMaximized());
    }

    void expandedWordbookCardHasContinuousEdges()
    {
        QTemporaryDir dir;
        core::WordbookRepository repo(dir.filePath("translation.sqlite3"));
        core::WordbookEntry entry{{}, "package", "包裹", "en", "zh-Hans"};
        entry.pronunciations = {{"英式", "/ˈpækɪdʒ/"}, {"美式", "/ˈpækɪdʒ/"}};
        entry.definitions = {{"n", "包裹；包装盒；一整套建议或服务；套餐；软件包"},
                             {"v", "打包；包装；将多项产品或服务组合销售"}};
        QVERIFY(repo.upsert(entry));
        ui::WordbookDialog book(repo);
        book.show();
        auto *list = book.findChild<QListWidget *>();
        QVERIFY(list && list->count() == 2);
        list->itemClicked(list->item(1));
        auto *panel = list->itemWidget(list->item(2));
        QVERIFY(panel);
        const auto checkCard = [&] {
            QCoreApplication::processEvents();
            const QRect header = list->visualItemRect(list->item(1));
            const QRect detail = list->visualItemRect(list->item(2));
            QTRY_COMPARE_WITH_TIMEOUT(panel->geometry(), detail, 500);
            QCOMPARE(header.left(), detail.left());
            QCOMPARE(header.right(), detail.right());
            QCOMPARE(header.bottom() + 1, detail.top());
            const auto image = list->viewport()->grab().toImage();
            const qreal scale = image.devicePixelRatio();
            const auto pixel = [&](int x, int y) {
                return image.pixelColor(qFloor((x + 0.5) * scale), qFloor((y + 0.5) * scale));
            };
            const auto background = pixel(header.left() + 2, header.center().y());
            QVERIFY(background != QColor(Qt::white));
            for (int x : {header.left() + 1, header.right() - 1})
                for (int y = header.bottom() - 3; y <= detail.top() + 3; ++y)
                    QCOMPARE(pixel(x, y), background);
        };
        checkCard();
        const auto path = qEnvironmentVariable("SNIPASTE_TEST_ARTIFACTS");
        if (!path.isEmpty() && QDir().mkpath(path))
            book.grab().save(QDir(path).filePath("wordbook-package.png"));
        auto *explain = panel->findChild<QPushButton *>("wordbookExplain");
        QVERIFY(explain);
        explain->click();
        book.setExplanation("package 在软件开发中通常指可安装、分发的软件包。");
        book.resize(560, 500);
        auto *pin = book.findChild<QToolButton *>("wordbookPin");
        QVERIFY(pin);
        pin->click();
        QCOMPARE(list->itemWidget(list->item(2)), panel);
        checkCard();
        if (!path.isEmpty())
            QVERIFY(book.grab().save(QDir(path).filePath("wordbook-pinned.png")));
    }

    void wordbookPronunciations()
    {
        QTemporaryDir dir;
        core::WordbookRepository repo(dir.filePath("translation.sqlite3"));
        core::WordbookEntry entry{{}, "target", "目标", "en", "zh-Hans"};
        entry.pronunciations = {{"英式", "/ˈtɑːɡɪt; ˈtɑːɡət; ˈtɑːɡɪt; ˈtɑːɡət/"}, {"美式", "/ˈtɑːrɡɪt; ˈtɑːrɡət/"}};
        QVERIFY(repo.upsert(entry));
        ui::WordbookDialog book(repo);
        book.show();
        auto *list = book.findChild<QListWidget *>();
        QVERIFY(list && list->count() == 2);
        list->itemClicked(list->item(1));
        auto *panel = list->itemWidget(list->item(2));
        QVERIFY(panel);
        const auto labels = panel->findChildren<QLabel *>("translationPronunciation");
        const auto buttons = panel->findChildren<QToolButton *>("pronunciationSpeak");
        QCOMPARE(labels.size(), 2);
        QCOMPARE(buttons.size(), 2);
        for (int i = 0; i < 2; ++i)
        {
            QVERIFY(labels[i]->text().contains(entry.pronunciations[i].text));
            QVERIFY(buttons[i]->toolTip().contains(entry.pronunciations[i].dialect));
            QVERIFY(!buttons[i]->icon().isNull() && buttons[i]->text().isEmpty());
        }
        const auto pos = [panel](QWidget *widget) { return widget->mapTo(panel, QPoint()); };
        QTRY_COMPARE(pos(buttons[0]).y(), pos(buttons[1]).y());
        QTRY_VERIFY(pos(buttons[0]).x() + buttons[0]->width() < pos(labels[1]).x());
        const int initial = list->item(2)->sizeHint().height();
        book.resize(450, 500);
        QTRY_VERIFY(pos(buttons[0]).y() + buttons[0]->height() <= pos(buttons[1]).y());
        QVERIFY(list->item(2)->sizeHint().height() > initial);
        book.resize(800, 500);
        QTRY_COMPARE(list->item(2)->sizeHint().height(), initial);
    }

    void wordbookDictionaryAndContextMenu()
    {
        QTemporaryDir dir;
        core::WordbookRepository repo(dir.filePath("translation.sqlite3"));
        core::WordbookEntry entry{{}, "efficient", "高效的", "en", "zh-Hans"};
        entry.pronunciations = {{"英式", "/ɪˈfɪʃənt/"}, {"美式", "/ɪˈfɪʃənt/"}};
        entry.definitions = {{"adj", "生效的，效率高的；（人）有能力的，能胜任的"}};
        QVERIFY(repo.upsert(entry));
        ui::WordbookDialog book(repo);
        book.show();
        auto *list = book.findChild<QListWidget *>();
        QVERIFY(list && list->count() == 2);
        list->itemClicked(list->item(1));
        QCoreApplication::processEvents();
        auto *detail = list->itemWidget(list->item(2));
        QVERIFY(detail);
        auto *text = detail->findChild<QTextEdit *>("wordbookDetail");
        QVERIFY(text);
        QCOMPARE(text->toPlainText().simplified(), "adj. 生效的，效率高的；（人）有能力的，能胜任的");
        const QString expected = "adj. 生效的，效率高的；（人）有能力的，能胜任的";
        QCOMPARE(storedTranslation(dir.filePath("translation.sqlite3")), "");
        QCOMPARE(repo.entries().first().translatedText, expected);
        auto *copy = detail->findChild<QToolButton *>("wordbookCopy");
        QVERIFY(copy && !copy->icon().isNull());
        QCOMPARE(copy->toolTip(), "复制释义");
        text->setFocus();
        QTest::keySequence(text, QKeySequence::SelectAll);
        QCOMPARE(text->textCursor().selectedText().simplified(), expected);
        const QPoint pos(10, 10);
        QContextMenuEvent event(QContextMenuEvent::Mouse, pos, text->viewport()->mapToGlobal(pos));
        QApplication::sendEvent(text->viewport(), &event);
        auto *menu = qobject_cast<QMenu *>(QApplication::activePopupWidget());
        QVERIFY(menu);
        QCOMPARE(menu->actions().size(), 1);
        QVERIFY(menu->actions().first()->isEnabled());
        const auto path = qEnvironmentVariable("SNIPASTE_TEST_ARTIFACTS");
        if (!path.isEmpty() && QDir().mkpath(path))
            menu->grab().save(QDir(path).filePath("wordbook-menu.png"));
        menu->close();
        text->moveCursor(QTextCursor::Start);
        if (!path.isEmpty())
            book.grab().save(QDir(path).filePath("wordbook-efficient.png"));
        if (QApplication::platformName() == "offscreen")
        {
            copy->click();
            QCOMPARE(QApplication::clipboard()->text(), expected);
        }

        entry.definitions = {{"adjective", "working well without wasting time"}};
        QVERIFY(repo.upsert(entry));
        list->itemClicked(list->item(1));
        auto *updated = list->itemWidget(list->item(2))->findChild<QTextEdit *>("wordbookDetail");
        QVERIFY(updated && updated->toPlainText().contains("高效的"));
        QVERIFY(updated->toPlainText().contains("working well"));
        QCOMPARE(storedTranslation(dir.filePath("translation.sqlite3")), "高效的");
        entry.definitions.clear();
        QVERIFY(repo.upsert(entry));
        QCOMPARE(repo.entries().first().translatedText, "高效的");
        QCOMPARE(storedTranslation(dir.filePath("translation.sqlite3")), "高效的");
    }

    void wordbookReleasesSurfaceOnClose()
    {
        QTemporaryDir dir;
        core::WordbookRepository repo(dir.filePath("translation.sqlite3"));
        ui::WordbookDialog book(repo);
        book.show();
        QVERIFY(QTest::qWaitForWindowExposed(&book));
        const QSize size = book.size();
        QTRY_COMPARE(book.backingStore()->size(), size);
        book.close();
        QCOMPARE(book.backingStore()->size(), QSize(1, 1));
        book.show();
        QVERIFY(QTest::qWaitForWindowExposed(&book));
        QCOMPARE(book.size(), size);
        QTRY_COMPARE(book.backingStore()->size(), size);
    }

    void popupReleasesOnlyItsOwnSurface()
    {
        QTemporaryDir dir;
        core::WordbookRepository repo(dir.filePath("translation.sqlite3"));
        ui::TranslationPopup popup(repo);
        for (int i = 0; i < 2; ++i)
        {
            popup.showTranslation("test", "测试", "en", "zh", QPoint(100, 100));
            for (auto *widget : QApplication::topLevelWidgets())
                if (auto *button = qobject_cast<QToolButton *>(widget); button && button->toolTip() == "打开翻译")
                    button->click();
            QVERIFY(popup.cardVisible());
            QVERIFY(QTest::qWaitForWindowExposed(&popup));
            QTRY_COMPARE(popup.backingStore()->size(), popup.size());
            popup.hide();
            QCOMPARE(popup.backingStore()->size(), QSize(1, 1));
        }

        QWidget overlay;
        ui::TranslationPopup embedded(repo, &overlay);
        overlay.show();
        QVERIFY(QTest::qWaitForWindowExposed(&overlay));
        embedded.showScreenshot(QRect(20, 20, 100, 50));
        embedded.hide();
        QCOMPARE(overlay.backingStore()->size(), overlay.size());
    }

    void hiddenWordbookDefersReload()
    {
        QTemporaryDir dir;
        core::WordbookRepository repo(dir.filePath("translation.sqlite3"));
        QVERIFY(repo.upsert({{}, "capture", "捕获"}));
        ui::WordbookDialog book(repo);
        book.show();
        auto *list = book.findChild<QListWidget *>();
        QVERIFY(list && list->count() == 2);
        auto *release = book.findChild<QTimer *>("releaseWordbookEntries");
        QVERIFY(release && release->isSingleShot());
        QCOMPARE(release->interval(), 30000);
        book.close();
        QVERIFY(release->isActive());
        QVERIFY(repo.upsert({{}, "target", "目标"}));
        QCOMPARE(list->count(), 2);
        book.show();
        QVERIFY(!release->isActive());
        QCOMPARE(list->count(), 3);
        book.close();
        release->start(1);
        QTRY_COMPARE(list->count(), 0);
        book.show();
        QCOMPARE(list->count(), 3);
        list->itemClicked(list->item(1));
        QVERIFY(list->itemWidget(list->item(2)));
    }

    void wordbookInteractions()
    {
        QTemporaryDir dir;
        core::WordbookRepository repo(dir.filePath("translation.sqlite3"));
        ui::WordbookDialog book(repo);
        book.show();
        book.hide();
        auto *list = book.findChild<QListWidget *>();
        auto *search = book.findChild<QLineEdit *>();
        auto *sort = book.findChild<QComboBox *>();
        auto *tabs = book.findChild<QTabBar *>();
        QVERIFY(list && search && sort && tabs);
        const auto button = [&book](const QString &label) -> QPushButton * {
            for (auto *b : book.findChildren<QPushButton *>())
                if (b->text() == label)
                    return b;
            return nullptr;
        };
        QVERIFY(repo.upsert({{}, "capture", "捕获"}));
        QVERIFY(repo.upsert({{}, "resolve", "解决"}));
        QVERIFY(repo.upsert({{}, "look up", "查找"}));
        QVERIFY(repo.upsert({{}, "This is a sentence.", "这是一个句子。"}));
        book.show();
        QCOMPARE(list->count(), 4);
        search->setText("解");
        QCOMPARE(list->count(), 2);
        search->setText("CAP");
        QCOMPARE(list->item(1)->text(), "capture");
        search->clear();
        sort->setCurrentIndex(2);
        QCOMPARE(list->count(), 3);
        const auto click = [list](int row) {
            QTest::mouseClick(list->viewport(), Qt::LeftButton, Qt::NoModifier,
                              list->visualItemRect(list->item(row)).center());
        };
        click(0);
        QCOMPARE(list->count(), 4);
        QVERIFY(button("管理") && button("管理")->isVisible());
        auto *speak = list->itemWidget(list->item(1))->findChild<QToolButton *>("wordbookSpeak");
        QVERIFY(speak && !speak->icon().isNull() && speak->text().isEmpty());
        click(0);
        QCOMPARE(list->count(), 3);
        button("管理")->click();
        click(0);
        click(2);
        QCOMPARE(list->item(0)->checkState(), Qt::Checked);
        QCOMPARE(list->item(2)->checkState(), Qt::Checked);
        QVERIFY(button("删除"));
        button("删除")->click();
        QCOMPARE(repo.entries().size(), 2);
        QCOMPARE(list->count(), 1);
        QCOMPARE(list->item(0)->text(), "look up");
        QVERIFY(button("撤销"));
        button("撤销")->click();
        QCOMPARE(list->count(), 3);
        search->setText("解决");
        button("管理")->click();
        QVERIFY(button("全选"));
        button("全选")->click();
        button("删除")->click();
        QCOMPARE(repo.entries().size(), 3);
        QCOMPARE(list->count(), 0);
        button("撤销")->click();
        QCOMPARE(list->count(), 1);
        tabs->setCurrentIndex(1);
        QCOMPARE(list->count(), 1);
        QCOMPARE(list->item(0)->text(), "This is a sentence.");
    }

    void languagesAndYoudaoDirection()
    {
        QCOMPARE(core::translationTarget("你好", {}, "zh-en"), "en");
        QCOMPARE(core::translationTarget("example", {}, "zh-en"), "zh-Hans");
        QCOMPARE(core::translationTarget("你好", {}, "ja"), "ja");
        const auto result = core::makeTranslationProvider("youdao")->translate("word", "en", "ja");
        QVERIFY(!result.success && result.error.contains("中英互译"));
    }

    void youdaoReturnsOneCompleteResult()
    {
        const auto word = core::parseYoudaoResponse("{"
            "\"simple\":{\"word\":[{\"ukphone\":\"uk\",\"usphone\":\"us\"}]},"
            "\"ec\":{\"word\":[{\"trs\":[{\"tr\":[{\"l\":{\"i\":[\"adj. 更大的\"]}}]}]}]},"
            "\"fanyi\":{\"type\":\"en2zh-CHS\",\"tran\":\"更大\"}"
            "}", "zh-Hans");
        QVERIFY(word.success);
        QCOMPARE(word.translatedText, "adj. 更大的");
        QCOMPARE(word.pronunciations.size(), 2);
        QCOMPARE(word.definitions.size(), 1);
        QCOMPARE(word.definitions.first().partOfSpeech, "adj");

        const auto phrase = core::parseYoudaoResponse("{"
            "\"ce\":{\"word\":[{\"trs\":[{\"tr\":[{\"l\":{\"i\":[{\"#text\":\"artificial\"},\" \",{\"#text\":\"intelligence\"}]}}]}]}]}"
            "}", "en");
        QCOMPARE(phrase.translatedText, "artificial intelligence");
        const auto sentence = "{\"fanyi\":{\"type\":\"en2zh-CHS\",\"tran\":\"门开了。\"}}";
        QCOMPARE(core::parseYoudaoResponse(sentence, "zh-Hans").translatedText, "门开了。");
        QVERIFY(!core::parseYoudaoResponse(sentence, "en").success);
        QVERIFY(!core::parseYoudaoResponse("{}", "zh-Hans").success);
    }

    void failedWriteDoesNotChangeEntries()
    {
        QTemporaryDir dir;
        core::WordbookRepository repo(dir.path());
        QVERIFY(!repo.upsert({{}, "capture", "捕获"}));
        QVERIFY(repo.entries().isEmpty());
    }

    void failedBatchDeleteIsAtomic()
    {
        QTemporaryDir dir;
        const auto path = dir.filePath("translation.sqlite3");
        core::WordbookRepository repo(path);
        QVERIFY(repo.upsert({{}, "capture", "捕获"}));
        QVERIFY(repo.upsert({{}, "light", "光"}));
        const auto original = repo.entries();
        {
            auto db = QSqlDatabase::addDatabase("QSQLITE", "wordbook-test");
            db.setDatabaseName(path);
            QVERIFY(db.open());
            QSqlQuery query(db);
            QVERIFY(query.exec("CREATE TRIGGER keep_last BEFORE DELETE ON entries "
                               "WHEN (SELECT COUNT(*) FROM entries) = 1 "
                               "BEGIN SELECT RAISE(ABORT, 'test failure'); END"));
        }
        QSqlDatabase::removeDatabase("wordbook-test");
        QSignalSpy changed(&repo, &core::WordbookRepository::changed);
        QVERIFY(!repo.remove({original.first().id, original.last().id}));
        QCOMPARE(changed.size(), 0);
        QCOMPARE(repo.entries().size(), 2);
    }

    void phrasesAndSentences()
    {
        QTemporaryDir dir;
        core::WordbookRepository repo(dir.filePath("translation.sqlite3"));
        for (const QString &text : {"look up", "state-of-the-art", "don't"})
        {
            QVERIFY(repo.upsert({{}, text, "示例"}));
            QCOMPARE(repo.entries().first().kind, "word");
        }
        for (const QString &text : {"今天我们去看电影", "I like it.", "The light changes every single minute"})
        {
            QVERIFY(repo.upsert({{}, text, "示例"}));
            QCOMPARE(repo.entries().first().kind, "sentence");
        }
    }

    void imageSelectionDoesNotOfferTextTranslation()
    {
        QTemporaryDir dir;
        core::ConfigStore config(dir.filePath("config.ini"));
        config.setValue("translation/enabled", true);
        config.setValue("translation/selection", false); // Inject selections without installing a global hook.
        core::CommandRegistry commands;
        app::TranslationController controller(config, commands);
        controller.applySettings();
        auto *monitor = controller.findChild<platform::SelectionMonitor *>();
        QVERIFY(monitor);
        const auto bubble = []() -> QToolButton * {
            for (auto *widget : QApplication::topLevelWidgets())
                if (auto *button = qobject_cast<QToolButton *>(widget);
                    button && button->isVisible() && button->toolTip() == "打开翻译")
                    return button;
            return nullptr;
        };
        monitor->selectionCaptured(QStringLiteral("\uFFFC"), {100, 100}, false, {});
        QVERIFY(!bubble());
        monitor->selectionCaptured(QStringLiteral("\u200B\uFFFC \uFFFC\uFEFF"), {100, 100}, false, {});
        QVERIFY(!bubble());
        monitor->selectionCaptured(QStringLiteral("one\uFFFCtwo"), {100, 100}, false, {});
        auto *button = bubble();
        QVERIFY(button);
        ui::TranslationPopup *popup = nullptr;
        for (auto *widget : QApplication::topLevelWidgets())
            if (auto *candidate = qobject_cast<ui::TranslationPopup *>(widget))
                popup = candidate;
        QVERIFY(popup);
        disconnect(popup, nullptr, &controller, nullptr);
        QSignalSpy requests(popup, &ui::TranslationPopup::translationRequested);
        button->click();
        QCOMPARE(requests.count(), 1);
        QCOMPARE(requests.first().first().toString(), "one two");
        QCOMPARE(requests.first().last().toString(), "youdao");
    }

    void outsideClickDismissesOnlyBubbleWhenPinned()
    {
        QTemporaryDir dir;
        core::ConfigStore config(dir.filePath("config.ini"));
        config.setValue("translation/enabled", true);
        config.setValue("translation/selection", false);
        config.setValue("translation/bubbleAnimated", false);
        core::CommandRegistry commands;
        app::TranslationController controller(config, commands);
        controller.applySettings();
        auto *monitor = controller.findChild<platform::SelectionMonitor *>();
        QVERIFY(monitor);
        monitor->selectionCaptured("run", {100, 100}, false, {});
        ui::TranslationPopup *popup = nullptr;
        QToolButton *bubble = nullptr;
        for (auto *widget : QApplication::topLevelWidgets())
        {
            if (auto *view = qobject_cast<ui::TranslationPopup *>(widget))
                popup = view;
            if (auto *button = qobject_cast<QToolButton *>(widget); button && button->toolTip() == "打开翻译")
                bubble = button;
        }
        QVERIFY(popup && bubble);
        disconnect(popup, &ui::TranslationPopup::translationRequested, &controller, nullptr);
        bubble->click();
        auto *pin = popup->findChild<QToolButton *>("translationPin");
        QVERIFY(pin);
        pin->click();
        monitor->mousePressed(popup->frameGeometry().center());
        monitor->mousePressed(bubble->frameGeometry().center());
        QVERIFY(bubble->isVisible());
        monitor->mousePressed({0, 0});
        QVERIFY(!bubble->isVisible());
        QVERIFY(popup->isPinned() && popup->cardVisible());

        pin->click();
        monitor->mousePressed({0, 0});
        QVERIFY(!popup->isVisible());
        monitor->selectionCaptured("next", {100, 100}, false, {});
        QVERIFY(bubble->isVisible());
        bubble->click();
        monitor->mousePressed({0, 0});
        QVERIFY(!popup->isVisible() && !bubble->isVisible());
    }

    void selectionPopupIsReusedUntilBothTriggersAreDisabled()
    {
        QTemporaryDir dir;
        core::ConfigStore config(dir.filePath("config.ini"));
        core::CommandRegistry commands;
        app::TranslationController controller(config, commands);
        auto *monitor = controller.findChild<platform::SelectionMonitor *>();
        QVERIFY(monitor);
        const auto popup = []() -> ui::TranslationPopup * {
            for (auto *widget : QApplication::topLevelWidgets())
                if (auto *view = qobject_cast<ui::TranslationPopup *>(widget))
                    return view;
            return nullptr;
        };
        config.setValue("translation/enabled", true);
        controller.applySettings();
        monitor->stop(); // Inject selections directly without listening to desktop input.
        QVERIFY(!popup());
        monitor->selectionCaptured("first", {100, 100}, false, {});
        QPointer<ui::TranslationPopup> first = popup();
        QVERIFY(first);
        QPointer<QToolButton> bubble;
        for (auto *widget : QApplication::topLevelWidgets())
            if (auto *button = qobject_cast<QToolButton *>(widget); button && button->toolTip() == "打开翻译")
                bubble = button;
        QVERIFY(bubble);
        first->hide();
        config.setValue("translation/selection", false);
        config.setValue("translation/hover", true);
        controller.applySettings();
        monitor->stop();
        monitor->selectionCaptured("second", {100, 100}, true, {});
        QVERIFY(first && first->isVisible());
        QVERIFY(bubble && bubble->isVisible());

        config.setValue("translation/hover", false);
        controller.applySettings();
        QVERIFY(first.isNull());
        QVERIFY(bubble.isNull());
        config.setValue("translation/selection", true);
        controller.applySettings();
        monitor->stop();
        QVERIFY(!popup());
        monitor->selectionCaptured("third", {100, 100}, false, {});
        QVERIFY(popup() && popup()->isVisible());
        popup()->hide();
        config.setValue("translation/enabled", false);
        controller.applySettings();
        QVERIFY(!popup());
    }

    void bubbleStyleDefaultsToDot()
    {
        QTemporaryDir dir;
        core::ConfigStore config(dir.filePath("config.ini"));
        QCOMPARE(ui::BubbleOptions::load(config).style, "dot");
        config.setValue("translation/bubbleStyle", "sparkle");
        QCOMPARE(ui::BubbleOptions::load(config).style, "dot");
        for (const QString &style : {"snowflake", "ghost"})
        {
            config.setValue("translation/bubbleStyle", style);
            QCOMPARE(ui::BubbleOptions::load(config).style, style);
        }
    }

    void bubbleStylesKeepHitAreaAndRespondWithoutAnimation()
    {
        ui::TranslationBubble bubble;
        bubble.move(100, 100);
        QList<QImage> styles;
        for (const QString &style : {"dot", "snowflake", "ghost"})
        {
            bubble.setOptions({style, 0, false, false});
            bubble.show();
            QCOMPARE(bubble.size(), QSize(24, 24));
            const auto smallIcon = bubble.grab().toImage();
            QVERIFY(!styles.contains(smallIcon));
            styles.append(smallIcon);
            bubble.dismiss();
            QVERIFY(!bubble.isVisible());
            bubble.setOptions({style, 2, false, false});
            bubble.show();
            QCOMPARE(bubble.size(), QSize(24, 24));
            const auto largeIcon = bubble.grab().toImage();
            QVERIFY(largeIcon != smallIcon);
            bubble.startReading();
            QVERIFY(bubble.grab().toImage() != largeIcon);
            bubble.finishReading(true);
            QCOMPARE(bubble.grab().toImage(), largeIcon);
            bubble.startReading();
            bubble.finishReading(false);
            QVERIFY(bubble.isVisible());
            QVERIFY(bubble.grab().toImage() != largeIcon);
            bubble.dismiss();
        }
    }

    void bubbleDimsAndCancelsAnUnfinishedExit()
    {
        ui::TranslationBubble bubble;
        bubble.move(150, 150);
        bubble.show();
        QTest::qWait(250);
        const auto ready = bubble.grab().toImage();
        QTRY_VERIFY_WITH_TIMEOUT(bubble.grab().toImage() != ready, 2200);
        QEnterEvent enter({12, 12}, {12, 12}, bubble.mapToGlobal(QPoint(12, 12)));
        QApplication::sendEvent(&bubble, &enter);
        QTest::qWait(220);
        QVERIFY(bubble.grab().toImage() != ready);
        bubble.dismiss();
        bubble.hide();
        bubble.show();
        QTest::qWait(250);
        QVERIFY(bubble.isVisible());
        QCOMPARE(bubble.grab().toImage(), ready);
    }

    void selectionCopyWaitsForBubbleAndUsesTheExactText()
    {
        QTemporaryDir dir;
        core::WordbookRepository repo(dir.filePath("translation.sqlite3"));
        ui::TranslationPopup popup(repo);
        QSignalSpy requests(&popup, &ui::TranslationPopup::translationRequested);
        popup.setProvider("google");
        popup.showPending({}, {}, "zh-Hans", {100, 100});
        QVERIFY(!popup.findChild<QWidget *>("translationCard"));
        QVERIFY(requests.isEmpty());
        QToolButton *bubble = nullptr;
        for (auto *widget : QApplication::topLevelWidgets())
            if (auto *button = qobject_cast<QToolButton *>(widget);
                button && button->isVisible() && button->toolTip() == "复制所选文字并翻译")
                bubble = button;
        QVERIFY(bubble);
        QEnterEvent enter({12, 12}, {12, 12}, bubble->mapToGlobal(QPoint(12, 12)));
        QApplication::sendEvent(bubble, &enter);
        QTRY_COMPARE(requests.count(), 1);
        QVERIFY(!popup.cardVisible());
        popup.setSourceText(QStringLiteral(""));
        QVERIFY(bubble->isVisible());
        QVERIFY(!popup.cardVisible());
        requests.clear();
        QApplication::sendEvent(bubble, &enter);
        QTest::qWait(200);
        QVERIFY(requests.isEmpty()); // Only a click should retry an empty copy.
        const QPoint selectionPosition = bubble->pos();
        bubble->click();
        QCOMPARE(requests.count(), 1);
        QVERIFY(requests.first().first().toString().isEmpty());
        QCOMPARE(requests.first().last().toString(), "google");
        QVERIFY(bubble->isVisible());
        QVERIFY(!popup.cardVisible());
        bubble->click();
        QCOMPARE(requests.count(), 1);
        popup.setSourceText("store");
        QVERIFY(popup.cardVisible());
        QTest::qWait(200);
        QVERIFY(bubble->isVisible());
        QCOMPARE(bubble->pos(), selectionPosition);
        QVERIFY(!popup.geometry().intersects(bubble->geometry()));
        auto *result = popup.findChild<QTextEdit *>("translationResult");
        QVERIFY(result);
        QCOMPARE(result->toPlainText(), "翻译中…");
        popup.setTranslation("存储");
        QVERIFY(bubble->isVisible());
        QCOMPARE(bubble->pos(), selectionPosition);
        bubble->click();
        QCOMPARE(requests.count(), 1);
        auto *original = popup.findChild<QTextEdit *>("translationOriginal");
        QVERIFY(original);
        QCOMPARE(original->toPlainText(), "store");
        original->clear();
        QTest::qWait(425);
        QCOMPARE(requests.count(), 1);
        original->setPlainText("config_store.cpp");
        QTRY_COMPARE(requests.count(), 2);
        QCOMPARE(requests.last().first().toString(), "config_store.cpp");
        popup.hide();
        QTRY_VERIFY(!bubble->isVisible());
    }

    void invalidOrCancelledTargetsCannotCopy()
    {
        const platform::SelectionTarget none;
        QVERIFY(none.copyText(1, {}).isEmpty());
        std::stop_source cancelled;
        cancelled.request_stop();
        const platform::SelectionTarget target{1, 2, 3};
        QVERIFY(target.copyText(1, cancelled.get_token()).isEmpty());
    }

    void enlargedTranslationCardGivesSpaceToText()
    {
        QTemporaryDir dir;
        core::WordbookRepository repo(dir.filePath("translation.sqlite3"));
        ui::TranslationPopup popup(repo);
        const QString text = QString("First line\nSecond line\nThird line\n").repeated(3).trimmed();
        popup.showTranslation(text, text, "en", "zh-Hans", {100, 100});
        for (auto *w : QApplication::topLevelWidgets())
            if (auto *b = qobject_cast<QToolButton *>(w); b && b->toolTip() == "打开翻译")
                b->click();
        QVERIFY(popup.cardVisible());
        auto *original = popup.findChild<QTextEdit *>("translationOriginal");
        auto *result = popup.findChild<QTextEdit *>("translationResult");
        auto *provider = popup.findChild<QToolButton *>("translationProvider");
        QVERIFY(original && result && provider);
        QCoreApplication::processEvents();
        const int top = provider->mapTo(&popup, QPoint()).y();
        const int sourceHeight = original->height();
        const int resultHeight = result->height();
        popup.resize(830, popup.height() + 300);
        QCoreApplication::processEvents();
        QCOMPARE(provider->mapTo(&popup, QPoint()).y(), top);
        QVERIFY(original->height() > sourceHeight + 100);
        QVERIFY(result->height() > resultHeight + 100);
        const auto path = qEnvironmentVariable("SNIPASTE_TEST_ARTIFACTS");
        if (!path.isEmpty())
            QVERIFY(QDir().mkpath(path) && popup.grab().save(QDir(path).filePath("translation-resized.png")));
        popup.setTranslation("译文");
        QCoreApplication::processEvents();
        QCOMPARE(provider->mapTo(&popup, QPoint()).y(), top);
        QVERIFY(original->height() > sourceHeight + 100);

        popup.setSourceText("deprecated");
        popup.setTranslation("已弃用", {{"英", "/ˈdeprəkeɪtɪd/"}}, {{"adj", "已弃用的"}});
        QCoreApplication::processEvents();
        auto *definitions = popup.findChild<QTextEdit *>("translationDefinitions");
        QVERIFY(definitions && definitions->isVisible());
        QVERIFY(original->height() < sourceHeight);
        QVERIFY(definitions->height() > resultHeight + 200);
    }

    void translationCardResizesFromEveryEdgeAndCorner()
    {
        QTemporaryDir dir;
        core::WordbookRepository repo(dir.filePath("translation.sqlite3"));
        ui::TranslationPopup popup(repo);
        popup.showTranslation("capture", "record", "en", "zh-Hans", {100, 100});
        for (auto *widget : QApplication::topLevelWidgets())
            if (auto *button = qobject_cast<QToolButton *>(widget); button && button->toolTip() == "打开翻译")
                button->click();
        QVERIFY(popup.cardVisible());
        const auto resizeFrom = [&](int x, int y, Qt::CursorShape cursor) {
            const auto initial = popup.geometry();
            const auto area = popup.rect().adjusted(5, 5, -5, -5);
            const QPoint point(x < 0 ? area.left() : x > 0 ? area.right() : area.center().x(),
                               y < 0 ? (x ? area.top() : 1) : y > 0 ? area.bottom() : area.center().y());
            auto *widget = popup.childAt(point);
            QVERIFY(widget);
            const QPoint start = widget->mapFrom(&popup, point);
            QTest::mouseMove(widget, start);
            QCOMPARE(widget->cursor().shape(), cursor);
            const QPoint delta(18 * x, 12 * y);
            QTest::mousePress(widget, Qt::LeftButton, {}, start);
            QTest::mouseMove(widget, start + delta);
            QTest::mouseRelease(widget, Qt::LeftButton, {}, start);
            QCOMPARE(popup.geometry(), initial.adjusted(qMin(0, delta.x()), qMin(0, delta.y()),
                                                        qMax(0, delta.x()), qMax(0, delta.y())));
        };
        resizeFrom(-1, 1, Qt::SizeBDiagCursor);
        resizeFrom(1, 1, Qt::SizeFDiagCursor);
        resizeFrom(-1, -1, Qt::SizeFDiagCursor);
        resizeFrom(1, -1, Qt::SizeBDiagCursor);
        resizeFrom(-1, 0, Qt::SizeHorCursor);
        resizeFrom(1, 0, Qt::SizeHorCursor);
        resizeFrom(0, -1, Qt::SizeVerCursor);
        resizeFrom(0, 1, Qt::SizeVerCursor);

        const QPoint fixed = popup.geometry().bottomRight();
        auto *corner = popup.childAt(5, 5);
        QVERIFY(corner);
        QTest::mousePress(corner, Qt::LeftButton, {}, {5, 5});
        QTest::mouseMove(corner, {800, 600});
        QTest::mouseRelease(corner, Qt::LeftButton, {}, {5, 5});
        QCOMPARE(popup.size(), popup.minimumSize());
        QCOMPARE(popup.geometry().bottomRight(), fixed);
    }

    void translationCardDragsOnlyFromHeader()
    {
        QTemporaryDir dir;
        core::WordbookRepository repo(dir.filePath("translation.sqlite3"));
        ui::TranslationPopup popup(repo);
        popup.showTranslation("capture", "record", "en", "zh-Hans", {100, 100});
        QToolButton *bubble = nullptr;
        for (auto *w : QApplication::topLevelWidgets())
            if (auto *b = qobject_cast<QToolButton *>(w); b && b->toolTip() == "打开翻译")
                bubble = b;
        QVERIFY(bubble);
        bubble->click();
        QVERIFY(popup.cardVisible());
        auto *pin = popup.findChild<QToolButton *>("translationPin");
        QVERIFY(pin);
        auto *header = pin->parentWidget();
        QCOMPARE(header->cursor().shape(), Qt::ArrowCursor);
        const QPoint delta(18, 12);
        auto drag = [&](QWidget *widget, QPoint from) {
            const auto before = popup.pos();
            const auto bubbleBefore = bubble->pos();
            QTest::mousePress(widget, Qt::LeftButton, {}, from);
            QTest::mouseMove(widget, from + delta);
            QTest::mouseRelease(widget, Qt::LeftButton, {}, from);
            QCOMPARE(popup.pos(), before + delta);
            QVERIFY(bubble->isVisible());
            QCOMPARE(bubble->pos(), bubbleBefore);
        };
        drag(header, header->rect().center());
        const QPoint topEdge(popup.width() / 3, 3);
        auto *topArea = popup.childAt(topEdge);
        QVERIFY(topArea);
        drag(topArea, topArea->mapFrom(&popup, topEdge));
        const auto normal = popup.geometry();
        QTest::mouseDClick(header, Qt::LeftButton);
        QTRY_VERIFY(popup.isMaximized());
        QTest::mouseDClick(header, Qt::LeftButton);
        QTRY_COMPARE(popup.geometry(), normal);
        popup.setTranslation("record", {}, {{"v", "record"}});
        for (auto *edit : popup.findChildren<QTextEdit *>())
        {
            if (edit->objectName() == "translationExplanation")
                continue;
            auto *area = edit->viewport();
            QVERIFY(area->isVisible());
            const auto before = popup.pos();
            const QPoint start = edit->cursorRect(QTextCursor(edit->document())).center();
            const QPoint blank(area->width() - 40, start.y());
            QTest::mousePress(area, Qt::LeftButton, {}, blank);
            QTest::mouseMove(area, start);
            QTest::mouseRelease(area, Qt::LeftButton, {}, start);
            QCOMPARE(popup.pos(), before);
            QCOMPARE(edit->textCursor().selectionStart(), 0);
            QCOMPARE(edit->textCursor().selectionEnd(), edit->document()->characterCount() - 1);
            edit->moveCursor(QTextCursor::Start);
        }
        auto *original = popup.findChild<QTextEdit *>("translationOriginal");
        QVERIFY(original);
        const auto before = popup.pos();
        QTextCursor cursor(original->document());
        const QPoint start = original->cursorRect(cursor).center() + QPoint(1, 0);
        cursor.movePosition(QTextCursor::End);
        const QPoint end = original->cursorRect(cursor).center();
        QTest::mousePress(original->viewport(), Qt::LeftButton, {}, start);
        QTest::mouseMove(original->viewport(), end);
        QTest::mouseRelease(original->viewport(), Qt::LeftButton, {}, end);
        QCOMPARE(original->textCursor().selectedText(), "capture");
        QCOMPARE(popup.pos(), before);
    }

    void sentenceAndWordViews()
    {
        QTemporaryDir dir;
        core::WordbookRepository repo(dir.filePath("translation.sqlite3"));
        ui::TranslationPopup popup(repo);
        popup.showTranslation("deprecated", "已弃用", {}, "zh-Hans", {100, 100});
        for (auto *w : QApplication::topLevelWidgets())
            if (auto *b = qobject_cast<QToolButton *>(w); b && b->toolTip() == "打开翻译")
                b->click();
        QVERIFY(popup.cardVisible());
        const auto save = [&popup](const QString &name) {
            const auto path = qEnvironmentVariable("SNIPASTE_TEST_ARTIFACTS");
            return path.isEmpty() || (QDir().mkpath(path) && popup.grab().save(QDir(path).filePath(name)));
        };
        auto *provider = popup.findChild<QToolButton *>("translationProvider");
        auto *explain = popup.findChild<QToolButton *>("translationExplain");
        auto *detail = popup.findChild<QTextEdit *>("translationExplanation");
        auto *original = popup.findChild<QTextEdit *>("translationOriginal");
        auto *result = popup.findChild<QTextEdit *>("translationResult");
        QVERIFY(provider && explain && original && result && detail);
        QCOMPARE(provider->text(), "有道翻译");
        popup.setTranslation("已弃用", {{"英", "/ˈdeprəkeɪtɪd/"}, {"美", "/ˈdeprəkeɪtɪd/"}},
                             {{"adj", "已弃用的；不建议使用的"}});
        QVERIFY(original->property("word").toBool());
        QVERIFY(!result->isVisible());
        QCoreApplication::processEvents();
        QVERIFY(save("translation-word.png"));
        auto *copy = popup.findChild<QToolButton *>("translationCopy");
        QVERIFY(copy && copy->isEnabled());
        QCOMPARE(copy->toolTip(), "复制释义");
        if (QApplication::platformName() == "offscreen")
        {
            copy->click();
            QCOMPARE(QApplication::clipboard()->text(), "adj. 已弃用的；不建议使用的");
        }
        popup.setTranslation({}, {}, {{"", "查阅"}, {"", "查找"}});
        QVERIFY(copy->isEnabled());
        QCOMPARE(popup.findChild<QTextEdit *>("translationDefinitions")->toPlainText(), "查阅\n查找");
        popup.setSourceText("This method is deprecated and will be removed in the next release.");
        popup.setTranslation("此方法已弃用，将在下一个版本中移除。");
        QVERIFY(!original->property("word").toBool());
        QVERIFY(result->isVisible());
        QVERIFY(!popup.findChild<QTextEdit *>("translationDefinitions")->isVisible());
        QCoreApplication::processEvents();
        QVERIFY(save("translation-sentence.png"));
        QSignalSpy explanations(&popup, &ui::TranslationPopup::explanationRequested);
        QVERIFY(!detail->isVisible());
        explain->click();
        QCOMPARE(explanations.size(), 1);
        popup.setExplanation("请求超时", true);
        explain->click();
        QCOMPARE(explanations.size(), 2);
        popup.setExplanation("deprecated 表示此方法目前仍可调用，但已不推荐使用。建议在升级前改用替代方法。");
        QVERIFY(detail->isVisible());
        QVERIFY(save("translation-expanded.png"));
        QSignalSpy requests(&popup, &ui::TranslationPopup::translationRequested);
        const auto actions = provider->menu()->actions();
        const QStringList engines{"google", "bing", "youdao", "ai"};
        QCOMPARE(actions.size(), engines.size());
        for (int i = 0; i < actions.size(); ++i)
        {
            actions[i]->trigger();
            QCOMPARE(requests.size(), 1);
            QCOMPARE(requests.takeFirst().last().toString(), engines[i]);
            QCOMPARE(provider->text(), actions[i]->text());
            QVERIFY(actions[i]->isChecked());
        }
        QVERIFY(!detail->isVisible());
        QVERIFY(repo.entries().isEmpty());
    }

    void pronunciationsShareOneRowWhenTheyFit()
    {
        QTemporaryDir dir;
        core::WordbookRepository repo(dir.filePath("translation.sqlite3"));
        ui::TranslationPopup popup(repo);
        popup.showTranslation("target", "目标", "en", "zh-Hans", {100, 100});
        for (auto *widget : QApplication::topLevelWidgets())
            if (auto *button = qobject_cast<QToolButton *>(widget); button && button->toolTip() == "打开翻译")
                button->click();
        popup.setTranslation("目标", {{"英式", "/ˈtɑːɡɪt; ˈtɑːɡət/"}, {"美式", "/ˈtɑːrɡɪt/"}},
                             {{"n", "目标；指标；靶子"}, {"v", "把……作为目标；瞄准"}});
        QCoreApplication::processEvents();
        auto buttons = popup.findChildren<QToolButton *>("pronunciationSpeak");
        QCOMPARE(buttons.size(), 2);
        const auto position = [&popup](QToolButton *button) { return button->mapTo(&popup, QPoint()); };
        QCOMPARE(position(buttons[0]).y(), position(buttons[1]).y());
        QVERIFY(position(buttons[0]).x() + buttons[0]->width() < position(buttons[1]).x());
        QVERIFY(position(buttons[1]).x() + buttons[1]->width() <= popup.width());
        const auto path = qEnvironmentVariable("SNIPASTE_TEST_ARTIFACTS");
        if (!path.isEmpty())
            QVERIFY(QDir().mkpath(path) && popup.grab().save(QDir(path).filePath("translation-target.png")));

        popup.setTranslation("目标", {{"英式", "/ˈtɑːɡɪt; ˈtɑːɡət; ˈtɑːɡɪt; ˈtɑːɡət/"},
                                      {"美式", "/ˈtɑːrɡɪt; ˈtɑːrɡət; ˈtɑːrɡɪt; ˈtɑːrɡət/"}});
        QCoreApplication::processEvents();
        buttons = popup.findChildren<QToolButton *>("pronunciationSpeak");
        QCOMPARE(buttons.size(), 2);
        QVERIFY(position(buttons[0]).y() + buttons[0]->height() <= position(buttons[1]).y());
        popup.resize(760, popup.height());
        QCoreApplication::processEvents();
        QCOMPARE(position(buttons[0]).y(), position(buttons[1]).y());
    }

    void pronunciationDoesNotHideTranslation()
    {
        QTemporaryDir dir;
        core::WordbookRepository repo(dir.filePath("translation.sqlite3"));
        ui::TranslationPopup popup(repo);
        popup.showPending("capture", "en", "zh-Hans", {100, 100});
        QSignalSpy requests(&popup, &ui::TranslationPopup::translationRequested);
        for (auto *w : QApplication::topLevelWidgets())
            if (auto *b = qobject_cast<QToolButton *>(w); b && b->toolTip() == "打开翻译")
                b->click();
        QCOMPARE(requests.size(), 1);
        popup.setTranslation("捕获", {{"美式", "/ˈkæptʃər/"}});
        auto *result = popup.findChild<QTextEdit *>("translationResult");
        QVERIFY(result && !result->isHidden());
        QCOMPARE(result->toPlainText(), "捕获");
        auto *save = popup.findChild<QToolButton *>("translationSave");
        QVERIFY(save && save->isEnabled());
        QCoreApplication::processEvents();
        auto *copy = popup.findChild<QToolButton *>("translationCopy");
        QVERIFY(copy && result->geometry().bottom() < copy->geometry().top());
        QVERIFY(save->geometry().bottom() < result->geometry().top());
        save->click();
        QCOMPARE(repo.entries().size(), 1);
        popup.showTranslation("capture", "捕获", "en", "zh-Hans", {100, 100});
        QCOMPARE(save->toolTip(), "取消收藏");
        save->click();
        QVERIFY(repo.entries().isEmpty());
        requests.clear();
        popup.setTranslationError("timeout");
        QVERIFY(!save->isEnabled());
        for (auto *b : popup.findChildren<QToolButton *>())
            if (b->text() == "重试")
                b->click();
        QCOMPARE(requests.size(), 1);
    }
};

QTEST_MAIN(TranslationTest)
#include "translation_test.moc"
