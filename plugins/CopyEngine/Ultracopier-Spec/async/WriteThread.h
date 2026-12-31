/** \file WriteThread.h
\brief Thread changed to open/close and write the destination file
\author alpha_one_x86
\licence GPL3, see the file COPYING */

#ifndef WRITETHREAD_H
#define WRITETHREAD_H

#include <QThread>
#include <QByteArray>
#include <QMutex>
#include <QSemaphore>
#include <QCryptographicHash>
#include <queue>

#ifdef Q_OS_WIN32
#include <windows.h>
#endif

#include "../Environment.h"
#include "../StructEnumDefinition_CopyEngine.h"
#include "../CopyEngineUltracopier-SpecVariable.h"

#ifdef WIDESTRING
#define INTERNALTYPEPATH std::wstring
#define INTERNALTYPECHAR wchar_t
#else
#define INTERNALTYPEPATH std::string
#define INTERNALTYPECHAR char
#endif

/// \brief Thread changed to open/close and write the destination file
class WriteThread : public QThread
{
    Q_OBJECT
public:
    explicit WriteThread();
    ~WriteThread();
    //internal function
    bool seek(const int64_t &position);/// \todo search if is use full
    /// \brief get the size of the destination file
    int64_t size() const;

    //can't be static into WriteThread, linked by instance then by ListThread
    QMultiHash<QString,WriteThread *> *writeFileList;
    QMutex       *writeFileListMutex;
    bool buffer;
    static unsigned int                 numberOfBlock;
protected:
    void run();
public:
    /// \brief open the destination to open it
    void openWrite(const INTERNALTYPEPATH &file,const uint64_t &startSize,const unsigned int &stopCountAtRequest);
    /// \brief to give back to openWrite(): a stop() after the request cancels that open
    unsigned int getStopCount();
    /// \brief to return the error string
    std::string errorString() const;
    /// \brief to stop all (finalNoRetry: pure skip with no put-to-end retry). An openWrite() is always
    /// answered by exactly one closed(), stopped or not; a stop() without open answers nothing.
    void stop(bool finalNoRetry=false);
    /// \brief a retry of a failed attempt: close a still-open destination WITHOUT closed() -- that signal
    /// would land in the NEW attempt's state machine and, the reader being already closed, complete the
    /// partial as done. Runs on the write thread (it owns the fd); the reopen is queued behind it.
    void abortForRetry();
    /// \brief to write data
    bool write(char *data, const unsigned int size);
    #ifdef ULTRACOPIER_PLUGIN_DEBUG
    /// \brief to set the id
    void setId(int id);
    /// \brief get the write stat
    enum WriteStat
    {
        Idle=0,
        InodeOperation=1,
        Write=2,
        Close=3,
        Read=5
    };
    WriteStat status;
    #endif
    /// \brief do the fake open
    void fakeOpen();
    /// \brief do the fake writeIsStarted
    void fakeWriteIsStarted();
    /// \brief do the fake writeIsStopped
    void fakeWriteIsStopped();
    /// \brief set block size in KB mostly for speed
    bool setBlockSize(const int blockSize);
    /// \brief get the last good position
    int64_t getLastGoodPosition() const;
    /// \brief did the destination already exist with NON-EMPTY content when opened (a real
    /// pre-existing file with data to lose)? Used by the transfer thread to NEVER truncate/unlink the
    /// user's pre-existing destination on a 0-byte overwrite whose source vanished/errored (data loss).
    bool getDestinationPreExisted() const;
    /// \brief buffer is empty
    bool bufferIsEmpty();
    #ifdef ULTRACOPIER_PLUGIN_SPEED_SUPPORT
    /// \brief set the current max speed in KB/s
    void setMultiForBigSpeed(const int &multiForBigSpeed);
    #endif
    void pause();
    void resume();
    void reemitStartOpen();
    //return 0 if sucess
    int destTruncate(const uint64_t &startSize);
    void setOsSpecFlags(bool os_spec_flags);
public slots:
    /// \brief start the operation
    void postOperation();
    /// \brief flush buffer
    void flushBuffer();
    /// \brief set the end is detected
    void endIsDetected();
    /// \brief reopen the file
    //void reopen();
    /// \brief flush and seek to zero
    void flushAndSeekToZero();
    void setDeletePartiallyTransferredFiles(const bool &deletePartiallyTransferredFiles);
    /// \brief executed at regular interval to do a speed throling
    void timeOfTheBlockCopyFinished();

    void resumeNotStarted();
signals:
    void error() const;
    void opened() const;
    void reopened() const;
    void writeIsStarted() const;
    void writeIsStopped() const;
    void flushedAndSeekedToZero() const;
    void closed() const;
    //internal signals
    void internalStartOpen() const;
    //void internalStartReopen() const;
    void internalStartWrite() const;
    void internalStartClose() const;
    void internalStartCloseSilent() const;
    void internalStartEndOfFile() const;
    void internalStartFlushAndSeekToZero() const;
    void openWriteSend(const INTERNALTYPEPATH &file,const uint64_t &startSize,const unsigned int &stopCountAtRequest);
    /// \brief To debug source
    void debugInformation(const Ultracopier::DebugLevel &level,const std::string &fonction,const std::string &text,const std::string &file,const int &ligne) const;
private:
    struct DataBlock
    {
        char * data;
        unsigned int size;
    };
    std::string             errorString_internal;
    volatile bool		stopIt;
    QMutex              stopMutex;		///< stopCount and the re-arm of stopIt by openWrite()
    unsigned int        stopCount;
    volatile bool       postOperationRequested;
    bool os_spec_flags;
    QMutex              accessList;		///< For use the list
    #ifdef ULTRACOPIER_PLUGIN_SPEED_SUPPORT
    QSemaphore          waitNewClockForSpeed,waitNewClockForSpeed2;
    volatile int		numberOfBlockCopied,numberOfBlockCopied2;		///< Multiple for count the number of block copied
    volatile int		multiplicatorForBigSpeed;	///< Multiple for count the number of block needed
    volatile int		MultiForBigSpeed;
    #endif
    QSemaphore          writeFull;
    volatile bool       writeFullBlocked;
    QSemaphore          isOpen;
    QSemaphore          pauseMutex;
    volatile bool		putInPause;
    std::queue<DataBlock>	theBlockList;		///< Store the block list
    uint64_t             lastGoodPosition;
    DataBlock          blockArray;		///< temp data for block writing, the data
    int64_t              bytesWriten;		///< temp data for block writing, the bytes writen
    int                 id;
    volatile bool       endDetected;
    uint64_t             startSize;
    bool                fakeMode;
    bool                needRemoveTheFile;
    bool                destinationPreExisted;  ///< dest existed with NON-EMPTY content at open: it is
                                                ///< the user's data, never truncate/unlink it on a
                                                ///< 0-byte overwrite whose source failed (data loss)
    bool                salvageBufferedOnClose; ///< #23 read-salvage-drain (revertible -- grep "#23 read-salvage"):
                                                ///< a PURE read-fault skip kept theBlockList (skip() did NOT
                                                ///< flushBuffer); internalClose drains it into the kept partial.
    bool                deletePartiallyTransferredFiles;
    #ifdef ULTRACOPIER_PLUGIN_SPEED_SUPPORT
    volatile int        multiForBigSpeed;           ///< Multiple for count the number of block needed
    #endif

    #ifdef Q_OS_UNIX
    int to;
    #else
    HANDLE to;
    #endif
    INTERNALTYPEPATH file;
private slots:
    bool internalOpen();
    void internalWrite();
    void internalCloseSlot();
    void internalCloseSilentSlot();
    void internalClose(bool emitSignal=true);
    //void internalReopen();
    void internalEndOfFile();
    void internalFlushAndSeekToZero();
    void openWriteInternal(const INTERNALTYPEPATH &file,const uint64_t &startSize,const unsigned int &stopCountAtRequest);
};

#endif // WRITETHREAD_H
