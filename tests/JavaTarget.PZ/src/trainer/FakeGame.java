package trainer;

import java.util.Queue;
import trainer.pz.Module;

// Test entry for the PZ module in JavaTarget: Module with a fake game whose "game thread" is Target's MainThread loop
// (a queue drained once per frame, as zombie.MainThread) and whose Lua is this class. recv echoes each line back
// through Bridge.send; "stats" answers the counters; "newstate" makes the next tick see a new Lua state; "fail" raises.
public final class FakeGame implements Module.Game {
    private final Queue<Runnable> queue;
    private final Class<?> target;
    private Object state = new Object();
    private int inits, recvs, ticks, offThread;

    @SuppressWarnings("unchecked")
    private FakeGame() throws Exception {
        target = FakeGame.class.getClassLoader().loadClass("Target"); // the target's class, through the system loader
        queue = (Queue<Runnable>) target.getField("queue").get(null);
    }

    public static int start(String pipe) throws Exception { return Module.start(pipe, new FakeGame()); }

    private void check() { if (!Thread.currentThread().getName().equals("MainThread")) offThread++; }

    public boolean post(Runnable r) { queue.add(r); return true; }

    public Object state() { return state; }

    public void init(String dir, int gen) { check(); inits++; }

    public boolean isFunction(String global) { return true; }

    public Object call(String global, String arg) throws Exception {
        check();
        switch (global) {
            case "trainer_ready": return Boolean.TRUE;
            case "trainer_tick": ticks++; return null;
            case "trainer_recv":
                recvs++;
                if (arg.equals("stats"))
                    Bridge.send("inits=" + inits + " ticks=" + ticks + " frames=" + target.getField("frames").getInt(null) + " offThread=" + offThread);
                else if (arg.equals("newstate")) state = new Object();
                else if (arg.equals("fail")) throw new Exception("boom");
                else Bridge.send("echo " + arg);
                return null;
            default: throw new IllegalArgumentException(global);
        }
    }
}
