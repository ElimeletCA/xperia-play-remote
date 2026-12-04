package org.xperialegacy.remote;

public final class PlayerRecoveryTest {
    private static void require(boolean condition) {
        if (!condition) throw new AssertionError();
    }

    public static void main(String[] args) {
        PlayerRecovery supervisor = new PlayerRecovery();
        for (int attempt = 0; attempt < 3; attempt++) {
            supervisor.started(100);
            supervisor.progress(300);
            require(supervisor.check(2799) == PlayerRecovery.Action.NONE);
            require(supervisor.check(2800) == PlayerRecovery.Action.STOP);
            supervisor.progress(4000);
            require(supervisor.check(4799) == PlayerRecovery.Action.NONE);
            require(supervisor.check(4800) == PlayerRecovery.Action.TERMINATE);
            require(supervisor.check(9000) == PlayerRecovery.Action.NONE);
            require(supervisor.canRetry() == (attempt < 2));
            if (supervisor.canRetry()) supervisor.retry();
        }
        PlayerRecovery cancelled = new PlayerRecovery();
        cancelled.started(100);
        cancelled.cancel();
        require(cancelled.check(101) == PlayerRecovery.Action.STOP);
        require(cancelled.check(2101) == PlayerRecovery.Action.TERMINATE);
        require(!cancelled.canRetry());
    }
}
