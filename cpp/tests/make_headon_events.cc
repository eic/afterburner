// Writes head-on electron-proton events for the tests, as a HepMC3 ASCII file:
//
//   make_headon_events <output.hepmc> [number of events, default 200]
//
// Every event has an 18 GeV electron along -z and a 275 GeV proton along +z (status 4), the layout that
// abconv expects from a generator (README, "Input file requirements"). The final state is a scattered
// electron, a Lambda that decays to a proton and a pion at a displaced vertex, and one particle that stands for
// the rest of the hadronic final state and makes the four-momentum balance. The events differ from each other
// and are the same on every platform: the numbers come from a counter-based formula, without <random>.
// The kinematics are made up. Only the structure matters to the tests.

#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <iostream>
#include <memory>
#include <string>

#include <HepMC3/GenEvent.h>
#include <HepMC3/GenParticle.h>
#include <HepMC3/GenVertex.h>
#include <HepMC3/WriterAscii.h>

using HepMC3::FourVector;

namespace {

const double electron_mass = 0.000510999;   // GeV
const double proton_mass = 0.938272;
const double pion_mass = 0.139570;

// A number in [0, 1) that depends only on the event and on which quantity is asked for (splitmix64)
double uniform(std::uint64_t event, std::uint64_t quantity) {
    std::uint64_t x = event * 0x9E3779B97F4A7C15ULL + quantity * 0xBF58476D1CE4E5B9ULL + 1;
    x ^= x >> 30; x *= 0xBF58476D1CE4E5B9ULL;
    x ^= x >> 27; x *= 0x94D049BB133111EBULL;
    x ^= x >> 31;
    return static_cast<double>(x >> 11) / 9007199254740992.0;   // 2^53
}

FourVector on_shell(double px, double py, double pz, double mass) {
    return FourVector(px, py, pz, std::sqrt(px * px + py * py + pz * pz + mass * mass));
}

HepMC3::GenParticlePtr particle(const FourVector &momentum, int pdg, int status) {
    auto result = std::make_shared<HepMC3::GenParticle>(momentum, pdg, status);
    result->set_generated_mass(momentum.m());
    return result;
}

}  // namespace

int main(int argc, char **argv) {
    if (argc < 2) {
        std::cerr << "usage: make_headon_events <output.hepmc> [number of events]\n";
        return EXIT_FAILURE;
    }
    const long n_events = argc > 2 ? std::atol(argv[2]) : 200;

    HepMC3::WriterAscii writer(argv[1]);
    for (long i = 0; i < n_events; ++i) {
        HepMC3::GenEvent event(HepMC3::Units::GEV, HepMC3::Units::MM);
        event.set_event_number(static_cast<int>(i));

        // Beams
        auto beam_electron = particle(on_shell(0, 0, -18.0, electron_mass), 11, 4);
        auto beam_proton = particle(on_shell(0, 0, 275.0, proton_mass), 2212, 4);

        // Scattered electron: transverse momentum 1 to 3 GeV
        const double pt = 1.0 + 2.0 * uniform(i, 1);
        const double phi = 2.0 * M_PI * uniform(i, 2);
        auto electron = particle(on_shell(pt * std::cos(phi), pt * std::sin(phi), -15.0 - 2.0 * uniform(i, 3), electron_mass), 11, 1);

        // Lambda decay products, then the Lambda as their sum
        const double lx = 0.6 * (uniform(i, 4) - 0.5), ly = 0.6 * (uniform(i, 5) - 0.5), lz = 20.0 + 20.0 * uniform(i, 6);
        auto decay_proton = particle(on_shell(0.8 * lx, 0.8 * ly + 0.1, 0.8 * lz, proton_mass), 2212, 1);
        auto decay_pion = particle(on_shell(0.2 * lx, 0.2 * ly - 0.1, 0.2 * lz, pion_mass), -211, 1);
        const FourVector lambda_momentum = decay_proton->momentum() + decay_pion->momentum();
        auto lambda = particle(lambda_momentum, 3122, 2);

        // The rest of the hadronic final state as one particle
        const FourVector rest = beam_electron->momentum() + beam_proton->momentum() - electron->momentum() - lambda_momentum;
        auto remnant = particle(rest, 2212, 1);

        auto primary_vertex = std::make_shared<HepMC3::GenVertex>();
        primary_vertex->add_particle_in(beam_electron);
        primary_vertex->add_particle_in(beam_proton);
        primary_vertex->add_particle_out(electron);
        primary_vertex->add_particle_out(lambda);
        primary_vertex->add_particle_out(remnant);
        event.add_vertex(primary_vertex);

        // The Lambda decays 50 to 500 mm from the collision, on its line of flight (time in mm, c = 1)
        const double distance = 50.0 + 450.0 * uniform(i, 7);
        const double length = lambda_momentum.length();
        const FourVector decay_position(distance * lambda_momentum.px() / length, distance * lambda_momentum.py() / length,
                                        distance * lambda_momentum.pz() / length, distance * lambda_momentum.e() / length);
        auto decay_vertex = std::make_shared<HepMC3::GenVertex>(decay_position);
        decay_vertex->add_particle_in(lambda);
        decay_vertex->add_particle_out(decay_proton);
        decay_vertex->add_particle_out(decay_pion);
        event.add_vertex(decay_vertex);

        writer.write_event(event);
    }
    writer.close();
    std::cout << "wrote " << n_events << " events to " << argv[1] << "\n";
    return EXIT_SUCCESS;
}
