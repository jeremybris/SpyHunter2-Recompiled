// The game in its folder, assets unless the config's [xbe] path names another: its files, or a disc image (.iso) with
// this executable's xbe on it. The xbe must be the one this executable was recompiled from; another release's would run
// its own data under this code.
#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#else
#include <strings.h>
#endif

#include <algorithm>
#include <cstdlib>
#include <cwctype>
#include <fstream>
#include <string_view>

#include "app/app.h"
#include "core/log.h"
#include "image_symbols.h"
#include "kernel/crypto.h"
#include "kernel/disc.h"

extern const char kImageSha1[];  // the xbe recompiled into this executable, written by CMake

namespace app {

namespace {

namespace fs = std::filesystem;

// the game folder beside the exe or in any folder above it (the build output)
fs::path FindAssets() {
    auto dir = ExeDir();
    std::error_code ec;
    for (int i = 0; i < 6; i++) {
        if (fs::is_directory(dir / IMAGE_ASSETS, ec)) return dir / IMAGE_ASSETS;
        if (!dir.has_parent_path() || dir.parent_path() == dir) break;
        dir = dir.parent_path();
    }
    return {};
}

// the xbe this executable was recompiled from, or another release of it with its own config
bool Runs(const std::string& sha) {
    if (sha == kImageSha1) return true;
    for (auto& [xbe, release] : kGame.releases)
        if (std::string_view(xbe) == IMAGE_XBE && sha == release) return true;
    return false;
}

// extract-xiso turns one jump of the XDK's disc check (7D, jge) into EB, jmp, in each xbe it writes to an image or a
// folder, unless told not to. The game is otherwise the same: with the jump put back the xbe is the one on the disc, and
// what is built from it is too. False when the xbe has no such jump, or is not a release this executable runs without it.
bool UndoDiscPatch(std::vector<uint8_t>& xbe, std::string& sha) {
    static constexpr uint8_t kPatched[] = {0xE8, 0xCA, 0xFD, 0xFF, 0xFF, 0x85, 0xC0, 0xEB};
    std::vector<uint8_t> original = xbe;
    bool found = false;
    for (auto at = original.begin();; at += std::size(kPatched)) {
        at = std::search(at, original.end(), std::begin(kPatched), std::end(kPatched));
        if (at == original.end()) break;
        at[std::size(kPatched) - 1] = 0x7D;
        found = true;
    }
    if (!found) return false;
    std::string original_sha = Sha1(original);
    if (!Runs(original_sha)) return false;
    xbe = std::move(original);
    sha = std::move(original_sha);
    return true;
}

bool ReadHostFile(const fs::path& path, std::vector<uint8_t>& out) {
    std::ifstream f(path, std::ios::binary);
    if (!f) return false;
    out.assign(std::istreambuf_iterator<char>(f), {});
    return true;
}

// what is wrong with the copy: a launcher's setup step prints it and asks for another, and a launcher that starts the
// game shows its own message for the exit code; else the game shows it
bool Refuse(const std::wstring& text) {
    std::u8string utf8 = fs::path(text).u8string();
    LOGR("Game: not started: %s", reinterpret_cast<const char*>(utf8.c_str()));
    if (Flag(L"--prepare")) Print(L"wrong-input game " + text);
#ifdef _WIN32
    else if (!_wgetenv(L"RECOMPLAUNCHER")) MessageBoxW(nullptr, text.c_str(), kGame.short_title, MB_ICONERROR);
#else
    else if (!std::getenv("RECOMPLAUNCHER")) MessageBox(Utf8(kGame.short_title), Utf8(text), true);
#endif
    return false;
}

// dir / name as the file system has it. Windows finds a file whatever its case; on Linux a copy's DEFAULT.XBE is
// looked up among the folder's names when default.xbe is not there as written.
fs::path InFolder(const fs::path& dir, const char* name) {
#ifndef _WIN32
    std::error_code ec;
    if (!fs::exists(dir / name, ec))
        for (auto& e : fs::directory_iterator(dir, ec))
            if (!strcasecmp(e.path().filename().c_str(), name)) return e.path();
#endif
    return dir / name;
}

}  // namespace

std::string Sha1(const std::vector<uint8_t>& data) {
    alignas(8) uint8_t ctx[128];
    uint8_t digest[20];
    crypto::ShaInit(ctx);
    crypto::ShaUpdate(ctx, data.data(), data.size());
    crypto::ShaFinal(ctx, digest);
    std::string hex;
    for (uint8_t b : digest) {
        hex += "0123456789abcdef"[b >> 4];
        hex += "0123456789abcdef"[b & 15];
    }
    return hex;
}

bool FindGame(GameFiles& game) {
    std::vector<fs::path> isos;
    std::error_code ec;
    // --game <path> names the copy, a disc image or the folder of its files, instead of the assets folder
    fs::path given = ArgPath(Arg(L"--game"));
    bool image = !given.empty() && fs::is_regular_file(given, ec);
    fs::path assets = given.empty() ? FindAssets() : image ? given.parent_path() : given;
    if (image) isos.push_back(given);
    else if (!assets.empty())
        for (auto& e : fs::directory_iterator(assets, ec)) {
            std::wstring ext = e.path().extension().wstring();
            std::transform(ext.begin(), ext.end(), ext.begin(), [](wchar_t c) { return wchar_t(std::towlower(c)); });
            if (ext == L".iso" && e.is_regular_file(ec)) isos.push_back(e.path());
        }
    std::sort(isos.begin(), isos.end());

    // the first copy with this xbe wins, the extracted files before any image; another release is kept to offer
    GameFiles other;
    std::unique_ptr<kernel::Disc> other_disc;
    fs::path other_name;
    auto consider = [&](const fs::path& name, std::vector<uint8_t> xbe, std::unique_ptr<kernel::Disc> disc) {
        std::string sha = Sha1(xbe);
        std::string found = sha;
        bool patched = !Runs(sha) && UndoDiscPatch(xbe, sha), match = patched || Runs(sha);
        LOGR("Game: %s in %s, sha1 %s%s", IMAGE_XBE, name.string().c_str(), found.c_str(),
             patched ? ", patched by an image tool, used as on the disc" : match ? "" : ", another release");
        if (match) {
            game = {assets, std::move(xbe)};
            kernel::MountDisc(std::move(disc));
            return true;
        }
        if (other_name.empty()) {
            other = {assets, std::move(xbe)};
            other_disc = std::move(disc);
            other_name = name;
        }
        return false;
    };

    std::vector<uint8_t> xbe;
    if (!image && !assets.empty() && ReadHostFile(InFolder(assets, IMAGE_XBE), xbe) && consider(assets, std::move(xbe), nullptr)) return true;
    for (const fs::path& iso : isos) {
        auto disc = std::make_unique<kernel::Disc>();
        std::string error;
        if (!disc->Open(iso, error)) {
            LOGR("Game: %s: %s", iso.string().c_str(), error.c_str());
            continue;
        }
        if (!disc->Load(IMAGE_XBE, xbe)) {
            LOGR("Game: %s has no %s", iso.string().c_str(), IMAGE_XBE);
            continue;
        }
        if (consider(iso, std::move(xbe), std::move(disc))) return true;
    }

    if (other_name.empty()) {
        if (given.empty()) return Refuse(kGame.missing);
        std::string xbe_name = IMAGE_XBE;
        return Refuse(L"No " + std::wstring(xbe_name.begin(), xbe_name.end()) + L" was found in " + given.filename().wstring() +
                      L". Pick the game's Xbox disc image (.iso), or the folder of its files.");
    }
    if (!given.empty() || Flag(L"--prepare"))
        return Refuse(other_name.filename().wstring() + L" is another game or another release. This port needs the USA release.");
    std::wstring text = other_name.filename().wstring() +
                        L" is a different release of the game than this build was made from, and will most likely "
                        L"crash.\n\nStart it anyway?";
#ifdef _WIN32
    if (MessageBoxW(nullptr, text.c_str(), kGame.short_title, MB_ICONWARNING | MB_YESNO | MB_DEFBUTTON2) != IDYES) return false;
#else
    if (!MessageBox(Utf8(kGame.short_title), Utf8(text), false, true)) return false;
#endif
    game = std::move(other);
    kernel::MountDisc(std::move(other_disc));
    return true;
}

}  // namespace app
