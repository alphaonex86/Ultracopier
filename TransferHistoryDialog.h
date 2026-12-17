/** \file TransferHistoryDialog.h
\brief Dialog to browse, configure, and replay past Copy/Move transfers
\licence GPL3, see the file COPYING */

#ifndef TRANSFER_HISTORY_DIALOG_H
#define TRANSFER_HISTORY_DIALOG_H

#include <QDialog>
#include <cstdint>
#include <string>
#include <vector>

#include "StructEnumDefinition.h"
#include "TransferHistoryManager.h"

class QCheckBox;
class QComboBox;
class QLabel;
class QLineEdit;
class QPlainTextEdit;
class QPushButton;
class QSpinBox;
class QTreeWidget;
class QTreeWidgetItem;

class TransferHistoryDialog : public QDialog
{
    Q_OBJECT
public:
    explicit TransferHistoryDialog(QWidget *parent = nullptr);
    ~TransferHistoryDialog();

public slots:
    void showHistory(unsigned int targetInstanceId = 0);
    void refreshHistory();

signals:
    void startTransferFromHistory(const Ultracopier::CopyMode &mode,
                                  const std::vector<std::string> &sources,
                                  const std::string &destination,
                                  unsigned int targetInstanceId) const;

private slots:
    void onFilterChanged();
    void onSelectionChanged();
    void onContextMenuRequested(const QPoint &pos);
    void onItemDoubleClicked(QTreeWidgetItem *item, int column);
    void onCopySameDestination();
    void onCopyOtherDestination();
    void onMoveSameDestination();
    void onMoveOtherDestination();
    void onRemoveSelected();
    void onClearHistory();
    void onRecordToggled(bool checked);
    void onMaxEntriesChanged(int value);
    void onOptionValueChanged(const std::string &group, const std::string &name, const std::string &value);

private:
    bool getSelectedEntry(TransferHistoryEntry &out) const;
    void triggerReplay(Ultracopier::CopyMode mode, bool chooseNewDestination);
    void syncOptionsFromEngine();
    void updateButtonStates();
    static QString summarizeSources(const std::vector<std::string> &sources);
    static QString formatSizeAndFiles(uint64_t totalFiles, uint64_t totalBytes);

    unsigned int m_targetInstanceId;

    QLineEdit *m_searchEdit;
    QComboBox *m_modeFilter;
    QLabel *m_countLabel;
    QTreeWidget *m_treeWidget;
    QPlainTextEdit *m_detailsEdit;

    QCheckBox *m_addToCurrentWindowCheck;
    QPushButton *m_btnCopySame;
    QPushButton *m_btnCopyOther;
    QPushButton *m_btnMoveSame;
    QPushButton *m_btnMoveOther;

    QCheckBox *m_recordHistoryCheck;
    QSpinBox *m_maxEntriesSpin;
    QPushButton *m_btnRemove;
    QPushButton *m_btnClear;
    QPushButton *m_btnClose;
};

#endif // TRANSFER_HISTORY_DIALOG_H
