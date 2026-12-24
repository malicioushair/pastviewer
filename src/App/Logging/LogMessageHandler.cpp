#include "LogMessageHandler.h"

#include <QFileInfo>
#include <glog/logging.h>

namespace PastViewer::Logging {

void LogMessageHandler(QtMsgType type, const QMessageLogContext & context, const QString & message)
{
#ifdef NDEBUG
    if (type == QtDebugMsg)
        return;
#endif

    auto text = QString("[%1] ").arg(context.category ? context.category : "default");
    if (context.file)
    {
        text += QFileInfo(QString::fromUtf8(context.file)).fileName();
        if (context.line > 0)
            text += QString(":%1").arg(context.line);
        text += ' ';
    }
    text += message;

    switch (type)
    {
        case QtDebugMsg:
        case QtInfoMsg:
            LOG(INFO) << text.toStdString();
            break;
        case QtWarningMsg:
            LOG(WARNING) << text.toStdString();
            break;
        case QtCriticalMsg:
        case QtFatalMsg:
            // Qt aborts after the handler returns for fatal messages.
            LOG(ERROR) << text.toStdString();
            break;
    }
}

} // namespace PastViewer::Logging
