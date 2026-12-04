package org.xperialegacy.remote;

final class PlayerRecovery {
    enum Action { NONE, STOP, TERMINATE }
    private long deadline;
    private boolean stopping;
    private boolean terminal;
    private boolean cancelled;
    private int retries;

    void started(long now) {
        deadline = now + 12000;
        stopping = terminal = cancelled = false;
    }

    void progress(long now) {
        if (!stopping) deadline = now + 2500;
    }

    void cancel() { cancelled = true; }

    Action check(long now) {
        if (terminal || now < deadline && !cancelled) return Action.NONE;
        if (!stopping) {
            stopping = true;
            deadline = now + 2000;
            return Action.STOP;
        }
        if (now < deadline) return Action.NONE;
        terminal = true;
        return Action.TERMINATE;
    }

    boolean stopping() { return stopping; }
    boolean canRetry() { return canRetry(false); }
    boolean canRetry(boolean cleanExit) { return (stopping || cleanExit) && !cancelled && retries < 2; }
    void retry() { ++retries; }
}
