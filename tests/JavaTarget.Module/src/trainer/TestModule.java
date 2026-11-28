package trainer;

import java.io.File;
import java.io.FileWriter;

// Test module for the bootstrap's "jni" route: loaded by a URLClassLoader whose parent is the system class loader.
public class TestModule {
    public static int start(String arg) throws Exception {
        // Each inject gets a new class loader, so "already running" lives in a system property, not a static.
        if (System.getProperties().putIfAbsent("trainer.testmodule.started", arg) != null) return 1;
        // Target sits in the default package of the target's class path: reach it through our parent loader.
        Class<?> target = TestModule.class.getClassLoader().loadClass("Target");
        target.getField("calls").setInt(null, target.getField("calls").getInt(null) + 1);
        File jar = new File(TestModule.class.getProtectionDomain().getCodeSource().getLocation().toURI());
        try (FileWriter w = new FileWriter(new File(jar.getParentFile(), "module.log"), true)) {
            w.write("started " + Thread.currentThread().getName() + " " + arg + "\n");
        }
        return 0;
    }
}
