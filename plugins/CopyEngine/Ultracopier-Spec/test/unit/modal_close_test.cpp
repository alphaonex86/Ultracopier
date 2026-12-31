// Closes the transfer window while a modal dialog of the REAL CopyEngine is open, in the order Core
// does it: engine->cancel(), delete the window, then delete the engine once canBeDeleted() is
// delivered (queued). Built with ASan by cases/modal_close.py.
//
// argv: <dialog> <close|reload|accept|nested|skip|retry> <src> <dest>
//   close  -> the engine must outlive the dialog's stack frame, then be released
//   reload -> only the window is replaced (theme change): the question must be asked again
//   accept -> the chosen path must really be used
//   nested -> as close, with a second dialog opened from the first one
//   skip/retry -> answer the error dialog (retry: once <dest> is writable), the copy must finish
#include "CopyEngine.h"
#include "StubFacility.h"
#include <QApplication>
#include <QElapsedTimer>
#include <QFile>
#include <QFileDialog>
#include <QLineEdit>
#include <QPointer>
#include <QTimer>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

struct Host : public QObject
{
    CopyEngine *engine=nullptr;
    QWidget *window=nullptr;
    std::string scenario,mode,src,dest;
    bool insideDialog=false,engineDeletedInsideDialog=false,copyDone=false,sawActive=false;
    int dialogs=0;
    QTimer watcher;

    // the options panel lives in the window and owns the filters/renaming dialogs, as in Core
    void openWindow()
    {
        window=new QWidget();
        engine->getOptionsEngine(new QWidget(window));
        engine->setInterfacePointer(window);
    }
    void closeWindow()
    {
        engine->cancel();
        delete window;
        window=nullptr;
    }
    void deleteEngine()
    {
        if(insideDialog)
        {
            engineDeletedInsideDialog=true;
            std::printf("VIOLATION engine deleted while its modal dialog is on the stack\n");
            std::fflush(stdout);
        }
        delete engine;
        engine=nullptr;
    }
    // runs from the dialog's own event loop, so its caller's frame is below on the stack
    void onDialog(QWidget *dialog)
    {
        watcher.stop();
        dialogs++;
        std::printf("DIALOG %s\n",dialog->metaObject()->className());
        std::fflush(stdout);
        if(mode=="accept")
        {
            QFileDialog *fileDialog=qobject_cast<QFileDialog *>(dialog);
            QLineEdit *name=(fileDialog==nullptr) ? nullptr : fileDialog->findChild<QLineEdit *>("fileNameEdit");
            if(name==nullptr)
                return;
            name->setText(QString::fromStdString(scenario=="export" ? dest : src));// selectFile() skips a focused edit
            QMetaObject::invokeMethod(fileDialog,"accept");
            return;
        }
        if(mode=="skip" || mode=="retry")
        {
            if(mode=="retry")
                QFile::setPermissions(QString::fromStdString(dest),QFile::ReadOwner|QFile::WriteOwner|QFile::ExeOwner);
            QMetaObject::invokeMethod(dialog,mode=="skip" ? "on_Skip_clicked" : "on_Retry_clicked");
            watcher.start();// the folder itself can ask next
            return;
        }
        if(mode=="reload" && dialogs==1)
        {
            delete window;
            openWindow();
            watcher.start();
            return;
        }
        if(mode=="nested" && dialogs==1)
        {
            watcher.start();
            if(scenario=="filters")
                QMetaObject::invokeMethod(dialog,"on_add_inclusion_clicked");
            else
            {
                QLineEdit *name=dialog->findChild<QLineEdit *>("lineEditNewName");
                if(name==nullptr)
                    return;
                name->setText("a/b");
                QMetaObject::invokeMethod(dialog,"on_lineEditNewName_returnPressed");
            }
            return;
        }
        const QPointer<QWidget> guard(dialog);
        insideDialog=true;
        closeWindow();
        QElapsedTimer t;
        t.start();
        while(engine!=nullptr && t.elapsed()<1500)
            QCoreApplication::processEvents(QEventLoop::AllEvents,20);
        insideDialog=false;
        if(!guard.isNull())
            guard->close();// not owned by the window: the user closes it
    }
};

static void configure(CopyEngine &e)
{
    e.setAutoStart(true);
    e.setFileCollision(0);    // 0 = Ask everywhere, the shipping default
    e.setFolderCollision(0);
    e.setFileError(0);
    e.setFolderError(0);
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

static bool openDialog(Host &h)
{
    PluginInterface_CopyEngine *e=h.engine;
    const std::vector<std::string> sources(1,h.src);
    if(h.scenario=="addfile") { e->userAddFile(Ultracopier::Copy); return true; }
    if(h.scenario=="addfolder") { e->userAddFolder(Ultracopier::Copy); return true; }
    if(h.scenario=="export") { e->exportTransferList(); return true; }
    if(h.scenario=="import") { e->importTransferList(); return true; }
    if(h.scenario=="exporterror") { e->exportErrorIntoTransferList(); return true; }
    if(h.scenario=="askdestination") { e->newCopy(sources); return true; }
    if(h.scenario=="samedestination") { return e->newCopy(sources,h.dest) && (e->newCopy(sources),true); }
    if(h.scenario=="copy" || h.scenario=="nativecopy") return e->newCopy(sources,h.dest);
    if(h.scenario=="filters") return QMetaObject::invokeMethod(h.engine,"showFilterDialog");
    if(h.scenario=="renamingrules") return QMetaObject::invokeMethod(h.engine,"showRenamingRules");
    if(h.scenario=="listwarning")
        return QMetaObject::invokeMethod(h.engine,"warningTransferList",Q_ARG(std::string,std::string("test")));
    if(h.scenario=="listerror")
        return QMetaObject::invokeMethod(h.engine,"errorTransferList",Q_ARG(std::string,std::string("test")));
    if(h.scenario=="diskspace")
    {
        Diskspace d;
        d.drive="/";
        d.requiredSpace=2;
        d.freeSpace=1;
        return QMetaObject::invokeMethod(h.engine,"missingDiskSpace",Q_ARG(std::vector<Diskspace>,std::vector<Diskspace>(1,d)));
    }
    return false;
}

int main(int argc,char **argv)
{
    QApplication app(argc,argv);
    app.setQuitOnLastWindowClosed(false);
    if(argc!=5)
    {
        std::fprintf(stderr,"usage: <dialog> <close|reload|accept|nested> <src> <dest>\n");
        return 2;
    }
    StubFacility facility;
    Host h;
    h.scenario=argv[1];
    h.mode=argv[2];
    h.src=argv[3];
    h.dest=argv[4];
    h.engine=new CopyEngine(&facility);
    h.engine->connectTheSignalsSlots();
    configure(*h.engine);
    if(h.scenario=="nativecopy")
        h.engine->setNativeCopy(true);
    h.openWindow();
    if(h.mode=="accept")
        h.engine->setDefaultDestinationFolder(h.dest);
    QObject::connect(h.engine,&PluginInterface_CopyEngine::canBeDeleted,&h,[&h](){ h.deleteEngine(); },Qt::QueuedConnection);
    QObject::connect(h.engine,&PluginInterface_CopyEngine::actionInProgess,&h,[&h](const Ultracopier::EngineActionInProgress &a) {
        if(a!=Ultracopier::Idle)
            h.sawActive=true;
        else if(h.sawActive)
            h.copyDone=true;
    });
    h.watcher.setInterval(20);
    QObject::connect(&h.watcher,&QTimer::timeout,&h,[&h]() {
        QWidget *dialog=QApplication::activeModalWidget();
        if(dialog!=nullptr)
            h.onDialog(dialog);
    });
    h.watcher.start();
    QTimer::singleShot(60000,&app,[]() {
        std::printf("TIMEOUT\n");
        std::fflush(stdout);
        std::_Exit(3);
    });

    if(!openDialog(h))
    {
        std::printf("unable to start the scenario\n");
        return 2;
    }
    // answered: wait for the copy (export writes from the list thread, the caller checks the file)
    const bool answered=(h.mode=="accept" || h.mode=="skip" || h.mode=="retry");
    const bool waitCopy=(answered && h.scenario!="export");
    QElapsedTimer t;
    t.start();
    while(answered && t.elapsed()<(waitCopy ? 20000 : 1000) && !(waitCopy && h.copyDone))
        QCoreApplication::processEvents(QEventLoop::AllEvents,20);
    if(answered && h.engine!=nullptr)
        h.closeWindow();
    t.restart();
    while(h.engine!=nullptr && t.elapsed()<20000)
        QCoreApplication::processEvents(QEventLoop::AllEvents,20);

    const bool released=(h.engine==nullptr);
    std::printf("DONE dialogs=%d released=%d deletedInsideDialog=%d copyDone=%d\n",
                h.dialogs,released ? 1 : 0,h.engineDeletedInsideDialog ? 1 : 0,h.copyDone ? 1 : 0);
    std::fflush(stdout);
    const int wantedDialogs=(h.mode=="reload" || h.mode=="nested") ? 2 : 1;
    const bool dialogsOk=(h.mode=="skip") ? h.dialogs>=1 : h.dialogs==wantedDialogs;
    const bool ok=released && !h.engineDeletedInsideDialog && dialogsOk && (!waitCopy || h.copyDone);
    return ok ? 0 : 1;
}
