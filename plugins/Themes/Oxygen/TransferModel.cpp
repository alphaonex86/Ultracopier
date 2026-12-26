#include "TransferModel.h"
#include "../../../cpp11addition.h"
#include <algorithm>

#define COLUMN_COUNT 3

// Model

QIcon *TransferModel::start=NULL;
QIcon *TransferModel::stop=NULL;

TransferModel::TransferModel()
{
    /// \warning to prevent Must construct a QGuiApplication before QPixmap IN STATIC WINDOWS VERSION ONLY
    if(TransferModel::start==NULL)
        TransferModel::start=new QIcon(QStringLiteral(":/resources/player_play.png"));
    if(TransferModel::stop==NULL)
        TransferModel::stop=new QIcon(QStringLiteral(":/resources/player_pause.png"));
    currentIndexSearch=0;
    haveSearchItem=false;
    loop_size=0,index_for_loop=0;
    sub_loop_size=0,sub_index_for_loop=0;
    row=0,column=0;
    facilityEngine=NULL;
    currentIndexSearch=0;
    haveSearchItem=false;
    searchId=0;
}

int TransferModel::columnCount( const QModelIndex& parent ) const
{
    return parent == QModelIndex() ? COLUMN_COUNT : 0;
}

QVariant TransferModel::data( const QModelIndex& index, int role ) const
{
    int row,column;
    row=index.row();
    column=index.column();
    if(index.parent()!=QModelIndex() || row < 0 || (unsigned int)row >= transfertItemList.size() || column < 0 || column >= COLUMN_COUNT)
        return QVariant();

    const TransfertItem& item = *transfertItemList.at(row);
    if(role==Qt::UserRole)
        return (quint64)item.id;
    else if(role==Qt::DisplayRole)
    {
        switch(column)
        {
            case 0:
                return QString::fromStdString(pathTreeStr.resolve(item.srcNode));
            break;
            case 1:
                return QString::fromStdString(item.size);
            break;
            case 2:
                return QString::fromStdString(pathTreeStr.resolve(item.dstNode));
            break;
            default:
            return QVariant();
        }
    }
    else if(role==Qt::ToolTipRole)
    {
        const QString src=QString::fromStdString(pathTreeStr.resolve(item.srcNode));
        const QString dst=QString::fromStdString(pathTreeStr.resolve(item.dstNode));
        const QString sz=QString::fromStdString(item.size);
        const QString srcLabel=facilityEngine!=NULL ? QString::fromStdString(facilityEngine->translateText("Source")) : QStringLiteral("Source");
        const QString dstLabel=facilityEngine!=NULL ? QString::fromStdString(facilityEngine->translateText("Destination")) : QStringLiteral("Destination");
        const QString sizeLabel=facilityEngine!=NULL ? QString::fromStdString(facilityEngine->translateText("Size")) : QStringLiteral("Size");
        return srcLabel+QStringLiteral(": ")+src
               +QStringLiteral("\n")+dstLabel+QStringLiteral(": ")+dst
               +QStringLiteral("\n")+sizeLabel+QStringLiteral(": ")+sz;
    }
    else if(role==Qt::DecorationRole)
    {
        switch(column)
        {
            case 0:
                if(stopId.find(item.id)!=stopId.cend())
                    return *stop;
                else if(startId.find(item.id)!=startId.cend())
                    return *start;
                else
                    return QVariant();
            break;
            default:
            return QVariant();
        }
    }
    else if(role==Qt::BackgroundRole)
    {
        if(!search_text.empty() && (pathTreeStr.resolve(item.srcNode).find(search_text)!=std::string::npos ||
                                    pathTreeStr.resolve(item.dstNode).find(search_text)!=std::string::npos))
        {
            if(haveSearchItem && searchId==item.id)
                return QColor(255,150,150,100);
            else
                return QColor(255,255,0,100);
        }
        else
            return QVariant();
    }
    return QVariant();
}

int TransferModel::rowCount( const QModelIndex& parent ) const
{
    return parent == QModelIndex() ? (int)transfertItemList.size() : 0;
}

uint64_t TransferModel::firstId() const
{
    if(transfertItemList.size()>0)
        return transfertItemList.front()->id;
    else
        return 0;
}

QVariant TransferModel::headerData( int section, Qt::Orientation orientation, int role ) const
{
    if(facilityEngine==NULL)
        abort();
    if ( role == Qt::DisplayRole && orientation == Qt::Horizontal && section >= 0 && section < COLUMN_COUNT ) {
        switch ( section ) {
            case 0:
            return QString::fromStdString(facilityEngine->translateText("Source"));
            case 1:
            return QString::fromStdString(facilityEngine->translateText("Size"));
            case 2:
            return QString::fromStdString(facilityEngine->translateText("Destination"));
        }
    }

    return QAbstractTableModel::headerData( section, orientation, role );
}

bool TransferModel::setData( const QModelIndex& index, const QVariant& value, int role )
{
    row=index.row();
    column=index.column();
    if(index.parent()!=QModelIndex() || row < 0 || (unsigned int)row >= transfertItemList.size() || column < 0 || column >= COLUMN_COUNT)
        return false;

    TransfertItem& item = *transfertItemList[row];
    if(role==Qt::UserRole)
    {
        item.id=value.toULongLong();
        return true;
    }
    else if(role==Qt::DisplayRole)
    {
        switch(column)
        {
            case 0:
                item.srcNode=pathTreeStr.intern(value.toString().toStdString());
                emit dataChanged(index,index);
                return true;
            break;
            case 1:
                item.size=value.toString().toStdString();
                emit dataChanged(index,index);
                return true;
            break;
            case 2:
                item.dstNode=pathTreeStr.intern(value.toString().toStdString());
                emit dataChanged(index,index);
                return true;
            break;
            default:
            return false;
        }
    }
    return false;
}

/*
  Return[0]: totalFile
  Return[1]: totalSize
  Return[2]: currentFile
  */
std::vector<uint64_t> TransferModel::synchronizeItems(const std::vector<Ultracopier::ReturnActionOnCopyList>& returnActions)
{
    /* Fast path for the common copy-phase batch: only RemoveItem (completed files) + state
       updates (PreOperation/Transfer/PostOperation/CustomOperation), no AddingItem/MoveItem.
       The list columns (source/size/destination) are static, so nothing visible changes
       except the completed rows leaving. Remove them with granular beginRemoveRows() — the
       QTreeView then updates only the affected rows (O(removed)) instead of the
       layoutAboutToBeChanged/layoutChanged full O(n) viewItems rebuild below. The fast
       pipelined backends (io_uring/IOCP) complete many files per refresh, so the full
       rebuild was the GUI thread's main cost; this removes it. */
    bool hasAddOrMove=false;
    for(const Ultracopier::ReturnActionOnCopyList &a : returnActions)
        if(a.type==Ultracopier::AddingItem || a.type==Ultracopier::MoveItem)
        {
            hasAddOrMove=true;
            break;
        }
    if(!hasAddOrMove)
    {
        quint64 fastCurrentFile=0;
        std::unordered_set<uint64_t> idsToRemoveFast;
        for(const Ultracopier::ReturnActionOnCopyList &action : returnActions)
        {
            switch(action.type)
            {
                case Ultracopier::RemoveItem:
                    if(currentIndexSearch>0 && action.userAction.position<=currentIndexSearch)
                        currentIndexSearch--;
                    idsToRemoveFast.insert(action.addAction.id);
                    fastCurrentFile++;
                    startId.erase(action.addAction.id);
                    stopId.erase(action.addAction.id);
                    internalRunningOperation.erase(action.addAction.id);
                break;
                case Ultracopier::PreOperation:
                {
                    ItemOfCopyListWithMoreInformations tempItem;
                    tempItem.currentReadProgression=0;
                    tempItem.currentWriteProgression=0;
                    tempItem.generalData=action.addAction;
                    tempItem.actionType=action.type;
                    internalRunningOperation[action.addAction.id]=tempItem;
                }
                break;
                case Ultracopier::Transfer:
                    if(startId.find(action.addAction.id)==startId.cend())
                        startId.insert(action.addAction.id);
                    stopId.erase(action.addAction.id);
                    if(internalRunningOperation.find(action.addAction.id)!=internalRunningOperation.cend())
                        internalRunningOperation[action.addAction.id].actionType=action.type;
                break;
                case Ultracopier::PostOperation:
                    if(stopId.find(action.addAction.id)==stopId.cend())
                        stopId.insert(action.addAction.id);
                    startId.erase(action.addAction.id);
                break;
                case Ultracopier::CustomOperation:
                {
                    bool custom_with_progression=(action.addAction.size==1);
                    if(custom_with_progression)
                    {
                        if(startId.find(action.addAction.id)!=startId.cend())
                        {
                            startId.erase(action.addAction.id);
                            if(stopId.find(action.addAction.id)==stopId.cend())
                                stopId.insert(action.addAction.id);
                        }
                    }
                    else
                    {
                        stopId.erase(action.addAction.id);
                        if(startId.find(action.addAction.id)==startId.cend())
                            startId.insert(action.addAction.id);
                    }
                    if(internalRunningOperation.find(action.addAction.id)!=internalRunningOperation.cend())
                    {
                        ItemOfCopyListWithMoreInformations &item=internalRunningOperation[action.addAction.id];
                        item.actionType=action.type;
                        item.custom_with_progression=custom_with_progression;
                        item.currentReadProgression=0;
                        item.currentWriteProgression=0;
                    }
                }
                break;
                default:
                break;
            }
        }
        // Remove flagged rows in contiguous ranges, scanning high-to-low so the lower
        // positions stay valid; each contiguous run is one beginRemoveRows/endRemoveRows.
        if(!idsToRemoveFast.empty())
        {
            int i=(int)transfertItemList.size()-1;
            while(i>=0)
            {
                if(idsToRemoveFast.find(transfertItemList[i]->id)!=idsToRemoveFast.cend())
                {
                    const int last=i;
                    while(i>=0 && idsToRemoveFast.find(transfertItemList[i]->id)!=idsToRemoveFast.cend())
                        i--;
                    const int first=i+1;
                    beginRemoveRows(QModelIndex(),first,last);
                    transfertItemList.erase(transfertItemList.cbegin()+first,transfertItemList.cbegin()+last+1);
                    endRemoveRows();
                }
                else
                    i--;
            }
        }
        std::vector<uint64_t> fastList(3);
        fastList[0]=0;
        fastList[1]=0;
        fastList[2]=fastCurrentFile;
        return fastList;
    }

    const QModelIndexList oldIndexes = persistentIndexList();
    QModelIndexList newIndexes=oldIndexes;
    QMap<int, quint64> oldMapping;  // model index row in model before update, item id
    QMap<quint64, int> newMapping;  // item id, model index row in model after update
    for ( int i = 0; i < oldIndexes.count(); i++ ) {
        const QModelIndex& index = oldIndexes.at(i);
        oldMapping[index.row()] = index.data( Qt::UserRole ).value<quint64>();
    }

    loop_size=(int)returnActions.size();
    index_for_loop=0;
    quint64 totalFile=0,totalSize=0,currentFile=0;
    emit layoutAboutToBeChanged();
    /* Removals are deferred and applied in a single compaction pass per batch
       instead of erasing one element at a time. A RemoveItem erase shifts every
       later element of transfertItemList (O(n)); files complete near the front,
       so each erase shifts almost the whole vector and a full copy is O(n^2) -
       this was ~39% of CPU in profiling and the main reason a copy is far slower
       than rsync. Items are removed by their unique id (the same id space used
       by startId/stopId/internalRunningOperation), so the result is identical to
       the position-based erase. Pending removals are flushed before any
       position-sensitive MoveItem so positions stay consistent. */
    std::unordered_set<uint64_t> idsToRemove;
    auto applyPendingRemovals=[&](){
        if(!idsToRemove.empty())
        {
            transfertItemList.erase(
                std::remove_if(transfertItemList.begin(),transfertItemList.end(),
                    [&idsToRemove](const std::unique_ptr<TransfertItem> &it){
                        return idsToRemove.find(it->id)!=idsToRemove.cend();
                    }),
                transfertItemList.end());
            idsToRemove.clear();
        }
    };
    while(index_for_loop<loop_size)
    {
        const Ultracopier::ReturnActionOnCopyList& action=returnActions.at(index_for_loop);
        switch(action.type)
        {
            case Ultracopier::AddingItem:
            {
                std::unique_ptr<TransfertItem> newItem(new TransfertItem);
                newItem->id=action.addAction.id;
                newItem->srcNode=pathTreeStr.intern(action.addAction.sourceFullPath);
                newItem->size=facilityEngine->sizeToString((double)action.addAction.size);
                newItem->dstNode=pathTreeStr.intern(action.addAction.destinationFullPath);
                transfertItemList.push_back(std::move(newItem));
                totalFile++;
                totalSize+=action.addAction.size;
            }
            break;
            case Ultracopier::MoveItem:
            {
                // Positions in MoveItem are relative to the list with prior
                // removals already applied; materialise them before moving.
                applyPendingRemovals();
                //bool current_entry=
                if(action.userAction.position<0)
                {
                    ULTRACOPIER_DEBUGCONSOLE(Ultracopier::DebugLevel_Warning,QStringLiteral("id: %1, position is wrong: %2").arg(action.addAction.id).arg(action.userAction.position).toStdString());
                    break;
                }
                if((unsigned int)action.userAction.position>(transfertItemList.size()-1))
                {
                    ULTRACOPIER_DEBUGCONSOLE(Ultracopier::DebugLevel_Warning,QStringLiteral("id: %1, position is wrong: %2").arg(action.addAction.id).arg(action.userAction.position).toStdString());
                    break;
                }
                if(action.userAction.moveAt<0)
                {
                    ULTRACOPIER_DEBUGCONSOLE(Ultracopier::DebugLevel_Warning,QStringLiteral("id: %1, position is wrong: %2").arg(action.addAction.id).arg(action.userAction.position).toStdString());
                    break;
                }
                if((unsigned int)action.userAction.moveAt>(transfertItemList.size()-1))
                {
                    ULTRACOPIER_DEBUGCONSOLE(Ultracopier::DebugLevel_Warning,QStringLiteral("id: %1, position is wrong: %2").arg(action.addAction.id).arg(action.userAction.position).toStdString());
                    break;
                }
                if(action.userAction.position==action.userAction.moveAt)
                {
                    ULTRACOPIER_DEBUGCONSOLE(Ultracopier::DebugLevel_Warning,QStringLiteral("id: %1, move at same position: %2").arg(action.addAction.id).arg(action.userAction.position).toStdString());
                    break;
                }
                std::unique_ptr<TransfertItem> transfertItem=std::move(transfertItemList[action.userAction.position]);
                transfertItemList.erase(transfertItemList.cbegin()+action.userAction.position);
                transfertItemList.insert(transfertItemList.cbegin()+action.userAction.moveAt,std::move(transfertItem));
                //newIndexes.move(action.userAction.position,action.userAction.moveAt);
            }
            break;
            case Ultracopier::RemoveItem:
            {
                if(currentIndexSearch>0 && action.userAction.position<=currentIndexSearch)
                    currentIndexSearch--;
                /* Remove by ID only -- never bounds-check userAction.position against the rows.
                   The engine removes a finished file with an O(1) tombstone and compacts its
                   list only every 512 of them, so the position it ships is a PHYSICAL slot of a
                   sparse list and runs ahead of this dense one. Rejecting the action on it left
                   finished files displayed forever, so the list never emptied and the window
                   never closed ("blocked at 99%"). Same rule as the fast path above. */
                // Defer the physical erase; compacted in one pass (see applyPendingRemovals).
                idsToRemove.insert(action.addAction.id);
                currentFile++;
                startId.erase(action.addAction.id);
                stopId.erase(action.addAction.id);
                internalRunningOperation.erase(action.addAction.id);
                //newIndexes.remove(action.userAction.moveAt);
            }
            break;
            case Ultracopier::PreOperation:
            {
                ItemOfCopyListWithMoreInformations tempItem;
                tempItem.currentReadProgression=0;
                tempItem.currentWriteProgression=0;
                tempItem.generalData=action.addAction;
                tempItem.actionType=action.type;
                internalRunningOperation[action.addAction.id]=tempItem;
            }
            break;
            case Ultracopier::Transfer:
            {
                if(startId.find(action.addAction.id)==startId.cend())
                    startId.insert(action.addAction.id);
                stopId.erase(action.addAction.id);
                if(internalRunningOperation.find(action.addAction.id)!=internalRunningOperation.cend())
                    internalRunningOperation[action.addAction.id].actionType=action.type;
                else
                    ULTRACOPIER_DEBUGCONSOLE(Ultracopier::DebugLevel_Warning,QStringLiteral("unable to found entry for file %1: actionType: Transfer").arg(action.addAction.id).toStdString());
            }
            break;
            case Ultracopier::PostOperation:
            {
                if(stopId.find(action.addAction.id)==stopId.cend())
                    stopId.insert(action.addAction.id);
                startId.erase(action.addAction.id);
            }
            break;
            case Ultracopier::CustomOperation:
            {
                bool custom_with_progression=(action.addAction.size==1);
                //without progression
                if(custom_with_progression)
                {
                    if(startId.find(action.addAction.id)!=startId.cend())
                    {
                        startId.erase(action.addAction.id);
                        if(stopId.find(action.addAction.id)==stopId.cend())
                            stopId.insert(action.addAction.id);
                    }
                }
                //with progression
                else
                {
                    stopId.erase(action.addAction.id);
                    if(startId.find(action.addAction.id)==startId.cend())
                        startId.insert(action.addAction.id);
                }
                if(internalRunningOperation.find(action.addAction.id)!=internalRunningOperation.cend())
                {
                    ItemOfCopyListWithMoreInformations &item=internalRunningOperation[action.addAction.id];
                    item.actionType=action.type;
                    item.custom_with_progression=custom_with_progression;
                    item.currentReadProgression=0;
                    item.currentWriteProgression=0;
                }
            }
            break;
            default:
                //unknow code, ignore it
            break;
        }
        index_for_loop++;
    }
    // Apply all deferred removals in one O(n) compaction pass.
    applyPendingRemovals();

    if(!oldIndexes.isEmpty())
    {
        #if QT_VERSION >= QT_VERSION_CHECK(5, 14, 0)
        const QList<quint64> &l = oldMapping.values();
        const QSet<quint64> ids(l.cbegin(),l.cend());
        #else
        const QSet<quint64> ids = oldMapping.values().toSet();
        #endif

        for ( unsigned int i = 0; i < transfertItemList.size(); i++ ) {
            const TransferModel::TransfertItem& item = *transfertItemList.at(i);

            if ( ids.contains( item.id ) ) {
                newMapping[ item.id ] = i;
            }
        }

        for ( int i = 0; i < oldIndexes.count(); i++ ) {
            const QModelIndex& index = oldIndexes.at(i);
            const int newRow = newMapping.value( oldMapping.value(index.row()), -1 );
            newIndexes[ i ] = newRow == -1 ? QModelIndex() : QAbstractTableModel::index( newRow, index.column(), index.parent() );
        }
    }

    changePersistentIndexList( oldIndexes, newIndexes );
    emit layoutChanged();
    {
        std::vector<uint64_t> newList;
        newList.resize(3);
        newList[0]=totalFile;
        newList[1]=totalSize;
        newList[2]=currentFile;
        return newList;
    }
}

void TransferModel::setFacilityEngine(FacilityInterface * facilityEngine)
{
    this->facilityEngine=facilityEngine;
}

int TransferModel::search(const std::string &text, bool searchNext)
{
    emit layoutAboutToBeChanged();
    search_text=text;
    emit layoutChanged();
    if(transfertItemList.size()==0)
        return -1;
    if(text.empty())
        return -1;
    if(searchNext)
    {
        currentIndexSearch++;
        if(currentIndexSearch>=loop_size)
            currentIndexSearch=0;
    }
    index_for_loop=0;
    loop_size=(int)transfertItemList.size();
    while(index_for_loop<loop_size)
    {
        const TransfertItem &transfertItem=*transfertItemList.at(currentIndexSearch);
        if(pathTreeStr.resolve(transfertItem.srcNode).find(search_text)!=std::string::npos ||
                pathTreeStr.resolve(transfertItem.dstNode).find(search_text)!=std::string::npos)
        {
            haveSearchItem=true;
            searchId=transfertItemList.at(currentIndexSearch)->id;
            return currentIndexSearch;
        }
        currentIndexSearch++;
        if(currentIndexSearch>=loop_size)
            currentIndexSearch=0;
        index_for_loop++;
    }
    haveSearchItem=false;
    return -1;
}

int TransferModel::searchPrev(const std::string &text)
{
    emit layoutAboutToBeChanged();
    search_text=text;
    emit layoutChanged();
    if(transfertItemList.size()==0)
        return -1;
    if(text.empty())
        return -1;
    if(currentIndexSearch==0)
        currentIndexSearch=loop_size-1;
    else
        currentIndexSearch--;
    index_for_loop=0;
    loop_size=(int)transfertItemList.size();
    while(index_for_loop<loop_size)
    {
        const TransfertItem &transfertItem=*transfertItemList.at(currentIndexSearch);
        if(pathTreeStr.resolve(transfertItem.srcNode).find(search_text)!=std::string::npos ||
                pathTreeStr.resolve(transfertItem.dstNode).find(search_text)!=std::string::npos)
        {
            haveSearchItem=true;
            searchId=transfertItemList.at(currentIndexSearch)->id;
            return currentIndexSearch;
        }
        if(currentIndexSearch==0)
            currentIndexSearch=loop_size-1;
        else
            currentIndexSearch--;
        index_for_loop++;
    }
    haveSearchItem=false;
    return -1;
}

void TransferModel::setFileProgression(std::vector<Ultracopier::ProgressionItem> &progressionList)
{
    loop_size=(int)progressionList.size();
    index_for_loop=0;
    while(index_for_loop<loop_size)
    {
        if(internalRunningOperation.find(progressionList.at(index_for_loop).id)!=internalRunningOperation.cend())
        {
            internalRunningOperation[progressionList.at(index_for_loop).id].generalData.size=progressionList.at(index_for_loop).total;
            internalRunningOperation[progressionList.at(index_for_loop).id].currentReadProgression=progressionList.at(index_for_loop).currentRead;
            internalRunningOperation[progressionList.at(index_for_loop).id].currentWriteProgression=progressionList.at(index_for_loop).currentWrite;
            #ifdef ULTRACOPIER_PLUGIN_DEBUG
            progressionList.erase(progressionList.cbegin()+index_for_loop);
            index_for_loop--;
            loop_size--;
            #endif
        }
        index_for_loop++;
    }
    #ifdef ULTRACOPIER_PLUGIN_DEBUG
    if(progressionList.size()>0)
        ULTRACOPIER_DEBUGCONSOLE(Ultracopier::DebugLevel_Notice,"progression remaning items");
    #endif
}

TransferModel::currentTransfertItem TransferModel::getCurrentTransfertItem() const
{
    currentTransfertItem returnItem;
    returnItem.progressBar_read=-1;
    returnItem.progressBar_write=0;
    returnItem.haveItem=startId.size()>0;
    if(returnItem.haveItem)
    {
        if(internalRunningOperation.find(*startId.cbegin())==internalRunningOperation.cend())
        {
            returnItem.haveItem=false;
            return returnItem;
        }
        const ItemOfCopyListWithMoreInformations &itemTransfer=internalRunningOperation.at(*startId.cbegin());
        returnItem.from=itemTransfer.generalData.sourceFullPath;
        returnItem.to=itemTransfer.generalData.destinationFullPath;
        returnItem.current_file=itemTransfer.generalData.destinationFileName+", "+facilityEngine->sizeToString((double)itemTransfer.generalData.size);
        returnItem.id=itemTransfer.generalData.id;
        switch(itemTransfer.actionType)
        {
            case Ultracopier::CustomOperation:
            if(!itemTransfer.custom_with_progression)
                returnItem.progressBar_read=-1;
            else
            {
                if(itemTransfer.generalData.size>0)
                {
                    returnItem.progressBar_read=(int)(((double)itemTransfer.currentReadProgression/(double)itemTransfer.generalData.size)*65535);
                    returnItem.progressBar_write=(int)(((double)itemTransfer.currentWriteProgression/(double)itemTransfer.generalData.size)*65535);
                }
                else
                    returnItem.progressBar_read=-1;
            }
            break;
            case Ultracopier::Transfer:
            if(itemTransfer.generalData.size>0)
            {
                returnItem.progressBar_read=(int)(((double)itemTransfer.currentReadProgression/(double)itemTransfer.generalData.size)*65535);
                returnItem.progressBar_write=(int)(((double)itemTransfer.currentWriteProgression/(double)itemTransfer.generalData.size)*65535);
            }
            else
            {
                returnItem.progressBar_read=0;
                returnItem.progressBar_write=0;
            }
            break;
            //should never pass here -> why?
            case Ultracopier::PostOperation:
                //ULTRACOPIER_DEBUGCONSOLE(Ultracopier::DebugLevel_Warning,QStringLiteral("wrong action type for file %1: actionType: PostOperation").arg(itemTransfer.generalData.id).arg(itemTransfer.actionType).toStdString());
                returnItem.progressBar_read=65535;
                returnItem.progressBar_write=65535;
            break;
            //should never pass here -> why?
            case Ultracopier::PreOperation:
                //ULTRACOPIER_DEBUGCONSOLE(Ultracopier::DebugLevel_Warning,QStringLiteral("wrong action type for file %1: actionType: PreOperation").arg(itemTransfer.generalData.id).arg(itemTransfer.actionType).toStdString());
                returnItem.progressBar_read=0;
                returnItem.progressBar_write=0;
            break;
            default:
                returnItem.progressBar_read=0;
                returnItem.progressBar_write=0;
                ULTRACOPIER_DEBUGCONSOLE(Ultracopier::DebugLevel_Warning,QStringLiteral("unknow action type for file %1: actionType: %2").arg(itemTransfer.generalData.id).arg(itemTransfer.actionType).toStdString());
                break;
        }
    }
    else
    {
        returnItem.haveItem=stopId.size()>0;
        if(returnItem.haveItem)
        {
            if(internalRunningOperation.find(*stopId.cbegin())==internalRunningOperation.cend())
            {
                returnItem.haveItem=false;
                return returnItem;
            }
            const ItemOfCopyListWithMoreInformations &itemTransfer=internalRunningOperation.at(*stopId.cbegin());
            returnItem.from=itemTransfer.generalData.sourceFullPath;
            returnItem.to=itemTransfer.generalData.destinationFullPath;
            returnItem.current_file=itemTransfer.generalData.destinationFileName+", "+facilityEngine->sizeToString((double)itemTransfer.generalData.size);
            returnItem.id=itemTransfer.generalData.id;
            switch(itemTransfer.actionType)
            {
                case Ultracopier::CustomOperation:
                if(!itemTransfer.custom_with_progression)
                    returnItem.progressBar_read=-1;
                else
                {
                    if(itemTransfer.generalData.size>0)
                    {
                        returnItem.progressBar_read=(int)(((double)itemTransfer.currentReadProgression/(double)itemTransfer.generalData.size)*65535);
                        returnItem.progressBar_write=(int)(((double)itemTransfer.currentWriteProgression/(double)itemTransfer.generalData.size)*65535);
                    }
                    else
                        returnItem.progressBar_read=-1;
                }
                break;
                case Ultracopier::Transfer:
                if(itemTransfer.generalData.size>0)
                {
                    returnItem.progressBar_read=(int)(((double)itemTransfer.currentReadProgression/(double)itemTransfer.generalData.size)*65535);
                    returnItem.progressBar_write=(int)(((double)itemTransfer.currentWriteProgression/(double)itemTransfer.generalData.size)*65535);
                }
                else
                {
                    returnItem.progressBar_read=0;
                    returnItem.progressBar_write=0;
                }
                break;
                case Ultracopier::PostOperation:
                    ULTRACOPIER_DEBUGCONSOLE(Ultracopier::DebugLevel_Warning,QStringLiteral("wrong action type for file %1: actionType: %2").arg(itemTransfer.generalData.id).arg(itemTransfer.actionType).toStdString());
                    returnItem.progressBar_read=65535;
                    returnItem.progressBar_write=65535;
                break;
                //should never pass here
                case Ultracopier::PreOperation:
                    ULTRACOPIER_DEBUGCONSOLE(Ultracopier::DebugLevel_Warning,QStringLiteral("wrong action type for file %1: actionType: %2").arg(itemTransfer.generalData.id).arg(itemTransfer.actionType).toStdString());
                    returnItem.progressBar_read=0;
                    returnItem.progressBar_write=0;
                break;
                default:
                    returnItem.progressBar_read=65535;
                    returnItem.progressBar_write=65535;
                    ULTRACOPIER_DEBUGCONSOLE(Ultracopier::DebugLevel_Warning,QStringLiteral("unknow action type for file %1: actionType: %2").arg(itemTransfer.generalData.id).arg(itemTransfer.actionType).toStdString());
                    break;
            }
        }
    }
    if(returnItem.haveItem && returnItem.progressBar_read!=-1 && returnItem.progressBar_write>returnItem.progressBar_read)
    {
        int tempVar=returnItem.progressBar_write;
        returnItem.progressBar_write=returnItem.progressBar_read;
        returnItem.progressBar_read=tempVar;
    }
    return returnItem;
}
