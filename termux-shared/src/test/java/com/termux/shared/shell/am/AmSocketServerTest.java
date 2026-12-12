package com.termux.shared.shell.am;

import org.junit.Assert;
import org.junit.Test;

public class AmSocketServerTest {

    @Test
    public void testRewriteLegacyPackageArgs() {
        String pkg = "com.antigravity.cli";
        String[] input = new String[] {
            "startservice",
            "-n", "com.termux/com.termux.app.TermuxService",
            "-a", "com.termux.service_wake_lock",
            "-p", "com.termux",
            "--es", "com.termux.execute.cwd", "/data/data/com.termux/files/home",
            "-d", "file:///data/user/0/com.termux/files/usr/tmp/out.txt",
            "content://com.termux.documents/tree/primary",
            "/data/data/com.termux/files/apps/com.termux/termux-am/am.sock",
            "com.termux.unrelated"
        };

        String[] actual = AmSocketServer.rewriteLegacyPackageArgs(pkg, input);
        String[] expected = new String[] {
            "startservice",
            "-n", "com.antigravity.cli/com.termux.app.TermuxService",
            "-a", "com.antigravity.cli.service_wake_lock",
            "-p", "com.antigravity.cli",
            "--es", "com.antigravity.cli.execute.cwd", "/data/data/com.antigravity.cli/files/home",
            "-d", "file:///data/data/com.antigravity.cli/files/usr/tmp/out.txt",
            "content://com.antigravity.cli.documents/tree/primary",
            "/data/data/com.antigravity.cli/files/apps/com.antigravity.cli/termux-am/am.sock",
            "com.termux.unrelated"
        };
        Assert.assertArrayEquals(expected, actual);
    }

    @Test
    public void testUpstreamPackageIsNoOp() {
        String[] input = new String[] { "broadcast", "-a", "com.termux.app.reload_style", "-p", "com.termux" };
        Assert.assertSame(input, AmSocketServer.rewriteLegacyPackageArgs("com.termux", input));
    }
}
