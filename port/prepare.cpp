#include "prepare.h"

// Android and Xbox have their own import flows and no command line.
#if !defined(__ANDROID__) && !defined(BATTLESHIP_UWP)

#include "first_run.h"
#include "port_log.h"

#include <libultraship/libultraship.h>

#include <cstdint>
#include <cstdio>
#include <cstring>
#include <exception>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <system_error>
#include <utility>
#include <vector>

// libzip comes in through libultraship, whose .o2r loader is built on it.
#include <zip.h>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <shellapi.h>
#endif

namespace fs = std::filesystem;

namespace ssb64 {

namespace {

#if defined(REGION_JP)
constexpr const char* kGameCode = "NALJ";
constexpr const char* kNeededRom = "the Japanese version (Nintendo All-Star! Dairantou Smash Brothers)";
#else
constexpr const char* kGameCode = "NALE";
constexpr const char* kNeededRom = "the USA version of Super Smash Bros";
#endif

// The largest N64 cartridge is 64 MB.
constexpr uintmax_t kMaxRomSize = 64u * 1024u * 1024u;

void Progress(const char* fraction, const char* text) {
    std::printf("progress %s %s\n", fraction, text);
    std::fflush(stdout);
}

int WrongRom(const std::string& reason) {
    port_log("prepare: wrong ROM: %s\n", reason.c_str());
    std::printf("wrong-input game %s\n", reason.c_str());
    std::fflush(stdout);
    return 1;
}

int Failed(const std::string& reason, const std::string& logPath = {}) {
    port_log("prepare: ERROR %s\n", reason.c_str());
    if (!logPath.empty()) {
        std::printf("Log: %s\n", logPath.c_str());
    }
    std::printf("%s\n", reason.c_str());
    std::fflush(stdout);
    return 1;
}

bool ReadFile(const fs::path& path, std::vector<uint8_t>& out) {
    std::ifstream in(path, std::ios::binary);
    if (!in) {
        return false;
    }
    out.assign(std::istreambuf_iterator<char>(in), {});
    return !in.bad();
}

/* Replace the bytes of a .zip with those of the one N64 ROM inside it. */
bool UnzipRom(std::vector<uint8_t>& data) {
    zip_error_t error;
    zip_error_init(&error);
    zip_source_t* source = zip_source_buffer_create(data.data(), data.size(), 0, &error);
    zip_t* archive = source ? zip_open_from_source(source, ZIP_RDONLY, &error) : nullptr;
    zip_error_fini(&error);
    if (!archive) {
        if (source) {
            zip_source_free(source);
        }
        return false;
    }

    std::vector<uint8_t> rom;
    const zip_int64_t count = zip_get_num_entries(archive, 0);
    for (zip_int64_t i = 0; i < count && rom.empty(); ++i) {
        zip_stat_t stat;
        if (zip_stat_index(archive, i, 0, &stat) != 0 || stat.size == 0 || stat.size > kMaxRomSize) {
            continue;
        }
        const std::string name = stat.name;
        const std::string ext = name.size() < 4 ? "" : name.substr(name.size() - 4);
        if (ext != ".z64" && ext != ".n64" && ext != ".v64" && ext != ".Z64" && ext != ".N64" && ext != ".V64") {
            continue;
        }
        if (zip_file_t* file = zip_fopen_index(archive, i, 0)) {
            rom.resize(static_cast<size_t>(stat.size));
            if (zip_fread(file, rom.data(), rom.size()) != static_cast<zip_int64_t>(rom.size())) {
                rom.clear();
            }
            zip_fclose(file);
        }
    }
    zip_discard(archive);
    data = std::move(rom);
    return !data.empty();
}

/* The 4-letter game code from the ROM header, whatever its byte order (.z64
 * big-endian, .v64 byteswapped, .n64 little-endian). Empty when the file is
 * not an N64 ROM. */
std::string ReadGameCode(const std::vector<uint8_t>& rom) {
    if (rom.size() < 0x1000) {
        return {};
    }
    size_t swap;
    if (rom[0] == 0x80 && rom[1] == 0x37) {
        swap = 0;
    } else if (rom[0] == 0x37 && rom[1] == 0x80) {
        swap = 1;
    } else if (rom[2] == 0x37 && rom[3] == 0x80) {
        swap = 3;
    } else {
        return {};
    }
    std::string code;
    for (size_t i = 0x3B; i < 0x3F; ++i) {
        code += static_cast<char>(rom[i ^ swap]);
    }
    return code;
}

/* Torch checks the ROM's SHA-1 against config.yml and says so in its log. */
bool LogSaysUnknownRom(const std::string& logPath) {
    std::ifstream log(logPath);
    std::string line;
    while (std::getline(log, line)) {
        if (line.find("ROM not recognized") != std::string::npos) {
            return true;
        }
    }
    return false;
}

int Prepare(const fs::path& path) {
    const std::string target = Ship::Context::GetPathRelativeToAppDirectory(SSB64_O2R_NAME);
    if (AssetsMatchThisBuild(target)) {
        Progress("1", "Already built");
        return 0;
    }

    if (path.empty()) {
        return Failed(std::string("Pass your ROM with --game <path>: ") + kNeededRom + ".");
    }

    Progress("0.05", "Checking your ROM");
    std::error_code ec;
    if (!fs::is_regular_file(path, ec)) {
        return WrongRom("That file is not there any more. Choose your ROM again.");
    }
    if (fs::file_size(path, ec) > kMaxRomSize) {
        return WrongRom("That file is too big to be a Nintendo 64 ROM.");
    }
    std::vector<uint8_t> rom;
    if (!ReadFile(path, rom)) {
        return Failed("Could not read the ROM file.");
    }
    if (rom.size() > 4 && std::memcmp(rom.data(), "PK\x03\x04", 4) == 0 && !UnzipRom(rom)) {
        return WrongRom("There is no .z64, .n64 or .v64 ROM in that zip.");
    }

    const std::string code = ReadGameCode(rom);
    if (code.empty()) {
        return WrongRom("That is not a Nintendo 64 ROM (.z64, .n64 or .v64).");
    }
    if (code != kGameCode) {
        const bool otherRegion = code.compare(0, 3, kGameCode, 3) == 0;
        return WrongRom(std::string(otherRegion ? "That is Super Smash Bros. from another region."
                                                : "That is another game's ROM.") +
                        " This build needs " + kNeededRom + ".");
    }

    // Hand Torch a plain copy: the ROM may have come out of a zip, or have a
    // name the command line can't carry.
    const fs::path staged = fs::path(target).replace_filename(std::string(SSB64_APP_NAME) + "-prepare.z64");
    fs::create_directories(staged.parent_path(), ec);
    {
        std::ofstream out(staged, std::ios::binary | std::ios::trunc);
        out.write(reinterpret_cast<const char*>(rom.data()), static_cast<std::streamsize>(rom.size()));
        if (!out) {
            return Failed("Could not write to the data folder. Is the drive full?");
        }
    }

    Progress("0.2", "Extracting the game's files from your ROM");
    const ExtractionResult result = ExtractAssetsIfNeeded(target, /*silent=*/true, staged.string());
    fs::remove(staged, ec);

    // A failed re-extraction reports success with the old archive kept, which
    // is right for the game but not here: ask the archive itself.
    if (!AssetsMatchThisBuild(target)) {
        if (LogSaysUnknownRom(result.logPath)) {
            return WrongRom(std::string("That ROM is changed or a bad dump. It has to be an unmodified copy of ") +
                            kNeededRom + ".");
        }
        return Failed(result.error.empty() ? "The game's files could not be extracted." : result.error,
                      result.logPath);
    }

    Progress("1", "Done");
    return 0;
}

} // namespace

LaunchOptions ParseLaunchOptions(int argc, char* argv[]) {
    std::vector<fs::path::string_type> args;
#ifdef _WIN32
    // argv is in the ANSI code page, which can't hold every file name.
    (void)argc;
    (void)argv;
    int count = 0;
    if (LPWSTR* wide = CommandLineToArgvW(GetCommandLineW(), &count)) {
        args.assign(wide, wide + count);
        LocalFree(wide);
    }
#else
    args.assign(argv, argv + argc);
#endif

    const auto prepare = fs::path("--prepare").native();
    const auto game = fs::path("--game").native();
    const auto gameEquals = fs::path("--game=").native();

    LaunchOptions options;
    for (size_t i = 1; i < args.size(); ++i) {
        if (args[i] == prepare) {
            options.prepare = true;
        } else if (args[i] == game && i + 1 < args.size()) {
            options.game = args[++i];
        } else if (args[i].rfind(gameEquals, 0) == 0) {
            options.game = args[i].substr(gameEquals.size());
        }
    }
    if (!options.game.empty()) {
        // Absolute now: UseLauncherDataDir() can change the working directory.
        std::error_code ec;
        const fs::path absolute = fs::absolute(options.game, ec);
        if (!ec) {
            options.game = absolute;
        }
    }
    return options;
}

int RunPrepare(const fs::path& gamePath) {
    // The app-data lookups need a Context for the app's name. Nothing in it is
    // initialized, so there is no window, no config and no audio.
    static auto context = Ship::Context::CreateUninitializedInstance(SSB64_APP_NAME, SSB64_APP_NAME,
                                                                     "BattleShip.cfg.json");
    try {
        return Prepare(gamePath);
    } catch (const std::exception& e) {
        return Failed(e.what());
    }
}

} // namespace ssb64

#endif // !__ANDROID__ && !BATTLESHIP_UWP
