package com.termux.app.activities;

import android.os.Build;
import android.os.Bundle;
import android.widget.TextView;

import androidx.appcompat.app.AppCompatActivity;
import androidx.core.content.ContextCompat;

import com.google.android.material.button.MaterialButton;
import com.termux.R;
import com.termux.app.AntigravityCliManager;
import com.termux.shared.activity.media.AppCompatActivityUtils;
import com.termux.shared.android.PackageUtils;
import com.termux.shared.interact.ShareUtils;
import com.termux.shared.termux.TermuxConstants;
import com.termux.shared.theme.NightMode;

import java.io.File;

/**
 * Displays complete project background, third-party development disclaimer,
 * pre-configured Ubuntu PRoot + Antigravity CLI details, and runtime diagnostics.
 */
public final class InfoActivity extends AppCompatActivity {

    @Override
    protected void onCreate(Bundle savedInstanceState) {
        super.onCreate(savedInstanceState);

        AppCompatActivityUtils.setNightMode(this, NightMode.TRUE.getName(), true);
        setContentView(R.layout.activity_info);
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.LOLLIPOP) {
            getWindow().setStatusBarColor(ContextCompat.getColor(this, R.color.agy_toolbar_bg));
        }

        AppCompatActivityUtils.setToolbar(this, R.id.info_toolbar);
        AppCompatActivityUtils.setToolbarTitle(this, R.id.info_toolbar, getString(R.string.title_activity_info), 0);
        AppCompatActivityUtils.setShowBackButtonInActionBar(this, true);

        populateInfo();
    }

    @Override
    public boolean onSupportNavigateUp() {
        onBackPressed();
        return true;
    }

    private void populateInfo() {
        String appVersion = PackageUtils.getVersionNameForPackage(this);
        if (appVersion == null || appVersion.isEmpty()) appVersion = "1.0.0";
        String cachedCliVer = AntigravityCliManager.getCachedInstalledAgyVersion(this);
        String cliDisplay = cachedCliVer != null ? ("v" + cachedCliVer) : "Pending setup";

        TextView versionsBadge = findViewById(R.id.info_versions_badge);
        versionsBadge.setText("App v" + appVersion + "  •  CLI " + cliDisplay + "  •  " + AntigravityCliManager.getAgyPlatform());

        TextView thirdPartyText = findViewById(R.id.info_third_party_text);
        thirdPartyText.setText(getString(R.string.info_third_party_body));

        TextView archText = findViewById(R.id.info_architecture_text);
        archText.setText(getString(R.string.info_architecture_body));

        TextView guideText = findViewById(R.id.info_guide_text);
        guideText.setText(getString(R.string.info_guide_body));

        File rootfs = AntigravityCliManager.resolveUbuntuRootfsDir();
        String diagnostics =
            "Package ID      : " + TermuxConstants.TERMUX_PACKAGE_NAME + "\n" +
            "App Version     : " + appVersion + "\n" +
            "Antigravity CLI : " + cliDisplay + "\n" +
            "Platform Target : " + AntigravityCliManager.getAgyPlatform() + "\n" +
            "Device ABIs     : " + String.join(", ", Build.SUPPORTED_ABIS) + "\n" +
            "Android Release : Android " + Build.VERSION.RELEASE + " (API " + Build.VERSION.SDK_INT + ")\n" +
            "Termux Prefix   : " + TermuxConstants.TERMUX_PREFIX_DIR_PATH + "\n" +
            "Termux Home     : " + TermuxConstants.TERMUX_HOME_DIR_PATH + "\n" +
            "Ubuntu RootFS   : " + (rootfs != null ? rootfs.getAbsolutePath() : "Not installed yet") + "\n" +
            "Update Manifest : " + AntigravityCliManager.MANIFEST_BASE_URL + AntigravityCliManager.getAgyPlatform() + ".json\n" +
            "Install Guide   : " + AntigravityCliManager.TELEGRAPH_GUIDE_URL;

        TextView diagView = findViewById(R.id.info_diagnostics_text);
        diagView.setText(diagnostics);

        MaterialButton copyBtn = findViewById(R.id.info_copy_diagnostics_button);
        copyBtn.setOnClickListener(v ->
            ShareUtils.copyTextToClipboard(
                this,
                "Antigravity CLI Diagnostics",
                diagnostics,
                getString(R.string.msg_diagnostics_copied)));

        // Refresh CLI version live in background if Ubuntu is already ready
        new Thread(() -> {
            String liveVer = AntigravityCliManager.getInstalledAgyVersion(this, true);
            if (liveVer != null) {
                final String finalAppVer = PackageUtils.getVersionNameForPackage(this);
                runOnUiThread(() -> {
                    versionsBadge.setText(
                        "App v" + (finalAppVer != null ? finalAppVer : "1.0.0") +
                        "  •  CLI v" + liveVer +
                        "  •  " + AntigravityCliManager.getAgyPlatform());
                });
            }
        }, "agy-info-ver").start();
    }
}
