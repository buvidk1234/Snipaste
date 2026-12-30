#pragma once

#include <QImage>
#include <QList>
#include <QObject>
#include <QPointer>
#include <QRect>
#include <QSize>
#include <QString>
#include <QTimer>
#include <functional>

namespace snipin::ui
{

class PasteWindow;

struct PasteWindowSettings
{
    bool resizeEnabled = true;
    bool exchangeNavigationKeys = false;
    qint64 maxNetworkImageBytes = 20LL * 1024 * 1024;
    int maxSize = 12000;
    QSize thumbnailSize = QSize(62, 62);
    bool wheelCenter = false;
    bool resetTransform = true;
    bool disableDpiScaling = false;
    bool helpKeys = false;
    bool closeConfirm = true;
    bool destroyConfirm = true;
    bool shadowEnabled = true;
#ifdef Q_OS_MACOS
    QColor shadowColor = QColor(60, 68, 80, 100);
#endif
    QString backgroundMode = QStringLiteral("伪透明");
    bool smoothScale = true;
    QString escapeAction = QStringLiteral("关闭贴图");
    QString shiftEscapeAction = QStringLiteral("销毁贴图");
    QStringList mouseActions;
    bool virtualDesktopPinned = false;
    bool flashTransparency = true;
    bool keepOnDrag = false;
    int copyAsFileMode = 2;

    bool operator==(const PasteWindowSettings &) const = default;
};

class PasteManager final : public QObject
{
    Q_OBJECT

  public:
    explicit PasteManager(QObject *parent = nullptr);
    ~PasteManager() override;
    void prepareEditorCache();

    PasteWindow *createPaste(const QImage &image);
    PasteWindow *pasteClipboard(const QImage &image);
    void rememberCapture(const QImage &image, const QRect &globalRegion);
    void applyWindowSettings(PasteWindowSettings settings);
    void setUseCapturePosition(bool enabled);
    void setDefaultOpacity(qreal opacity);
    void setShadowEnabled(bool enabled);
    void setDisableDpiScaling(bool enabled);
    void setMagneticAttachThreshold(int pixels);
    void setHiddenForFileDialog(bool hidden);
    void setFlashNew(bool enabled);
    void setActivateNew(bool enabled);
    void setFlashTransparency(bool enabled);
    void setFlashGroupSwitch(bool enabled);
    void setHideAllOnPasteKey(bool enabled);
    PasteWindow *createPasteAtPosition(const QImage &image, const QPoint &globalPosition);
    void setRestoreCount(int count);
    void toggleAll();
    void showAll();
    void hideAll();
    void switchGroup();
    void switchGroup(int index);
    int createGroup(const QString &name = {});
    void renameGroup(int index, const QString &name);
    void moveGroup(int from, int to);
    void moveWindowInGroup(int groupIndex, int from, int to);
    void moveWindowToGroup(PasteWindow *window, int index);
    QList<PasteWindow *> windowsInGroup(int index) const;
    QStringList groupNames() const;
    int groupIndexOf(PasteWindow *window) const;
    int activeGroup() const;
    void showGroup(int index);
    void emptyCurrentGroup();
    void toggleSolo();
    bool soloMode() const;
    void clearSelection();
    void selectAllVisible();
    int selectedCount() const;
    void destroySelected();
    void moveSelectedToGroup(int index);
    void toggleClickThroughSelected();
    // Toggle the pin directly under the mouse.  If no pin is under the
    // cursor, clear click-through on every pin as in Snipin's global action.
    void toggleClickThroughAtCursor(const QPoint &globalPosition);
    void disableClickThroughAll();
    void moveSelectedBy(const QPoint &delta);
    void destroyAll();
    void loadState(const QString &directory);
    void saveState(const QString &directory) const;
    int visibleCount() const;
    int groupCount() const;

  private:
    struct Group
    {
        QString name;
        QList<QPointer<PasteWindow>> windows;
    };

    void applyWindowSettings(PasteWindow *window);
    void syncWindow(PasteWindow *window, const PasteWindowSettings *previous);
    PasteWindow *createWindow(const QImage &image);
    void forEachWindow(const std::function<void(PasteWindow *)> &action);
    void prune();
    void setGroupVisible(int groupIndex, bool visible);
#ifdef Q_OS_MACOS
    void endSoloWithoutRestoring();
#endif
    void onWindowActivated(PasteWindow *window, Qt::KeyboardModifiers modifiers);
    void connectWindow(PasteWindow *window);
    void snapWindowToNearby(PasteWindow *window);
    void onWindowClosed(PasteWindow *window);
    void trimClosed();
    PasteWindow *restoreClosedAt(qsizetype index);

    QList<Group> m_groups;
    QPointer<PasteWindow> m_preparedWindow;
    QTimer m_prepareEditorTimer;
    int m_activeGroup = 0;
    QList<QPointer<PasteWindow>> m_selected;
    QList<QPointer<PasteWindow>> m_closed;
    // Keep only a signature of the last clipboard image.  The full image is
    // already owned by the active/closed pin and need not stay resident in
    // the manager just to detect a repeated paste.
    quint64 m_lastClipboardFingerprint = 0;
    QSize m_lastClipboardSize;
    QRect m_captureRegion;
    quint64 m_captureFingerprint = 0;
    qint64 m_captureImageKey = 0;
    QSize m_captureSize;
    bool m_captureAwaitingPaste = false;
    PasteWindowSettings m_windowSettings;
    bool m_useCapturePosition = true;
    qreal m_defaultOpacity = 1.0;
    int m_magneticAttachThreshold = 0;
    int m_restoreCount = 1;
    bool m_soloMode = false;
    bool m_hiddenForFileDialog = false;
    bool m_flashNew = true;
    bool m_activateNew = true;
    bool m_flashGroupSwitch = true;
    bool m_hideAllOnPasteKey = false;
    QList<QPointer<PasteWindow>> m_fileDialogVisible;
};

} // namespace snipin::ui
