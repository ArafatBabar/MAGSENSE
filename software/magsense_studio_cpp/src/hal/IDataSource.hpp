#pragma once

#include "core/MagFrame.hpp"

#include <QObject>
#include <QString>

namespace magsense::hal {

/// Common data source abstraction shared by SimulationDataSource and hardware UsbDataSource.
/// High-rate acquisition runs on a worker thread inside the source; consumers should avoid
/// blocking the UI thread with per-sample work.
class IDataSource : public QObject {
    Q_OBJECT

public:
    explicit IDataSource(QObject* parent = nullptr) : QObject(parent) {}
    ~IDataSource() override = default;

    virtual void start() = 0;
    virtual void pause() = 0;
    virtual void stop() = 0;
    virtual void setSampleRateHz(int hz) = 0;

    virtual bool isRunning() const = 0;
    virtual bool isPaused() const = 0;
    virtual int sampleRateHz() const = 0;
    virtual magsense::core::SourceMode sourceMode() const = 0;
    virtual QString statusText() const = 0;

signals:
    void frameReady(const magsense::core::MagFrame& frame);
    void statusChanged(bool active, const QString& statusText);
    void errorOccurred(const QString& message);
};

} // namespace magsense::hal
