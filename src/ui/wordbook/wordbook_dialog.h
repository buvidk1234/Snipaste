#pragma once

#include "core/translation/wordbook_repository.h"

#include <QDialog>
#include <QTimer>

class QComboBox;
class QLabel;
class QLineEdit;
class QListWidget;
class QListWidgetItem;
class QPushButton;
class QTabBar;
class QTextEdit;

namespace snipaste::ui
{

class WordbookDialog final : public QDialog
{
    Q_OBJECT

  public:
    explicit WordbookDialog(core::WordbookRepository &repository, QWidget *parent = nullptr);

    void setExplanation(const QString &text, bool failed = false);

  signals:
    void explanationRequested(const QString &source, const QString &translation);
    void detailClosed();

  protected:
    void showEvent(QShowEvent *event) override;

  private:
    void closeDetail();
    void refresh();
    void toggleDetail(QListWidgetItem *item);
    void setEditing(bool editing);
    void updateSelection();
    void removeSelected();
    void showMessage(const QString &text);

    core::WordbookRepository &m_repository;
    QTabBar *m_tabs;
    QLineEdit *m_search;
    QComboBox *m_sort;
    QListWidget *m_list;
    QLabel *m_empty;
    QPushButton *m_manage;
    QPushButton *m_all;
    QLabel *m_selected;
    QPushButton *m_delete;
    QLabel *m_message;
    QPushButton *m_undo;
    QListWidgetItem *m_detail = nullptr;
    QTextEdit *m_explanation = nullptr;
    QPushButton *m_explain = nullptr;
    QTimer m_releaseEntries{this};
    int m_savedScroll = 0;
    bool m_reloadPending = false;
    QVector<core::WordbookEntry> m_entries;
    QVector<core::WordbookEntry> m_deleted;
    bool m_editing = false;
    bool m_explanationFailed = false;
};

} // namespace snipaste::ui
