package trainer.pz;

import java.io.FileInputStream;
import java.io.InputStreamReader;
import java.io.Reader;
import java.nio.charset.StandardCharsets;
import se.krka.kahlua.integration.LuaReturn;
import se.krka.kahlua.luaj.compiler.LuaCompiler;
import se.krka.kahlua.vm.JavaFunction;
import se.krka.kahlua.vm.KahluaTable;
import se.krka.kahlua.vm.KahluaUtil;
import se.krka.kahlua.vm.LuaCallFrame;
import se.krka.kahlua.vm.LuaClosure;
import trainer.Bridge;
import zombie.Lua.LuaManager;
import zombie.MainThread;
import zombie.gameStates.GameLoadingState;
import zombie.iso.ChunkSaveWorker;

// Module.Game for Project Zomboid (classes read in the decompiled game, see the Task 2 report of the Java family):
// - post: zombie.MainThread.queueInvokeOnMainThread; MainThread.mainLoop drains that queue on "MainThread" before each
//   frame step (GameWindow.mainThreadStep), the thread and lock the game's own Lua events run under. The queue runs an
//   item inline when the loop is not initialised or the caller is the main thread, so we post only while mainThread is
//   alive, only from the pump thread, and the item re-checks its thread before touching Lua.
// - state: LuaManager.env (LuaManager.init makes a new one); null while GameLoadingState's loader thread is alive,
//   because that thread runs Lua (LuaEventManager.triggerEvent) during the world load, and while ChunkSaveWorker.saving.
// - Lua: LuaManager.caller.protectedCall on LuaManager.thread, as the game's events; trainer_dofile compiles with
//   LuaCompiler.loadis and runs the chunk on the calling Lua thread, as Kahlua's own require.
final class PzGame implements Module.Game {
    public boolean post(Runnable r) {
        Thread main = MainThread.mainThread;
        if (main == null || !main.isAlive()) return false;
        MainThread.queueInvokeOnMainThread(() -> { if (Thread.currentThread() == main) r.run(); });
        return true;
    }

    public Object state() {
        Thread loader = GameLoadingState.loader;
        if (loader != null && loader.isAlive()) return null;
        if (LuaManager.caller == null || LuaManager.thread == null) return null;
        // IsoCell.save busy-waits while chunks are queued and drains this queue meanwhile (MainThread.busyWait): no tick
        // inside a world save. saving is also true for short stretches while chunks unload during play (ticks just wait).
        ChunkSaveWorker w = ChunkSaveWorker.instance;
        if (w != null && w.saving) return null;
        return LuaManager.env;
    }

    private static String arg(LuaCallFrame frame, int nArgs) {
        return nArgs >= 1 ? KahluaUtil.rawTostring(frame.get(0)) : null; // strings and numbers, as lua_tolstring
    }

    public void init(String dir, int gen) throws Exception {
        KahluaTable env = LuaManager.env;
        env.rawset("TRAINER", Boolean.TRUE);
        env.rawset("TRAINER_GEN", String.valueOf(gen));
        env.rawset("TRAINER_DIR", dir);
        env.rawset("trainer_send", (JavaFunction) (frame, n) -> {
            String s = arg(frame, n);
            if (s != null) Bridge.send(s);
            return 0;
        });
        env.rawset("trainer_log", (JavaFunction) (frame, n) -> {
            String s = arg(frame, n);
            if (s != null) Bridge.log("lua: " + s);
            return 0;
        });
        env.rawset("trainer_keydown", (JavaFunction) (frame, n) -> {
            String s = arg(frame, n);
            frame.push(Boolean.valueOf(s != null && Bridge.keyDown(s)));
            return 1;
        });
        env.rawset("trainer_dofile", (JavaFunction) (frame, n) -> {
            String path = arg(frame, n);
            if (path == null) throw new RuntimeException("trainer_dofile: path expected");
            LuaClosure chunk;
            try (Reader r = new InputStreamReader(new FileInputStream(path), StandardCharsets.UTF_8)) {
                chunk = LuaCompiler.loadis(r, path, frame.getEnvironment());
            } catch (java.io.IOException e) {
                throw new RuntimeException("cannot open " + path + ": " + e.getMessage());
            }
            frame.push(frame.getThread().call(chunk, null, null, null)); // first result only (init.lua needs one)
            return 1;
        });
        call("trainer_dofile", dir + "lua\\init.lua");
    }

    public boolean isFunction(String global) {
        Object v = LuaManager.env.rawget(global);
        return v instanceof LuaClosure || v instanceof JavaFunction;
    }

    public Object call(String global, String arg) {
        Object[] args = arg == null ? new Object[0] : new Object[] { arg };
        LuaReturn r = LuaManager.caller.protectedCall(LuaManager.thread, LuaManager.env.rawget(global), args);
        if (!r.isSuccess()) throw new RuntimeException(r.getErrorString());
        return r.size() == 0 ? null : r.getFirst();
    }
}
