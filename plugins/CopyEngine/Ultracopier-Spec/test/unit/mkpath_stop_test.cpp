// Stops or skips a transfer while its thread is still inside mkpath() of the destination folder (a
// slow network share), on the REAL CopyEngine. The fs_preload verb mkdirhold blocks that mkdir() until
// <release> exists. A long <delay us> puts the action inside it, a short one races it with the open
// that follows. See cases/mkpath_stop.py.
//
// argv: <copy|move> <cancel|skip> <src folder> <dest> <release> <delay us>
//   cancel -> the engine must be released (canBeDeleted), without asking anything
//   skip   -> the job must go on with the next file and finish
#include "CopyEngine.h"
#include "StubFacility.h"
#include <QApplication>
#include <QElapsedTimer>
#include <QFile>
#include <QThread>
#include <QWidget>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

static void configure(CopyEngine &e,const bool ask)
{
    e.setAutoStart(true);
    e.setFileCollision(0);
    e.setFolderCollision(0);
    e.setFileError(ask ? 0 : 1);// 0 = Ask, 1 = Skip
    e.setFolderError(ask ? 0 : 1);
    e.setInodeThreads(1);
    e.setParallelizeIfSmallerThan(128);
    e.setCoalesceSourceStat(true);
    e.setRightTransfer(false);
    e.setKeepDate(false);
    e.setMkFullPath(true);
    e.setCheckDestinationFolderExists(true);
    e.setMoveTheWholeFolder(false);
    e.setFollowTheStrictOrder(false);
    e.setDeletePartiallyTransferredFiles(true);
    e.setRenameTheOriginalDestination(false);
    e.setChecksum(false);
    e.setCheckDiskSpace(false);
    e.setBuffer(false);
    e.set_setFilters({},{},{},{});
    e.setRenamingRules("","");
}

static void pump(const int ms)
{
    QElapsedTimer t;
    t.start();
    while(t.elapsed()<ms)
        QCoreApplication::processEvents(QEventLoop::AllEvents,10);
}

int main(int argc,char **argv)
{
    std::setvbuf(stdout,nullptr,_IONBF,0);
    QApplication app(argc,argv);
    app.setQuitOnLastWindowClosed(false);
    if(argc!=7)
    {
        std::fprintf(stderr,"usage: <copy|move> <cancel|skip> <src folder> <dest> <release> <delay us>\n");
        return 2;
    }
    const bool move=std::string(argv[1])=="move";
    const bool cancel=std::string(argv[2])=="cancel";
    const std::vector<std::string> sources(1,argv[3]);
    const std::string dest=argv[4];
    const QString release=QString::fromLocal8Bit(argv[5]);

    StubFacility facility;
    CopyEngine *engine=new CopyEngine(&facility);
    engine->connectTheSignalsSlots();
    configure(*engine,cancel);
    QWidget *window=new QWidget();
    engine->setInterfacePointer(window);

    bool sawActive=false,done=false,canDelete=false;
    std::vector<uint64_t> ids;
    std::string first;
    QObject::connect(engine,&PluginInterface_CopyEngine::actionInProgess,&app,[&](const Ultracopier::EngineActionInProgress &a) {
        if(a!=Ultracopier::Idle)
            sawActive=true;
        else if(sawActive)
            done=true;
    });
    QObject::connect(engine,&PluginInterface_CopyEngine::canBeDeleted,&app,[&]() { canDelete=true; },Qt::QueuedConnection);
    QObject::connect(engine,&PluginInterface_CopyEngine::newActionOnList,&app,[&](const std::vector<Ultracopier::ReturnActionOnCopyList> &actions) {
        for(const Ultracopier::ReturnActionOnCopyList &a : actions)
            if(a.type==Ultracopier::AddingItem)
            {
                if(ids.empty())
                    first=a.addAction.sourceFileName;
                ids.push_back(a.addAction.id);
            }
    });

    if(!(move ? engine->newMove(sources,dest) : engine->newCopy(sources,dest)))
        return 2;
    QElapsedTimer t;
    t.start();
    while((!QFile::exists(release+".begin") || ids.empty()) && t.elapsed()<20000)
        pump(10);
    if(!QFile::exists(release+".begin") || ids.empty())
    {
        std::printf("mkdir never reached\n");
        return 2;
    }
    std::printf("FIRST %s\n",first.c_str());
    if(cancel)
    {
        engine->cancel();// then the window, as Core does
        delete window;
        window=nullptr;
    }
    else
        engine->skip(ids.front());
    QThread::usleep((unsigned long)std::atol(argv[6]));// the list thread acts meanwhile
    QFile f(release);
    if(!f.open(QIODevice::WriteOnly))
        return 2;
    f.close();

    bool asked=false;
    t.restart();
    while(!(cancel ? canDelete : done) && !asked && t.elapsed()<20000)
    {
        pump(20);
        asked=QApplication::activeModalWidget()!=nullptr;
    }
    std::printf("RESULT finished=%d asked=%d ms=%lld\n",(cancel ? canDelete : done) ? 1 : 0,asked ? 1 : 0,(long long)t.elapsed());
    if(asked || !(cancel ? canDelete : done))
        std::_Exit(1);// a stuck engine cannot be destroyed
    if(!cancel)
        pump(500);
    delete engine;
    delete window;
    std::printf("RELEASED\n");
    return 0;
}
