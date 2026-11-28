package trainer;

import java.io.File;

// The natives of JavaBridge.dll (src\JavaBridge), which sits next to this jar. A native library belongs to the class
// loader that loaded it, and each inject loads the jar through a new one: Module checks "already running" before this
// class is touched, so the DLL is loaded once per process.
public final class Bridge {
    private static final String DIR; // the jar's folder, ending with a separator

    static {
        try {
            DIR = new File(Bridge.class.getProtectionDomain().getCodeSource().getLocation().toURI()).getParent() + File.separator;
        } catch (java.net.URISyntaxException e) {
            throw new ExceptionInInitializerError(e);
        }
        System.load(DIR + "JavaBridge.dll");
    }

    private Bridge() {}

    public static String dir() { return DIR; }

    /** Starts the pipe server thread (TrainerApp-pid); false when it could not start. */
    public static native boolean open(String pipeName);

    /** The next line from the app (or the synthetic connected/disconnected lines), null when none is queued. Game thread only. */
    public static native String poll();

    public static native void send(String line);

    /** True when the game's window is in front and the key (the app's key names) is down. */
    public static native boolean keyDown(String key);

    /** Appends a line to bridge.log next to the DLL. */
    public static native void log(String line);
}
