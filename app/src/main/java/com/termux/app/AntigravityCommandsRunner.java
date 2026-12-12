package com.termux.app;

import android.content.Context;
import android.os.Handler;
import android.os.Looper;

import androidx.annotation.NonNull;
import androidx.annotation.Nullable;

import com.termux.shared.logger.Logger;
import com.termux.shared.termux.TermuxConstants;
import com.termux.terminal.TerminalBuffer;
import com.termux.terminal.TerminalEmulator;
import com.termux.terminal.TerminalSession;

import java.io.BufferedReader;
import java.io.File;
import java.io.FileInputStream;
import java.io.FileOutputStream;
import java.io.InputStreamReader;
import java.nio.charset.StandardCharsets;
import java.util.ArrayList;
import java.util.HashMap;
import java.util.HashSet;
import java.util.List;
import java.util.Map;
import java.util.Set;
import java.util.regex.Matcher;
import java.util.regex.Pattern;

/**
 * Coordinates sequential, one-by-one execution of the built-in setup commands
 * inside a fresh Termux terminal session, transitioning cleanly across `proot-distro login`
 * into the Ubuntu PRoot shell and marking first-time setup complete once `agy` is ready.
 */
public final class AntigravityCommandsRunner {

    private static final String LOG_TAG = "AntigravityCommandsRunner";
    private static final long POLL_INTERVAL_MS = 180L;
    private static final long PROMPT_SETTLE_MS = 350L;
    private static final long NEXT_CMD_DELAY_MS = 180L;
    private static final String OSC_READY_PREFIX = "agy_ready;";

    private static final Pattern SHELL_PROMPT_PATTERN =
        Pattern.compile("^.{1,96}(?:@[^:\\s]+:[^#$%]*|[~/][^#$%]*)?[#$]$");

    private static final Pattern PROOT_LOGIN_PATTERN =
        Pattern.compile("^\\s*(?:\\S+/)?proot-distro\\s+login\\s+[^-\\s]\\S*(?:\\s+--[^\\s]+)*\\s*$");

    public interface SetupCallback {
        void onSetupCompleted();
        void onSetupFailed(@NonNull String reason);
    }

    public enum State {
        IDLE,
        WAITING_INITIAL_PROMPT,
        RUNNING_IN_TERMUX,
        ENTERING_CONTAINER,
        RUNNING_IN_CONTAINER,
        COMPLETED,
        FAILED
    }

    private static final AntigravityCommandsRunner INSTANCE = new AntigravityCommandsRunner();

    private final Handler mMainHandler = new Handler(Looper.getMainLooper());

    private Context mAppContext;
    private String mSessionHandle;
    private TerminalSession mSession;
    private List<String> mCommands = new ArrayList<>();
    private int mNextIndex = 0;
    private State mState = State.IDLE;
    private boolean mInsideContainer = false;
    private File mTempAptConfigFile;
    private SetupCallback mCallback;

    private long mCommandSentTimeMs = 0L;
    private long mLastTextChangeTimeMs = 0L;
    private long mTextEpoch = 0L;
    private long mCommandStartTextEpoch = 0L;
    private long mTitleEpoch = 0L;
    private long mCommandStartTitleEpoch = 0L;
    private int mLogicalLineBefore = -1;
    private boolean mSawChildProcess = false;
    private String mLastSentCommand = "";

    private final Runnable mPollRunnable = new Runnable() {
        @Override
        public void run() {
            if (mState != State.ENTERING_CONTAINER && mState != State.RUNNING_IN_CONTAINER) {
                return;
            }
            evaluateContainerProgress();
            if (mState == State.ENTERING_CONTAINER || mState == State.RUNNING_IN_CONTAINER) {
                mMainHandler.postDelayed(this, POLL_INTERVAL_MS);
            }
        }
    };

    private AntigravityCommandsRunner() {}

    @NonNull
    public static AntigravityCommandsRunner getInstance() {
        return INSTANCE;
    }

    public synchronized boolean isActive() {
        return mState == State.WAITING_INITIAL_PROMPT
            || mState == State.RUNNING_IN_TERMUX
            || mState == State.ENTERING_CONTAINER
            || mState == State.RUNNING_IN_CONTAINER;
    }

    public synchronized boolean isTrackingSession(@Nullable TerminalSession session) {
        return session != null && mSessionHandle != null && mSessionHandle.equals(session.mHandle);
    }

    public synchronized void setCallback(@Nullable SetupCallback callback) {
        mCallback = callback;
    }

    @NonNull
    public static HashMap<String, String> buildInitialSetupEnvironment(@Nullable File tempAptConfig) {
        HashMap<String, String> env = new HashMap<>();
        // Emits an invisible OSC 9999 notification right before each Termux bash prompt with exact $? exit code.
        env.put("PROMPT_COMMAND", "printf '\\033]9999;" + OSC_READY_PREFIX + "%d\\007' \"$?\"");
        env.put("DEBIAN_FRONTEND", "noninteractive");
        if (tempAptConfig != null) {
            env.put("APT_CONFIG", tempAptConfig.getAbsolutePath());
        }
        return env;
    }

    @Nullable
    public static File createTempAptConfigFile() {
        try {
            File tmpDir = TermuxConstants.TERMUX_TMP_PREFIX_DIR;
            if (!tmpDir.exists()) {
                //noinspection ResultOfMethodCallIgnored
                tmpDir.mkdirs();
            }
            File conf = new File(tmpDir, ".agy_apt.conf");
            String body =
                "Dpkg::Options {\n" +
                "   \"--force-confdef\";\n" +
                "   \"--force-confold\";\n" +
                "};\n";
            try (FileOutputStream fos = new FileOutputStream(conf)) {
                fos.write(body.getBytes(StandardCharsets.UTF_8));
                fos.getFD().sync();
            }
            return conf;
        } catch (Throwable e) {
            Logger.logWarn(LOG_TAG, "Failed writing temporary APT config: " + e.getMessage());
            return null;
        }
    }

    public synchronized void startTracking(
        @NonNull Context context,
        @NonNull TerminalSession session,
        @NonNull List<String> commands,
        @Nullable File tempAptConfigFile,
        @Nullable SetupCallback callback
    ) {
        stopInternal();
        mAppContext = context.getApplicationContext();
        mSession = session;
        mSessionHandle = session.mHandle;
        mCommands = new ArrayList<>(commands);
        mNextIndex = 0;
        mInsideContainer = false;
        mTempAptConfigFile = tempAptConfigFile;
        mCallback = callback;
        mTextEpoch = 0L;
        mTitleEpoch = 0L;
        mLastTextChangeTimeMs = System.currentTimeMillis();
        mState = mCommands.isEmpty() ? State.COMPLETED : State.WAITING_INITIAL_PROMPT;
        Logger.logInfo(LOG_TAG, "Tracking setup session with " + mCommands.size() + " built-in command(s)");
    }

    public synchronized void rebindSession(@NonNull TerminalSession session) {
        if (mSessionHandle != null && mSessionHandle.equals(session.mHandle)) {
            mSession = session;
        }
    }

    public void onOscSignal(@NonNull TerminalSession session, int code, @NonNull String payload) {
        if (!isTrackingSession(session) || code != 9999) return;
        if (!payload.startsWith(OSC_READY_PREFIX)) return;

        int exitCode = 0;
        String codePart = payload.substring(OSC_READY_PREFIX.length()).trim();
        if (!codePart.isEmpty()) {
            try {
                exitCode = Integer.parseInt(codePart);
            } catch (NumberFormatException ignored) {}
        }

        final int parsedExit = exitCode;
        mMainHandler.post(() -> handleTermuxPromptSignal(session, parsedExit));
    }

    public void onTextChanged(@NonNull TerminalSession session) {
        if (!isTrackingSession(session)) return;
        mTextEpoch++;
        mLastTextChangeTimeMs = System.currentTimeMillis();
    }

    public void onTitleChanged(@NonNull TerminalSession session) {
        if (!isTrackingSession(session)) return;
        mTitleEpoch++;
    }

    public void onSessionFinished(@NonNull TerminalSession session) {
        if (!isTrackingSession(session)) return;
        mMainHandler.removeCallbacks(mPollRunnable);
        if (isActive()) {
            mState = State.FAILED;
            cleanupTempAptConfig();
            if (mCallback != null) {
                mCallback.onSetupFailed("Terminal session exited before setup completed.");
            }
        }
    }

    private void handleTermuxPromptSignal(@NonNull TerminalSession session, int exitCode) {
        if (!isTrackingSession(session)) return;

        if (mState == State.WAITING_INITIAL_PROMPT) {
            if (mNextIndex < mCommands.size()) {
                mState = State.RUNNING_IN_TERMUX;
                mMainHandler.postDelayed(this::dispatchNextCommand, NEXT_CMD_DELAY_MS);
            }
            return;
        }

        if (mState == State.ENTERING_CONTAINER) {
            if (System.currentTimeMillis() - mCommandSentTimeMs < 50L) {
                return;
            }
            int rootPid = session.getPid();
            ProcSnapshot snap = rootPid > 0 ? inspectSessionProcesses(rootPid) : null;
            if (snap == null || !snap.hasContainerShell) {
                failSetup("Command failed with exit code " + exitCode + ": " + mLastSentCommand);
            }
            return;
        }

        if (mState == State.RUNNING_IN_TERMUX) {
            if (System.currentTimeMillis() - mCommandSentTimeMs < 50L) {
                return;
            }
            if (exitCode != 0) {
                failSetup("Command failed with exit code " + exitCode + ": " + mLastSentCommand);
                return;
            }
            advanceAndScheduleNext();
        }
    }

    private void advanceAndScheduleNext() {
        mNextIndex++;
        if (mNextIndex >= mCommands.size()) {
            finishSetupSequence();
            return;
        }
        mMainHandler.postDelayed(this::dispatchNextCommand, NEXT_CMD_DELAY_MS);
    }

    private void dispatchNextCommand() {
        if (mSession == null || !mSession.isRunning()) {
            failSetup("Setup terminal session is no longer running.");
            return;
        }

        if (mNextIndex >= mCommands.size()) {
            finishSetupSequence();
            return;
        }

        String cmd = mCommands.get(mNextIndex);
        boolean isLastCommand = (mNextIndex == mCommands.size() - 1);

        // If this is the final `agy` launch command and `agy` is installed, persist setup completion
        // immediately before starting interactive `agy`, since `agy` stays open until the user exits.
        if (isLastCommand && isAgyLaunchCommand(cmd)) {
            if (AntigravityCliManager.isUbuntuAgyReady()) {
                String detectedVer = detectRecentAgyVersionFromScreen();
                AntigravityCliManager.markFirstTimeSetupComplete(mAppContext, detectedVer);
                cleanupTempAptConfig();
                mState = State.COMPLETED;
                mMainHandler.removeCallbacks(mPollRunnable);
                mSession.write(cmd + "\n");
                if (mCallback != null) {
                    mCallback.onSetupCompleted();
                }
                return;
            } else {
                cleanupTempAptConfig();
                mState = State.FAILED;
                mMainHandler.removeCallbacks(mPollRunnable);
                mSession.write(cmd + "\n");
                if (mCallback != null) {
                    mCallback.onSetupFailed("Antigravity CLI binary was not found after running setup commands.");
                }
                return;
            }
        }

        mLastSentCommand = cmd;
        mCommandSentTimeMs = System.currentTimeMillis();
        mCommandStartTextEpoch = mTextEpoch;
        mCommandStartTitleEpoch = mTitleEpoch;
        mSawChildProcess = false;

        TerminalEmulator emulator = mSession.getEmulator();
        if (emulator != null && emulator.getScreen() != null) {
            mLogicalLineBefore = emulator.getScreen().getActiveTranscriptRows() + emulator.getCursorRow();
        } else {
            mLogicalLineBefore = -1;
        }

        if (isInteractiveContainerLoginCommand(cmd)) {
            mState = State.ENTERING_CONTAINER;
            mSession.write(cmd + "\n");
            scheduleContainerPoll();
        } else if (mInsideContainer) {
            mState = State.RUNNING_IN_CONTAINER;
            mSession.write(cmd + "\n");
            scheduleContainerPoll();
        } else {
            mState = State.RUNNING_IN_TERMUX;
            mSession.write(cmd + "\n");
        }
    }

    private void scheduleContainerPoll() {
        mMainHandler.removeCallbacks(mPollRunnable);
        mMainHandler.postDelayed(mPollRunnable, POLL_INTERVAL_MS);
    }

    private void evaluateContainerProgress() {
        if (mSession == null || !mSession.isRunning()) {
            failSetup("Setup session terminated unexpectedly.");
            return;
        }
        TerminalEmulator emulator = mSession.getEmulator();
        if (emulator == null || emulator.getScreen() == null) {
            return;
        }

        int rootPid = mSession.getPid();
        if (rootPid <= 0) return;

        ProcSnapshot snap = inspectSessionProcesses(rootPid);
        if (snap == null || !snap.hasContainerShell) {
            return;
        }

        if (snap.containerShellChildren > 0 || (snap.ttyPgrp > 0 && snap.ttyPgrp != snap.containerShellPgrp)) {
            mSawChildProcess = true;
            return;
        }

        long now = System.currentTimeMillis();
        long elapsedMs = now - mCommandSentTimeMs;
        long quietMs = now - mLastTextChangeTimeMs;
        if (elapsedMs < 200L || quietMs < PROMPT_SETTLE_MS) {
            return;
        }

        if (snap.ttyPgrp > 0 && snap.ttyPgrp != snap.containerShellPgrp) {
            return;
        }

        TerminalBuffer screen = emulator.getScreen();
        int cursorRow = emulator.getCursorRow();
        int cursorCol = emulator.getCursorCol();
        if (cursorCol <= 0) {
            return;
        }

        String currentLine = getScreenRowText(emulator, cursorRow);
        if (!isPromptLine(currentLine)) {
            return;
        }

        if (mState == State.ENTERING_CONTAINER) {
            mInsideContainer = true;
            mMainHandler.removeCallbacks(mPollRunnable);
            advanceAndScheduleNext();
            return;
        }

        if (mState == State.RUNNING_IN_CONTAINER) {
            int logicalLineNow = screen.getActiveTranscriptRows() + cursorRow;
            boolean progressed = mSawChildProcess
                || mTitleEpoch > mCommandStartTitleEpoch
                || (mLogicalLineBefore >= 0 && logicalLineNow > mLogicalLineBefore)
                || mTextEpoch > mCommandStartTextEpoch;

            if (!progressed || lineStillEchoesCommand(currentLine, mLastSentCommand)) {
                return;
            }

            mMainHandler.removeCallbacks(mPollRunnable);
            advanceAndScheduleNext();
        }
    }

    private void finishSetupSequence() {
        mMainHandler.removeCallbacks(mPollRunnable);
        cleanupTempAptConfig();
        if (AntigravityCliManager.isUbuntuAgyReady()) {
            String detectedVer = detectRecentAgyVersionFromScreen();
            AntigravityCliManager.markFirstTimeSetupComplete(mAppContext, detectedVer);
            mState = State.COMPLETED;
            if (mCallback != null) {
                mCallback.onSetupCompleted();
            }
        } else {
            mState = State.FAILED;
            if (mCallback != null) {
                mCallback.onSetupFailed("Commands finished, but Antigravity CLI was not found inside Ubuntu PRoot.");
            }
        }
    }

    private void failSetup(@NonNull String reason) {
        Logger.logError(LOG_TAG, reason);
        mMainHandler.removeCallbacks(mPollRunnable);
        cleanupTempAptConfig();
        mState = State.FAILED;
        if (mCallback != null) {
            mCallback.onSetupFailed(reason);
        }
    }

    private void stopInternal() {
        mMainHandler.removeCallbacks(mPollRunnable);
        cleanupTempAptConfig();
        mState = State.IDLE;
        mInsideContainer = false;
        mSession = null;
        mSessionHandle = null;
    }

    private void cleanupTempAptConfig() {
        if (mTempAptConfigFile != null && mTempAptConfigFile.exists()) {
            //noinspection ResultOfMethodCallIgnored
            mTempAptConfigFile.delete();
        }
        mTempAptConfigFile = null;
    }

    @Nullable
    private String detectRecentAgyVersionFromScreen() {
        if (mSession == null || mSession.getEmulator() == null) return null;
        TerminalEmulator emulator = mSession.getEmulator();
        TerminalBuffer screen = emulator.getScreen();
        if (screen == null) return null;

        int cursorRow = emulator.getCursorRow();
        int topRow = Math.max(-screen.getActiveTranscriptRows(), cursorRow - 20);
        for (int row = cursorRow; row >= topRow; row--) {
            String text = getScreenRowText(emulator, row);
            if (text.isEmpty() || text.contains("agy --version")) continue;
            String ver = AntigravityCliManager.extractSemver(text);
            if (ver != null) return ver;
        }
        return null;
    }

    @NonNull
    private static String getScreenRowText(@NonNull TerminalEmulator emulator, int row) {
        try {
            String raw = emulator.getSelectedText(0, row, emulator.getColumns(), row);
            return raw != null ? raw.trim() : "";
        } catch (Throwable ignored) {
            return "";
        }
    }

    private static boolean isPromptLine(@NonNull String trimmedLine) {
        if (trimmedLine.isEmpty() || trimmedLine.length() > 96) return false;
        return SHELL_PROMPT_PATTERN.matcher(trimmedLine).matches();
    }

    private static boolean lineStillEchoesCommand(@NonNull String currentLine, @NonNull String cmd) {
        String trimmedCmd = cmd.trim();
        if (trimmedCmd.isEmpty()) return false;
        int probeLen = Math.min(trimmedCmd.length(), 16);
        String probe = trimmedCmd.substring(0, probeLen);
        return currentLine.contains(probe);
    }

    private static boolean isInteractiveContainerLoginCommand(@NonNull String cmd) {
        return PROOT_LOGIN_PATTERN.matcher(cmd).matches();
    }

    private static boolean isAgyLaunchCommand(@NonNull String cmd) {
        String t = cmd.trim();
        return "agy".equals(t) || (t.startsWith("agy ") && !t.startsWith("agy --version") && !t.startsWith("agy -v"));
    }

    private static final class ProcEntry {
        final int pid;
        final String comm;
        final char state;
        final int ppid;
        final int pgrp;
        final int tpgid;

        ProcEntry(int pid, String comm, char state, int ppid, int pgrp, int tpgid) {
            this.pid = pid;
            this.comm = comm;
            this.state = state;
            this.ppid = ppid;
            this.pgrp = pgrp;
            this.tpgid = tpgid;
        }
    }

    private static final class ProcSnapshot {
        final boolean hasContainerShell;
        final int containerShellPgrp;
        final int containerShellChildren;
        final int ttyPgrp;

        ProcSnapshot(boolean hasContainerShell, int containerShellPgrp, int containerShellChildren, int ttyPgrp) {
            this.hasContainerShell = hasContainerShell;
            this.containerShellPgrp = containerShellPgrp;
            this.containerShellChildren = containerShellChildren;
            this.ttyPgrp = ttyPgrp;
        }
    }

    @Nullable
    private static ProcSnapshot inspectSessionProcesses(int rootPid) {
        File procDir = new File("/proc");
        File[] entries = procDir.listFiles();
        if (entries == null) return null;

        Map<Integer, ProcEntry> byPid = new HashMap<>();
        Map<Integer, List<ProcEntry>> childrenMap = new HashMap<>();

        for (File entry : entries) {
            String name = entry.getName();
            if (!isAllDigits(name)) continue;
            ProcEntry pe = readProcStat(entry);
            if (pe == null) continue;
            byPid.put(pe.pid, pe);
            List<ProcEntry> list = childrenMap.get(pe.ppid);
            if (list == null) {
                list = new ArrayList<>();
                childrenMap.put(pe.ppid, list);
            }
            list.add(pe);
        }

        ProcEntry root = byPid.get(rootPid);
        if (root == null) return null;
        int ttyPgrp = root.tpgid;

        // BFS from rootPid to locate `proot` and its spawned interactive shell (`bash`/`sh`/`dash`/`zsh`).
        List<ProcEntry> queue = new ArrayList<>();
        Set<Integer> visited = new HashSet<>();
        queue.add(root);
        visited.add(root.pid);

        ProcEntry containerShell = null;
        for (int idx = 0; idx < queue.size(); idx++) {
            ProcEntry cur = queue.get(idx);
            if ("proot".equals(cur.comm)) {
                List<ProcEntry> prootKids = childrenMap.get(cur.pid);
                if (prootKids != null) {
                    for (ProcEntry kid : prootKids) {
                        if (kid.state != 'Z' && isShellComm(kid.comm)) {
                            containerShell = kid;
                            break;
                        }
                    }
                }
                if (containerShell != null) break;
            }
            List<ProcEntry> kids = childrenMap.get(cur.pid);
            if (kids != null) {
                for (ProcEntry kid : kids) {
                    if (visited.add(kid.pid)) {
                        queue.add(kid);
                    }
                }
            }
        }

        if (containerShell == null) {
            return new ProcSnapshot(false, -1, 0, ttyPgrp);
        }

        int nonZombieKids = 0;
        List<ProcEntry> shellKids = childrenMap.get(containerShell.pid);
        if (shellKids != null) {
            for (ProcEntry kid : shellKids) {
                if (kid.state != 'Z') {
                    nonZombieKids++;
                }
            }
        }

        return new ProcSnapshot(true, containerShell.pgrp, nonZombieKids, ttyPgrp);
    }

    private static boolean isShellComm(@Nullable String comm) {
        return "bash".equals(comm) || "sh".equals(comm) || "dash".equals(comm) || "zsh".equals(comm) || "fish".equals(comm);
    }

    private static boolean isAllDigits(@NonNull String s) {
        if (s.isEmpty()) return false;
        for (int i = 0; i < s.length(); i++) {
            char c = s.charAt(i);
            if (c < '0' || c > '9') return false;
        }
        return true;
    }

    @Nullable
    private static ProcEntry readProcStat(@NonNull File pidDir) {
        File statFile = new File(pidDir, "stat");
        try (BufferedReader br = new BufferedReader(
            new InputStreamReader(new FileInputStream(statFile), StandardCharsets.UTF_8))) {
            String line = br.readLine();
            if (line == null) return null;
            int openParen = line.indexOf('(');
            int closeParen = line.lastIndexOf(')');
            if (openParen <= 0 || closeParen <= openParen || closeParen + 2 >= line.length()) {
                return null;
            }
            int pid = Integer.parseInt(line.substring(0, openParen).trim());
            String comm = line.substring(openParen + 1, closeParen);
            String[] rest = line.substring(closeParen + 2).trim().split("\\s+");
            if (rest.length < 6) return null;
            char state = rest[0].charAt(0);
            int ppid = Integer.parseInt(rest[1]);
            int pgrp = Integer.parseInt(rest[2]);
            int tpgid = Integer.parseInt(rest[5]);
            return new ProcEntry(pid, comm, state, ppid, pgrp, tpgid);
        } catch (Throwable ignored) {
            return null;
        }
    }
}
