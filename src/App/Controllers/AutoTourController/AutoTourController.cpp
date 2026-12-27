#include "AutoTourController.h"

#include "App/Tours/RoutingProvider.h"

#include <QElapsedTimer>
#include <QPointer>
#include <QTimer>

#include <utility>

#ifdef PASTVIEWER_WALK_FIXTURE
    #include "WalkFixture.h"
#endif

using namespace AutoTourGenerator;

struct AutoTourController::Impl
{
    AutoTourController & controller;
    const QAbstractItemModel & rawModel;
    RoutingProvider & routing;
    AutoTourOptions options;
    QElapsedTimer timer;
    quint64 request {};
    State state { Idle };
    QString error;
    QVariant tour;

    void Finish(Result<DisplayTour> result);
};

AutoTourController::AutoTourController(const QAbstractItemModel & raw, RoutingProvider & routing)
    : m_impl(std::make_unique<Impl>(*this, raw, routing))
{
}

AutoTourController::~AutoTourController() = default;

int AutoTourController::GetRequestedMinutes() const
{
    return m_impl->options.minutes;
}

int AutoTourController::GetTargetStops() const
{
    return m_impl->options.targetStops;
}

AutoTourController::State AutoTourController::GetState() const
{
    return m_impl->state;
}

QString AutoTourController::GetErrorMessage() const
{
    return m_impl->error;
}

QVariant AutoTourController::GetGeneratedTour() const
{
    return m_impl->tour;
}

void AutoTourController::Cancel(const QString & reason)
{
    const bool pending = m_impl->state == SelectingCandidates || m_impl->state == CalculatingRoute;
    const auto elapsed = pending ? static_cast<int>(m_impl->timer.elapsed()) : 0;
    ++m_impl->request;
    m_impl->routing.Cancel();
    m_impl->error.clear();
    m_impl->tour.clear();
    m_impl->state = Idle;
    emit StateChanged();
    if (pending)
        emit generationCancelled(reason.isEmpty() ? QStringLiteral("other") : reason, elapsed);
}

void AutoTourController::Generate(const QGeoCoordinate & start)
{
    Cancel("replaced");
    m_impl->timer.start();
    m_impl->state = SelectingCandidates;
    emit StateChanged();
    QTimer::singleShot(0, this, [this, start, request = m_impl->request] {
        if (request != m_impl->request)
            return;
        if (!start.isValid())
            return m_impl->Finish(std::unexpected(Error::InvalidOptions));

#ifdef PASTVIEWER_WALK_FIXTURE
        m_impl->Finish(WalkFixture());
#else
        m_impl->options.start = start;
        m_impl->routing.Generate(m_impl->options, m_impl->rawModel, [self = QPointer(this), request](auto result) {
            if (self && self->m_impl->request == request)
                self->m_impl->Finish(std::move(result));
        });
        if (m_impl->state == SelectingCandidates)
        {
            m_impl->state = CalculatingRoute;
            emit StateChanged();
        }
#endif
    });
}

void AutoTourController::Impl::Finish(Result<DisplayTour> result)
{
    const auto elapsed = static_cast<int>(timer.elapsed());
    if (result)
    {
        tour = QVariant::fromValue(*result);
        state = Ready;
        emit controller.StateChanged();
        emit controller.generated(elapsed);
        return;
    }

    QString reason;
    switch (result.error())
    {
        case Error::Cancelled:
            controller.Cancel();
            return;
        case Error::InvalidOptions:
            reason = "location";
            error = AutoTourController::tr("Choose a valid starting point on the map.");
            break;
        case Error::InsufficientPhotos:
            reason = "photos";
            error = AutoTourController::tr("Not enough photos nearby. Move the map to an area with more photos, wait for them to load and try again.");
            break;
        case Error::OverBudget:
        case Error::NoFeasibleRoute:
        case Error::InvalidGeometry:
            reason = "route";
            error = AutoTourController::tr("No suitable walking route was found within %1 minutes. Try another starting point.").arg(options.minutes);
            break;
        case Error::NetworkUnavailable:
            reason = "network";
            error = AutoTourController::tr("Check your internet connection and try again.");
            break;
        case Error::DownloadFailed:
            reason = "download";
            error = AutoTourController::tr("Couldn't download walking map data. Please try again later.");
            break;
        case Error::InsufficientStorage:
            reason = "storage";
            error = AutoTourController::tr("Not enough storage space. Free up some space and try again.");
            break;
        case Error::MissingRoutingData:
            reason = "coverage";
            error = AutoTourController::tr("Walking map data is unavailable for this area. Try another starting point.");
            break;
        case Error::InvalidRoutingData:
            reason = "invalid_data";
            error = AutoTourController::tr("Couldn't process the downloaded map data. Please try again later.");
            break;
        case Error::GraphBuildFailed:
            reason = "graph_build";
            error = AutoTourController::tr("Couldn't prepare the walking map. Please try again.");
            break;
        case Error::Timeout:
            reason = "timeout";
            error = AutoTourController::tr("Calculating the walk took too long. Please try again.");
            break;
        case Error::InvalidResponse:
            reason = "routing";
            error = AutoTourController::tr("Could not calculate the walk. Try another starting point.");
            break;
    }
    state = Failed;
    emit controller.StateChanged();
    emit controller.generationFailed(reason, elapsed);
}
