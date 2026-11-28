import java.io.BufferedReader;
import java.io.InputStreamReader;
import java.util.concurrent.ConcurrentLinkedQueue;

// Stand-in for a Java game (bootstrap "jni" route): prints its pid, then answers "value" and "calls" on stdin.
// Like Project Zomboid's zombie.MainThread, a "MainThread" loop drains a queue once per frame: items queued while it
// drains wait for the next frame.
public class Target {
    public static int calls; // set by the test module through the system class loader
    public static final ConcurrentLinkedQueue<Runnable> queue = new ConcurrentLinkedQueue<>();
    public static volatile int frames;

    public static int value() { return 1; }

    public static void main(String[] args) throws Exception {
        Thread main = new Thread(() -> {
            while (true) {
                for (int n = queue.size(); n > 0; n--) queue.poll().run();
                frames++;
                try { Thread.sleep(10); } catch (InterruptedException e) { return; }
            }
        }, "MainThread");
        main.setDaemon(true);
        main.start();
        System.out.println(ProcessHandle.current().pid());
        BufferedReader in = new BufferedReader(new InputStreamReader(System.in));
        for (String line; (line = in.readLine()) != null; ) {
            if (line.equals("value")) System.out.println(value());
            else if (line.equals("calls")) System.out.println(calls);
        }
    }
}
