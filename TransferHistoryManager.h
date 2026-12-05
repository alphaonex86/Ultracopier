/** \file TransferHistoryManager.h
\brief Persistent manager for Copy/Move transfer history
\licence GPL3, see the file COPYING */

#ifndef TRANSFER_HISTORY_MANAGER_H
#define TRANSFER_HISTORY_MANAGER_H

#include <QObject>
#include <QString>
#include <cstdint>
#include <string>
#include <vector>

#include "StructEnumDefinition.h"

struct TransferHistoryEntry
{
    uint64_t id;
    QString timestamp;
    Ultracopier::CopyMode mode;
    std::vector<std::string> sources;
    std::string destination;
    uint64_t totalFiles;
    uint64_t totalBytes;
    QString status;
};

class TransferHistoryManager : public QObject
{
    Q_OBJECT
public:
    explicit TransferHistoryManager(QObject *parent = nullptr);
    ~TransferHistoryManager();

    static TransferHistoryManager *transferHistoryManager;

    uint64_t addEntry(const Ultracopier::CopyMode &mode,
                      const std::vector<std::string> &sources,
                      const std::string &destination);
    void updateEntryStatus(const uint64_t &id,
                           const QString &status,
                           const uint64_t &totalFiles = 0,
                           const uint64_t &totalBytes = 0);
    void removeEntries(const std::vector<uint64_t> &ids);
    void clearHistory();

    const std::vector<TransferHistoryEntry> &entries() const;
    bool findEntry(const uint64_t &id, TransferHistoryEntry &out) const;

    bool isEnabled() const;
    void setEnabled(bool enabled);

    int maxEntries() const;
    void setMaxEntries(int limit);

    QString storageFilePath() const;

    static std::string normalizePath(const std::string &path);

signals:
    void historyChanged() const;

private slots:
    void onOptionValueChanged(const std::string &group, const std::string &name, const std::string &value);

private:
    void load();
    void save() const;
    void pruneToLimit();

    std::vector<TransferHistoryEntry> m_entries;
    uint64_t m_nextId;
    QString m_storagePath;
};

#endif // TRANSFER_HISTORY_MANAGER_H
