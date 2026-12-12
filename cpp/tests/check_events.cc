// Checks on HepMC3 ASCII files for the tests of abconv. One mode per call:
//
//   check_events beam-effects <head-on input> <abconv output>   the output is the input with beam effects added
//   check_events identical <file one> <file two>                the two files hold the same events
//   check_events differ <file one> <file two>                   the two files got different beam effects
//   check_events seed <abconv output> [expected seed]           prints the stored seed, or compares it
//
// The program prints every failed check with the measured value and its limit, and returns 1 if any failed.
//
// "beam-effects" expects the input of make_headon_events (18 GeV electrons on 275 GeV protons) processed with
// the default preset, which is IP6 high divergence. Its limits follow from that preset's numbers, listed below.

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <iostream>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

#include <HepMC3/GenEvent.h>
#include <HepMC3/GenParticle.h>
#include <HepMC3/GenRunInfo.h>
#include <HepMC3/GenVertex.h>
#include <HepMC3/ReaderAscii.h>

using HepMC3::FourVector;

namespace {

// ---- preset ip6_hidiv_275x18 (EicConfigurator.cc) and the EIC frame ----
const double crossing_angle = 25e-3;               // rad, between the proton beam and the +z axis
const double hadron_angle_hor = -crossing_angle;   // the proton beam points toward -x
const double hadron_angle_ver = 100e-6;            // rad
const double hadron_divergence_hor = 150e-6, hadron_divergence_ver = 150e-6;
const double lepton_divergence_hor = 202e-6, lepton_divergence_ver = 187e-6;
const double hadron_bunch_length = 60.0, lepton_bunch_length = 9.0;   // rms, mm

struct Particle {
    int pdg = 0;
    int status = 0;
    FourVector momentum;
};

struct Event {
    int number = 0;
    FourVector position;                  // the event position: the collision point
    std::vector<Particle> particles;
    std::vector<FourVector> vertices;
};

struct File {
    std::vector<Event> events;
    std::string seed;                     // run info attribute ab_random_seed, empty if absent
};

File read_file(const std::string &name) {
    File result;
    HepMC3::ReaderAscii reader(name);
    if (reader.failed()) {
        std::cerr << "cannot open " << name << "\n";
        std::exit(EXIT_FAILURE);
    }
    while (!reader.failed()) {
        HepMC3::GenEvent event;
        reader.read_event(event);
        if (reader.failed()) break;
        event.set_units(HepMC3::Units::GEV, HepMC3::Units::MM);
        if (result.events.empty() && event.run_info()) {
            result.seed = event.run_info()->attribute_as_string("ab_random_seed");
        }
        Event copy;
        copy.number = event.event_number();
        copy.position = event.event_pos();
        for (const auto &p : event.particles()) copy.particles.push_back({p->pdg_id(), p->status(), p->momentum()});
        for (const auto &v : event.vertices()) copy.vertices.push_back(v->position());
        result.events.push_back(copy);
    }
    reader.close();
    return result;
}

// Collects failed checks. Prints the first ones in full and counts the rest.
class Report {
public:
    void expect(bool passed, const std::string &message) {
        ++_checks;
        if (passed) return;
        if (++_failures <= 20) std::cout << "FAILED: " << message << "\n";
    }
    // |value - expected| <= limit
    void expect_near(double value, double expected, double limit, const std::string &what) {
        std::ostringstream message;
        message.precision(12);
        message << what << ": " << value << ", expected " << expected << " within " << limit;
        expect(std::fabs(value - expected) <= limit, message.str());
    }
    int finish(const std::string &mode) const {
        if (_failures > 20) std::cout << "... and " << _failures - 20 << " more failed checks\n";
        std::cout << mode << ": " << _checks - _failures << " of " << _checks << " checks passed\n";
        return _failures ? EXIT_FAILURE : EXIT_SUCCESS;
    }
private:
    long _checks = 0;
    long _failures = 0;
};

std::string in_event(const Event &event, const std::string &what) {
    return "event " + std::to_string(event.number) + ", " + what;
}

double product(const FourVector &a, const FourVector &b) {
    return a.e() * b.e() - a.px() * b.px() - a.py() * b.py() - a.pz() * b.pz();
}

bool same_vector(const FourVector &a, const FourVector &b) {
    return a.x() == b.x() && a.y() == b.y() && a.z() == b.z() && a.t() == b.t();
}

// Equal within a relative 1e-12 of the vector's size: the precision of a HepMC3 ASCII file
bool close_vector(const FourVector &a, const FourVector &b) {
    const double scale = std::fabs(a.x()) + std::fabs(a.y()) + std::fabs(a.z()) + std::fabs(a.t());
    const double limit = 1e-12 * scale + 1e-300;
    return std::fabs(a.x() - b.x()) <= limit && std::fabs(a.y() - b.y()) <= limit &&
           std::fabs(a.z() - b.z()) <= limit && std::fabs(a.t() - b.t()) <= limit;
}

// Finds the two beam particles (status 4). Returns false unless there is exactly one lepton and one hadron.
bool find_beams(const Event &event, const Particle *&lepton, const Particle *&hadron) {
    lepton = hadron = nullptr;
    int beams = 0;
    for (const auto &p : event.particles) {
        if (p.status != 4) continue;
        ++beams;
        if (std::abs(p.pdg) == 11) lepton = &p; else hadron = &p;
    }
    return beams == 2 && lepton && hadron;
}

bool same_layout(const File &one, const File &two, Report &report) {
    report.expect(one.events.size() == two.events.size(),
                  "number of events: " + std::to_string(one.events.size()) + " and " + std::to_string(two.events.size()));
    report.expect(!one.events.empty(), "the first file has no events");
    return !one.events.empty() && one.events.size() == two.events.size();
}

// ---- mode beam-effects ----
int check_beam_effects(const File &input, const File &output) {
    Report report;
    if (!same_layout(input, output, report)) return report.finish("beam-effects");

    const double n = static_cast<double>(input.events.size());
    double sum_hadron_hor = 0, sum_hadron_ver = 0, sum_lepton_hor = 0, sum_lepton_ver = 0;
    double sum_z = 0, sum_zz = 0, sum_t = 0, sum_tt = 0;

    for (size_t i = 0; i < input.events.size(); ++i) {
        const Event &before = input.events[i], &after = output.events[i];

        // Structure: abconv changes momenta and positions and nothing else
        report.expect(before.particles.size() == after.particles.size(), in_event(before, "number of particles changed"));
        report.expect(before.vertices.size() == after.vertices.size(), in_event(before, "number of vertices changed"));
        const Particle *lepton_before, *hadron_before, *lepton, *hadron;
        const bool beams_found = find_beams(before, lepton_before, hadron_before) && find_beams(after, lepton, hadron);
        report.expect(beams_found, in_event(before, "expected one beam lepton and one beam hadron (status 4)"));
        if (before.particles.size() != after.particles.size() || !beams_found) continue;

        // One Lorentz transformation for the whole event: it keeps every mass and every product of two four-momenta.
        // The products with the two beams tie every particle to the transformation that the beams received.
        for (size_t k = 0; k < before.particles.size(); ++k) {
            const Particle &p_before = before.particles[k], &p = after.particles[k];
            report.expect(p_before.pdg == p.pdg && p_before.status == p.status,
                          in_event(before, "particle " + std::to_string(k) + " changed its pdg or status"));
            const double energy_squared = p.momentum.e() * p.momentum.e();
            report.expect_near(product(p.momentum, p.momentum), product(p_before.momentum, p_before.momentum), 1e-9 * energy_squared,
                               in_event(before, "mass squared of particle " + std::to_string(k)));
            for (const auto &beam : {std::make_pair(hadron_before, hadron), std::make_pair(lepton_before, lepton)}) {
                const double expected = product(p_before.momentum, beam.first->momentum);
                report.expect_near(product(p.momentum, beam.second->momentum), expected, 1e-9 * p.momentum.e() * beam.second->momentum.e(),
                                   in_event(before, "product of particle " + std::to_string(k) + " with a beam momentum"));
            }
        }

        // Beam directions, event by event: within 6 sigma of the divergence around the nominal direction.
        // The electron beam defines -z; the proton beam leaves at -25 mrad in x and +0.1 mrad in y.
        const FourVector &ph = hadron->momentum, &pl = lepton->momentum;
        const double hadron_hor = std::atan2(ph.px(), ph.pz()), hadron_ver = std::atan2(ph.py(), ph.pz());
        const double lepton_hor = std::atan2(pl.px(), -pl.pz()), lepton_ver = std::atan2(pl.py(), -pl.pz());
        report.expect_near(hadron_hor, hadron_angle_hor, 6 * hadron_divergence_hor, in_event(before, "proton beam horizontal angle [rad]"));
        report.expect_near(hadron_ver, hadron_angle_ver, 6 * hadron_divergence_ver, in_event(before, "proton beam vertical angle [rad]"));
        report.expect_near(lepton_hor, 0, 6 * lepton_divergence_hor, in_event(before, "electron beam horizontal angle to -z [rad]"));
        report.expect_near(lepton_ver, 0, 6 * lepton_divergence_ver, in_event(before, "electron beam vertical angle to -z [rad]"));
        sum_hadron_hor += hadron_hor; sum_hadron_ver += hadron_ver;
        sum_lepton_hor += lepton_hor; sum_lepton_ver += lepton_ver;

        // Collision point: the input has it at the origin
        report.expect(same_vector(before.position, FourVector(0, 0, 0, 0)), in_event(before, "the input event is not at the origin"));
        const FourVector &ip = after.position;
        sum_z += ip.z(); sum_zz += ip.z() * ip.z();
        sum_t += ip.t(); sum_tt += ip.t() * ip.t();
    }

    // Mean beam directions: within 5 standard errors of the nominal direction
    const double errors = 5 / std::sqrt(n);
    report.expect_near(sum_hadron_hor / n, hadron_angle_hor, errors * hadron_divergence_hor, "mean proton beam horizontal angle [rad]");
    report.expect_near(sum_hadron_ver / n, hadron_angle_ver, errors * hadron_divergence_ver, "mean proton beam vertical angle [rad]");
    report.expect_near(sum_lepton_hor / n, 0, errors * lepton_divergence_hor, "mean electron beam horizontal angle to -z [rad]");
    report.expect_near(sum_lepton_ver / n, 0, errors * lepton_divergence_ver, "mean electron beam vertical angle to -z [rad]");

    // Collision points are spread along z and in time. Two bunches that pass through each other meet at
    // z = (z_p + z_e)/2 and ct = (z_e - z_p)/2 (z_p and z_e: positions of the two particles in their bunches),
    // so both have the rms sqrt(sigma_p^2 + sigma_e^2)/2. An rms of n values has the relative error 1/sqrt(2n).
    const double expected_rms = 0.5 * std::sqrt(hadron_bunch_length * hadron_bunch_length + lepton_bunch_length * lepton_bunch_length);
    const double rms_limit = 5 / std::sqrt(2 * n) * expected_rms;
    const double rms_z = std::sqrt(std::max(0.0, sum_zz / n - sum_z * sum_z / (n * n)));
    const double rms_t = std::sqrt(std::max(0.0, sum_tt / n - sum_t * sum_t / (n * n)));
    report.expect_near(rms_z, expected_rms, rms_limit, "rms of the collision point z [mm]");
    report.expect_near(rms_t, expected_rms, rms_limit, "rms of the collision time ct [mm]");
    report.expect_near(sum_z / n, 0, 5 * expected_rms / std::sqrt(n), "mean collision point z [mm]");
    report.expect_near(sum_t / n, 0, 5 * expected_rms / std::sqrt(n), "mean collision time ct [mm]");

    std::cout.precision(6);
    std::cout << "mean proton beam angle [mrad]: horizontal " << 1e3 * sum_hadron_hor / n << ", vertical " << 1e3 * sum_hadron_ver / n << "\n"
              << "mean electron beam angle to -z [mrad]: horizontal " << 1e3 * sum_lepton_hor / n << ", vertical " << 1e3 * sum_lepton_ver / n << "\n"
              << "collision point rms [mm]: z " << rms_z << ", ct " << rms_t << " (expected " << expected_rms << ")\n";
    return report.finish("beam-effects");
}

// ---- mode identical ----
int check_identical(const File &one, const File &two) {
    Report report;
    if (!same_layout(one, two, report)) return report.finish("identical");
    for (size_t i = 0; i < one.events.size(); ++i) {
        const Event &a = one.events[i], &b = two.events[i];
        report.expect(close_vector(a.position, b.position), in_event(a, "event positions differ"));
        report.expect(a.particles.size() == b.particles.size(), in_event(a, "numbers of particles differ"));
        report.expect(a.vertices.size() == b.vertices.size(), in_event(a, "numbers of vertices differ"));
        if (a.particles.size() != b.particles.size() || a.vertices.size() != b.vertices.size()) continue;
        for (size_t k = 0; k < a.particles.size(); ++k) {
            const bool same = a.particles[k].pdg == b.particles[k].pdg && a.particles[k].status == b.particles[k].status &&
                              close_vector(a.particles[k].momentum, b.particles[k].momentum);
            report.expect(same, in_event(a, "particle " + std::to_string(k) + " differs"));
        }
        for (size_t k = 0; k < a.vertices.size(); ++k) {
            report.expect(close_vector(a.vertices[k], b.vertices[k]), in_event(a, "vertex " + std::to_string(k) + " differs"));
        }
    }
    return report.finish("identical");
}

// ---- mode differ ----
int check_differ(const File &one, const File &two) {
    Report report;
    if (!same_layout(one, two, report)) return report.finish("differ");
    long same_position = 0, same_beam = 0;
    for (size_t i = 0; i < one.events.size(); ++i) {
        const Event &a = one.events[i], &b = two.events[i];
        const Particle *lepton_a, *hadron_a, *lepton_b, *hadron_b;
        if (!find_beams(a, lepton_a, hadron_a) || !find_beams(b, lepton_b, hadron_b)) {
            report.expect(false, in_event(a, "expected one beam lepton and one beam hadron (status 4)"));
            continue;
        }
        if (same_vector(a.position, b.position)) ++same_position;
        if (same_vector(hadron_a->momentum, hadron_b->momentum)) ++same_beam;
    }
    const std::string total = " of " + std::to_string(one.events.size()) + " events";
    report.expect(same_position == 0, "the collision point is the same in " + std::to_string(same_position) + total);
    report.expect(same_beam == 0, "the proton beam momentum is the same in " + std::to_string(same_beam) + total);
    return report.finish("differ");
}

// ---- mode seed ----
int check_seed(const File &file, const char *expected) {
    if (file.seed.empty()) {
        std::cout << "FAILED: the run info has no ab_random_seed\n";
        return EXIT_FAILURE;
    }
    if (!expected) {
        std::cout << file.seed << "\n";
        return EXIT_SUCCESS;
    }
    if (file.seed != expected) {
        std::cout << "FAILED: ab_random_seed is " << file.seed << ", expected " << expected << "\n";
        return EXIT_FAILURE;
    }
    return EXIT_SUCCESS;
}

}  // namespace

int main(int argc, char **argv) {
    const std::string mode = argc > 1 ? argv[1] : "";
    if (mode == "beam-effects" && argc == 4) return check_beam_effects(read_file(argv[2]), read_file(argv[3]));
    if (mode == "identical" && argc == 4) return check_identical(read_file(argv[2]), read_file(argv[3]));
    if (mode == "differ" && argc == 4) return check_differ(read_file(argv[2]), read_file(argv[3]));
    if (mode == "seed" && (argc == 3 || argc == 4)) return check_seed(read_file(argv[2]), argc == 4 ? argv[3] : nullptr);
    std::cerr << "usage: check_events beam-effects|identical|differ <file one> <file two>\n"
                 "       check_events seed <file> [expected seed]\n";
    return EXIT_FAILURE;
}
