package com.termux.app;

import android.app.Activity;
import android.content.Context;
import android.content.Intent;
import android.content.SharedPreferences;
import android.os.Build;
import android.os.Handler;
import android.os.Looper;
import android.system.Os;

import androidx.annotation.NonNull;
import androidx.annotation.Nullable;

import com.termux.R;
import com.termux.app.activities.AntigravityRestartActivity;
import com.termux.shared.android.PackageUtils;
import com.termux.shared.file.FileUtils;
import com.termux.shared.logger.Logger;
import com.termux.shared.termux.TermuxConstants;
import com.termux.shared.termux.TermuxConstants.TERMUX_APP.TERMUX_SERVICE;
import com.termux.shared.termux.file.TermuxFileUtils;
import com.termux.shared.termux.shell.command.environment.TermuxShellEnvironment;

import org.json.JSONObject;

import java.io.BufferedInputStream;
import java.io.BufferedReader;
import java.io.ByteArrayOutputStream;
import java.io.EOFException;
import java.io.File;
import java.io.FileInputStream;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.io.InputStreamReader;
import java.net.HttpURLConnection;
import java.net.URL;
import java.nio.charset.StandardCharsets;
import java.security.MessageDigest;
import java.util.ArrayList;
import java.util.List;
import java.util.Locale;
import java.util.Map;
import java.util.concurrent.TimeUnit;
import java.util.regex.Matcher;
import java.util.regex.Pattern;
import java.util.zip.GZIPInputStream;

/**
 * Manages the Ubuntu PRoot + Google Antigravity CLI lifecycle, built-in first-run setup
 * command parsing (`res/raw/commands.txt`), live version detection, OTA updates, and clean restarts.
 */
public final class AntigravityCliManager {

    private static final String LOG_TAG = "AntigravityCliManager";

    public static final String DISTRO_NAME = "ubuntu";

    public static final String MANIFEST_BASE_URL =
        "https://antigravity-cli-auto-updater-974169037036.us-central1.run.app/manifests/";
    public static final String TELEGRAPH_GUIDE_URL =
        "https://telegra.ph/How-to-Install-Google-Antigravity-CLI-on-Android-Using-Termux-07-29";

    private static final String PREFS_NAME = "antigravity_cli_state";
    private static final String KEY_CACHED_AGY_VERSION = "cached_agy_version";
    private static final String KEY_AGY_FILE_SIG = "cached_agy_file_sig";
    private static final String KEY_LATEST_VERSION = "latest_manifest_version";
    private static final String KEY_LATEST_URL = "latest_manifest_url";
    private static final String KEY_LATEST_SHA512 = "latest_manifest_sha512";
    private static final String KEY_LAST_CHECK_MS = "last_manifest_check_ms";
    private static final String KEY_STORAGE_PERMISSION_PROMPTED = "storage_permission_prompted_v2";
    private static final String KEY_NOTIFICATION_PERMISSION_PROMPTED = "notification_permission_prompted_v2";

    private static final Pattern SEMVER_PATTERN = Pattern.compile("(\\d+\\.\\d+\\.\\d+(?:[-+][0-9A-Za-z.-]+)?)");
    private static final Pattern LEADING_STEP_NUMBER_PATTERN = Pattern.compile("^\\s*\\d+\\.\\s*");

    public static final class ManifestInfo {
        @NonNull public final String version;
        @NonNull public final String downloadUrl;
        @NonNull public final String sha512;

        public ManifestInfo(@NonNull String version, @NonNull String downloadUrl, @NonNull String sha512) {
            this.version = version;
            this.downloadUrl = downloadUrl;
            this.sha512 = sha512;
        }
    }

    public interface UpdateListener {
        void onProgress(@NonNull String statusText, int percent);
        void onSuccess(@NonNull String newVersion);
        void onError(@NonNull String errorMessage);
    }

    private AntigravityCliManager() {}

    @NonNull
    private static SharedPreferences getPrefs(@NonNull Context context) {
        return context.getApplicationContext().getSharedPreferences(PREFS_NAME, Context.MODE_PRIVATE);
    }

    public static File getSetupDoneMarkerFile() {
        return new File(TermuxConstants.TERMUX_PREFIX_DIR_PATH + "/var/lib/antigravity/.setup_done");
    }

    public static File getVersionMarkerFile() {
        return new File(TermuxConstants.TERMUX_PREFIX_DIR_PATH + "/var/lib/antigravity/agy_version");
    }

    public static boolean wasStoragePermissionPrompted(@NonNull Context context) {
        return getPrefs(context).getBoolean(KEY_STORAGE_PERMISSION_PROMPTED, false);
    }

    public static void markStoragePermissionPrompted(@NonNull Context context) {
        getPrefs(context).edit().putBoolean(KEY_STORAGE_PERMISSION_PROMPTED, true).apply();
    }

    public static boolean wasNotificationPermissionPrompted(@NonNull Context context) {
        return getPrefs(context).getBoolean(KEY_NOTIFICATION_PERMISSION_PROMPTED, false);
    }

    public static void markNotificationPermissionPrompted(@NonNull Context context) {
        getPrefs(context).edit().putBoolean(KEY_NOTIFICATION_PERMISSION_PROMPTED, true).apply();
    }

    public static boolean isBootstrapExtracted() {
        return FileUtils.directoryFileExists(TermuxConstants.TERMUX_PREFIX_DIR_PATH, true) &&
            !TermuxFileUtils.isTermuxPrefixDirectoryEmpty();
    }

    @Nullable
    public static File resolveUbuntuRootfsDir() {
        File containersRootfs = new File(
            TermuxConstants.TERMUX_PREFIX_DIR_PATH + "/var/lib/proot-distro/containers/" + DISTRO_NAME + "/rootfs");
        if (containersRootfs.isDirectory()) return containersRootfs;

        File legacyRootfs = new File(
            TermuxConstants.TERMUX_PREFIX_DIR_PATH + "/var/lib/proot-distro/installed-rootfs/" + DISTRO_NAME);
        if (legacyRootfs.isDirectory()) return legacyRootfs;

        return null;
    }

    @Nullable
    public static File resolveAgyBinaryFile() {
        File rootfs = resolveUbuntuRootfsDir();
        if (rootfs == null) return null;
        return new File(rootfs, "root/.local/bin/agy");
    }

    public static boolean isUbuntuAgyReady() {
        File rootfs = resolveUbuntuRootfsDir();
        if (rootfs == null) return false;
        File agyBin = new File(rootfs, "root/.local/bin/agy");
        File bashBin = new File(rootfs, "bin/bash");
        return agyBin.isFile() && bashBin.exists();
    }

    public static boolean isFirstTimeSetupComplete() {
        return isBootstrapExtracted() && isUbuntuAgyReady() && getSetupDoneMarkerFile().isFile();
    }

    /**
     * Repairs the first-run setup marker if the Ubuntu rootfs and the agy binary are already
     * present (for example when the app process was killed after installing agy but before the
     * marker could be written). Must only be called on a background-free, fast path.
     */
    public static boolean repairSetupStateIfNeeded(@NonNull Context context) {
        if (isFirstTimeSetupComplete()) return true;
        if (!isBootstrapExtracted() || !isUbuntuAgyReady()) return false;

        markFirstTimeSetupComplete(context, getCachedInstalledAgyVersion(context));
        return isFirstTimeSetupComplete();
    }

    /**
     * Creates (or refreshes) the proot launcher wrapper and its environment shim inside the app
     * private prefix.
     *
     * <p>The Termux {@code proot} binary is built with a hardcoded
     * {@code /data/data/com.termux/files/usr} RUNPATH. When this app is installed under its own
     * package name that directory does not exist, so proot cannot find bionic libc/libtalloc.
     * {@code proot-distro} rebuilds its child environment from scratch and drops
     * {@code LD_LIBRARY_PATH}, so the wrapper restores it for proot only. The preloaded shim then
     * removes the bionic {@code LD_LIBRARY_PATH}/{@code LD_PRELOAD} from proot's environment
     * before proot launches the guest, otherwise glibc guest binaries would try to load bionic
     * libraries and fail.</p>
     */
    public static void ensureProotWrapper(@NonNull Context context) {
        if (!isBootstrapExtracted()) return;

        try {
            File libDir = TermuxConstants.TERMUX_LIB_PREFIX_DIR;
            if (!libDir.exists()) {
                //noinspection ResultOfMethodCallIgnored
                libDir.mkdirs();
            }
            File wrapperDir = new File(TermuxConstants.TERMUX_LIBEXEC_PREFIX_DIR_PATH, "antigravity");
            if (!wrapperDir.exists()) {
                //noinspection ResultOfMethodCallIgnored
                wrapperDir.mkdirs();
            }

            File shim = new File(TermuxConstants.TERMUX_ANTIGRAVITY_PROOT_SHIM_PATH);
            File nativeShim = new File(context.getApplicationInfo().nativeLibraryDir, "libantigravity-proot.so");
            if (nativeShim.isFile() && !sameFileContent(nativeShim, shim)) {
                copyFile(nativeShim, shim);
            }
            if (!shim.isFile()) {
                Logger.logWarn(LOG_TAG, "Proot environment shim is missing; not creating proot wrapper");
                return;
            }

            File wrapper = new File(TermuxConstants.TERMUX_ANTIGRAVITY_PROOT_WRAPPER_PATH);
            String script = buildProotWrapperScript();
            if (!fileContentEquals(wrapper, script)) {
                File tmp = new File(wrapper.getAbsolutePath() + ".tmp");
                try (FileOutputStream fos = new FileOutputStream(tmp)) {
                    fos.write(script.getBytes(StandardCharsets.UTF_8));
                    fos.getFD().sync();
                }
                Os.chmod(tmp.getAbsolutePath(), 0700);
                if (!tmp.renameTo(wrapper)) {
                    //noinspection ResultOfMethodCallIgnored
                    tmp.delete();
                    throw new IOException("Failed to move proot wrapper into place");
                }
            }
            Os.chmod(wrapper.getAbsolutePath(), 0700);
        } catch (Throwable e) {
            Logger.logWarn(LOG_TAG, "Failed ensuring proot wrapper: " + e.getMessage());
        }
    }

    /**
     * Overrides the default Termux MOTD so every new login shell starts with only the
     * plain-text welcome line, without the upstream Termux banner.
     */
    public static void ensureWelcomeMotd() {
        final String script =
            "#!/system/bin/sh\n" +
            "printf '%s\\n' 'Welcome to the Linux Terminal!'\n";

        try {
            File termuxDir = new File(TermuxConstants.TERMUX_HOME_DIR_PATH, ".termux");
            if (!termuxDir.isDirectory() && !termuxDir.mkdirs() && !termuxDir.isDirectory()) {
                Logger.logWarn(LOG_TAG, "Could not create ~/.termux directory");
                return;
            }

            File motd = new File(termuxDir, "motd.sh");
            if (!fileContentEquals(motd, script)) {
                File tmp = new File(motd.getAbsolutePath() + ".tmp");
                try (FileOutputStream fos = new FileOutputStream(tmp)) {
                    fos.write(script.getBytes(StandardCharsets.UTF_8));
                    fos.getFD().sync();
                }
                Os.chmod(tmp.getAbsolutePath(), 0700);
                if (!tmp.renameTo(motd)) {
                    //noinspection ResultOfMethodCallIgnored
                    tmp.delete();
                    throw new IOException("Failed to move welcome motd into place");
                }
            }
            Os.chmod(motd.getAbsolutePath(), 0700);
        } catch (Throwable e) {
            Logger.logWarn(LOG_TAG, "Failed ensuring welcome motd: " + e.getMessage());
        }
    }

    @NonNull
    private static String buildProotWrapperScript() {
        String prefix = TermuxConstants.TERMUX_PREFIX_DIR_PATH;
        return "#!/system/bin/sh\n" +
            "PREFIX='" + prefix + "'\n" +
            "LD_LIBRARY_PATH=\"$PREFIX/lib\"\n" +
            "export LD_LIBRARY_PATH\n" +
            "LD_PRELOAD=\"$PREFIX/lib/libantigravity-proot.so\"\n" +
            "export LD_PRELOAD\n" +
            "ANTIGRAVITY_PROOT_STRIP_ENV='LD_LIBRARY_PATH,LD_PRELOAD,ANTIGRAVITY_PROOT_STRIP_ENV'\n" +
            "export ANTIGRAVITY_PROOT_STRIP_ENV\n" +
            "PROOT_LOADER=\"$PREFIX/libexec/proot/loader\"\n" +
            "export PROOT_LOADER\n" +
            "PROOT_LOADER_32=\"$PREFIX/libexec/proot/loader32\"\n" +
            "export PROOT_LOADER_32\n" +
            "PROOT_TMP_DIR=\"$PREFIX/tmp\"\n" +
            "export PROOT_TMP_DIR\n" +
            "exec \"$PREFIX/bin/proot\" \"$@\"\n";
    }

    private static boolean fileContentEquals(@NonNull File file, @NonNull String content) {
        if (!file.isFile()) return false;
        byte[] expected = content.getBytes(StandardCharsets.UTF_8);
        if (file.length() != expected.length) return false;
        byte[] actual = readFileBytes(file);
        if (actual == null) return false;
        return java.util.Arrays.equals(actual, expected);
    }

    private static boolean sameFileContent(@NonNull File first, @NonNull File second) {
        if (!first.isFile() || !second.isFile()) return false;
        if (first.length() != second.length()) return false;
        byte[] a = readFileBytes(first);
        byte[] b = readFileBytes(second);
        return a != null && b != null && java.util.Arrays.equals(a, b);
    }

    @Nullable
    private static byte[] readFileBytes(@NonNull File file) {
        if (!file.isFile() || file.length() > 4L * 1024L * 1024L) return null;
        try (FileInputStream fis = new FileInputStream(file)) {
            ByteArrayOutputStream out = new ByteArrayOutputStream((int) Math.max(16, file.length()));
            byte[] buf = new byte[16384];
            int n;
            while ((n = fis.read(buf)) != -1) {
                out.write(buf, 0, n);
            }
            return out.toByteArray();
        } catch (IOException e) {
            return null;
        }
    }

    private static void copyFile(@NonNull File source, @NonNull File dest) throws Exception {
        File tmp = new File(dest.getAbsolutePath() + ".tmp");
        try (FileInputStream fis = new FileInputStream(source);
             FileOutputStream fos = new FileOutputStream(tmp)) {
            byte[] buf = new byte[16384];
            int n;
            while ((n = fis.read(buf)) != -1) {
                fos.write(buf, 0, n);
            }
            fos.getFD().sync();
        }
        Os.chmod(tmp.getAbsolutePath(), 0644);
        if (!tmp.renameTo(dest)) {
            //noinspection ResultOfMethodCallIgnored
            tmp.delete();
            throw new IOException("Failed to move " + dest.getAbsolutePath() + " into place");
        }
    }

    public static void cleanupIncompleteUbuntuContainerIfUnfinished() {
        if (isFirstTimeSetupComplete()) return;
        if (AntigravityCommandsRunner.getInstance().isActive()) return;

        File rootfs = resolveUbuntuRootfsDir();
        if (rootfs == null) return;

        File agyBin = new File(rootfs, "root/.local/bin/agy");
        File bashBin = new File(rootfs, "bin/bash");
        if (agyBin.isFile() && bashBin.exists()) {
            // The container is usable; only the completion marker is missing. Never delete it.
            return;
        }

        File pdBase = new File(TermuxConstants.TERMUX_PREFIX_DIR_PATH + "/var/lib/proot-distro");
        deleteRecursively(new File(pdBase, "containers/" + DISTRO_NAME));
        deleteRecursively(new File(pdBase, "installed-rootfs/" + DISTRO_NAME));
    }

    public static void markFirstTimeSetupComplete(@NonNull Context context, @Nullable String detectedVersion) {
        File rootfs = resolveUbuntuRootfsDir();
        if (rootfs != null) {
            safeChmod(new File(rootfs, "root/.local/bin/agy"), 0755);
        }

        File markerFile = getSetupDoneMarkerFile();
        File parent = markerFile.getParentFile();
        if (parent != null && !parent.exists()) {
            //noinspection ResultOfMethodCallIgnored
            parent.mkdirs();
        }

        String version = extractSemver(detectedVersion);
        if (version != null && !version.isEmpty()) {
            try (FileOutputStream fos = new FileOutputStream(getVersionMarkerFile())) {
                fos.write((version + "\n").getBytes(StandardCharsets.UTF_8));
                fos.getFD().sync();
            } catch (IOException e) {
                Logger.logWarn(LOG_TAG, "Failed writing agy_version marker: " + e.getMessage());
            }
        }

        try (FileOutputStream fos = new FileOutputStream(markerFile)) {
            fos.write("done\n".getBytes(StandardCharsets.UTF_8));
            fos.getFD().sync();
        } catch (IOException e) {
            Logger.logWarn(LOG_TAG, "Failed writing .setup_done marker: " + e.getMessage());
        }

        File agyFile = resolveAgyBinaryFile();
        if (agyFile != null && agyFile.isFile()) {
            String sig = agyFile.length() + ":" + agyFile.lastModified();
            SharedPreferences.Editor editor = getPrefs(context).edit().putString(KEY_AGY_FILE_SIG, sig);
            if (version != null && !version.isEmpty()) {
                editor.putString(KEY_CACHED_AGY_VERSION, version);
            }
            editor.apply();
        }
    }

    @NonNull
    public static List<String> readCommandsFromStream(@NonNull InputStream inputStream) throws IOException {
        List<String> commands = new ArrayList<>();
        try (BufferedReader reader = new BufferedReader(
            new InputStreamReader(inputStream, StandardCharsets.UTF_8))) {
            String line;
            boolean firstLine = true;
            while ((line = reader.readLine()) != null) {
                if (firstLine && !line.isEmpty() && line.charAt(0) == '\uFEFF') {
                    line = line.substring(1);
                }
                firstLine = false;
                String trimmed = line.trim();
                if (trimmed.isEmpty() || trimmed.startsWith("#")) {
                    continue;
                }
                String stripped = LEADING_STEP_NUMBER_PATTERN.matcher(trimmed).replaceFirst("").trim();
                if (!stripped.isEmpty()) {
                    commands.add(stripped);
                }
            }
        }
        return commands;
    }

    /** Loads the ordered first-run setup commands bundled inside {@code res/raw/commands.txt}. */
    @NonNull
    public static List<String> readBuiltinSetupCommands(@NonNull Context context) throws IOException {
        try (InputStream inputStream = context.getResources().openRawResource(R.raw.commands)) {
            return readCommandsFromStream(inputStream);
        }
    }

    @NonNull
    public static String getAgyPlatform() {
        try {
            String machine = Os.uname().machine;
            if (machine != null && (machine.contains("x86_64") || machine.contains("amd64"))) {
                return "linux_amd64";
            }
        } catch (Throwable ignored) {}

        for (String abi : Build.SUPPORTED_64_BIT_ABIS) {
            if ("arm64-v8a".equals(abi)) return "linux_arm64";
            if ("x86_64".equals(abi)) return "linux_amd64";
        }
        return "linux_arm64";
    }

    @NonNull
    public static Map<String, String> buildTermuxCommandEnv(@NonNull Context context) {
        Map<String, String> env = new TermuxShellEnvironment().getEnvironment(context, false);
        String versionName = PackageUtils.getVersionNameForPackage(context);
        if (versionName == null || versionName.isEmpty()) versionName = "1.0.0";

        env.put("TERMUX_APP__PACKAGE_NAME", TermuxConstants.TERMUX_PACKAGE_NAME);
        env.put("TERMUX_APP__APP_VERSION_NAME", versionName);
        env.put("TERMUX_VERSION", versionName);
        env.put("TERMUX__HOME", TermuxConstants.TERMUX_HOME_DIR_PATH);
        env.put("TERMUX__PREFIX", TermuxConstants.TERMUX_PREFIX_DIR_PATH);
        env.put("HOME", TermuxConstants.TERMUX_HOME_DIR_PATH);
        env.put("PREFIX", TermuxConstants.TERMUX_PREFIX_DIR_PATH);
        env.put("TMPDIR", TermuxConstants.TERMUX_TMP_PREFIX_DIR_PATH);
        env.put("PROOT_TMP_DIR", TermuxConstants.TERMUX_TMP_PREFIX_DIR_PATH);
        env.put("PD_PROOT_BIN", TermuxConstants.TERMUX_ANTIGRAVITY_PROOT_WRAPPER_PATH);
        env.put("PROOT_LOADER", TermuxConstants.TERMUX_LIBEXEC_PREFIX_DIR_PATH + "/proot/loader");
        env.put("PROOT_LOADER_32", TermuxConstants.TERMUX_LIBEXEC_PREFIX_DIR_PATH + "/proot/loader32");
        env.put("ANTIGRAVITY_DATA_DIR", TermuxConstants.TERMUX_INTERNAL_PRIVATE_APP_DATA_DIR_PATH);
        env.put("PATH", TermuxConstants.TERMUX_BIN_PREFIX_DIR_PATH + ":/system/bin:/system/xbin");
        env.put("LD_LIBRARY_PATH", TermuxConstants.TERMUX_LIB_PREFIX_DIR_PATH);
        env.put("LANG", "C.UTF-8");

        File nativeExec = new File(context.getApplicationInfo().nativeLibraryDir, "libantigravity-exec.so");
        File prefixExec = new File(TermuxConstants.TERMUX_LIB_PREFIX_DIR_PATH, "libantigravity-exec.so");
        if (nativeExec.exists()) {
            env.put("ANTIGRAVITY_EXEC_LIB", nativeExec.getAbsolutePath());
            env.put("LD_PRELOAD", nativeExec.getAbsolutePath());
        } else if (prefixExec.exists()) {
            env.put("ANTIGRAVITY_EXEC_LIB", prefixExec.getAbsolutePath());
            env.put("LD_PRELOAD", prefixExec.getAbsolutePath());
        }

        //noinspection ResultOfMethodCallIgnored
        TermuxConstants.TERMUX_TMP_PREFIX_DIR.mkdirs();
        return env;
    }

    private static void deleteRecursively(@Nullable File target) {
        if (target == null || !target.exists()) return;
        try {
            android.system.StructStat st = Os.lstat(target.getAbsolutePath());
            if ((st.st_mode & android.system.OsConstants.S_IFMT) == android.system.OsConstants.S_IFLNK) {
                //noinspection ResultOfMethodCallIgnored
                target.delete();
                return;
            }
        } catch (Throwable ignored) {}

        if (target.isDirectory()) {
            File[] children = target.listFiles();
            if (children != null) {
                for (File child : children) {
                    deleteRecursively(child);
                }
            }
        }
        //noinspection ResultOfMethodCallIgnored
        target.delete();
    }

    private static void safeChmod(@NonNull File file, int mode) {
        try {
            if (file.exists()) {
                Os.chmod(file.getAbsolutePath(), mode);
            }
        } catch (Throwable e) {
            Logger.logWarn(LOG_TAG, "chmod failed for " + file + ": " + e.getMessage());
        }
    }

    @Nullable
    public static String extractSemver(@Nullable String raw) {
        if (raw == null || raw.isEmpty()) return null;
        Matcher m = SEMVER_PATTERN.matcher(raw);
        return m.find() ? m.group(1) : null;
    }

    @Nullable
    public static String getCachedInstalledAgyVersion(@NonNull Context context) {
        File agyFile = resolveAgyBinaryFile();
        if (agyFile == null || !agyFile.isFile()) return null;
        String cached = getPrefs(context).getString(KEY_CACHED_AGY_VERSION, null);
        if (cached != null) return cached;
        return readVersionMarker();
    }

    @Nullable
    private static String readVersionMarker() {
        File marker = getVersionMarkerFile();
        if (!marker.isFile()) return null;
        try (FileInputStream fis = new FileInputStream(marker)) {
            byte[] buf = new byte[128];
            int n = fis.read(buf);
            if (n > 0) {
                return extractSemver(new String(buf, 0, n, StandardCharsets.UTF_8).trim());
            }
        } catch (IOException ignored) {}
        return null;
    }

    /**
     * Resolves the currently installed `agy` CLI version.
     * Uses cached signature when unchanged, or runs `agy --version` inside Ubuntu PRoot.
     */
    @Nullable
    public static String getInstalledAgyVersion(@NonNull Context context, boolean forceRefresh) {
        File agyFile = resolveAgyBinaryFile();
        if (agyFile == null || !agyFile.isFile()) return null;

        SharedPreferences prefs = getPrefs(context);
        String sig = agyFile.length() + ":" + agyFile.lastModified();
        String cachedSig = prefs.getString(KEY_AGY_FILE_SIG, null);
        String cachedVer = prefs.getString(KEY_CACHED_AGY_VERSION, null);

        if (!forceRefresh && cachedVer != null && sig.equals(cachedSig)) {
            return cachedVer;
        }

        String markerVer = readVersionMarker();
        if (!forceRefresh && markerVer != null) {
            prefs.edit()
                .putString(KEY_CACHED_AGY_VERSION, markerVer)
                .putString(KEY_AGY_FILE_SIG, sig)
                .apply();
            return markerVer;
        }

        String liveVer = queryAgyVersionLive(context);
        if (liveVer != null) {
            prefs.edit()
                .putString(KEY_CACHED_AGY_VERSION, liveVer)
                .putString(KEY_AGY_FILE_SIG, sig)
                .apply();
            return liveVer;
        }

        return cachedVer != null ? cachedVer : markerVer;
    }

    @Nullable
    public static String queryAgyVersionLive(@NonNull Context context) {
        File agyFile = resolveAgyBinaryFile();
        if (agyFile == null || !agyFile.isFile()) return null;

        Process process = null;
        try {
            String bashBin = TermuxConstants.TERMUX_BIN_PREFIX_DIR_PATH + "/bash";
            String prootDistroBin = TermuxConstants.TERMUX_BIN_PREFIX_DIR_PATH + "/proot-distro";
            if (!new File(bashBin).exists() || !new File(prootDistroBin).exists()) {
                return null;
            }
            ProcessBuilder pb = new ProcessBuilder(
                bashBin, "-c",
                "exec \"" + prootDistroBin + "\" login " + DISTRO_NAME + " -- /root/.local/bin/agy --version");
            pb.environment().putAll(buildTermuxCommandEnv(context));
            pb.redirectErrorStream(true);
            process = pb.start();

            ByteArrayOutputStream out = new ByteArrayOutputStream();
            Process procRef = process;
            Thread drainer = new Thread(() -> {
                byte[] buf = new byte[1024];
                try (InputStream is = procRef.getInputStream()) {
                    int n;
                    while ((n = is.read(buf)) != -1) {
                        out.write(buf, 0, n);
                    }
                } catch (IOException ignored) {}
            }, "agy-ver-drain");
            drainer.start();

            boolean finished = process.waitFor(15, TimeUnit.SECONDS);
            if (!finished) {
                process.destroyForcibly();
                return null;
            }
            drainer.join(2000);
            String text = out.toString(StandardCharsets.UTF_8.name()).trim();
            return extractSemver(text);
        } catch (Throwable e) {
            Logger.logWarn(LOG_TAG, "Failed querying live agy --version: " + e.getMessage());
        } finally {
            if (process != null) {
                try {
                    process.destroy();
                } catch (Throwable ignored) {}
            }
        }
        return null;
    }

    @Nullable
    public static ManifestInfo getCachedLatestManifest(@NonNull Context context) {
        SharedPreferences prefs = getPrefs(context);
        String ver = prefs.getString(KEY_LATEST_VERSION, null);
        String url = prefs.getString(KEY_LATEST_URL, null);
        String sha = prefs.getString(KEY_LATEST_SHA512, null);
        if (ver != null && url != null) {
            return new ManifestInfo(ver, url, sha != null ? sha : "");
        }
        return null;
    }

    @NonNull
    public static ManifestInfo checkLatestManifest(@NonNull Context context) throws Exception {
        String urlStr = MANIFEST_BASE_URL + getAgyPlatform() + ".json";
        HttpURLConnection conn = (HttpURLConnection) new URL(urlStr).openConnection();
        conn.setRequestMethod("GET");
        conn.setConnectTimeout(10000);
        conn.setReadTimeout(15000);
        conn.setRequestProperty("User-Agent", "AntigravityCLI-Android/1.0");
        conn.setRequestProperty("Accept", "application/json");

        try {
            int status = conn.getResponseCode();
            if (status < 200 || status >= 300) {
                throw new IOException("Manifest check returned HTTP " + status);
            }

            ByteArrayOutputStream baos = new ByteArrayOutputStream();
            byte[] buf = new byte[4096];
            try (InputStream is = conn.getInputStream()) {
                int n;
                while ((n = is.read(buf)) != -1) {
                    baos.write(buf, 0, n);
                }
            }
            JSONObject json = new JSONObject(baos.toString(StandardCharsets.UTF_8.name()));
            String version = json.getString("version").trim();
            String downloadUrl = json.getString("url").trim();
            String sha512 = json.optString("sha512", "").trim();

            if (version.isEmpty() || downloadUrl.isEmpty()) {
                throw new IOException("Incomplete release manifest JSON");
            }

            ManifestInfo info = new ManifestInfo(version, downloadUrl, sha512);
            getPrefs(context).edit()
                .putString(KEY_LATEST_VERSION, info.version)
                .putString(KEY_LATEST_URL, info.downloadUrl)
                .putString(KEY_LATEST_SHA512, info.sha512)
                .putLong(KEY_LAST_CHECK_MS, System.currentTimeMillis())
                .apply();
            return info;
        } finally {
            conn.disconnect();
        }
    }

    public static int compareVersions(@Nullable String candidate, @Nullable String current) {
        if (candidate == null && current == null) return 0;
        if (candidate == null) return -1;
        if (current == null) return 1;

        String c1 = candidate.trim().replaceFirst("^v", "");
        String c2 = current.trim().replaceFirst("^v", "");
        if (c1.equals(c2)) return 0;

        String[] p1 = c1.split("[+-]", 2);
        String[] p2 = c2.split("[+-]", 2);

        String[] nums1 = p1[0].split("\\.");
        String[] nums2 = p2[0].split("\\.");
        int max = Math.max(nums1.length, nums2.length);
        for (int i = 0; i < max; i++) {
            long n1 = i < nums1.length ? parseVersionInt(nums1[i]) : 0L;
            long n2 = i < nums2.length ? parseVersionInt(nums2[i]) : 0L;
            if (n1 != n2) return Long.compare(n1, n2);
        }

        boolean hasPre1 = p1.length > 1 && c1.contains("-");
        boolean hasPre2 = p2.length > 1 && c2.contains("-");
        if (hasPre1 != hasPre2) {
            return hasPre1 ? -1 : 1;
        }
        return c1.compareTo(c2);
    }

    private static long parseVersionInt(@NonNull String part) {
        String digits = part.replaceAll("[^0-9]", "");
        if (digits.isEmpty()) return 0L;
        try {
            return Long.parseLong(digits);
        } catch (NumberFormatException e) {
            return 0L;
        }
    }

    public static boolean isNewerVersion(@Nullable String latestVersion, @Nullable String currentVersion) {
        if (latestVersion == null || latestVersion.isEmpty() || currentVersion == null || currentVersion.isEmpty()) {
            return false;
        }
        return compareVersions(latestVersion, currentVersion) > 0;
    }

    public static void downloadAndInstallUpdate(
        @NonNull Activity activity,
        @NonNull ManifestInfo manifest,
        @NonNull UpdateListener listener
    ) {
        Handler mainHandler = new Handler(Looper.getMainLooper());
        Context appContext = activity.getApplicationContext();

        new Thread(() -> {
            File tmpArchive = new File(appContext.getCacheDir(), "agy_update_" + manifest.version + ".tar.gz.tmp");
            File stagingBin = null;
            HttpURLConnection conn = null;
            try {
                File rootfs = resolveUbuntuRootfsDir();
                if (rootfs == null || !rootfs.isDirectory()) {
                    throw new IOException("Ubuntu PRoot rootfs is not installed yet.");
                }
                File localBinDir = new File(rootfs, "root/.local/bin");
                //noinspection ResultOfMethodCallIgnored
                localBinDir.mkdirs();
                File targetBin = new File(localBinDir, "agy");
                stagingBin = new File(localBinDir, ".agy.update.tmp");

                postProgress(mainHandler, listener, "Downloading v" + manifest.version + "...", 2);

                conn = (HttpURLConnection) new URL(manifest.downloadUrl).openConnection();
                conn.setRequestMethod("GET");
                conn.setConnectTimeout(15000);
                conn.setReadTimeout(30000);
                conn.setInstanceFollowRedirects(true);
                conn.setRequestProperty("User-Agent", "AntigravityCLI-Android/1.0");

                int status = conn.getResponseCode();
                if (status < 200 || status >= 300) {
                    throw new IOException("Download failed with HTTP " + status);
                }

                long contentLength = conn.getContentLengthLong();
                MessageDigest sha512Digest = MessageDigest.getInstance("SHA-512");
                byte[] buffer = new byte[65536];
                long downloaded = 0;
                int lastPct = -1;

                try (InputStream is = new BufferedInputStream(conn.getInputStream(), 65536);
                     FileOutputStream fos = new FileOutputStream(tmpArchive)) {
                    int n;
                    while ((n = is.read(buffer)) != -1) {
                        fos.write(buffer, 0, n);
                        sha512Digest.update(buffer, 0, n);
                        downloaded += n;
                        if (contentLength > 0) {
                            int pct = (int) Math.min(80, 2 + (downloaded * 78L) / contentLength);
                            if (pct != lastPct) {
                                lastPct = pct;
                                postProgress(mainHandler, listener,
                                    "Downloading v" + manifest.version + " (" + pct + "%)...", pct);
                            }
                        }
                    }
                    fos.getFD().sync();
                }

                if (!manifest.sha512.isEmpty()) {
                    postProgress(mainHandler, listener, "Verifying SHA-512 integrity...", 85);
                    String actualHash = bytesToHex(sha512Digest.digest());
                    if (!actualHash.equalsIgnoreCase(manifest.sha512)) {
                        throw new IOException("SHA-512 verification failed! Aborting install.");
                    }
                }

                postProgress(mainHandler, listener, "Installing Antigravity CLI v" + manifest.version + "...", 92);
                extractBinaryFromTarGz(tmpArchive, stagingBin);
                Os.chmod(stagingBin.getAbsolutePath(), 0755);

                if (targetBin.exists() && !targetBin.delete()) {
                    Logger.logWarn(LOG_TAG, "Could not unlink previous agy binary before rename; attempting overwrite");
                }
                if (!stagingBin.renameTo(targetBin)) {
                    throw new IOException("Failed to move updated agy binary into " + targetBin.getAbsolutePath());
                }
                Os.chmod(targetBin.getAbsolutePath(), 0755);

                String verifiedVer = queryAgyVersionLive(appContext);
                if (verifiedVer == null || verifiedVer.isEmpty()) {
                    verifiedVer = manifest.version;
                }
                String sig = targetBin.length() + ":" + targetBin.lastModified();
                getPrefs(appContext).edit()
                    .putString(KEY_CACHED_AGY_VERSION, verifiedVer)
                    .putString(KEY_AGY_FILE_SIG, sig)
                    .putString(KEY_LATEST_VERSION, verifiedVer)
                    .apply();

                try (FileOutputStream fos = new FileOutputStream(getVersionMarkerFile())) {
                    fos.write((verifiedVer + "\n").getBytes(StandardCharsets.UTF_8));
                    fos.getFD().sync();
                } catch (IOException ignored) {}

                postProgress(mainHandler, listener, "Updated to v" + verifiedVer + ". Restarting...", 100);
                final String finalVersion = verifiedVer;
                mainHandler.post(() -> listener.onSuccess(finalVersion));
            } catch (Throwable e) {
                Logger.logStackTraceWithMessage(LOG_TAG, "Antigravity CLI update failed", e);
                String msg = e.getMessage() != null ? e.getMessage() : e.getClass().getSimpleName();
                mainHandler.post(() -> listener.onError(msg));
            } finally {
                if (conn != null) conn.disconnect();
                if (tmpArchive.exists()) {
                    //noinspection ResultOfMethodCallIgnored
                    tmpArchive.delete();
                }
                if (stagingBin != null && stagingBin.exists()) {
                    //noinspection ResultOfMethodCallIgnored
                    stagingBin.delete();
                }
            }
        }, "agy-updater").start();
    }

    private static void postProgress(
        @NonNull Handler mainHandler,
        @NonNull UpdateListener listener,
        @NonNull String status,
        int pct
    ) {
        mainHandler.post(() -> listener.onProgress(status, pct));
    }

    private static void extractBinaryFromTarGz(@NonNull File tarGzFile, @NonNull File outFile) throws IOException {
        byte[] header = new byte[512];
        byte[] copyBuf = new byte[65536];
        String nextLongName = null;
        String paxPath = null;
        boolean found = false;

        try (FileInputStream fis = new FileInputStream(tarGzFile);
             BufferedInputStream bis = new BufferedInputStream(fis, 65536);
             GZIPInputStream gis = new GZIPInputStream(bis, 65536)) {

            while (readFully(gis, header, 0, 512)) {
                if (isAllZero(header)) break;

                String name = extractTarString(header, 0, 100);
                String prefix = extractTarString(header, 345, 155);
                if (!prefix.isEmpty()) {
                    name = prefix + "/" + name;
                }
                if (nextLongName != null) {
                    name = nextLongName;
                    nextLongName = null;
                }
                if (paxPath != null) {
                    name = paxPath;
                    paxPath = null;
                }

                long size = parseTarOctal(header, 124, 12);
                byte typeFlag = header[156];

                if (typeFlag == 'L') {
                    byte[] data = readExactBytes(gis, (int) size);
                    nextLongName = trimNulls(new String(data, StandardCharsets.UTF_8));
                    skipPadding(gis, size);
                    continue;
                }
                if (typeFlag == 'x' || typeFlag == 'g') {
                    byte[] data = readExactBytes(gis, (int) size);
                    String parsed = parsePaxPath(new String(data, StandardCharsets.UTF_8));
                    if (typeFlag == 'x' && parsed != null) {
                        paxPath = parsed;
                    }
                    skipPadding(gis, size);
                    continue;
                }

                String normalized = name.startsWith("./") ? name.substring(2) : name;
                boolean isRegular = (typeFlag == '0' || typeFlag == 0);
                boolean isTarget = isRegular && ("antigravity".equals(normalized) || normalized.endsWith("/antigravity"));

                if (isTarget) {
                    try (FileOutputStream fos = new FileOutputStream(outFile)) {
                        long remaining = size;
                        while (remaining > 0) {
                            int toRead = (int) Math.min(copyBuf.length, remaining);
                            int n = gis.read(copyBuf, 0, toRead);
                            if (n < 0) throw new EOFException("Unexpected EOF reading antigravity binary from tar.gz");
                            fos.write(copyBuf, 0, n);
                            remaining -= n;
                        }
                        fos.getFD().sync();
                    }
                    found = true;
                    break;
                } else {
                    skipFully(gis, size);
                    skipPadding(gis, size);
                }
            }
        }

        if (!found || !outFile.isFile() || outFile.length() == 0) {
            throw new IOException("Expected 'antigravity' binary was not found inside release archive.");
        }
    }

    private static boolean readFully(@NonNull InputStream is, @NonNull byte[] buf, int off, int len) throws IOException {
        int total = 0;
        while (total < len) {
            int n = is.read(buf, off + total, len - total);
            if (n < 0) {
                if (total == 0) return false;
                throw new EOFException("Truncated tar header");
            }
            total += n;
        }
        return true;
    }

    @NonNull
    private static byte[] readExactBytes(@NonNull InputStream is, int len) throws IOException {
        if (len < 0 || len > 4 * 1024 * 1024) {
            throw new IOException("Invalid tar metadata entry size: " + len);
        }
        byte[] data = new byte[len];
        if (!readFully(is, data, 0, len) && len > 0) {
            throw new EOFException("Truncated tar metadata entry");
        }
        return data;
    }

    private static void skipFully(@NonNull InputStream is, long bytes) throws IOException {
        byte[] scratch = new byte[8192];
        long remaining = bytes;
        while (remaining > 0) {
            long skipped = is.skip(remaining);
            if (skipped > 0) {
                remaining -= skipped;
            } else {
                int n = is.read(scratch, 0, (int) Math.min(scratch.length, remaining));
                if (n < 0) throw new EOFException("Unexpected EOF skipping tar entry");
                remaining -= n;
            }
        }
    }

    private static void skipPadding(@NonNull InputStream is, long size) throws IOException {
        long mod = size % 512L;
        if (mod != 0) {
            skipFully(is, 512L - mod);
        }
    }

    private static boolean isAllZero(@NonNull byte[] block) {
        for (byte b : block) {
            if (b != 0) return false;
        }
        return true;
    }

    @NonNull
    private static String extractTarString(@NonNull byte[] header, int off, int len) {
        int end = off;
        int limit = off + len;
        while (end < limit && header[end] != 0) end++;
        return new String(header, off, end - off, StandardCharsets.UTF_8);
    }

    @NonNull
    private static String trimNulls(@NonNull String s) {
        int idx = s.indexOf('\0');
        return (idx >= 0 ? s.substring(0, idx) : s).trim();
    }

    private static long parseTarOctal(@NonNull byte[] header, int off, int len) {
        long value = 0;
        int end = off + len;
        int i = off;
        while (i < end && (header[i] == ' ' || header[i] == 0)) i++;
        for (; i < end; i++) {
            byte b = header[i];
            if (b == 0 || b == ' ') break;
            if (b >= '0' && b <= '7') {
                value = (value << 3) + (b - '0');
            }
        }
        return value;
    }

    @Nullable
    private static String parsePaxPath(@NonNull String paxPayload) {
        for (String line : paxPayload.split("\n")) {
            int sp = line.indexOf(' ');
            if (sp > 0 && sp + 1 < line.length()) {
                String kv = line.substring(sp + 1);
                if (kv.startsWith("path=")) {
                    return kv.substring(5);
                }
            }
        }
        return null;
    }

    @NonNull
    private static String bytesToHex(@NonNull byte[] bytes) {
        StringBuilder sb = new StringBuilder(bytes.length * 2);
        for (byte b : bytes) {
            sb.append(String.format(Locale.US, "%02x", b & 0xff));
        }
        return sb.toString();
    }

    public static void restartWholeApp(@NonNull Activity activity) {
        Context appContext = activity.getApplicationContext();

        try {
            Intent stopService = new Intent(appContext, TermuxService.class);
            stopService.setAction(TERMUX_SERVICE.ACTION_STOP_SERVICE);
            appContext.startService(stopService);
        } catch (Throwable e) {
            Logger.logWarn(LOG_TAG, "Failed requesting TermuxService stop during restart: " + e.getMessage());
        }

        Intent restartIntent = new Intent(activity, AntigravityRestartActivity.class);
        restartIntent.addFlags(Intent.FLAG_ACTIVITY_NEW_TASK | Intent.FLAG_ACTIVITY_NO_ANIMATION);
        restartIntent.putExtra(AntigravityRestartActivity.EXTRA_TARGET_PID, android.os.Process.myPid());
        activity.startActivity(restartIntent);
        activity.overridePendingTransition(0, 0);

        new Handler(Looper.getMainLooper()).postDelayed(() -> {
            try {
                activity.finishAffinity();
            } catch (Throwable ignored) {}
            android.os.Process.killProcess(android.os.Process.myPid());
            System.exit(0);
        }, 250);
    }
}
