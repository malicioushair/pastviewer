#pragma once

#include "AutoTourGenerator.h"

#include <QObject>
#include <QUrl>

#include <functional>
#include <memory>

class QNetworkAccessManager;

namespace AutoTourGenerator {

// The caller owns the network manager, which must outlive this provider.
class RoutingProvider final : public QObject
{
public:
    using Callback = std::function<void(Result<DisplayTour>)>;

    RoutingProvider(QNetworkAccessManager & network, QUrl baseUrl = DefaultBaseUrl(), QObject * parent = nullptr);
    ~RoutingProvider() override;

    void Generate(const AutoTourOptions & options, const QAbstractItemModel & rawModel, Callback callback);
    void Cancel();

private:
    static QUrl DefaultBaseUrl();

    struct Impl;
    std::unique_ptr<Impl> m_impl;
};

}
