/** \file TransferHistoryDialog.cpp
\brief Dialog to browse, configure, and replay past Copy/Move transfers
\licence GPL3, see the file COPYING */

#include "TransferHistoryDialog.h"
#include "FacilityEngine.h"
#include "OptionEngine.h"

#include <QAction>
#include <QCheckBox>
#include <QComboBox>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSpinBox>
#include <QTreeWidget>
#include <QVBoxLayout>

TransferHistoryDialog::TransferHistoryDialog(QWidget *parent) :
    QDialog(parent),
    m_targetInstanceId(0)
{
    setWindowTitle(tr("Transfer History - Ultracopier"));
    resize(860, 560);

    QVBoxLayout *mainLayout = new QVBoxLayout(this);
    mainLayout->setSpacing(8);

    // Filter row
    QHBoxLayout *filterLayout = new QHBoxLayout();
    m_searchEdit = new QLineEdit(this);
    m_searchEdit->setPlaceholderText(tr("Filter by source, destination, date, or status..."));
    m_searchEdit->setClearButtonEnabled(true);

    m_modeFilter = new QComboBox(this);
    m_modeFilter->addItem(tr("All modes"), QStringLiteral("All"));
    m_modeFilter->addItem(tr("Copy only"), QStringLiteral("Copy"));
    m_modeFilter->addItem(tr("Move only"), QStringLiteral("Move"));

    m_countLabel = new QLabel(this);
    m_countLabel->setAlignment(Qt::AlignRight | Qt::AlignVCenter);

    filterLayout->addWidget(m_searchEdit, 1);
    filterLayout->addWidget(m_modeFilter);
    filterLayout->addWidget(m_countLabel);
    mainLayout->addLayout(filterLayout);

    // History table
    m_treeWidget = new QTreeWidget(this);
    m_treeWidget->setColumnCount(6);
    m_treeWidget->setHeaderLabels(QStringList()
                                  << tr("Date / Time")
                                  << tr("Mode")
                                  << tr("Source(s)")
                                  << tr("Destination")
                                  << tr("Size / Files")
                                  << tr("Status"));
    m_treeWidget->setRootIsDecorated(false);
    m_treeWidget->setAlternatingRowColors(true);
    m_treeWidget->setSelectionMode(QAbstractItemView::ExtendedSelection);
    m_treeWidget->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_treeWidget->setUniformRowHeights(true);
    m_treeWidget->setContextMenuPolicy(Qt::CustomContextMenu);
    m_treeWidget->header()->setStretchLastSection(false);
    m_treeWidget->header()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
    m_treeWidget->header()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
    m_treeWidget->header()->setSectionResizeMode(2, QHeaderView::Stretch);
    m_treeWidget->header()->setSectionResizeMode(3, QHeaderView::Stretch);
    m_treeWidget->header()->setSectionResizeMode(4, QHeaderView::ResizeToContents);
    m_treeWidget->header()->setSectionResizeMode(5, QHeaderView::ResizeToContents);
    mainLayout->addWidget(m_treeWidget, 1);

    // Selected entry full details
    m_detailsEdit = new QPlainTextEdit(this);
    m_detailsEdit->setReadOnly(true);
    m_detailsEdit->setMaximumHeight(92);
    m_detailsEdit->setPlaceholderText(tr("Select a history item to view full source and destination paths."));
    mainLayout->addWidget(m_detailsEdit);

    // Replay action buttons
    m_addToCurrentWindowCheck = new QCheckBox(tr("Queue into active transfer window (if compatible)"), this);
    m_addToCurrentWindowCheck->setVisible(false);
    mainLayout->addWidget(m_addToCurrentWindowCheck);

    QHBoxLayout *actionLayout = new QHBoxLayout();
    m_btnCopySame = new QPushButton(tr("Copy to Same Destination"), this);
    m_btnCopyOther = new QPushButton(tr("Copy to Another Destination..."), this);
    m_btnMoveSame = new QPushButton(tr("Move to Same Destination"), this);
    m_btnMoveOther = new QPushButton(tr("Move to Another Destination..."), this);

    m_btnCopySame->setToolTip(tr("Re-copy the selected source item(s) to the original destination folder"));
    m_btnCopyOther->setToolTip(tr("Choose a new destination folder and copy the selected source item(s) there"));
    m_btnMoveSame->setToolTip(tr("Move the selected source item(s) to the original destination folder"));
    m_btnMoveOther->setToolTip(tr("Choose a new destination folder and move the selected source item(s) there"));

    actionLayout->addWidget(m_btnCopySame);
    actionLayout->addWidget(m_btnCopyOther);
    actionLayout->addWidget(m_btnMoveSame);
    actionLayout->addWidget(m_btnMoveOther);
    actionLayout->addStretch();
    mainLayout->addLayout(actionLayout);

    // Options and management row
    QHBoxLayout *bottomLayout = new QHBoxLayout();
    m_recordHistoryCheck = new QCheckBox(tr("Record transfer history"), this);
    QLabel *maxLabel = new QLabel(tr("Max items:"), this);
    m_maxEntriesSpin = new QSpinBox(this);
    m_maxEntriesSpin->setRange(10, 5000);
    m_maxEntriesSpin->setSingleStep(50);

    m_btnRemove = new QPushButton(tr("Remove Selected"), this);
    m_btnClear = new QPushButton(tr("Clear History"), this);
    m_btnClose = new QPushButton(tr("Close"), this);

    bottomLayout->addWidget(m_recordHistoryCheck);
    bottomLayout->addSpacing(10);
    bottomLayout->addWidget(maxLabel);
    bottomLayout->addWidget(m_maxEntriesSpin);
    bottomLayout->addStretch();
    bottomLayout->addWidget(m_btnRemove);
    bottomLayout->addWidget(m_btnClear);
    bottomLayout->addWidget(m_btnClose);
    mainLayout->addLayout(bottomLayout);

    // Signals
    connect(m_searchEdit, &QLineEdit::textChanged, this, &TransferHistoryDialog::onFilterChanged);
    connect(m_modeFilter, static_cast<void(QComboBox::*)(int)>(&QComboBox::currentIndexChanged),
            this, &TransferHistoryDialog::onFilterChanged);
    connect(m_treeWidget, &QTreeWidget::itemSelectionChanged, this, &TransferHistoryDialog::onSelectionChanged);
    connect(m_treeWidget, &QTreeWidget::customContextMenuRequested, this, &TransferHistoryDialog::onContextMenuRequested);
    connect(m_treeWidget, &QTreeWidget::itemDoubleClicked, this, &TransferHistoryDialog::onItemDoubleClicked);

    connect(m_btnCopySame, &QPushButton::clicked, this, &TransferHistoryDialog::onCopySameDestination);
    connect(m_btnCopyOther, &QPushButton::clicked, this, &TransferHistoryDialog::onCopyOtherDestination);
    connect(m_btnMoveSame, &QPushButton::clicked, this, &TransferHistoryDialog::onMoveSameDestination);
    connect(m_btnMoveOther, &QPushButton::clicked, this, &TransferHistoryDialog::onMoveOtherDestination);

    connect(m_btnRemove, &QPushButton::clicked, this, &TransferHistoryDialog::onRemoveSelected);
    connect(m_btnClear, &QPushButton::clicked, this, &TransferHistoryDialog::onClearHistory);
    connect(m_btnClose, &QPushButton::clicked, this, &QDialog::close);

    connect(m_recordHistoryCheck, &QCheckBox::toggled, this, &TransferHistoryDialog::onRecordToggled);
    connect(m_maxEntriesSpin, static_cast<void(QSpinBox::*)(int)>(&QSpinBox::valueChanged),
            this, &TransferHistoryDialog::onMaxEntriesChanged);

    if(TransferHistoryManager::transferHistoryManager != nullptr)
        connect(TransferHistoryManager::transferHistoryManager, &TransferHistoryManager::historyChanged,
                this, &TransferHistoryDialog::refreshHistory);
    if(OptionEngine::optionEngine != nullptr)
        connect(OptionEngine::optionEngine, &OptionEngine::newOptionValue,
                this, &TransferHistoryDialog::onOptionValueChanged);

    syncOptionsFromEngine();
    refreshHistory();
}

TransferHistoryDialog::~TransferHistoryDialog()
{
}

void TransferHistoryDialog::showHistory(unsigned int targetInstanceId)
{
    m_targetInstanceId = targetInstanceId;
    const bool hasTargetWindow = (m_targetInstanceId != 0);
    m_addToCurrentWindowCheck->setVisible(hasTargetWindow);
    m_addToCurrentWindowCheck->setChecked(hasTargetWindow);

    syncOptionsFromEngine();
    refreshHistory();
    show();
    raise();
    activateWindow();
}

void TransferHistoryDialog::syncOptionsFromEngine()
{
    if(TransferHistoryManager::transferHistoryManager == nullptr)
        return;
    const bool prevRecord = m_recordHistoryCheck->blockSignals(true);
    m_recordHistoryCheck->setChecked(TransferHistoryManager::transferHistoryManager->isEnabled());
    m_recordHistoryCheck->blockSignals(prevRecord);

    const bool prevMax = m_maxEntriesSpin->blockSignals(true);
    m_maxEntriesSpin->setValue(TransferHistoryManager::transferHistoryManager->maxEntries());
    m_maxEntriesSpin->blockSignals(prevMax);
}

void TransferHistoryDialog::onOptionValueChanged(const std::string &group, const std::string &name, const std::string &value)
{
    Q_UNUSED(value);
    if(group == "TransferHistory" && (name == "enabled" || name == "maxEntries"))
        syncOptionsFromEngine();
}

QString TransferHistoryDialog::summarizeSources(const std::vector<std::string> &sources)
{
    if(sources.empty())
        return QString();
    const QString firstPath = QString::fromStdString(sources.front());
    QFileInfo fi(firstPath);
    QString base = fi.fileName();
    if(base.isEmpty())
        base = firstPath;
    if(sources.size() == 1)
        return base;
    return tr("%1 (+%2 more)").arg(base).arg(static_cast<qulonglong>(sources.size() - 1));
}

QString TransferHistoryDialog::formatSizeAndFiles(uint64_t totalFiles, uint64_t totalBytes)
{
    if(totalFiles == 0 && totalBytes == 0)
        return QStringLiteral("-");
    QStringList parts;
    if(totalBytes > 0)
        parts << QString::fromStdString(FacilityEngine::facilityEngine.sizeToString(static_cast<double>(totalBytes)));
    if(totalFiles > 0)
        parts << (totalFiles == 1 ? tr("1 file") : tr("%1 files").arg(static_cast<qulonglong>(totalFiles)));
    return parts.join(QStringLiteral(" / "));
}

void TransferHistoryDialog::refreshHistory()
{
    if(TransferHistoryManager::transferHistoryManager == nullptr)
        return;

    // Remember current selection ID
    uint64_t selectedId = 0;
    const QList<QTreeWidgetItem *> currentSel = m_treeWidget->selectedItems();
    if(currentSel.size() == 1)
        selectedId = currentSel.first()->data(0, Qt::UserRole).toULongLong();

    const QString filterText = m_searchEdit->text().trimmed();
    const QString modeFilter = m_modeFilter->currentData().toString();

    m_treeWidget->clear();
    const std::vector<TransferHistoryEntry> &entries = TransferHistoryManager::transferHistoryManager->entries();
    size_t shownCount = 0;

    for(const TransferHistoryEntry &entry : entries)
    {
        const QString modeStr = (entry.mode == Ultracopier::Move) ? QStringLiteral("Move") : QStringLiteral("Copy");
        if(modeFilter != QStringLiteral("All") && modeStr != modeFilter)
            continue;

        const QString destStr = QString::fromStdString(entry.destination);
        QStringList allSources;
        allSources.reserve(static_cast<int>(entry.sources.size()));
        for(const std::string &src : entry.sources)
            allSources << QString::fromStdString(src);
        const QString joinedSources = allSources.join(QStringLiteral("\n"));

        if(!filterText.isEmpty())
        {
            const bool match = entry.timestamp.contains(filterText, Qt::CaseInsensitive)
                               || modeStr.contains(filterText, Qt::CaseInsensitive)
                               || joinedSources.contains(filterText, Qt::CaseInsensitive)
                               || destStr.contains(filterText, Qt::CaseInsensitive)
                               || entry.status.contains(filterText, Qt::CaseInsensitive);
            if(!match)
                continue;
        }

        QTreeWidgetItem *item = new QTreeWidgetItem(m_treeWidget);
        item->setData(0, Qt::UserRole, static_cast<qulonglong>(entry.id));
        item->setText(0, entry.timestamp);
        item->setText(1, modeStr);
        item->setText(2, summarizeSources(entry.sources));
        item->setToolTip(2, joinedSources);
        item->setText(3, destStr);
        item->setToolTip(3, destStr);
        item->setText(4, formatSizeAndFiles(entry.totalFiles, entry.totalBytes));
        item->setText(5, entry.status);

        if(selectedId != 0 && entry.id == selectedId)
            item->setSelected(true);
        shownCount++;
    }

    m_countLabel->setText(tr("%1 of %2 item(s)")
                              .arg(static_cast<qulonglong>(shownCount))
                              .arg(static_cast<qulonglong>(entries.size())));
    onSelectionChanged();
}

void TransferHistoryDialog::onFilterChanged()
{
    refreshHistory();
}

bool TransferHistoryDialog::getSelectedEntry(TransferHistoryEntry &out) const
{
    if(TransferHistoryManager::transferHistoryManager == nullptr)
        return false;
    const QList<QTreeWidgetItem *> sel = m_treeWidget->selectedItems();
    if(sel.size() != 1)
        return false;
    const uint64_t id = sel.first()->data(0, Qt::UserRole).toULongLong();
    return TransferHistoryManager::transferHistoryManager->findEntry(id, out);
}

void TransferHistoryDialog::onSelectionChanged()
{
    TransferHistoryEntry entry;
    if(getSelectedEntry(entry))
    {
        QStringList lines;
        lines << tr("Mode: %1   |   Date: %2   |   Status: %3")
                     .arg(entry.mode == Ultracopier::Move ? tr("Move") : tr("Copy"))
                     .arg(entry.timestamp)
                     .arg(entry.status);
        lines << tr("Destination: %1%2")
                     .arg(QString::fromStdString(entry.destination))
                     .arg(QFileInfo::exists(QString::fromStdString(entry.destination)) ? QString() : tr("  [not found]"));
        lines << tr("Source(s):");
        for(const std::string &src : entry.sources)
        {
            const QString qsrc = QString::fromStdString(src);
            lines << QStringLiteral("  - ") + qsrc + (QFileInfo::exists(qsrc) ? QString() : tr("  [missing]"));
        }
        m_detailsEdit->setPlainText(lines.join(QStringLiteral("\n")));
    }
    else
    {
        const int selCount = m_treeWidget->selectedItems().size();
        if(selCount > 1)
            m_detailsEdit->setPlainText(tr("%1 items selected. Select a single item to re-copy or move.").arg(selCount));
        else
            m_detailsEdit->clear();
    }
    updateButtonStates();
}

void TransferHistoryDialog::updateButtonStates()
{
    const int selCount = m_treeWidget->selectedItems().size();
    const bool singleSelected = (selCount == 1);
    m_btnCopySame->setEnabled(singleSelected);
    m_btnCopyOther->setEnabled(singleSelected);
    m_btnMoveSame->setEnabled(singleSelected);
    m_btnMoveOther->setEnabled(singleSelected);
    m_btnRemove->setEnabled(selCount > 0);
    const bool hasAny = (TransferHistoryManager::transferHistoryManager != nullptr
                         && !TransferHistoryManager::transferHistoryManager->entries().empty());
    m_btnClear->setEnabled(hasAny);
}

void TransferHistoryDialog::onContextMenuRequested(const QPoint &pos)
{
    QTreeWidgetItem *item = m_treeWidget->itemAt(pos);
    if(item == nullptr)
        return;
    if(!item->isSelected())
    {
        m_treeWidget->clearSelection();
        item->setSelected(true);
    }

    QMenu contextMenu(this);
    const bool singleSelected = (m_treeWidget->selectedItems().size() == 1);
    if(singleSelected)
    {
        QAction *actCopySame = contextMenu.addAction(tr("Copy to Same Destination"));
        QAction *actCopyOther = contextMenu.addAction(tr("Copy to Another Destination..."));
        contextMenu.addSeparator();
        QAction *actMoveSame = contextMenu.addAction(tr("Move to Same Destination"));
        QAction *actMoveOther = contextMenu.addAction(tr("Move to Another Destination..."));
        contextMenu.addSeparator();

        connect(actCopySame, &QAction::triggered, this, &TransferHistoryDialog::onCopySameDestination);
        connect(actCopyOther, &QAction::triggered, this, &TransferHistoryDialog::onCopyOtherDestination);
        connect(actMoveSame, &QAction::triggered, this, &TransferHistoryDialog::onMoveSameDestination);
        connect(actMoveOther, &QAction::triggered, this, &TransferHistoryDialog::onMoveOtherDestination);
    }
    QAction *actRemove = contextMenu.addAction(tr("Remove from History"));
    connect(actRemove, &QAction::triggered, this, &TransferHistoryDialog::onRemoveSelected);
    contextMenu.exec(m_treeWidget->viewport()->mapToGlobal(pos));
}

void TransferHistoryDialog::onItemDoubleClicked(QTreeWidgetItem *item, int column)
{
    Q_UNUSED(item);
    Q_UNUSED(column);
    onCopyOtherDestination();
}

void TransferHistoryDialog::triggerReplay(Ultracopier::CopyMode mode, bool chooseNewDestination)
{
    TransferHistoryEntry entry;
    if(!getSelectedEntry(entry))
        return;

    std::vector<std::string> existingSources;
    QStringList missingSources;
    for(const std::string &src : entry.sources)
    {
        const QString qsrc = QString::fromStdString(src);
        if(QFileInfo::exists(qsrc))
            existingSources.push_back(src);
        else
            missingSources << qsrc;
    }

    if(existingSources.empty())
    {
        QMessageBox::warning(this,
                             tr("Source Not Found"),
                             tr("None of the source files/folders exist anymore:\n\n%1")
                                 .arg(missingSources.join(QStringLiteral("\n"))));
        return;
    }

    if(!missingSources.isEmpty())
    {
        const QMessageBox::StandardButton reply = QMessageBox::question(
            this,
            tr("Some Sources Missing"),
            tr("Some source items no longer exist:\n\n%1\n\nContinue with the remaining %2 existing item(s)?")
                .arg(missingSources.join(QStringLiteral("\n")))
                .arg(static_cast<qulonglong>(existingSources.size())),
            QMessageBox::Yes | QMessageBox::No,
            QMessageBox::No);
        if(reply != QMessageBox::Yes)
            return;
    }

    std::string destination = entry.destination;
    if(chooseNewDestination)
    {
        QString startDir = QString::fromStdString(entry.destination);
        if(!QFileInfo::exists(startDir))
            startDir = QFileInfo(startDir).absolutePath();
        if(!QFileInfo::exists(startDir))
            startDir = QDir::homePath();

        const QString picked = QFileDialog::getExistingDirectory(
            this,
            mode == Ultracopier::Move ? tr("Select Destination Directory for Move") : tr("Select Destination Directory for Copy"),
            startDir,
            QFileDialog::ShowDirsOnly | QFileDialog::DontResolveSymlinks);
        if(picked.isEmpty())
            return;
        destination = picked.toStdString();
    }
    else
    {
        const QString qdest = QString::fromStdString(destination);
        if(!QDir(qdest).exists())
        {
            const QMessageBox::StandardButton reply = QMessageBox::question(
                this,
                tr("Destination Not Found"),
                tr("The original destination folder does not exist:\n\n%1\n\nDo you want to create it?").arg(qdest),
                QMessageBox::Yes | QMessageBox::No,
                QMessageBox::Yes);
            if(reply == QMessageBox::Yes)
            {
                if(!QDir().mkpath(qdest))
                {
                    QMessageBox::critical(this, tr("Error"), tr("Unable to create destination folder:\n%1").arg(qdest));
                    return;
                }
            }
            else
                return;
        }
    }

    const unsigned int targetId = (m_addToCurrentWindowCheck->isVisible() && m_addToCurrentWindowCheck->isChecked())
                                      ? m_targetInstanceId
                                      : 0;
    emit startTransferFromHistory(mode, existingSources, destination, targetId);
}

void TransferHistoryDialog::onCopySameDestination()
{
    triggerReplay(Ultracopier::Copy, false);
}

void TransferHistoryDialog::onCopyOtherDestination()
{
    triggerReplay(Ultracopier::Copy, true);
}

void TransferHistoryDialog::onMoveSameDestination()
{
    triggerReplay(Ultracopier::Move, false);
}

void TransferHistoryDialog::onMoveOtherDestination()
{
    triggerReplay(Ultracopier::Move, true);
}

void TransferHistoryDialog::onRemoveSelected()
{
    if(TransferHistoryManager::transferHistoryManager == nullptr)
        return;
    const QList<QTreeWidgetItem *> sel = m_treeWidget->selectedItems();
    if(sel.isEmpty())
        return;
    std::vector<uint64_t> ids;
    ids.reserve(static_cast<size_t>(sel.size()));
    for(QTreeWidgetItem *item : sel)
        ids.push_back(item->data(0, Qt::UserRole).toULongLong());
    TransferHistoryManager::transferHistoryManager->removeEntries(ids);
}

void TransferHistoryDialog::onClearHistory()
{
    if(TransferHistoryManager::transferHistoryManager == nullptr)
        return;
    const QMessageBox::StandardButton reply = QMessageBox::question(
        this,
        tr("Clear Transfer History"),
        tr("Remove all entries from transfer history?"),
        QMessageBox::Yes | QMessageBox::No,
        QMessageBox::No);
    if(reply == QMessageBox::Yes)
        TransferHistoryManager::transferHistoryManager->clearHistory();
}

void TransferHistoryDialog::onRecordToggled(bool checked)
{
    if(TransferHistoryManager::transferHistoryManager != nullptr)
        TransferHistoryManager::transferHistoryManager->setEnabled(checked);
}

void TransferHistoryDialog::onMaxEntriesChanged(int value)
{
    if(TransferHistoryManager::transferHistoryManager != nullptr)
        TransferHistoryManager::transferHistoryManager->setMaxEntries(value);
}
