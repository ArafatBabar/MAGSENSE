#include "hal/SimulationDataSource.hpp"

#include <Eigen/Core>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <random>

namespace magsense::hal {

using Clock = std::chrono::steady_clock;

SimulationDataSource::SimulationDataSource(QObject* parent)
    : IDataSource(parent) {
    m_worker = std::thread(&SimulationDataSource::workerLoop, this);
}

SimulationDataSource::~SimulationDataSource() {
    {
        std::lock_guard<std::mutex> lock(m_paramMutex);
        m_threadExit.store(true);
        m_running.store(false);
        m_paused.store(false);
    }
    m_wakeCv.notify_all();
    if (m_worker.joinable()) {
        m_worker.join();
    }
}

void SimulationDataSource::setDirectFrameSink(DirectFrameSink sink) {
    std::lock_guard<std::mutex> lock(m_sinkMutex);
    m_directSink = std::move(sink);
}

void SimulationDataSource::start() {
    {
        std::lock_guard<std::mutex> lock(m_paramMutex);
        const bool wasPaused = m_paused.load();
        m_paused.store(false);
        m_running.store(true);
        if (!wasPaused) {
            m_resetGeneration.fetch_add(1);
        }
    }
    m_wakeCv.notify_all();
    emit statusChanged(true, statusText());
}

void SimulationDataSource::pause() {
    {
        std::lock_guard<std::mutex> lock(m_paramMutex);
        if (!m_running.load()) {
            return;
        }
        m_paused.store(true);
    }
    m_wakeCv.notify_all();
    emit statusChanged(false, statusText());
}

void SimulationDataSource::stop() {
    {
        std::lock_guard<std::mutex> lock(m_paramMutex);
        m_running.store(false);
        m_paused.store(false);
        m_resetGeneration.fetch_add(1);
    }
    m_wakeCv.notify_all();
    emit statusChanged(false, statusText());
}

void SimulationDataSource::setSampleRateHz(int hz) {
    const int clamped = std::clamp(hz, 10, 1000);
    m_sampleRateHz.store(clamped);
    m_wakeCv.notify_all();
    if (m_running.load()) {
        emit statusChanged(!m_paused.load(), statusText());
    }
}

void SimulationDataSource::resetSimulation() {
    m_resetGeneration.fetch_add(1);
    m_wakeCv.notify_all();
}

QString SimulationDataSource::statusText() const {
    if (!m_running.load()) {
        return QStringLiteral("SIMULATION STOPPED");
    }
    if (m_paused.load()) {
        return QStringLiteral("SIMULATION PAUSED (%1 Hz)").arg(m_sampleRateHz.load());
    }
    return QStringLiteral("SIMULATION ACTIVE (%1 Hz)").arg(m_sampleRateHz.load());
}

SimScenario SimulationDataSource::scenario() const {
    std::lock_guard<std::mutex> lock(m_paramMutex);
    return m_scenario;
}

void SimulationDataSource::setScenario(SimScenario sc) {
    {
        std::lock_guard<std::mutex> lock(m_paramMutex);
        m_scenario = sc;
    }
}

uint64_t SimulationDataSource::seed() const {
    std::lock_guard<std::mutex> lock(m_paramMutex);
    return m_seed;
}

void SimulationDataSource::setSeed(uint64_t seed) {
    {
        std::lock_guard<std::mutex> lock(m_paramMutex);
        m_seed = seed;
    }
    m_resetGeneration.fetch_add(1);
}

double SimulationDataSource::speedScale() const {
    std::lock_guard<std::mutex> lock(m_paramMutex);
    return m_speedScale;
}

void SimulationDataSource::setSpeedScale(double speed) {
    std::lock_guard<std::mutex> lock(m_paramMutex);
    m_speedScale = std::clamp(speed, 0.1, 5.0);
}

double SimulationDataSource::noiseUt() const {
    std::lock_guard<std::mutex> lock(m_paramMutex);
    return m_noiseUt;
}

void SimulationDataSource::setNoiseUt(double noiseUt) {
    std::lock_guard<std::mutex> lock(m_paramMutex);
    m_noiseUt = std::clamp(noiseUt, 0.0, 5.0);
}

double SimulationDataSource::dipoleStrength() const {
    std::lock_guard<std::mutex> lock(m_paramMutex);
    return m_dipoleStrength;
}

void SimulationDataSource::setDipoleStrength(double strength) {
    std::lock_guard<std::mutex> lock(m_paramMutex);
    m_dipoleStrength = std::clamp(strength, 0.0, 20.0);
}

double SimulationDataSource::dipoleXMm() const {
    std::lock_guard<std::mutex> lock(m_paramMutex);
    return m_dipoleXMm;
}

double SimulationDataSource::dipoleYMm() const {
    std::lock_guard<std::mutex> lock(m_paramMutex);
    return m_dipoleYMm;
}

double SimulationDataSource::dipoleZMm() const {
    std::lock_guard<std::mutex> lock(m_paramMutex);
    return m_dipoleZMm;
}

void SimulationDataSource::setDipolePositionMm(double xMm, double yMm, double zMm) {
    std::lock_guard<std::mutex> lock(m_paramMutex);
    m_dipoleXMm = std::clamp(xMm, -180.0, 180.0);
    m_dipoleYMm = std::clamp(yMm, -180.0, 180.0);
    m_dipoleZMm = std::clamp(zMm, 10.0, 240.0);
}

magsense::core::MagFrame SimulationDataSource::generateSampleAt(
    double simTimeSec,
    uint64_t seq,
    std::array<float, 3> noiseSample[magsense::core::kSensorCount]) const {
    SimScenario sc;
    double speed = 1.0;
    double strength = 1.0;
    double xMm = 6.0;
    double yMm = 4.0;
    double zMm = 26.0;
    {
        std::lock_guard<std::mutex> lock(m_paramMutex);
        sc = m_scenario;
        speed = m_speedScale;
        strength = m_dipoleStrength;
        xMm = m_dipoleXMm;
        yMm = m_dipoleYMm;
        zMm = m_dipoleZMm;
    }

    const double tEff = simTimeSec * speed;
    // Realistic Earth geomagnetic vector (~48.5 uT, matching simulated_source.py)
    const Eigen::Vector3d earth(22.8, 14.3, 40.4);

    bool dipoleActive = false;
    double dx = xMm;
    double dy = yMm;
    double dz = zMm;
    Eigen::Vector3d mVec(0.0, 0.0, 1.0);

    switch (sc) {
        case SimScenario::UniformField:
            dipoleActive = false;
            break;
        case SimScenario::LocalizedSource:
            dipoleActive = true;
            dx = xMm;
            dy = yMm;
            dz = zMm;
            mVec = Eigen::Vector3d(0.15, -0.10, 1.0);
            break;
        case SimScenario::MovingSource: {
            dipoleActive = true;
            const double orbitR = 16.0 + std::max(0.0, zMm - 30.0) * 0.65;
            dx = orbitR * std::cos(0.75 * tEff);
            dy = orbitR * std::sin(0.55 * tEff);
            dz = zMm + (4.0 + std::max(0.0, zMm - 30.0) * 0.15) * std::sin(0.35 * tEff);
            mVec = Eigen::Vector3d(0.25 * std::cos(0.4 * tEff), 0.25 * std::sin(0.4 * tEff), 1.0);
            break;
        }
        case SimScenario::DipoleField:
            dipoleActive = true;
            dx = xMm;
            dy = yMm;
            dz = zMm;
            mVec = Eigen::Vector3d(0.25 * std::cos(0.4 * tEff), 0.25 * std::sin(0.4 * tEff), 1.0);
            break;
        case SimScenario::BackgroundNoise:
            dipoleActive = false;
            break;
    }

    magsense::core::MagFrame frame;
    frame.timestampS = simTimeSec;
    frame.seq = seq;
    frame.activeMask = 0x1Fu;
    frame.sampleRateHz = static_cast<uint16_t>(m_sampleRateHz.load());
    frame.sourceMode = magsense::core::SourceMode::Simulation;
    frame.hwFlags = 0u;
    frame.valid = true;

    const double kScale = 1.9e6 * strength;
    const Eigen::Vector3d dipolePos(dx, dy, dz);

    // Slight uniform AC interference on Uniform/Moving/Dipole (omitted on BackgroundNoise for clean baseline)
    double acMod = 0.0;
    if (sc != SimScenario::BackgroundNoise && sc != SimScenario::UniformField) {
        constexpr double twoPi = 6.283185307179586;
        acMod = 3.5 * std::sin(twoPi * 12.0 * tEff);
    } else if (sc == SimScenario::UniformField) {
        constexpr double twoPi = 6.283185307179586;
        acMod = 0.8 * std::sin(twoPi * 1.5 * tEff);
    }

    for (std::size_t i = 0; i < magsense::core::kSensorCount; ++i) {
        Eigen::Vector3d b = earth;
        b.z() += acMod;
        b.x() += 0.28 * acMod;

        if (dipoleActive) {
            const Eigen::Vector3d sPos(
                magsense::core::kSensorPositionsMm[i][0],
                magsense::core::kSensorPositionsMm[i][1],
                0.0);
            const Eigen::Vector3d r = sPos - dipolePos;
            const double rn = std::max(r.norm(), 1e-3);
            const Eigen::Vector3d rhat = r / rn;
            const double mDotR = rhat.dot(mVec);
            b += kScale * (3.0 * mDotR * rhat - mVec) / (rn * rn * rn);
        }

        frame.magXyzUt[i][0] = static_cast<float>(b.x()) + noiseSample[i][0];
        frame.magXyzUt[i][1] = static_cast<float>(b.y()) + noiseSample[i][1];
        frame.magXyzUt[i][2] = static_cast<float>(b.z()) + noiseSample[i][2];
    }

    frame.boardTempC = static_cast<float>(26.4 + 0.35 * std::sin(0.08 * tEff));
    frame.mcuTempC   = static_cast<float>(33.8 + 0.45 * std::sin(0.05 * tEff));
    return frame;
}

void SimulationDataSource::workerLoop() {
    uint64_t seenGen = m_resetGeneration.load();
    uint64_t seq = 0;
    double elapsedSimS = 0.0;
    uint64_t rngSeed = seed();
    std::mt19937_64 rng(rngSeed);
    auto nextTick = Clock::now();

    while (!m_threadExit.load()) {
        if (!m_running.load() || m_paused.load()) {
            std::unique_lock<std::mutex> lock(m_paramMutex);
            m_wakeCv.wait(lock, [&]() {
                return m_threadExit.load() || (m_running.load() && !m_paused.load());
            });
            nextTick = Clock::now();
            continue;
        }

        const uint64_t curGen = m_resetGeneration.load();
        if (curGen != seenGen) {
            seenGen = curGen;
            seq = 0;
            elapsedSimS = 0.0;
            rng.seed(seed());
            nextTick = Clock::now();
        }

        const int hz = std::max(10, m_sampleRateHz.load());
        const auto period = std::chrono::microseconds(1'000'000 / hz);
        nextTick += period;

        const auto now = Clock::now();
        if (nextTick > now) {
            std::this_thread::sleep_until(nextTick);
        } else if ((now - nextTick) > std::chrono::milliseconds(50)) {
            nextTick = now;
        }

        if (m_threadExit.load() || !m_running.load() || m_paused.load()) {
            continue;
        }

        const double sigma = noiseUt();
        std::normal_distribution<float> dist(0.0f, static_cast<float>(sigma));
        std::array<float, 3> noiseSample[magsense::core::kSensorCount]{};
        for (std::size_t i = 0; i < magsense::core::kSensorCount; ++i) {
            noiseSample[i][0] = (sigma > 0.0) ? dist(rng) : 0.0f;
            noiseSample[i][1] = (sigma > 0.0) ? dist(rng) : 0.0f;
            noiseSample[i][2] = (sigma > 0.0) ? dist(rng) : 0.0f;
        }

        elapsedSimS += 1.0 / static_cast<double>(hz);
        const magsense::core::MagFrame frame = generateSampleAt(elapsedSimS, seq++, noiseSample);

        {
            std::lock_guard<std::mutex> lock(m_sinkMutex);
            if (m_directSink) {
                m_directSink(frame);
            }
        }
        emit frameReady(frame);
    }
}

} // namespace magsense::hal
