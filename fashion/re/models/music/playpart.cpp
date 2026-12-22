// playpart: runs the remake's port of the player (fashion/remake/src/vrfplay.*) on the song as run_fashion.py --from-part
// does: paused until a tick, then from any position; and with the end part's pause, jump and resume before given ticks.
// Prints the register log. For parts.py.
//
// build (toolbox): S=../../../remake/src; g++ -std=c++20 -O2 -I$S playpart.cpp $S/vrfplay.cpp $S/gf1.cpp $S/exe.cpp -pthread -o runs/playpart
// usage: playpart FASHION.EXE LAST FIRST ORDER ROW [PAUSE JUMP RESUME]
#include <cstdio>
#include <cstdlib>
#include <string>

#include "exe.h"
#include "gf1.h"
#include "vrfplay.h"

int main(int argc, char** argv) {
    if (argc != 6 && argc != 9) return 2;
    FashionExe exe;
    std::string error, log;
    if (!exe.load(argv[1], &error)) {
        std::printf("%s\n", error.c_str());
        return 2;
    }
    const auto number = [&](int i) { return i < argc ? std::atoi(argv[i]) : -1; };
    const int last = number(2), first = number(3), pause = number(6), jump = number(7), resume = number(8);
    const vrf::Module module = vrf::loadModule(exe.file(0));
    gus::Card card;
    vrf::Player player(exe, module, card);
    player.setUpCard();
    player.upload();
    card.log = &log;
    player.start();
    while (card.tick < last) {
        ++card.tick;
        if (card.tick == first) {
            player.setPaused(false);
            player.setOrderRow(uint8_t(number(4)), uint8_t(number(5)));
            player.setTicksLeft(1);
        }
        if (card.tick == pause) player.setPaused(true);
        if (card.tick == jump) {
            player.setTicksLeft(1);
            player.setOrderRow(0x61, 0x20);
        }
        if (card.tick == resume) player.setPaused(false);
        log += std::to_string(card.tick) + " irq\n";
        player.timerInterrupt();
    }
    std::fputs(log.c_str(), stdout);
}
