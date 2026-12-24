#pragma once

#include <filesystem>

namespace ssb64 {

/* Command-line options for launchers and scripts:
 *
 *   --game <path> / --game=<path>   the player's ROM
 *   --prepare                       extract the assets without a window, then exit
 *
 * Without them nothing here changes how the game starts. */
struct LaunchOptions {
    bool prepare = false;
    std::filesystem::path game;
};

LaunchOptions ParseLaunchOptions(int argc, char* argv[]);

/* The windowless setup step behind --prepare. Runs the same extraction as the
 * first-run wizard and reports on stdout:
 *
 *   progress <0-1> <text>
 *   wrong-input game <reason>     the ROM can't be used (exit code 1)
 *
 * Exits with 0 right away when the archive already matches this build, so it
 * can be run after every update. Returns the process exit code. */
int RunPrepare(const std::filesystem::path& gamePath);

} // namespace ssb64
