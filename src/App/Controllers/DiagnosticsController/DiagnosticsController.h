#pragma once

#include <QObject>

#include <memory>

namespace PastViewer {

class DiagnosticsController final : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool busy READ GetBusy NOTIFY busyChanged)

public:
    DiagnosticsController();
    ~DiagnosticsController();

    Q_INVOKABLE void ShareLogs();

    bool GetBusy() const;

signals:
    void busyChanged();
    void failed();

private:
    struct Impl;
    std::unique_ptr<Impl> m_impl;
};

} // namespace PastViewer
