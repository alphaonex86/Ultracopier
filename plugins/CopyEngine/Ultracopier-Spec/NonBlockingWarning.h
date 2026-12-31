#ifndef NONBLOCKINGWARNING_H
#define NONBLOCKINGWARNING_H

#include <QMessageBox>

/// \brief QMessageBox::warning() puts its box on the stack: deleting its parent while it is open crashes
inline void showNonBlockingWarning(QWidget *parent,const QString &title,const QString &text)
{
    QMessageBox *box=new QMessageBox(QMessageBox::Warning,title,text,QMessageBox::Ok,parent);
    box->setAttribute(Qt::WA_DeleteOnClose);
    box->open();
}

#endif // NONBLOCKINGWARNING_H
