#pragma once

#include "AutoTourGenerator.h"

#include <functional>
#include <memory>

#include <QObject>
#include <QString>

namespace AutoTourGenerator {

class RoutingProvider final : public QObject
{
public:
    using Callback = std::function<void(Result<DisplayTour>)>;

    explicit RoutingProvider(QString tileExtract = {}, QObject * parent = nullptr);
    ~RoutingProvider() override;

    void Generate(const AutoTourOptions & options, const QAbstractItemModel & rawModel, Callback callback);
    void Cancel();
    static void TrimCacheAsync();

private:
    struct Impl;
    std::unique_ptr<Impl> m_impl;
};

}
