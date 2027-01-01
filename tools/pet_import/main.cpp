// つく～るPets のペットを、CharonCore が読める GLB にする。
//
//   pet_import --picker <PetPicker.exe> <out.glb>   公式の選択画面でログインして選ぶ
//   pet_import --tpm <file.tpm> <out.glb>           表示データを直接変換（動作確認用。入力は消さない）
//   pet_import --sample <out.glb>                   テスト用の形を書き出す
//
// <out.glb> の隣に、ペットを置くための CharonCore のプレハブ（<out>.xml・<out>_head.xml・<out>_body.xml）も書く。
//
// 終了コード: 0 = 書き出した、1 = 失敗、2 = 選択をキャンセルした。
// ログインと通信は PetPicker.exe だけが行い、このツールはパスワードもトークンも扱わない。
#include <windows.h>
#include <bcrypt.h>
#include <shlobj.h>

#include <cstdio>
#include <filesystem>
#include <fstream>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include "GlbWriter.h"
#include "PetPrefab.h"
#include "SamplePet.h"
#include "TouchClip.h"
#include "TpmModel.h"

namespace fs = std::filesystem;

namespace {

constexpr float kPetSizeMeters = 0.5f;  // 一番長い辺

// PetPicker.exe の受け渡しファイル。SDK の約束どおり、読んだら（失敗しても）消す。
class Handoff {
public:
    Handoff() {
        unsigned char random[16];
        if (BCryptGenRandom(nullptr, random, sizeof(random), BCRYPT_USE_SYSTEM_PREFERRED_RNG) != 0)
            throw std::runtime_error("could not create a session id");
        for (unsigned char c : random) {
            id_ += L"0123456789abcdef"[c >> 4];
            id_ += L"0123456789abcdef"[c & 15];
        }
        PWSTR base = nullptr;
        const HRESULT result = SHGetKnownFolderPath(FOLDERID_LocalAppData, 0, nullptr, &base);
        if (SUCCEEDED(result)) path_ = fs::path(base) / L"TsukuruPetsSDK" / L"Playback" / (id_ + L".tpm");
        CoTaskMemFree(base);
        if (FAILED(result)) throw std::runtime_error("could not find the local app data folder");
    }
    ~Handoff() {
        std::error_code ignored;
        fs::remove(path_, ignored);
    }
    Handoff(const Handoff&) = delete;
    Handoff& operator=(const Handoff&) = delete;
    const std::wstring& id() const { return id_; }
    const fs::path& path() const { return path_; }

private:
    std::wstring id_;
    fs::path path_;
};

void runAndWait(const fs::path& exe, const std::wstring& arguments) {
    std::wstring line = L"\"" + exe.wstring() + L"\" " + arguments;
    STARTUPINFOW startup{};
    startup.cb = sizeof(startup);
    PROCESS_INFORMATION process{};
    if (!CreateProcessW(exe.c_str(), line.data(), nullptr, nullptr, FALSE, 0, nullptr, nullptr, &startup, &process))
        throw std::runtime_error("could not start PetPicker.exe");
    CloseHandle(process.hThread);
    WaitForSingleObject(process.hProcess, INFINITE);
    CloseHandle(process.hProcess);
}

xrpets::TpmModel readFile(const fs::path& path) {
    std::ifstream input(path, std::ios::binary);
    if (!input) throw std::runtime_error("could not open the pet data");
    return xrpets::readTpm(input);
}

fs::path writeTemporary(const fs::path& target, const void* data, std::size_t size) {
    fs::path temporary = target;
    temporary += L".tmp";
    std::ofstream output(temporary, std::ios::binary | std::ios::trunc);
    output.write(static_cast<const char*>(data), std::streamsize(size));
    output.close();
    if (!output) throw std::runtime_error("could not write the pet files");
    return temporary;
}

// 途中で失敗しても前のペットを壊さないように、全部を別名で書き終えてから置き換える。
void save(xrpets::TpmModel model, const fs::path& path) {
    const std::string reaction = xrpets::addTouchClip(model);
    xrpets::addBodyClips(model);
    const auto glb = xrpets::writeGlb(model, kPetSizeMeters);
    const xrpets::PetPrefabs prefabs = xrpets::writePetPrefabs(model, kPetSizeMeters);
    const fs::path target = fs::absolute(path);
    fs::create_directories(target.parent_path());
    const auto sibling = [&](const wchar_t* suffix) {
        return target.parent_path() / (target.stem().wstring() + suffix + L".xml");
    };
    std::vector<std::pair<fs::path, fs::path>> written;
    const auto write = [&](const fs::path& to, const void* data, std::size_t size) {
        written.emplace_back(writeTemporary(to, data, size), to);
    };
    write(target, glb.data(), glb.size());
    write(sibling(L""), prefabs.pet.data(), prefabs.pet.size());
    write(sibling(L"_head"), prefabs.head.data(), prefabs.head.size());
    write(sibling(L"_body"), prefabs.body.data(), prefabs.body.size());
    for (const auto& [from, to] : written) fs::rename(from, to);

    std::size_t triangles = 0;
    for (const auto& s : model.surfaces) triangles += s.indices.size() / 3;
    std::printf("pet: %zu surfaces, %zu triangles, %zu motions, %zu bytes\n", model.surfaces.size(), triangles,
                model.clips.size(), glb.size());
    for (const auto& clip : model.clips) std::printf("  motion: %s (%.2f s)\n", clip.name.c_str(), clip.duration);
    std::printf("reaction: %s\n", reaction.empty() ? "small hop (this pet has no Jump motion)" : reaction.c_str());
}

int usage() {
    std::fprintf(stderr, "usage: pet_import --picker <PetPicker.exe> <out.glb>\n"
                         "       pet_import --tpm <file.tpm> <out.glb>\n"
                         "       pet_import --sample <out.glb>\n");
    return 1;
}

}  // namespace

int wmain(int argc, wchar_t** argv) {
    const std::vector<std::wstring> args(argv + 1, argv + argc);
    try {
        if (args.size() == 2 && args[0] == L"--sample") {
            save(xrpets::makeSamplePet(), args[1]);
        } else if (args.size() == 3 && args[0] == L"--tpm") {
            save(readFile(args[1]), args[2]);
        } else if (args.size() == 3 && args[0] == L"--picker") {
            const Handoff handoff;
            runAndWait(args[1], handoff.id() + L" motion");
            if (!fs::exists(handoff.path())) {
                std::printf("no pet was selected\n");
                return 2;
            }
            save(readFile(handoff.path()), args[2]);
        } else {
            return usage();
        }
    } catch (const std::exception& e) {
        std::fprintf(stderr, "pet_import: %s\n", e.what());
        return 1;
    }
    return 0;
}
