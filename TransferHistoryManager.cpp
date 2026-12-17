/** \file TransferHistoryManager.cpp
\brief Persistent manager for Copy/Move transfer history
\licence GPL3, see the file COPYING */

#include "TransferHistoryManager.h"
#include "OptionEngine.h"
#include "cpp11addition.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <QStandardPaths>
#include <QUrl>
#include <algorithm>

TransferHistoryManager *TransferHistoryManager::transferHistoryManager = nullptr;

TransferHistoryManager::TransferHistoryManager(QObject *parent) :
    QObject(parent),
    m_nextId(1)
{
    QString baseDir = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    if(baseDir.isEmpty())
        baseDir = QDir::homePath() + QStringLiteral("/.config/Ultracopier");
    QDir().mkpath(baseDir);
    m_storagePath = QDir(baseDir).filePath(QStringLiteral("transfer-history.json"));

    load();

    if(OptionEngine::optionEngine != nullptr)
        connect(OptionEngine::optionEngine, &OptionEngine::newOptionValue,
                this, &TransferHistoryManager::onOptionValueChanged);
}

TransferHistoryManager::~TransferHistoryManager()
{
}

std::string TransferHistoryManager::normalizePath(const std::string &path)
{
    if(path.empty())
        return path;
    QString qpath = QString::fromStdString(path);
    if(qpath.startsWith(QStringLiteral("file://"), Qt::CaseInsensitive))
    {
        QUrl url(qpath);
        const QString local = url.toLocalFile();
        if(!local.isEmpty())
            return local.toStdString();
    }
    return path;
}

bool TransferHistoryManager::isEnabled() const
{
    if(OptionEngine::optionEngine == nullptr)
        return true;
    return stringtobool(OptionEngine::optionEngine->getOptionValue("TransferHistory", "enabled"));
}

void TransferHistoryManager::setEnabled(bool enabled)
{
    if(OptionEngine::optionEngine == nullptr)
        return;
    OptionEngine::optionEngine->setOptionValue("TransferHistory", "enabled", enabled ? "true" : "false");
}

int TransferHistoryManager::maxEntries() const
{
    if(OptionEngine::optionEngine == nullptr)
        return 200;
    bool ok = false;
    const uint32_t parsed = stringtouint32(OptionEngine::optionEngine->getOptionValue("TransferHistory", "maxEntries"), &ok);
    if(!ok || parsed < 10)
        return 200;
    if(parsed > 5000)
        return 5000;
    return static_cast<int>(parsed);
}

void TransferHistoryManager::setMaxEntries(int limit)
{
    if(limit < 10)
        limit = 10;
    if(limit > 5000)
        limit = 5000;
    if(OptionEngine::optionEngine != nullptr)
        OptionEngine::optionEngine->setOptionValue("TransferHistory", "maxEntries", std::to_string(limit));
}

QString TransferHistoryManager::storageFilePath() const
{
    return m_storagePath;
}

uint64_t TransferHistoryManager::addEntry(const Ultracopier::CopyMode &mode,
                                          const std::vector<std::string> &sources,
                                          const std::string &destination)
{
    if(!isEnabled() || sources.empty() || destination.empty())
        return 0;

    TransferHistoryEntry entry;
    entry.id = m_nextId++;
    entry.timestamp = QDateTime::currentDateTime().toString(QStringLiteral("yyyy-MM-dd HH:mm:ss"));
    entry.mode = mode;
    entry.sources.reserve(sources.size());
    for(const std::string &src : sources)
    {
        const std::string cleaned = normalizePath(src);
        if(!cleaned.empty())
            entry.sources.push_back(cleaned);
    }
    if(entry.sources.empty())
        return 0;
    entry.destination = normalizePath(destination);
    entry.totalFiles = 0;
    entry.totalBytes = 0;
    entry.status = QStringLiteral("Running");

    m_entries.insert(m_entries.begin(), entry);
    pruneToLimit();
    save();
    emit historyChanged();
    return entry.id;
}

void TransferHistoryManager::updateEntryStatus(const uint64_t &id,
                                               const QString &status,
                                               const uint64_t &totalFiles,
                                               const uint64_t &totalBytes)
{
    if(id == 0)
        return;
    for(TransferHistoryEntry &entry : m_entries)
    {
        if(entry.id == id)
        {
            entry.status = status;
            if(totalFiles > 0)
                entry.totalFiles = totalFiles;
            if(totalBytes > 0)
                entry.totalBytes = totalBytes;
            save();
            emit historyChanged();
            return;
        }
    }
}

void TransferHistoryManager::removeEntries(const std::vector<uint64_t> &ids)
{
    if(ids.empty())
        return;
    const size_t before = m_entries.size();
    m_entries.erase(
        std::remove_if(m_entries.begin(), m_entries.end(),
                       [&ids](const TransferHistoryEntry &entry) {
                           return std::find(ids.begin(), ids.end(), entry.id) != ids.end();
                       }),
        m_entries.end());
    if(m_entries.size() != before)
    {
        save();
        emit historyChanged();
    }
}

void TransferHistoryManager::clearHistory()
{
    if(m_entries.empty())
        return;
    m_entries.clear();
    save();
    emit historyChanged();
}

const std::vector<TransferHistoryEntry> &TransferHistoryManager::entries() const
{
    return m_entries;
}

bool TransferHistoryManager::findEntry(const uint64_t &id, TransferHistoryEntry &out) const
{
    for(const TransferHistoryEntry &entry : m_entries)
    {
        if(entry.id == id)
        {
            out = entry;
            return true;
        }
    }
    return false;
}

void TransferHistoryManager::onOptionValueChanged(const std::string &group, const std::string &name, const std::string &value)
{
    Q_UNUSED(value);
    if(group == "TransferHistory" && name == "maxEntries")
    {
        const size_t before = m_entries.size();
        pruneToLimit();
        if(m_entries.size() != before)
        {
            save();
            emit historyChanged();
        }
    }
}

void TransferHistoryManager::pruneToLimit()
{
    const size_t limit = static_cast<size_t>(maxEntries());
    if(m_entries.size() > limit)
        m_entries.resize(limit);
}

void TransferHistoryManager::load()
{
    m_entries.clear();
    m_nextId = 1;

    QFile file(m_storagePath);
    if(!file.exists() || !file.open(QIODevice::ReadOnly))
        return;

    const QByteArray raw = file.readAll();
    file.close();

    QJsonParseError parseError;
    const QJsonDocument doc = QJsonDocument::fromJson(raw, &parseError);
    if(parseError.error != QJsonParseError::NoError || !doc.isArray())
        return;

    const QJsonArray array = doc.array();
    m_entries.reserve(static_cast<size_t>(array.size()));
    for(const QJsonValue &val : array)
    {
        if(!val.isObject())
            continue;
        const QJsonObject obj = val.toObject();
        TransferHistoryEntry entry;
        entry.id = static_cast<uint64_t>(obj.value(QStringLiteral("id")).toDouble(0));
        if(entry.id == 0)
            entry.id = m_nextId++;
        else if(entry.id >= m_nextId)
            m_nextId = entry.id + 1;

        entry.timestamp = obj.value(QStringLiteral("timestamp")).toString();
        const QString modeStr = obj.value(QStringLiteral("mode")).toString();
        entry.mode = (modeStr == QStringLiteral("Move")) ? Ultracopier::Move : Ultracopier::Copy;
        entry.destination = obj.value(QStringLiteral("destination")).toString().toStdString();
        entry.totalFiles = static_cast<uint64_t>(obj.value(QStringLiteral("totalFiles")).toDouble(0));
        entry.totalBytes = static_cast<uint64_t>(obj.value(QStringLiteral("totalBytes")).toDouble(0));
        entry.status = obj.value(QStringLiteral("status")).toString(QStringLiteral("Completed"));
        if(entry.status == QStringLiteral("Running"))
            entry.status = QStringLiteral("Interrupted");

        const QJsonArray srcArray = obj.value(QStringLiteral("sources")).toArray();
        for(const QJsonValue &srcVal : srcArray)
        {
            const std::string src = srcVal.toString().toStdString();
            if(!src.empty())
                entry.sources.push_back(src);
        }
        if(!entry.sources.empty() && !entry.destination.empty())
            m_entries.push_back(entry);
    }
    pruneToLimit();
}

void TransferHistoryManager::save() const
{
    QJsonArray array;
    for(const TransferHistoryEntry &entry : m_entries)
    {
        QJsonObject obj;
        obj.insert(QStringLiteral("id"), static_cast<double>(entry.id));
        obj.insert(QStringLiteral("timestamp"), entry.timestamp);
        obj.insert(QStringLiteral("mode"), entry.mode == Ultracopier::Move ? QStringLiteral("Move") : QStringLiteral("Copy"));
        obj.insert(QStringLiteral("destination"), QString::fromStdString(entry.destination));
        obj.insert(QStringLiteral("totalFiles"), static_cast<double>(entry.totalFiles));
        obj.insert(QStringLiteral("totalBytes"), static_cast<double>(entry.totalBytes));
        obj.insert(QStringLiteral("status"), entry.status);

        QJsonArray srcArray;
        for(const std::string &src : entry.sources)
            srcArray.append(QString::fromStdString(src));
        obj.insert(QStringLiteral("sources"), srcArray);
        array.append(obj);
    }

    QDir().mkpath(QFileInfo(m_storagePath).absolutePath());
    QSaveFile file(m_storagePath);
    if(!file.open(QIODevice::WriteOnly))
        return;
    file.write(QJsonDocument(array).toJson(QJsonDocument::Indented));
    file.commit();
}
