#include "core/Calibration.hpp"
#include "core/SpatialField.hpp"

#include <iomanip>
#include <iostream>
#include <optional>
#include <string>
#include <vector>

using namespace magsense::core;

/// Deterministic CLI fixture for side-by-side C++ vs Python algorithm cross-validation.
/// Reads test case from stdin:
///   cal <n_baseline> [n_baseline * 15 floats] [15 query floats]
///   field <upscale> <active_mask_int> <15 sensor xyz floats> <probe_x> <probe_y> <ax> <ay> <bx> <by>
int main() {
    std::string mode;
    std::cout << std::setprecision(9);
    while (std::cin >> mode) {
        if (mode == "cal") {
            int nBase = 0;
            std::cin >> nBase;
            std::vector<std::array<std::array<float, 3>, kSensorCount>> frames(static_cast<std::size_t>(nBase));
            for (int f = 0; f < nBase; ++f) {
                for (std::size_t s = 0; s < kSensorCount; ++s) {
                    for (std::size_t a = 0; a < 3; ++a) {
                        std::cin >> frames[static_cast<std::size_t>(f)][s][a];
                    }
                }
            }
            std::array<std::array<float, 3>, kSensorCount> query{};
            for (std::size_t s = 0; s < kSensorCount; ++s) {
                for (std::size_t a = 0; a < 3; ++a) {
                    std::cin >> query[s][a];
                }
            }
            CalibrationProcessor cal;
            cal.captureZero(frames);
            const auto out = cal.apply(query);
            std::cout << "CAL";
            for (std::size_t s = 0; s < kSensorCount; ++s) {
                for (std::size_t a = 0; a < 3; ++a) {
                    std::cout << ' ' << cal.offsetsUt()[s][a] << ' ' << cal.offsetStdUt()[s][a] << ' ' << out[s][a];
                }
            }
            std::cout << '\n';
        } else if (mode == "field") {
            int upscale = 8;
            int maskInt = 31;
            std::cin >> upscale >> maskInt;
            std::array<std::array<float, 3>, kSensorCount> xyz{};
            std::array<float, kSensorCount> mags{};
            for (std::size_t s = 0; s < kSensorCount; ++s) {
                std::cin >> xyz[s][0] >> xyz[s][1] >> xyz[s][2];
                mags[s] = std::sqrt(xyz[s][0] * xyz[s][0] + xyz[s][1] * xyz[s][1] + xyz[s][2] * xyz[s][2]);
            }
            float px = 0, py = 0, ax = 0, ay = 0, bx = 0, by = 0;
            std::cin >> px >> py >> ax >> ay >> bx >> by;

            const auto hm = interpolateCrossHeatmap(mags, upscale, static_cast<uint8_t>(maskInt));
            const auto pr = samplePointProbe(hm.surface, px, py);
            const auto tr = sampleTransectSlice(hm.surface, ax, ay, bx, by, 64);
            const auto fit = estimate3dDipoleFit(xyz, std::nullopt, static_cast<uint8_t>(maskInt));
            const auto vol = evaluate3dFieldVolume(fit, xyz, FieldComponentMode::Magnitude, 70.0, {0.71, 0.0, 0.71}, 14.0, true, static_cast<uint8_t>(maskInt));

            std::cout << "STATS " << hm.stats.minUt << ' ' << hm.stats.maxUt << ' '
                      << hm.stats.surfaceMinUt << ' ' << hm.stats.surfaceMaxUt << ' '
                      << hm.stats.peakSensorIdx << ' ' << hm.stats.peakXMm << ' ' << hm.stats.peakYMm << ' '
                      << hm.stats.gradXUtMm << ' ' << hm.stats.gradYUtMm << ' ' << hm.stats.gradMagUtMm << '\n';

            std::cout << "PROBE " << pr.valueUt << ' ' << pr.gradUtMm << ' ' << provenanceLabel(pr.provenance) << ' '
                      << pr.estUncertaintyUt << ' ' << pr.confidencePct << ' ' << pr.nearestSensor << ' ' << pr.nearestDistMm << '\n';

            std::cout << "TRANSECT " << tr.lengthMm << ' ' << tr.peakUt << ' ' << tr.minUt << ' ' << tr.fwhmMm;
            for (float v : tr.valuesUt) std::cout << ' ' << v;
            std::cout << '\n';

            std::cout << "DIPOLE " << (fit.fitValid ? 1 : 0) << ' '
                      << fit.posMm.x() << ' ' << fit.posMm.y() << ' ' << fit.posMm.z() << ' '
                      << fit.momentMam2 << ' ' << fit.r2 << ' ' << fit.residualRmsUt << ' '
                      << fit.uncertaintyMm << ' ' << fit.confidencePct << ' ' << fit.poleLabel << '\n';

            std::cout << "VOLUME " << vol.pointsMm.size() << ' ' << vol.minUt << ' ' << vol.maxUt << ' '
                      << vol.measMinUt << ' ' << vol.measMaxUt << '\n';

            std::cout << "SURFACE " << hm.rows << ' ' << hm.cols;
            for (int r = 0; r < hm.rows; ++r) {
                for (int c = 0; c < hm.cols; ++c) {
                    std::cout << ' ' << hm.surface(r, c);
                }
            }
            std::cout << '\n';
        }
    }
    return 0;
}
