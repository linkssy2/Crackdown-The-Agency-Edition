#include "app/app.h"
#include "core/log.h"
#include "cpu/dispatch.h"
#include "image_symbols.h"

extern const char kImageSha1[];
extern "C" void sub_82745DA8(PPCContext& ctx, uint8_t* base);

namespace app {

bool PrepareGameCode(const GameFiles& game) {
    if (game.xex.empty() || Sha1(game.xex) != kImageSha1) {
        LOGE("Game code: default.xex does not match this native build");
        return false;
    }
    const bool updated = !game.update.empty();
    const auto stamp = updated ? Sha1(game.update) : std::string();
    if (updated && stamp != IMAGE_UPDATES) {
        LOGE("Game code: unknown title update");
        return false;
    }
    // TU6 moved the entry point. Both modules use the disc's canonical host hook name.
    const auto library = StorageDir() / (updated ? "Crackdown.update.so" : "Crackdown.so");
    if (!dispatch::Load(library, stamp.c_str(), updated ? 0x827CF278 : 0x82745DA8, sub_82745DA8)) return false;
    LOGR("Game code: %s entry %08X, update %s", library.filename().c_str(), dispatch::EntryPoint(),
         updated ? stamp.c_str() : "none");
    return true;
}

}  // namespace app
