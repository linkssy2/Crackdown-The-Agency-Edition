#include "../common/title_update.h"
#include "rendering.h"

#include "kernel/kernel.h"

namespace crackdown {

bool gNativeDirectDraws = true;

namespace {
bool header_lock_verified = false;
constexpr struct { uint32_t address, value, updated_address, updated_value; } kHeaderLockChecks[] = {
    {0x825A8204, 0x39410080, 0x8261373C, 0x39410074},
        {0x825A8208, 0x39210088, 0x82613740, 0x39210070},
        {0x825A820C, 0x3901007C, 0x82613744, 0x39010080},
        {0x825A8210, 0x38E10074, 0x82613748, 0x38E1007C},
        {0x825A8214, 0x38C00000, 0x8261374C, 0x38C00000},
        {0x825A8218, 0x38A00000, 0x82613750, 0x38A00000},
        {0x825A821C, 0x38800000, 0x82613754, 0x38800000},
        {0x825A8220, 0x7E038378, 0x82613758, 0x7E439378},
        {0x825A8224, 0x48105F9D, 0x8261375C, 0x48123DFD},
        {0x825A8228, 0x81700030, 0x82613760, 0x81720030},
        {0x825A822C, 0x81500020, 0x82613764, 0x81520020},
        {0x825A8230, 0x7E038378, 0x82613768, 0x7E439378},
        {0x825A8234, 0x55650026, 0x8261376C, 0x55650026},
        {0x825A8238, 0x55440026, 0x82613770, 0x55440026},
        {0x825A823C, 0x48104945, 0x82613774, 0x48122705},
        {0x825A8328, 0x82C10074, 0x82613860, 0x82C1007C},
        {0x825A84A4, 0x7EC4B378, 0x826139F4, 0x7EC4B378},
        {0x825A84AC, 0x482742C5, 0x826139FC, 0x48291405},
        {0x825A84B0, 0x7EC4B378, 0x82613A00, 0x7EC4B378},
        {0x825A84B8, 0x482742B9, 0x82613A08, 0x482913F9},
        {0x825A84BC, 0x7EC4B378, 0x82613A0C, 0x7EC4B378},
        {0x825A84C4, 0x482742AD, 0x82613A14, 0x482913ED},
        {0x8281C724, 0x817F0020, 0x828A4DB4, 0x817F0020},
        {0x8281C72C, 0x7D4A2214, 0x828A4DBC, 0x7D4A2214},
        {0x8281C734, 0x915F0020, 0x828A4DC4, 0x915F0020},
        {0x8281C744, 0x817F0030, 0x828A4DD4, 0x817F0030},
        {0x8281C74C, 0x7D4AF214, 0x828A4DDC, 0x7D4AF214},
        {0x8281C754, 0x915F0030, 0x828A4DE4, 0x915F0030},
};

void ConfigureTextureReadback(const xex::Image& image) {
    header_lock_verified = false;
    if (image.title_id != 0x4D5307DC || image.base != 0x82000000 || image.entry != crackdown::ImageValue(0x82745DA8, 0x827CF278)) return;
    for (const auto& check : kHeaderLockChecks) {
        const auto address = ImageValue(check.address, check.updated_address);
        if (!image.Contains(address, 4) || kernel::R32(address) != ImageValue(check.value, check.updated_value)) {
            LOGE("Crackdown: texture-header lock exclusion not applied: image mismatch at %08X", address);
            return;
        }
    }
    header_lock_verified = true;
    LOGR("Crackdown: texture-header initialization lock excluded from CPU feedback; native lock retained");
}
}  // namespace

bool TextureReadback(uint32_t caller, uint32_t, uint32_t level, uint32_t flags) {
    // This lock supplies the base for GPU header aliases, not CPU texels. Other flags=0 locks do read pixels.
    return !header_lock_verified || caller != ImageValue(0x825A8228, 0x82613760) || level != 0 || flags != 0;
}

void ConfigureRendering() {
    const xex::Image& image = kernel::LoadedImage();
    ConfigureTextureReadback(image);
    if (!gNativeDirectDraws) {
        LOGR("Crackdown: native_direct_draws disabled; original command-buffer selection retained");
        return;
    }
    if (image.title_id != 0x4D5307DC || image.base != 0x82000000 || image.entry != crackdown::ImageValue(0x82745DA8, 0x827CF278)) {
        LOGE("Crackdown: native_direct_draws not applied: unsupported image");
        return;
    }
    // Match the direct-path selector and its fallback before changing the selector.
    constexpr struct { uint32_t address, value, updated_address, updated_value; } expected[] = {
        {0x82BA9048, 0x00000001, 0x82C39720, 0x00000001},
        {0x82BA904C, 0xFFFFFFFF, 0x82C39724, 0xFFFFFFFF},
        {0x823B4FAC, 0x3D6082BB, 0x823F583C, 0x3D6082C4},
        {0x823B4FB0, 0x396B904C, 0x823F5840, 0x396B9724},
        {0x823B4FB4, 0x814BFFFC, 0x823F5844, 0x814BFFFC},
        {0x823B4FB8, 0x2B0A0000, 0x823F5848, 0x2B0A0000},
        {0x823B4FBC, 0x419A004C, 0x823F584C, 0x419A004C},
        {0x823B5008, 0x3940FFFF, 0x823F5898, 0x3940FFFF},
        {0x823B500C, 0x914B0000, 0x823F589C, 0x914B0000},
        {0x823B35D8, 0x815DFFBC, 0x823F3DB8, 0x815DFFBC},
        {0x823B35DC, 0x2F0AFFFF, 0x823F3DBC, 0x2F0AFFFF},
        {0x823B35E0, 0x419A0074, 0x823F3DC0, 0x419A0074},
        {0x823B3E8C, 0x419A0164, 0x823F466C, 0x419A0164},
        {0x823B41A8, 0x48003789, 0x823F4988, 0x480038C1},
    };
    for (const auto& check : expected) {
        const auto address = ImageValue(check.address, check.updated_address);
        if (!image.Contains(address, 4) || kernel::R32(address) != ImageValue(check.value, check.updated_value)) {
            LOGE("Crackdown: native_direct_draws not applied: image mismatch at %08X", address);
            return;
        }
    }
    // Serialized CBUF assets cannot populate the host's draw recorder; use the game's own direct path.
    kernel::W32(ImageValue(0x82BA9048, 0x82C39720), 0);
    LOGR("Crackdown: native_direct_draws enabled; original direct draw path selected");
}

}  // namespace crackdown
