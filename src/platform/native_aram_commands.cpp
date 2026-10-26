#include <JSystem/JKernel/JKRAramPiece.hpp>
#include <revolution/aralt.h>
#include <stdexcept>

void JKRAramPiece::startDMA(JKRAMCommand* command) {
    if (!command) throw std::invalid_argument("null ARAM command");
    ARStartDMA(command->mTransferDirection, command->mSrc, command->mDst, command->mDataLength);
    doneDMA(reinterpret_cast<uintptr_t>(command));
}
