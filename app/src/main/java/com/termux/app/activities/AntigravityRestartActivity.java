package com.termux.app.activities;

import android.app.Activity;
import android.content.Intent;
import android.os.Bundle;
import android.os.Handler;
import android.os.Looper;
import android.os.Process;

import com.termux.app.TermuxActivity;

/**
 * Runs in an isolated `:restart` process to guarantee a clean cold relaunch of {@link TermuxActivity}
 * immediately after an Antigravity CLI update completes.
 */
public final class AntigravityRestartActivity extends Activity {

    public static final String EXTRA_TARGET_PID = "extra_target_pid";

    @Override
    protected void onCreate(Bundle savedInstanceState) {
        super.onCreate(savedInstanceState);

        int mainPid = getIntent().getIntExtra(EXTRA_TARGET_PID, -1);

        new Handler(Looper.getMainLooper()).postDelayed(() -> {
            if (mainPid > 0 && mainPid != Process.myPid()) {
                try {
                    Process.killProcess(mainPid);
                } catch (Throwable ignored) {}
            }

            Intent launchIntent = new Intent(this, TermuxActivity.class);
            launchIntent.addFlags(
                Intent.FLAG_ACTIVITY_NEW_TASK |
                Intent.FLAG_ACTIVITY_CLEAR_TASK |
                Intent.FLAG_ACTIVITY_CLEAR_TOP
            );
            startActivity(launchIntent);
            overridePendingTransition(0, 0);
            finish();
            Process.killProcess(Process.myPid());
            System.exit(0);
        }, 650);
    }
}
