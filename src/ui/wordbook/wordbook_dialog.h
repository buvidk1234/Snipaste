#pragma once

#include <QDialog>
#include <memory>

namespace snipaste::core
{
class WordbookRepository;
}

class QComboBox;
class QLabel;
class QTabWidget;
class QTableWidget;
class QToolButton;
class QWidget;

namespace snipaste::ui
{

class WordbookDialog final : public QDialog
{
  public:
    explicit WordbookDialog(core::WordbookRepository &repository, QWidget *parent = nullptr);
    ~WordbookDialog() override;

  private:
    struct Page;
    QWidget *createPage(const QString &kind, QWidget *parent);
    void refreshPage(Page &page);
    void refreshCurrentPage();
    void setEditing(Page &page, bool editing);
    core::WordbookRepository &m_repository;
    QTabWidget *m_tabs = nullptr;
    std::unique_ptr<Page> m_words;
    std::unique_ptr<Page> m_sentences;
};

} // namespace snipaste::ui
