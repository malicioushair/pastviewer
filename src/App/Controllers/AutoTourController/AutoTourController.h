#pragma once

#include <memory>

#include <QGeoCoordinate>
#include <QObject>
#include <QString>
#include <QVariant>

class QAbstractItemModel;

namespace AutoTourGenerator {
class RoutingProvider;
}

class AutoTourController final : public QObject
{
    Q_OBJECT

public:
    enum State
    {
        Idle,
        SelectingCandidates,
        CalculatingRoute,
        Ready,
        Failed
    };
    Q_ENUM(State)
    Q_PROPERTY(int requestedMinutes READ GetRequestedMinutes CONSTANT)
    Q_PROPERTY(int targetStops READ GetTargetStops CONSTANT)
    Q_PROPERTY(State state READ GetState NOTIFY StateChanged)
    Q_PROPERTY(QString errorMessage READ GetErrorMessage NOTIFY StateChanged)
    Q_PROPERTY(QVariant generatedTour READ GetGeneratedTour NOTIFY StateChanged)

    AutoTourController(const QAbstractItemModel & raw, AutoTourGenerator::RoutingProvider & routing);
    ~AutoTourController() override;

    int GetRequestedMinutes() const;
    int GetTargetStops() const;
    State GetState() const;
    QString GetErrorMessage() const;
    QVariant GetGeneratedTour() const;

    Q_INVOKABLE void Generate(const QGeoCoordinate & start);
    Q_INVOKABLE void Cancel(const QString & reason = {});

signals:
    void StateChanged();
    void generated(int latencyMs);
    void generationCancelled(const QString & reason, int latencyMs);
    void generationFailed(const QString & reason, int latencyMs);

private:
    struct Impl;
    std::unique_ptr<Impl> m_impl;
};
