#include "ui/wordbook/wordbook_dialog.h"

#include "platform/speech.h"
#include "ui/capture_icons.h"
#include "ui/translation/pronunciation_row.h"

#include <QApplication>
#include <QBackingStore>
#include <QClipboard>
#include <QComboBox>
#include <QDateTime>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QPainter>
#include <QPushButton>
#include <QScrollBar>
#include <QShortcut>
#include <QStyledItemDelegate>
#include <QTabBar>
#include <QTextEdit>
#include <QToolButton>
#include <QVBoxLayout>
#include <QWindow>
#include <algorithm>

namespace snipaste::ui
{
namespace
{
using core::WordbookEntry;
constexpr int EntryRole = Qt::UserRole;
constexpr int ExpandedRole = Qt::UserRole + 1;

QTextEdit *readOnlyText(QWidget *parent)
{
    auto *edit = new QTextEdit(parent);
    edit->setReadOnly(true);
    edit->setContextMenuPolicy(Qt::CustomContextMenu);
    QObject::connect(edit, &QWidget::customContextMenuRequested, edit, [edit](const QPoint &pos) {
        auto *menu = edit->createStandardContextMenu();
        menu->setAttribute(Qt::WA_DeleteOnClose);
        // For read-only text the first standard action is Copy. Keep its native
        // label, icon and shortcut. The corner button copies the complete result.
        const auto actions = menu->actions();
        for (auto *action : actions.mid(1))
            menu->removeAction(action);
        menu->popup(edit->viewport()->mapToGlobal(pos));
    });
    return edit;
}

class EntryDelegate final : public QStyledItemDelegate
{
  public:
    EntryDelegate(const QVector<WordbookEntry> &entries, QObject *parent)
        : QStyledItemDelegate(parent), m_entries(entries)
    {
    }

    void updateEditorGeometry(QWidget *editor, const QStyleOptionViewItem &option,
                              const QModelIndex &) const override
    {
        // The embedded detail panel fills the row, including the style's text inset.
        editor->setGeometry(option.rect);
    }

    void paint(QPainter *p, const QStyleOptionViewItem &opt, const QModelIndex &index) const override
    {
        p->save();
        const QRect rect = opt.rect;
        const QColor muted("#646d7c");
        const QColor ink("#20232b");
        const auto draw = [&](QRect box, const QString &text, int size, QColor color, bool bold = false) {
            QFont font = opt.font;
            font.setPixelSize(size);
            font.setWeight(bold ? QFont::DemiBold : QFont::Normal);
            p->setFont(font);
            p->setPen(color);
            p->drawText(box, Qt::AlignVCenter | Qt::TextSingleLine,
                        p->fontMetrics().elidedText(text, Qt::ElideRight, box.width()));
        };
        const auto entryIndex = index.data(EntryRole);
        if (!entryIndex.isValid())
        {
            draw(rect.adjusted(10, 0, 0, 0), index.data().toString(), 12, muted);
            p->restore();
            return;
        }
        const auto &entry = m_entries.at(entryIndex.toInt());
        const bool editing = index.data(Qt::CheckStateRole).isValid();
        const bool expanded = index.data(ExpandedRole).toBool();
        const bool checked = index.data(Qt::CheckStateRole).toInt() == Qt::Checked;
        p->setRenderHint(QPainter::Antialiasing);
        if (expanded || checked || opt.state & (QStyle::State_MouseOver | QStyle::State_HasFocus))
        {
            p->setPen(Qt::NoPen);
            p->setBrush(checked ? QColor("#edf3ff") : QColor("#f5f7fa"));
            // Clip the bottom corners out of the expanded heading.
            if (expanded)
                p->setClipRect(rect, Qt::IntersectClip);
            p->drawRoundedRect(rect.adjusted(0, 0, 0, expanded ? 7 : 0), 7, 7);
        }
        else
        {
            p->setPen(QColor("#f0f1f4"));
            p->drawLine(rect.bottomLeft() + QPoint(10, 0), rect.bottomRight() - QPoint(10, 0));
        }
        const QRect body = rect.adjusted(10, 0, -44, 0);
        const int mid = body.center().y();
        const QString original = entry.sourceText.simplified();
        const QString translation = entry.translatedText.simplified();
        if (entry.kind == "sentence")
        {
            draw(body.adjusted(0, 6, 0, -32), original, 15, ink);
            draw(body.adjusted(0, 32, 0, -6), translation, 14, muted);
        }
        else
        {
            const int column = qBound(155, body.width() * 36 / 100, 280);
            const QRect title(body.x(), body.y(), column - 12, body.height());
            draw(title, original, 16, ink, true);
            if (!expanded)
            {
                const QString summary = entry.definitions.isEmpty() ? translation : entry.definitions.first().plainText();
                draw(body.adjusted(column, 0, 0, 0), summary, 14, muted);
            }
        }
        const int x = rect.right() - 23;
        if (editing)
        {
            p->setBrush(checked ? QColor("#4476df") : QColor("#ffffff"));
            p->setPen(checked ? QColor("#4476df") : QColor("#aeb6c1"));
            p->drawRoundedRect(QRect(x - 8, mid - 8, 16, 16), 4, 4);
            if (checked)
            {
                p->setPen(QPen(Qt::white, 1.8));
                p->drawPolyline(QPolygon{{x - 4, mid}, {x - 1, mid + 3}, {x + 5, mid - 4}});
            }
        }
        else
        {
            p->translate(x, mid);
            if (expanded)
                p->rotate(90);
            p->setPen(QPen(QColor("#9099a7"), 1.6));
            p->drawPolyline(QPolygon{{-2, -5}, {3, 0}, {-2, 5}});
        }
        p->restore();
    }

  private:
    const QVector<WordbookEntry> &m_entries;
};

QDateTime updated(const WordbookEntry &entry)
{
    return QDateTime::fromString(entry.updatedAt, Qt::ISODateWithMs).toLocalTime();
}
} // namespace

WordbookDialog::WordbookDialog(core::WordbookRepository &repository, QWidget *parent)
    : QDialog(parent, Qt::Window | Qt::WindowTitleHint | Qt::WindowSystemMenuHint |
                          Qt::WindowMinMaxButtonsHint | Qt::WindowCloseButtonHint),
      m_repository(repository)
{
    setWindowTitle(QStringLiteral("单词本"));
    resize(800, 600);
    setMinimumSize(450, 320);
    setStyleSheet(QStringLiteral(R"(
        QDialog { background: white; }
        QWidget { color: #20232b; font-size: 13px; }
        QPushButton#wordbookExplain { color: #6352bd; }
        QTextEdit#wordbookExplanation { background: #f2efff; color: #484267; padding: 5px; }
        QToolButton#wordbookPin { border: none; border-radius: 6px; background: transparent; }
        QToolButton#wordbookPin:hover { background: #f5f6f9; }
        QToolButton#wordbookPin:checked { background: #e43849; }
        QTabBar::tab { color: #697383; padding: 10px 8px; margin-right: 16px;
                       border-bottom: 2px solid transparent; font-size: 15px; }
        QTabBar::tab:selected { color: #20232b; font-weight: 600; border-bottom-color: #e43849; }
        QLineEdit { background: #f5f6f9; border: 1px solid transparent; border-radius: 7px; padding: 6px 10px; }
        QLineEdit:focus { border-color: #bdc6d4; background: white; }
        QPushButton, QComboBox { background: white; border: 1px solid #e4e8ee;
                                 border-radius: 6px; padding: 6px 10px; }
        QComboBox { padding-right: 24px; }
        QComboBox::drop-down { border: none; width: 24px; }
        QComboBox::down-arrow { image: url(:/resources/preferences-arrow-down.svg); width: 12px; height: 12px; }
        QPushButton:hover, QComboBox:hover { background: #f6f7fa; }
        QPushButton#deleteEntries { color: #d62d40; }
        QPushButton:disabled, QPushButton#deleteEntries:disabled { color: #a6adb8; }
        QListWidget, QComboBox QAbstractItemView, QTextEdit { background: white; border: none; outline: none; }
        QLabel { color: #646d7c; }
        QWidget#detail { background: #f5f7fa; border-bottom-left-radius: 7px; border-bottom-right-radius: 7px; }
        QTextEdit { background: transparent; border-radius: 6px; font-size: 14px; }
    )"));
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(20, 8, 20, 14);
    layout->setSpacing(10);
    m_tabs = new QTabBar(this);
    m_tabs->setExpanding(false);
    m_tabs->setDrawBase(false);
    m_tabs->addTab("单词");
    m_tabs->addTab("句子");
    auto *pin = new QToolButton(this);
    pin->setObjectName("wordbookPin");
    pin->setCheckable(true);
    pin->setFixedSize(30, 30);
    pin->setIconSize(QSize(20, 20));
    pin->setCursor(Qt::PointingHandCursor);
    const auto updatePin = [pin](bool pinned) {
        pin->setIcon(captureIcon(CaptureIcon::Paste, pinned));
        pin->setToolTip(pinned ? "取消置顶" : "置顶单词本");
        pin->setAccessibleName(pin->toolTip());
    };
    updatePin(false);
    connect(pin, &QToolButton::toggled, this, [this, updatePin](bool pinned) {
        updatePin(pinned);
        // Changing the QWidget flags would hide and show the entire dialog.
        windowHandle()->setFlag(Qt::WindowStaysOnTopHint, pinned);
    });
    auto *header = new QHBoxLayout;
    header->addWidget(m_tabs, 1);
    header->addWidget(pin);
    layout->addLayout(header);

    auto *tools = new QHBoxLayout;
    m_search = new QLineEdit(this);
    m_search->setPlaceholderText("搜索原文或译文");
    m_search->setClearButtonEnabled(true);
    m_search->setMaximumWidth(320);
    tools->addWidget(m_search);
    m_all = new QPushButton("全选", this);
    m_all->setCheckable(true);
    m_selected = new QLabel(this);
    tools->addWidget(m_all);
    tools->addWidget(m_selected);
    tools->addStretch();
    m_sort = new QComboBox(this);
    m_sort->addItems({"最近收藏", "最早收藏", "A – Z", "Z – A"});
    tools->addWidget(m_sort);
    m_delete = new QPushButton("删除", this);
    m_delete->setObjectName("deleteEntries");
    m_manage = new QPushButton("管理", this);
    tools->addWidget(m_delete);
    tools->addWidget(m_manage);
    layout->addLayout(tools);
    m_list = new QListWidget(this);
    m_list->setItemDelegate(new EntryDelegate(m_entries, m_list));
    m_list->setMouseTracking(true);
    m_list->setSelectionMode(QAbstractItemView::NoSelection);
    m_list->setResizeMode(QListView::Adjust);
    m_list->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
    m_list->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    layout->addWidget(m_list, 1);
    m_empty = new QLabel(this);
    m_empty->setAlignment(Qt::AlignCenter);
    layout->addWidget(m_empty, 1);

    auto *footer = new QHBoxLayout;
    m_message = new QLabel(this);
    m_undo = new QPushButton("撤销", this);
    m_undo->hide();
    footer->addWidget(m_message);
    footer->addStretch();
    footer->addWidget(m_undo);
    layout->addLayout(footer);
    for (auto *button : findChildren<QPushButton *>())
        button->setAutoDefault(false);

    m_entries = repository.entries();
    connect(&repository, &core::WordbookRepository::changed, this, [this] {
        if (!isVisible())
        {
            m_reloadPending = true;
            return;
        }
        m_entries = m_repository.entries();
        refresh();
    });
    connect(m_tabs, &QTabBar::currentChanged, this, [this] {
        m_search->clear();
        setEditing(false);
    });
    connect(m_search, &QLineEdit::textChanged, this, &WordbookDialog::refresh);
    connect(m_sort, &QComboBox::currentIndexChanged, this, &WordbookDialog::refresh);
    connect(m_manage, &QPushButton::clicked, this, [this] { setEditing(!m_editing); });
    connect(m_delete, &QPushButton::clicked, this, &WordbookDialog::removeSelected);
    connect(m_all, &QPushButton::clicked, this, [this] {
        const bool select = m_all->isChecked();
        for (int i = 0; i < m_list->count(); ++i)
            if (auto *item = m_list->item(i); item->data(EntryRole).isValid())
                item->setCheckState(select ? Qt::Checked : Qt::Unchecked);
        updateSelection();
    });
    connect(m_undo, &QPushButton::clicked, this, [this] {
        if (!m_repository.restore(m_deleted))
            return showMessage("恢复失败，请检查文件权限后重试");
        m_deleted.clear();
        showMessage({});
    });
    const auto activate = [this](QListWidgetItem *item) {
        if (!item || !item->data(EntryRole).isValid())
            return;
        if (m_editing)
        {
            item->setCheckState(item->checkState() == Qt::Checked ? Qt::Unchecked : Qt::Checked);
            updateSelection();
        }
        else
            toggleDetail(item);
    };
    connect(m_list, &QListWidget::itemClicked, this, activate);
    for (const auto key : {Qt::Key_Return, Qt::Key_Space})
    {
        auto *shortcut = new QShortcut(QKeySequence(key), m_list);
        shortcut->setContext(Qt::WidgetShortcut);
        connect(shortcut, &QShortcut::activated, this, [this, activate] { activate(m_list->currentItem()); });
    }
    // Keep quick reopens cheap, and preserve checked rows during batch edits.
    m_releaseEntries.setObjectName("releaseWordbookEntries");
    m_releaseEntries.setSingleShot(true);
    m_releaseEntries.setInterval(30000);
    connect(this, &QDialog::finished, this, [this] {
        closeDetail();
        m_savedScroll = m_list->verticalScrollBar()->value();
        if (auto *store = backingStore())
            store->resize(QSize(1, 1));
        if (!m_editing || !m_delete->isEnabled())
            m_releaseEntries.start();
    });
    connect(&m_releaseEntries, &QTimer::timeout, this, [this] {
        m_list->clear();
        m_entries = QVector<WordbookEntry>();
        m_reloadPending = true;
    });
    showMessage({});
    setEditing(false);
}

void WordbookDialog::showEvent(QShowEvent *event)
{
    m_releaseEntries.stop();
    if (m_reloadPending)
    {
        m_reloadPending = false;
        m_entries = m_repository.entries();
        refresh();
        m_list->verticalScrollBar()->setValue(m_savedScroll);
    }
    QDialog::showEvent(event);
}

void WordbookDialog::setEditing(bool editing)
{
    m_editing = editing;
    m_manage->setText(editing ? "完成" : "管理");
    m_all->setVisible(editing);
    m_selected->setVisible(editing);
    m_delete->setVisible(editing);
    m_sort->setVisible(!editing);
    m_search->setVisible(!editing);
    refresh();
}

void WordbookDialog::refresh()
{
    const int scroll = m_list->verticalScrollBar()->value();
    closeDetail();
    m_list->clear();
    const bool words = m_tabs->currentIndex() == 0;
    const QString term = m_search->text().trimmed();
    QVector<int> entries;
    entries.reserve(m_entries.size());
    int wordCount = 0;
    for (int i = 0; i < m_entries.size(); ++i)
    {
        const auto &entry = m_entries.at(i);
        const bool isWord = entry.kind == "word";
        wordCount += isWord;
        if (isWord == words && (entry.sourceText.contains(term, Qt::CaseInsensitive) ||
                                entry.translatedText.contains(term, Qt::CaseInsensitive)))
            entries.append(i);
    }
    m_tabs->setTabText(0, QString("单词  %1").arg(wordCount));
    m_tabs->setTabText(1, QString("句子  %1").arg(m_entries.size() - wordCount));
    const int sort = m_sort->currentIndex();
    std::stable_sort(entries.begin(), entries.end(), [this, sort](int left, int right) {
        const auto &a = m_entries.at(left);
        const auto &b = m_entries.at(right);
        if (sort < 2)
            return sort == 0 ? a.updatedAt > b.updatedAt : a.updatedAt < b.updatedAt;
        const int order = a.sourceText.compare(b.sourceText, Qt::CaseInsensitive);
        return sort == 2 ? order < 0 : order > 0;
    });
    QString lastDate;
    const QDate today = QDate::currentDate();
    for (int index : entries)
    {
        const auto &entry = m_entries.at(index);
        if (sort < 2)
        {
            const auto date = updated(entry).date();
            const QString label = date == today ? "今天" : date == today.addDays(-1) ? "昨天"
                                  : date.isValid() ? date.toString("yyyy-MM-dd") : "未知日期";
            if (lastDate != label)
            {
                lastDate = label;
                auto *header = new QListWidgetItem(label, m_list);
                header->setFlags(Qt::NoItemFlags);
                header->setSizeHint({0, 30});
            }
        }
        auto *item = new QListWidgetItem(entry.sourceText, m_list);
        item->setFlags(Qt::ItemIsEnabled | Qt::ItemIsSelectable);
        item->setData(EntryRole, index);
        item->setData(Qt::AccessibleDescriptionRole, entry.translatedText);
        item->setSizeHint({0, words ? 46 : 68});
        if (m_editing)
            item->setCheckState(Qt::Unchecked);
    }
    m_list->setVisible(!entries.isEmpty());
    m_empty->setVisible(entries.isEmpty());
    if (!m_repository.readable())
        m_empty->setText("单词本读取失败，已暂停写入以保护原文件。");
    else if (!term.isEmpty())
        m_empty->setText("没有匹配的收藏");
    else
        m_empty->setText(QString("还没有收藏%1\n\n划选文字后，点击翻译卡片上的 ☆ 即可收藏。")
                             .arg(words ? "单词" : "句子"));
    m_manage->setEnabled(m_editing || !entries.isEmpty());
    m_list->verticalScrollBar()->setValue(scroll);
    updateSelection();
}

void WordbookDialog::updateSelection()
{
    int count = 0;
    int total = 0;
    for (int i = 0; i < m_list->count(); ++i)
    {
        const auto *item = m_list->item(i);
        total += item->data(EntryRole).isValid();
        count += item->checkState() == Qt::Checked;
    }
    m_all->setEnabled(total > 0);
    m_all->setChecked(count && count == total);
    m_all->setText(m_all->isChecked() ? "取消全选" : "全选");
    m_selected->setText(QString("已选 %1 项").arg(count));
    m_delete->setEnabled(count > 0);
}

void WordbookDialog::removeSelected()
{
    QSet<QString> ids;
    QVector<WordbookEntry> deleted;
    for (int i = 0; i < m_list->count(); ++i)
    {
        const auto *item = m_list->item(i);
        if (item->checkState() == Qt::Checked)
        {
            deleted.append(m_entries.at(item->data(EntryRole).toInt()));
            ids.insert(deleted.last().id);
        }
    }
    if (!m_repository.remove(ids))
        return showMessage("删除失败，请检查文件权限后重试");
    m_deleted = std::move(deleted);
    setEditing(false);
    showMessage(QString("已删除 %1 项").arg(m_deleted.size()));
}

void WordbookDialog::showMessage(const QString &text)
{
    m_message->setText(text);
    m_message->setVisible(!text.isEmpty());
    m_undo->setVisible(!m_deleted.isEmpty());
}

void WordbookDialog::closeDetail()
{
    if (!m_detail)
        return;
    emit detailClosed();
    const int row = m_list->row(m_detail);
    m_list->item(row - 1)->setData(ExpandedRole, false);
    delete m_list->takeItem(row);
    m_detail = nullptr;
    m_explanation = nullptr;
    m_explain = nullptr;
    m_explanationFailed = false;
}

void WordbookDialog::setExplanation(const QString &text, bool failed)
{
    if (!m_detail)
        return;
    m_explanation->setPlainText(text);
    m_explain->setText(failed ? "重试 AI 详解" : "收起详解");
    m_explain->setEnabled(true);
    m_explanationFailed = failed;
}

void WordbookDialog::toggleDetail(QListWidgetItem *item)
{
    const bool expanded = item->data(ExpandedRole).toBool();
    closeDetail();
    if (expanded)
        return;

    const auto entry = m_entries.at(item->data(EntryRole).toInt());
    auto *panel = new QWidget;
    panel->setObjectName("detail");
    auto *layout = new QVBoxLayout(panel);
    layout->setContentsMargins(10, 0, 10, 10);
    PronunciationRow *pronunciations = nullptr;
    if (!entry.pronunciations.isEmpty())
    {
        pronunciations = new PronunciationRow(panel);
        pronunciations->setPronunciations(entry.sourceText, entry.pronunciations);
        const auto margins = layout->contentsMargins();
        pronunciations->fitToWidth(m_list->viewport()->width() - margins.left() - margins.right());
        layout->addWidget(pronunciations);
    }
    QStringList lines;
    if (entry.kind == "sentence" || entry.definitions.isEmpty() || entry.sourceText.size() > 16)
        lines << entry.sourceText.toHtmlEscaped();
    if (entry.kind == "sentence" || !core::hasChineseDefinition(entry.definitions))
        lines << entry.translatedText.toHtmlEscaped();
    for (const auto &definition : entry.definitions)
        lines << definition.html();
    auto *text = readOnlyText(panel);
    text->setObjectName("wordbookDetail");
    text->document()->setDocumentMargin(0);
    text->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Ignored);
    // Measure with the list width before the item widget is inserted and laid out.
    text->resize(qMax(100, m_list->viewport()->width() - 32), 180);
    text->setHtml(lines.join("<br>"));
    text->document()->setTextWidth(text->width() - 16);
    layout->addWidget(text);
    auto *buttons = new QHBoxLayout;
    if (!pronunciations)
    {
        auto *speak = createSpeakButton(panel);
        speak->setObjectName("wordbookSpeak");
        connect(speak, &QToolButton::clicked, speak, [source = entry.sourceText] { platform::speakText(source); });
        buttons->addWidget(speak);
    }
    const int baseHeight = qBound(92, 64 + qCeil(text->document()->size().height()), 238);
    m_explanation = readOnlyText(panel);
    m_explanation->setObjectName("wordbookExplanation");
    m_explanation->setFixedHeight(84);
    m_explanation->hide();
    layout->addWidget(m_explanation);
    const auto updateHeight = [this, baseHeight, pronunciations, layout] {
        const int audioHeight = pronunciations ? pronunciations->height() + layout->spacing() : 0;
        const int explanationHeight = m_explanation->isHidden() ? 0 : m_explanation->height() + layout->spacing();
        m_detail->setSizeHint({0, baseHeight + audioHeight + explanationHeight});
    };
    m_explain = new QPushButton("AI 详解", panel);
    m_explain->setAutoDefault(false);
    buttons->addWidget(m_explain);
    connect(m_explain, &QPushButton::clicked, this, [this, entry, updateHeight] {
        const bool retry = m_explanationFailed;
        const bool expand = retry || m_explanation->isHidden();
        m_explanation->setVisible(expand);
        updateHeight();
        m_list->scrollToItem(m_detail);
        m_explain->setText(expand ? "收起详解" : "AI 详解");
        if (expand && (retry || m_explanation->toPlainText().isEmpty()))
        {
            m_explanationFailed = false;
            m_explanation->setPlainText("正在生成详解…");
            m_explain->setEnabled(false);
            emit explanationRequested(entry.sourceText, entry.translatedText);
        }
    });
    m_explain->setObjectName("wordbookExplain");
    m_explain->setToolTip("将原文和译文发送给 AI，按语境解释");
    buttons->addStretch();
    auto *copy = new QToolButton(panel);
    copy->setObjectName("wordbookCopy");
    copy->setIcon(QIcon(":/resources/translation-copy.svg"));
    copy->setToolTip(core::hasChineseDefinition(entry.definitions) ? "复制释义" : "复制译文");
    copy->setAccessibleName(copy->toolTip());
    copy->setAutoRaise(true);
    copy->setFixedSize(30, 30);
    connect(copy, &QToolButton::clicked, copy, [entry] { QApplication::clipboard()->setText(entry.translatedText); });
    buttons->addWidget(copy);
    layout->addLayout(buttons);
    item->setData(ExpandedRole, true);
    m_detail = new QListWidgetItem;
    m_detail->setFlags(Qt::ItemIsEnabled);
    updateHeight();
    if (pronunciations)
        connect(pronunciations, &PronunciationRow::heightChanged, panel, updateHeight);
    m_list->insertItem(m_list->row(item) + 1, m_detail);
    m_list->setItemWidget(m_detail, panel);
    m_list->scrollToItem(m_detail);
}

} // namespace snipaste::ui
