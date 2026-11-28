package trainer.pz;

import java.util.concurrent.CountDownLatch;
import java.util.concurrent.TimeUnit;
import trainer.Bridge;

// Project Zomboid module, started by the bootstrap's jni route (static int start(String pipeName)): 0 started,
// 1 already running, else failed. It opens the pipe once, then a pump thread queues one tick at a time onto the game
// thread (Game.post); each tick, as LuaBridge's frame (src\LuaBridge\bridge.cpp): a new Lua state gets the trainer
// globals and lua\init.lua once (an init that raises marks it broken, never served); a state is served once its
// trainer_ready() says yes (no trainer_ready counts as yes), and then gets every queued pipe line through
// trainer_recv(line) and one trainer_tick(). A newly served state with a client connected first gets a synthetic
// "connected", so its host sends a fresh hello. Lua errors go to bridge.log, logged once until they change or a new state starts.
public final class Module {
    /** The game seam: PzGame in the game, a fake in the tests. */
    public interface Game {
        /** Queues r onto the game's main thread; false when there is none to queue on right now. */
        boolean post(Runnable r);
        /** The current Lua state (a different object = a new state), or null while Lua must be left alone. */
        Object state();
        /** In the current state: sets TRAINER, TRAINER_GEN, TRAINER_DIR and the trainer_* functions, then runs dir\lua\init.lua. */
        void init(String dir, int gen) throws Exception;
        boolean isFunction(String global);
        /** Calls a global function with one string argument (none when arg is null); its first result. Throws on a Lua error. */
        Object call(String global, String arg) throws Exception;
    }

    static final String CONNECTED = "{\"Type\":\"connected\"}", DISCONNECTED = "{\"Type\":\"disconnected\"}";

    private final Game game;
    private final String dir;
    // Game thread only.
    private Object state;
    private int gen;
    private boolean broken, served, client;
    private String lastError;

    private Module(Game game, String dir) { this.game = game; this.dir = dir; }

    public static int start(String pipeName) { return start(pipeName, new PzGame()); }

    public static int start(String pipeName, Game game) {
        // Each inject loads this jar through a new class loader, so "already running" is process-wide, not a static.
        if (System.getProperties().putIfAbsent("trainer.pz.started", pipeName) != null) return 1;
        try {
            if (!Bridge.open(pipeName)) { System.getProperties().remove("trainer.pz.started"); return 2; }
            Module m = new Module(game, Bridge.dir());
            Thread pump = new Thread(m::pump, "trainer-pump");
            pump.setDaemon(true);
            pump.start();
            return 0;
        } catch (Throwable e) {
            System.getProperties().remove("trainer.pz.started"); // shortcut: a retry after the DLL loaded fails again (one loader per DLL)
            throw e; // the bootstrap logs it
        }
    }

    // One tick queued at a time: one queued while the game drains its queue waits for the next frame's drain, so at
    // most one tick per frame. The wait is bounded because a post the game drops never runs.
    private void pump() {
        while (true) {
            CountDownLatch done = new CountDownLatch(1);
            try {
                if (game.post(() -> { try { tick(); } finally { done.countDown(); } })) done.await(1, TimeUnit.SECONDS);
                else Thread.sleep(100);
            } catch (InterruptedException e) {
                return;
            }
        }
    }

    private void tick() {
        try {
            Object s = game.state();
            if (s == null) return;
            if (s != state) {
                if (state != null) Bridge.log("new Lua state, running init.lua again");
                state = s;
                broken = served = false;
                lastError = null; // the same error in the new state is logged again
                try { game.init(dir, ++gen); }
                catch (Throwable e) { broken = true; fail("init.lua", e); }
            }
            if (broken) return;
            boolean hello = false;
            if (!served) {
                if (game.isFunction("trainer_ready")) {
                    Object r;
                    try { r = game.call("trainer_ready", null); }
                    catch (Throwable e) { fail("trainer_ready", e); return; }
                    if (r == null || Boolean.FALSE.equals(r)) return;
                }
                if (gen > 1) Bridge.log("serving Lua state " + gen);
                served = true;
                hello = client; // the client's "connected" went to the old state's host
            }
            if (hello) recv(CONNECTED);
            for (String line; (line = Bridge.poll()) != null; ) {
                if (line.equals(CONNECTED)) client = true;
                else if (line.equals(DISCONNECTED)) client = false;
                recv(line);
            }
            if (game.isFunction("trainer_tick")) {
                try { game.call("trainer_tick", null); } catch (Throwable e) { fail("trainer_tick", e); }
            }
        } catch (Throwable e) {
            fail("tick", e); // never into the game's loop
        }
    }

    private void recv(String line) {
        if (!game.isFunction("trainer_recv")) return;
        try { game.call("trainer_recv", line); } catch (Throwable e) { fail("trainer_recv", e); }
    }

    private void fail(String what, Throwable e) {
        String msg = what + ": " + (e.getMessage() != null ? e.getMessage() : e.toString());
        if (!msg.equals(lastError)) Bridge.log(msg); // an error every tick is logged once until it changes
        lastError = msg;
    }
}
