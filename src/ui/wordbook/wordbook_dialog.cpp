#include "ui/wordbook/wordbook_dialog.h"

#include "core/translation/wordbook_repository.h"

#include <QAbstractItemView>
#include <QComboBox>
#include <QDateTime>
#include <QHeaderView>
#include <QHBoxLayout>
#include <QLabel>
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
    QTableWidget *table = nullptr;
    QLabel *detail = nullptr;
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
    resize(720, 520);
    m_tabs = new QTabWidget(this);
    m_words = std::make_unique<Page>();
    m_sentences = std::make_unique<Page>();
    m_tabs->addTab(createPage(QStringLiteral("word"), m_tabs), QStringLiteral("单词"));
    m_tabs->addTab(createPage(QStringLiteral("sentence"), m_tabs), QStringLiteral("句子"));
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(12, 12, 12, 12);
    layout->addWidget(m_tabs);
    connect(m_tabs, &QTabWidget::currentChanged, this, [this] { refreshCurrentPage(); });
    refreshCurrentPage();
}

QWidget *WordbookDialog::createPage(const QString &kind, QWidget *parent)
{
    auto page = std::make_unique<Page>();
    page->kind = kind;
    auto *container = new QWidget(parent);
    auto *layout = new QVBoxLayout(container);
    layout->setContentsMargins(0, 8, 0, 0);
    layout->setSpacing(8);

    auto *toolbar = new QHBoxLayout;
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
    page->table = new QTableWidget(splitter);
    page->table->setColumnCount(3);
    page->table->setHorizontalHeaderLabels(
        {QStringLiteral("原文"), QStringLiteral("译文"), QStringLiteral("详情")});
    page->table->setSelectionBehavior(QAbstractItemView::SelectRows);
    page->table->setSelectionMode(QAbstractItemView::ExtendedSelection);
    page->table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    page->table->setAlternatingRowColors(false);
    page->table->verticalHeader()->setVisible(false);
    page->table->horizontalHeader()->setStretchLastSection(false);
    page->table->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Stretch);
    page->table->horizontalHeader()->setSectionResizeMode(1, QHeaderView::Stretch);
    page->table->horizontalHeader()->setSectionResizeMode(2, QHeaderView::ResizeToContents);
    page->detail = new QLabel(splitter);
    page->detail->setWordWrap(true);
    page->detail->setAlignment(Qt::AlignTop | Qt::AlignLeft);
    page->detail->setMinimumWidth(220);
    page->detail->setStyleSheet(QStringLiteral("QLabel { padding: 14px; border-left: 1px solid #dddddd; }"));
    page->detail->hide();
    splitter->addWidget(page->table);
    splitter->addWidget(page->detail);
    splitter->setStretchFactor(0, 1);
    splitter->setStretchFactor(1, 0);
    layout->addWidget(splitter, 1);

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
            if (auto *item = raw->table->item(index.row(), 0))
                ids.append(item->data(Qt::UserRole).toString());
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
    connect(page->table, &QTableWidget::cellClicked, this, [this, raw = page.get()](int row, int column) {
        if (column != 2)
            return;
        const QString source = raw->table->item(row, 0)->text();
        const QString translated = raw->table->item(row, 1)->text();
        raw->detail->setText(source + QStringLiteral("\n\n") + translated);
        raw->detail->show();
    });
    connect(page->table, &QTableWidget::cellDoubleClicked, this,
            [this, raw = page.get()](int row, int) {
                raw->detail->setText(raw->table->item(row, 0)->text() + QStringLiteral("\n\n") +
                                     raw->table->item(row, 1)->text());
                raw->detail->show();
            });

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
    for (const auto &entry : entries)
    {
        const int row = page.table->rowCount();
        page.table->insertRow(row);
        auto *source = new QTableWidgetItem(entry.sourceText);
        source->setData(Qt::UserRole, entry.id);
        page.table->setItem(row, 0, source);
        page.table->setItem(row, 1, new QTableWidgetItem(entry.translatedText));
        auto *expand = new QTableWidgetItem(QStringLiteral("↗"));
        expand->setTextAlignment(Qt::AlignCenter);
        page.table->setItem(row, 2, expand);
    }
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
