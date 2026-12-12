#pragma once

#include "hal/IDataSource.hpp"

#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <functional>
#include <mutex>
#include <thread>

namespace magsense::hal {

enum class SimScenario : int {
    UniformField     = 0,
    LocalizedSource  = 1,
    MovingSource     = 2,
    DipoleField      = 3,
    BackgroundNoise  = 4
};

/// Deterministic high-rate 5-sensor MMC5983MA magnetic simulation engine running on a dedicated thread.
/// Supports rates from 10 Hz up to 1000 Hz without coupling to the UI frame rate.
class SimulationDataSource : public IDataSource {
    Q_OBJECT

public:
    using DirectFrameSink = std::function<void(const magsense::core::MagFrame&)>;

    explicit SimulationDataSource(QObject* parent = nullptr);
    ~SimulationDataSource() override;

    void setDirectFrameSink(DirectFrameSink sink);

    void start() override;
    void pause() override;
    void stop() override;
    void setSampleRateHz(int hz) override;
    void resetSimulation();

    bool isRunning() const override { return m_running.load(); }
    bool isPaused() const override { return m_paused.load(); }
    int sampleRateHz() const override { return m_sampleRateHz.load(); }
    magsense::core::SourceMode sourceMode() const override { return magsense::core::SourceMode::Simulation; }
    QString statusText() const override;

    // Deterministic simulation parameters
    SimScenario scenario() const;
    void setScenario(SimScenario sc);
    uint64_t seed() const;
    void setSeed(uint64_t seed);
    double speedScale() const;
    void setSpeedScale(double speed);
    double noiseUt() const;
    void setNoiseUt(double noiseUt);
    double dipoleStrength() const;
    void setDipoleStrength(double strength);
    double dipoleXMm() const;
    double dipoleYMm() const;
    double dipoleZMm() const;
    void setDipolePositionMm(double xMm, double yMm, double zMm);

    /// Deterministic sample evaluation helper (exposed for CTest scenario verification).
    magsense::core::MagFrame generateSampleAt(double simTimeSec, uint64_t seq, std::array<float, 3> noiseSample[magsense::core::kSensorCount]) const;

private:
    void workerLoop();

    std::atomic<bool> m_running{false};
    std::atomic<bool> m_paused{false};
    std::atomic<bool> m_threadExit{false};
    std::atomic<int>  m_sampleRateHz{100};

    mutable std::mutex m_paramMutex;
    std::condition_variable m_wakeCv;
    SimScenario m_scenario = SimScenario::MovingSource;
    uint64_t m_seed = 42ull;
    double m_speedScale = 1.0;
    double m_noiseUt = 0.06;
    double m_dipoleStrength = 1.0;
    double m_dipoleXMm = 6.0;
    double m_dipoleYMm = 4.0;
    double m_dipoleZMm = 26.0;

    std::atomic<uint64_t> m_resetGeneration{0};
    DirectFrameSink m_directSink;
    std::mutex m_sinkMutex;
    std::thread m_worker;
};

} // namespace magsense::hal
