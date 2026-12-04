#include "../native/credit_recovery.h"
#include <assert.h>

int main() {
    using xperia::CreditRecovery;
    xperia::PipelineProgress progress = {};
    CreditRecovery recovery;
    assert(recovery.poll(1400000, 1000000, progress, 4) == CreditRecovery::Wait);
    progress.fbd = 1460000;
    progress.ready = 3;
    assert(recovery.poll(1500000, 1000000, progress, 4) == CreditRecovery::Congested);
    progress.ready = 0;
    progress.read = 2000000;
    assert(recovery.poll(2500000, 1000000, progress, 4) == CreditRecovery::Congested);
    assert(recovery.poll(3000000, 1000000, progress, 4) == CreditRecovery::Exhausted);

    CreditRecovery noDeferredBuffer;
    progress = xperia::PipelineProgress();
    assert(noDeferredBuffer.poll(1500000, 1000000, progress, 4, false) == CreditRecovery::Wait);
    assert(noDeferredBuffer.poll(3000000, 1000000, progress, 4, false) == CreditRecovery::Exhausted);

    CreditRecovery stalled;
    progress = xperia::PipelineProgress();
    assert(stalled.poll(1500000, 1000000, progress, 4) == CreditRecovery::GrantOne);
    assert(stalled.poll(1700000, 1000000, progress, 5) == CreditRecovery::Wait);
    assert(stalled.poll(2000000, 1000000, progress, 6) == CreditRecovery::Wait);
    assert(stalled.poll(2100000, 1000000, progress, 5) == CreditRecovery::GrantOne);
    assert(stalled.poll(2600000, 1000000, progress, 5) == CreditRecovery::Wait);
    assert(stalled.poll(3000000, 1000000, progress, 6) == CreditRecovery::Exhausted);
    progress.released = 3100000;
    assert(stalled.poll(3200000, 3100000, progress, 4) == CreditRecovery::Wait);
    assert(stalled.poll(3700000, 3100000, progress, 4) == CreditRecovery::Wait);
    assert(stalled.poll(5100000, 3100000, progress, 4) == CreditRecovery::Exhausted);
}
