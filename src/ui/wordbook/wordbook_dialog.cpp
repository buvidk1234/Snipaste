#include "ui/wordbook/wordbook_dialog.h"

#include "core/translation/wordbook_repository.h"

#include <QAbstractItemView>
#include <QColor>
#include <QComboBox>
#include <QDateTime>
#include <QHeaderView>
#include <QHBoxLayout>
#include <QLabel>
#include <QFont>
#include <QPushButton>
#include <QSplitter>
#include <QTabWidget>
#include <QTableWidget>
#include <QToolButton>
#include <QVBoxLayout>
#include <algorithm>

namespace snipaste::ui
{

struct WordbookDialog::Page
{
    QString kind;
    QComboBox *sort = nullptr;
    QSplitter *splitter = nullptr;
    QTableWidget *table = nullptr;
    QLabel *detail = nullptr;
    QLabel *count = nullptr;
    QToolButton *selectAll = nullptr;
    QToolButton *deleteSelected = nullptr;
    QToolButton *finish = nullptr;
    bool editing = false;
};

WordbookDialog::~WordbookDialog() = default;

WordbookDialog::WordbookDialog(core::WordbookRepository &repository, QWidget *parent)
    : QDialog(parent), m_repository(repository)
{
    setWindowTitle(QStringLiteral("单词本"));
    setAttribute(Qt::WA_DeleteOnClose, false);
    setModal(false);
    resize(1020, 680);
    setStyleSheet(QStringLiteral(
        "QDialog { background: #ffffff; color: #16181d; }"
        "QTabWidget::pane { background: #ffffff; border: none; border-top: 1px solid #edf0f3; }"
        "QTabBar { background: #ffffff; }"
        "QTabBar::tab { background: #ffffff; color: #9aa2ad; border: none; "
        "padding: 15px 30px 12px; min-width: 62px; font-size: 14px; }"
        "QTabBar::tab:hover { color: #16181d; background: #fafbfc; }"
        "QTabBar::tab:selected { color: #16181d; border-bottom: 2px solid #16181d; }"
        "QComboBox { background: #ffffff; color: #4b5563; border: 1px solid #dfe4ea; "
        "border-radius: 5px; padding: 5px 25px 5px 10px; min-height: 22px; }"
        "QComboBox:hover { border-color: #aeb7c3; background: #fafbfc; }"
        "QComboBox QAbstractItemView { background: #ffffff; color: #16181d; "
        "selection-background-color: #eef2ff; selection-color: #16181d; }"
        "QTableWidget { background: #ffffff; color: #16181d; border: none; outline: none; "
        "selection-background-color: #f5f7fb; selection-color: #16181d; }"
        "QTableWidget::item { border: none; padding: 0 12px; }"
        "QTableWidget::item:hover { background: #f7f9fc; }"
        "QTableWidget::item:selected { background: #f3f6fb; color: #16181d; }"
        "QTableWidget::indicator { width: 20px; height: 20px; }"
        "QTableWidget::indicator:unchecked { background: #ffffff; border: 1px solid #aeb6c1; "
        "border-radius: 5px; }"
        "QTableWidget::indicator:checked { background: #6f87ff; border: 1px solid #6f87ff; "
        "border-radius: 5px; }"
        "QToolButton { background: transparent; color: #657080; border: none; padding: 5px 9px; }"
        "QToolButton:hover { background: #f1f4f8; border-radius: 5px; color: #16181d; }"
        "QToolButton#rowExpand { color: #9aa2ad; font-size: 20px; padding: 0; }"
        "QToolButton#rowExpand:hover { color: #16181d; background: #f1f4f8; }"
        "QSplitter::handle { background: #f5f7fa; }"
        "QSplitter::handle:horizontal { width: 12px; border-left: 1px solid #edf0f3; "
        "border-right: 1px solid #edf0f3; }"
        "QLabel#wordbookCount { color: #9aa2ad; padding: 10px 0 0; }"
        "QLabel#wordbookDate { color: #9aa2ad; padding: 12px 10px 5px; font-size: 12px; }"));
    m_tabs = new QTabWidget(this);
    m_tabs->setDocumentMode(true);
    m_tabs->setElideMode(Qt::ElideNone);
    m_words = std::make_unique<Page>();
    m_sentences = std::make_unique<Page>();
    m_tabs->addTab(createPage(QStringLiteral("word"), m_tabs), QStringLiteral("单词"));
    m_tabs->addTab(createPage(QStringLiteral("sentence"), m_tabs), QStringLiteral("句子"));
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);
    layout->addWidget(m_tabs);
    connect(m_tabs, &QTabWidget::currentChanged, this, [this] { refreshCurrentPage(); });
    refreshCurrentPage();
}

QWidget *WordbookDialog::createPage(const QString &kind, QWidget *parent)
{
    auto page = std::make_unique<Page>();
    page->kind = kind;
    auto *container = new QWidget(parent);
    container->setObjectName(QStringLiteral("wordbookPage"));
    auto *layout = new QVBoxLayout(container);
    layout->setContentsMargins(22, 8, 22, 16);
    layout->setSpacing(4);

    auto *toolbar = new QHBoxLayout;
    toolbar->setContentsMargins(10, 4, 10, 6);
    toolbar->setSpacing(6);
    page->sort = new QComboBox(container);
    page->sort->addItem(QStringLiteral("最新"), QStringLiteral("newest"));
    page->sort->addItem(QStringLiteral("最早"), QStringLiteral("oldest"));
    page->sort->addItem(QStringLiteral("A–Z"), QStringLiteral("az"));
    page->sort->addItem(QStringLiteral("Z–A"), QStringLiteral("za"));
    page->sort->setToolTip(QStringLiteral("排序"));
    toolbar->addWidget(page->sort);
    toolbar->addStretch();
    page->selectAll = new QToolButton(container);
    page->selectAll->setText(QStringLiteral("全选"));
    page->deleteSelected = new QToolButton(container);
    page->deleteSelected->setText(QStringLiteral("删除"));
    page->finish = new QToolButton(container);
    page->finish->setText(QStringLiteral("完成"));
    toolbar->addWidget(page->selectAll);
    toolbar->addWidget(page->deleteSelected);
    toolbar->addWidget(page->finish);
    layout->addLayout(toolbar);

    auto *splitter = new QSplitter(Qt::Horizontal, container);
    page->splitter = splitter;
    page->table = new QTableWidget(splitter);
    page->table->setColumnCount(5);
    page->table->horizontalHeader()->hide();
    page->table->setSelectionBehavior(QAbstractItemView::SelectRows);
    page->table->setSelectionMode(QAbstractItemView::ExtendedSelection);
    page->table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    page->table->setAlternatingRowColors(false);
    page->table->setShowGrid(false);
    page->table->setFocusPolicy(Qt::NoFocus);
    page->table->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
    page->table->setTextElideMode(Qt::ElideRight);
    page->table->verticalHeader()->setVisible(false);
    page->table->horizontalHeader()->setStretchLastSection(false);
    page->table->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Fixed);
    page->table->horizontalHeader()->setSectionResizeMode(1, QHeaderView::Fixed);
    page->table->horizontalHeader()->setSectionResizeMode(2, QHeaderView::Interactive);
    page->table->horizontalHeader()->setSectionResizeMode(3, QHeaderView::Stretch);
    page->table->horizontalHeader()->setSectionResizeMode(4, QHeaderView::ResizeToContents);
    page->table->setColumnWidth(0, 42);
    page->table->setColumnWidth(1, 48);
    page->table->setColumnWidth(2, 220);
    page->table->setColumnWidth(4, 42);
    page->table->setColumnHidden(0, true);
    page->detail = new QLabel(splitter);
    page->detail->setWordWrap(true);
    page->detail->setAlignment(Qt::AlignTop | Qt::AlignLeft);
    page->detail->setMinimumWidth(300);
    page->detail->setTextInteractionFlags(Qt::TextSelectableByMouse | Qt::TextSelectableByKeyboard);
    page->detail->setStyleSheet(QStringLiteral(
        "QLabel { color: #16181d; background: #ffffff; padding: 14px; "
        "border-left: 1px solid #e7eaf0; }"));
    page->detail->hide();
    splitter->addWidget(page->table);
    splitter->addWidget(page->detail);
    splitter->setStretchFactor(0, 1);
    splitter->setStretchFactor(1, 0);
    layout->addWidget(splitter, 1);
    page->count = new QLabel(container);
    page->count->setObjectName(QStringLiteral("wordbookCount"));
    layout->addWidget(page->count);

    connect(page->sort, &QComboBox::currentIndexChanged, this, [this] { refreshCurrentPage(); });
    connect(page->selectAll, &QToolButton::clicked, this, [this, raw = page.get()] {
        if (!raw->table)
            return;
        raw->table->selectAll();
        setEditing(*raw, true);
    });
    connect(page->deleteSelected, &QToolButton::clicked, this, [this, raw = page.get()] {
        QStringList ids;
        for (const QModelIndex &index : raw->table->selectionModel()->selectedRows())
        {
            if (auto *item = raw->table->item(index.row(), 2))
            {
                const QString id = item->data(Qt::UserRole).toString();
                if (!id.isEmpty())
                    ids.append(id);
            }
        }
        if (!ids.isEmpty())
            m_repository.remove(ids);
        setEditing(*raw, false);
        refreshPage(*raw);
    });
    connect(page->finish, &QToolButton::clicked, this, [this, raw = page.get()] {
        raw->table->clearSelection();
        setEditing(*raw, false);
    });
    connect(page->table, &QTableWidget::itemSelectionChanged, this, [this, raw = page.get()] {
        setEditing(*raw, !raw->table->selectionModel()->selectedRows().isEmpty());
    });
    const auto showDetail = [raw = page.get()](int row) {
        auto *sourceItem = raw->table->item(row, 2);
        auto *translatedItem = raw->table->item(row, 3);
        if (!sourceItem || !translatedItem)
            return;
        raw->detail->setText(sourceItem->text() + QStringLiteral("\n\n") + translatedItem->text());
        raw->detail->show();
        const int width = raw->splitter->width();
        raw->splitter->setSizes({qMax(420, width * 55 / 100), qMax(300, width * 45 / 100)});
    };
    connect(page->table, &QTableWidget::cellDoubleClicked, this,
            [showDetail](int row, int) { showDetail(row); });

    if (kind == QStringLiteral("word"))
        m_words = std::move(page);
    else
        m_sentences = std::move(page);
    return container;
}

void WordbookDialog::setEditing(Page &page, bool editing)
{
    page.editing = editing;
    page.sort->setVisible(!editing);
    page.table->setColumnHidden(0, !editing);
    page.selectAll->setVisible(editing);
    page.deleteSelected->setVisible(editing);
    page.finish->setVisible(editing);
}

void WordbookDialog::refreshPage(Page &page)
{
    QVector<core::WordbookEntry> entries;
    for (const auto &entry : m_repository.entries())
        if (entry.kind == page.kind)
            entries.append(entry);
    const QString sort = page.sort->currentData().toString();
    std::sort(entries.begin(), entries.end(), [&sort](const auto &left, const auto &right) {
        if (sort == QStringLiteral("az"))
            return left.sourceText.toCaseFolded() < right.sourceText.toCaseFolded();
        if (sort == QStringLiteral("za"))
            return left.sourceText.toCaseFolded() > right.sourceText.toCaseFolded();
        const QDateTime leftTime = QDateTime::fromString(left.updatedAt, Qt::ISODateWithMs);
        const QDateTime rightTime = QDateTime::fromString(right.updatedAt, Qt::ISODateWithMs);
        return sort == QStringLiteral("oldest") ? leftTime < rightTime : leftTime > rightTime;
    });
    page.table->setRowCount(0);
    QString currentDate;
    int entryNumber = 0;
    for (const auto &entry : entries)
    {
        const QDateTime updatedAt = QDateTime::fromString(entry.updatedAt, Qt::ISODateWithMs);
        const QString date = updatedAt.isValid() ? updatedAt.toLocalTime().date().toString(Qt::ISODate)
                                                 : QStringLiteral("未知日期");
        if (date != currentDate)
        {
            currentDate = date;
            const int dateRow = page.table->rowCount();
            page.table->insertRow(dateRow);
            page.table->setSpan(dateRow, 1, 1, page.table->columnCount() - 1);
            auto *dateItem = new QTableWidgetItem(date);
            dateItem->setForeground(QColor(QStringLiteral("#8a919d")));
            dateItem->setFlags(Qt::NoItemFlags);
            page.table->setItem(dateRow, 1, dateItem);
            page.table->setRowHeight(dateRow, 42);
        }
        const int row = page.table->rowCount();
        page.table->insertRow(row);
        ++entryNumber;
        auto *check = new QTableWidgetItem;
        check->setFlags(Qt::ItemIsEnabled | Qt::ItemIsSelectable | Qt::ItemIsUserCheckable);
        check->setCheckState(Qt::Unchecked);
        page.table->setItem(row, 0, check);
        auto *number = new QTableWidgetItem(QStringLiteral("%1").arg(entryNumber, 2, 10, QLatin1Char('0')));
        number->setForeground(QColor(QStringLiteral("#8a919d")));
        page.table->setItem(row, 1, number);
        auto *source = new QTableWidgetItem(entry.sourceText);
        source->setData(Qt::UserRole, entry.id);
        QFont sourceFont = source->font();
        sourceFont.setBold(true);
        sourceFont.setPointSize(11);
        source->setFont(sourceFont);
        page.table->setItem(row, 2, source);
        auto *translated = new QTableWidgetItem(entry.translatedText);
        translated->setForeground(QColor(QStringLiteral("#657080")));
        page.table->setItem(row, 3, translated);
        auto *expand = new QToolButton(page.table);
        expand->setObjectName(QStringLiteral("rowExpand"));
        expand->setText(QStringLiteral("›"));
        expand->setToolTip(QStringLiteral("展开完整翻译"));
        connect(expand, &QToolButton::clicked, this, [raw = &page, row] {
            auto *sourceItem = raw->table->item(row, 2);
            auto *translatedItem = raw->table->item(row, 3);
            if (!sourceItem || !translatedItem)
                return;
            raw->detail->setText(sourceItem->text() + QStringLiteral("\n\n") + translatedItem->text());
            raw->detail->show();
            const int width = raw->splitter->width();
            raw->splitter->setSizes({qMax(420, width * 55 / 100), qMax(300, width * 45 / 100)});
        });
        page.table->setCellWidget(row, 4, expand);
        page.table->setRowHeight(row, 54);
    }
    page.count->setText(QStringLiteral("共%1个%2").arg(entries.size())
                            .arg(page.kind == QStringLiteral("word") ? QStringLiteral("单词")
                                                                       : QStringLiteral("句子")));
    page.detail->hide();
    setEditing(page, false);
}

void WordbookDialog::refreshCurrentPage()
{
    if (!m_words || !m_sentences)
        return;
    refreshPage(m_tabs->currentIndex() == 0 ? *m_words : *m_sentences);
}

} // namespace snipaste::ui
