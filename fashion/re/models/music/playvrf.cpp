// playvrf: runs the remake's port of the player (fashion/remake/src/vrfplay.*) on any VRF file, not paused, for a number of
// ticks after the start 0x6132, and prints the register log. For fuzz.py.
//
// build (toolbox): S=../../../remake/src; g++ -std=c++20 -O2 -I$S playvrf.cpp $S/vrfplay.cpp $S/gf1.cpp $S/exe.cpp -pthread -o runs/playvrf
// usage: playvrf FASHION.EXE MODULE TICKS
#include <cstdio>
#include <cstdlib>
#include <exception>

#include "exe.h"
#include "gf1.h"
#include "vrfplay.h"

int main(int argc, char** argv) {
    if (argc != 4) return 2;
    FashionExe exe;
    std::string error, log;
    if (!exe.load(argv[1], &error)) {
        std::printf("%s\n", error.c_str());
        return 2;
    }
    const std::vector<uint8_t> file = readFile(argv[2]);
    try {
        const vrf::Module module = vrf::loadModule(file);
        gus::Card card;
        card.log = &log;
        vrf::Player player(exe, module, card);
        player.start();
        player.setPaused(false);
        for (int n = std::atoi(argv[3]); card.tick < n;) {
            ++card.tick;
            player.timerInterrupt();
            const vrf::Position& p = player.position();
            char b[64];
            std::snprintf(b, sizeof b, "%d pos %d %d %d %d\n", card.tick, p.order, p.row, p.speed, p.ticksLeft);
            log += b;
        }
    } catch (const std::exception& e) {
        log += e.what();
        log += '\n';
    }
    std::fputs(log.c_str(), stdout);
}
