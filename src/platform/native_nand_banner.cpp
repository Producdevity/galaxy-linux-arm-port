#include <revolution/nand.h>
#include <cstring>
#include <stdexcept>

extern "C" void NANDInitBanner(NANDBanner* banner, u32 flags, const u16* title, const u16* comment) {
    if (!banner || !title || !comment) throw std::invalid_argument("invalid native NAND banner arguments");
    std::memset(banner, 0, sizeof(*banner));
    banner->signature = NAND_BANNER_SIGNATURE;
    banner->flag = flags;
    const u16* text[]{title, comment};
    for (unsigned row = 0; row < 2; ++row) {
        if (!text[row][0]) banner->comment[row][0] = u' ';
        else for (unsigned i = 0; i < NAND_BANNER_COMMENT_SIZE && text[row][i]; ++i)
            banner->comment[row][i] = text[row][i];
    }
}
