package com.termux.app;

import android.Manifest;
import android.annotation.SuppressLint;
import android.app.AlertDialog;
import android.app.NotificationManager;
import android.content.ActivityNotFoundException;
import android.content.BroadcastReceiver;
import android.content.ComponentName;
import android.content.Context;
import android.content.Intent;
import android.content.IntentFilter;
import android.content.ServiceConnection;
import android.net.Uri;
import android.os.Build;
import android.os.Bundle;
import android.os.Environment;
import android.os.Handler;
import android.os.IBinder;
import android.os.Looper;
import android.view.ContextMenu;
import android.view.ContextMenu.ContextMenuInfo;
import android.view.Gravity;
import android.view.Menu;
import android.view.MenuItem;
import android.view.View;
import android.view.ViewGroup;
import android.view.WindowManager;
import android.widget.EditText;
import android.widget.ImageButton;
import android.widget.ListView;
import android.widget.ProgressBar;
import android.widget.RelativeLayout;
import android.widget.TextView;
import android.widget.Toast;

import com.google.android.material.button.MaterialButton;
import com.termux.R;
import com.termux.app.activities.HelpActivity;
import com.termux.app.activities.InfoActivity;
import com.termux.app.activities.SettingsActivity;
import com.termux.app.api.file.FileReceiverActivity;
import com.termux.app.terminal.TermuxActivityRootView;
import com.termux.app.terminal.TermuxTerminalSessionActivityClient;
import com.termux.app.terminal.io.TermuxTerminalExtraKeys;
import com.termux.shared.activities.ReportActivity;
import com.termux.shared.activity.ActivityUtils;
import com.termux.shared.activity.media.AppCompatActivityUtils;
import com.termux.shared.data.IntentUtils;
import com.termux.shared.android.PermissionUtils;
import com.termux.shared.data.DataUtils;
import com.termux.shared.termux.TermuxConstants;
import com.termux.shared.termux.TermuxConstants.TERMUX_APP.TERMUX_ACTIVITY;
import com.termux.shared.termux.crash.TermuxCrashUtils;
import com.termux.shared.termux.settings.preferences.TermuxAppSharedPreferences;
import com.termux.app.terminal.TermuxSessionsListViewController;
import com.termux.app.terminal.io.TerminalToolbarViewPager;
import com.termux.app.terminal.TermuxTerminalViewClient;
import com.termux.shared.termux.extrakeys.ExtraKeysView;
import com.termux.shared.termux.interact.TextInputDialogUtils;
import com.termux.shared.logger.Logger;
import com.termux.shared.notification.NotificationUtils;
import com.termux.shared.termux.TermuxUtils;
import com.termux.shared.termux.settings.properties.TermuxAppSharedProperties;
import com.termux.shared.termux.theme.TermuxThemeUtils;
import com.termux.shared.theme.NightMode;
import com.termux.shared.view.ViewUtils;
import com.termux.terminal.TerminalSession;
import com.termux.terminal.TerminalSessionClient;
import com.termux.view.TerminalView;
import com.termux.view.TerminalViewClient;

import androidx.annotation.NonNull;
import androidx.annotation.Nullable;
import androidx.appcompat.app.AppCompatActivity;
import androidx.core.app.ActivityCompat;
import androidx.drawerlayout.widget.DrawerLayout;
import androidx.viewpager.widget.ViewPager;

import java.util.Arrays;
import java.util.List;

/**
 * A terminal emulator activity.
 * <p/>
 * See
 * <ul>
 * <li>http://www.mongrel-phones.com.au/default/how_to_make_a_local_service_and_bind_to_it_in_android</li>
 * <li>https://code.google.com/p/android/issues/detail?id=6426</li>
 * </ul>
 * about memory leaks.
 */
public final class TermuxActivity extends AppCompatActivity implements ServiceConnection {

    /**
     * The connection to the {@link TermuxService}. Requested in {@link #onCreate(Bundle)} with a call to
     * {@link #bindService(Intent, ServiceConnection, int)}, and obtained and stored in
     * {@link #onServiceConnected(ComponentName, IBinder)}.
     */
    TermuxService mTermuxService;

    /**
     * The {@link TerminalView} shown in  {@link TermuxActivity} that displays the terminal.
     */
    TerminalView mTerminalView;

    /**
     *  The {@link TerminalViewClient} interface implementation to allow for communication between
     *  {@link TerminalView} and {@link TermuxActivity}.
     */
    TermuxTerminalViewClient mTermuxTerminalViewClient;

    /**
     *  The {@link TerminalSessionClient} interface implementation to allow for communication between
     *  {@link TerminalSession} and {@link TermuxActivity}.
     */
    TermuxTerminalSessionActivityClient mTermuxTerminalSessionActivityClient;

    /**
     * Termux app shared preferences manager.
     */
    private TermuxAppSharedPreferences mPreferences;

    /**
     * Termux app SharedProperties loaded from termux.properties
     */
    private TermuxAppSharedProperties mProperties;

    /**
     * The root view of the {@link TermuxActivity}.
     */
    TermuxActivityRootView mTermuxActivityRootView;

    /**
     * The space at the bottom of {@link @mTermuxActivityRootView} of the {@link TermuxActivity}.
     */
    View mTermuxActivityBottomSpaceView;

    /**
     * The terminal extra keys view.
     */
    ExtraKeysView mExtraKeysView;

    /**
     * The client for the {@link #mExtraKeysView}.
     */
    TermuxTerminalExtraKeys mTermuxTerminalExtraKeys;

    /**
     * The termux sessions list controller.
     */
    TermuxSessionsListViewController mTermuxSessionListViewController;

    /**
     * The {@link TermuxActivity} broadcast receiver for various things like terminal style configuration changes.
     */
    private final BroadcastReceiver mTermuxActivityBroadcastReceiver = new TermuxActivityBroadcastReceiver();

    /**
     * The last toast shown, used cancel current toast before showing new in {@link #showToast(String, boolean)}.
     */
    Toast mLastToast;

    /**
     * If between onResume() and onStop(). Note that only one session is in the foreground of the terminal view at the
     * time, so if the session causing a change is not in the foreground it should probably be treated as background.
     */
    private boolean mIsVisible;

    /**
     * If onResume() was called after onCreate().
     */
    private boolean mIsOnResumeAfterOnCreate = false;

    /**
     * If the first-launch notification prompt is pending and the storage prompt must
     * wait until it has been dismissed.
     */
    private boolean mWaitingForFirstLaunchNotificationPrompt = false;

    /**
     * If the first-launch notification prompt has taken window focus.
     */
    private boolean mFirstLaunchNotificationPromptShown = false;

    private final Handler mFirstLaunchPermissionsHandler = new Handler(Looper.getMainLooper());

    private final Runnable mFirstLaunchStorageFallbackRunnable = () -> {
        if (!mWaitingForFirstLaunchNotificationPrompt) return;
        mWaitingForFirstLaunchNotificationPrompt = false;
        if (!isFinishing() && !isDestroyed())
            maybeRequestStoragePermissionOnFirstLaunch();
    };

    /**
     * If activity was restarted like due to call to {@link #recreate()} after receiving
     * {@link TERMUX_ACTIVITY#ACTION_RELOAD_STYLE}, system dark night mode was changed or activity
     * was killed by android.
     */
    private boolean mIsActivityRecreated = false;

    /**
     * The {@link TermuxActivity} is in an invalid state and must not be run.
     */
    private boolean mIsInvalidState;

    private int mNavBarHeight;

    private float mTerminalToolbarDefaultHeight;


    private static final int CONTEXT_MENU_SELECT_URL_ID = 0;
    private static final int CONTEXT_MENU_SHARE_TRANSCRIPT_ID = 1;
    private static final int CONTEXT_MENU_SHARE_SELECTED_TEXT = 10;
    private static final int CONTEXT_MENU_AUTOFILL_USERNAME = 11;
    private static final int CONTEXT_MENU_AUTOFILL_PASSWORD = 2;
    private static final int CONTEXT_MENU_RESET_TERMINAL_ID = 3;
    private static final int CONTEXT_MENU_KILL_PROCESS_ID = 4;
    private static final int CONTEXT_MENU_STYLING_ID = 5;
    private static final int CONTEXT_MENU_TOGGLE_KEEP_SCREEN_ON = 6;
    private static final int CONTEXT_MENU_HELP_ID = 7;
    private static final int CONTEXT_MENU_SETTINGS_ID = 8;
    private static final int CONTEXT_MENU_REPORT_ID = 9;
    private static final int CONTEXT_MENU_INFO_ID = 12;

    private TextView mAgyVersionText;
    private TextView mAgyUpdateAvailableText;
    private MaterialButton mAgyUpdateButton;
    private View mAgyUpdateProgressContainer;
    private ProgressBar mAgyUpdateProgressBar;
    private TextView mAgyUpdateStatusText;
    private AntigravityCliManager.ManifestInfo mPendingAgyManifest;
    private boolean mIsUpdatingAgy = false;
    private boolean mIsCheckingAgy = false;
    private long mLastAgyManifestCheckMs = 0L;

    private static final String ARG_TERMINAL_TOOLBAR_TEXT_INPUT = "terminal_toolbar_text_input";
    private static final String ARG_ACTIVITY_RECREATED = "activity_recreated";

    private static final String LOG_TAG = "TermuxActivity";

    /** Request code for the first-launch notification permission prompt. */
    private static final int REQUEST_GRANT_NOTIFICATIONS_PERMISSION = 1001;

    @Override
    public void onCreate(Bundle savedInstanceState) {
        Logger.logDebug(LOG_TAG, "onCreate");
        mIsOnResumeAfterOnCreate = true;

        if (savedInstanceState != null)
            mIsActivityRecreated = savedInstanceState.getBoolean(ARG_ACTIVITY_RECREATED, false);

        // Delete ReportInfo serialized object files from cache older than 14 days
        ReportActivity.deleteReportInfoFilesOlderThanXDays(this, 14, false);

        // Load Termux app SharedProperties from disk
        mProperties = TermuxAppSharedProperties.getProperties();
        reloadProperties();

        setActivityTheme();

        super.onCreate(savedInstanceState);

        setContentView(R.layout.activity_termux);

        // Load termux shared preferences
        // This will also fail if TermuxConstants.TERMUX_PACKAGE_NAME does not equal applicationId
        mPreferences = TermuxAppSharedPreferences.build(this, true);
        if (mPreferences == null) {
            // An AlertDialog should have shown to kill the app, so we don't continue running activity code
            mIsInvalidState = true;
            return;
        }

        setMargins();

        mTermuxActivityRootView = findViewById(R.id.activity_termux_root_view);
        mTermuxActivityRootView.setActivity(this);
        mTermuxActivityBottomSpaceView = findViewById(R.id.activity_termux_bottom_space_view);
        mTermuxActivityRootView.setOnApplyWindowInsetsListener(new TermuxActivityRootView.WindowInsetsListener());

        View content = findViewById(android.R.id.content);
        content.setOnApplyWindowInsetsListener((v, insets) -> {
            mNavBarHeight = insets.getSystemWindowInsetBottom();
            return insets;
        });

        if (mProperties.isUsingFullScreen()) {
            getWindow().addFlags(WindowManager.LayoutParams.FLAG_FULLSCREEN);
        }

        setTermuxTerminalViewAndClients();

        setTerminalToolbarView(savedInstanceState);

        setSettingsButtonView();

        setInfoButtonView();

        setStoragePermissionButtonView();

        setAgyDrawerUpdaterViews();

        setNewSessionButtonView();

        setToggleKeyboardView();

        registerForContextMenu(mTerminalView);

        FileReceiverActivity.updateFileReceiverActivityComponentsState(this);

        try {
            // Start the {@link TermuxService} and make it run regardless of who is bound to it
            Intent serviceIntent = new Intent(this, TermuxService.class);
            startService(serviceIntent);

            // Attempt to bind to the service, this will call the {@link #onServiceConnected(ComponentName, IBinder)}
            // callback if it succeeds.
            if (!bindService(serviceIntent, this, 0))
                throw new RuntimeException("bindService() failed");
        } catch (Exception e) {
            Logger.logStackTraceWithMessage(LOG_TAG,"TermuxActivity failed to start TermuxService", e);
            Logger.showToast(this,
                getString(e.getMessage() != null && e.getMessage().contains("app is in background") ?
                    R.string.error_termux_service_start_failed_bg : R.string.error_termux_service_start_failed_general),
                true);
            mIsInvalidState = true;
            return;
        }

        // Send the {@link TermuxConstants#BROADCAST_TERMUX_OPENED} broadcast to notify apps that Termux
        // app has been opened.
        TermuxUtils.sendTermuxOpenedBroadcast(this);
    }

    @Override
    public void onStart() {
        super.onStart();

        Logger.logDebug(LOG_TAG, "onStart");

        if (mIsInvalidState) return;

        mIsVisible = true;

        if (mTermuxTerminalSessionActivityClient != null)
            mTermuxTerminalSessionActivityClient.onStart();

        if (mTermuxTerminalViewClient != null)
            mTermuxTerminalViewClient.onStart();

        if (mPreferences.isTerminalMarginAdjustmentEnabled())
            addTermuxActivityRootViewGlobalLayoutListener();

        registerTermuxActivityBroadcastReceiver();
    }

    @Override
    public void onResume() {
        super.onResume();

        Logger.logVerbose(LOG_TAG, "onResume");

        if (mIsInvalidState) return;

        if (mTermuxTerminalSessionActivityClient != null)
            mTermuxTerminalSessionActivityClient.onResume();

        if (mTermuxTerminalViewClient != null)
            mTermuxTerminalViewClient.onResume();

        // Check if a crash happened on last run of the app or if a plugin crashed and show a
        // notification with the crash details if it did
        TermuxCrashUtils.notifyAppCrashFromCrashLogFile(this, LOG_TAG);

        if (mIsOnResumeAfterOnCreate) {
            if (!maybeRequestNotificationPermissionOnFirstLaunch()) {
                maybeRequestStoragePermissionOnFirstLaunch();
            }
        } else {
            maybeRequestStoragePermissionOnFirstLaunch();
        }
        updateStoragePermissionStatus();

        mIsOnResumeAfterOnCreate = false;
    }

    @Override
    public void onWindowFocusChanged(boolean hasFocus) {
        super.onWindowFocusChanged(hasFocus);

        if (!mWaitingForFirstLaunchNotificationPrompt) return;

        if (!hasFocus) {
            mFirstLaunchNotificationPromptShown = true;
            mFirstLaunchPermissionsHandler.removeCallbacks(mFirstLaunchStorageFallbackRunnable);
        } else if (mFirstLaunchNotificationPromptShown) {
            // The notification prompt has been dismissed; the native storage prompt
            // can now be shown.
            mWaitingForFirstLaunchNotificationPrompt = false;
            maybeRequestStoragePermissionOnFirstLaunch();
        }
    }

    @Override
    protected void onStop() {
        super.onStop();

        Logger.logDebug(LOG_TAG, "onStop");

        if (mIsInvalidState) return;

        mIsVisible = false;

        if (mTermuxTerminalSessionActivityClient != null)
            mTermuxTerminalSessionActivityClient.onStop();

        if (mTermuxTerminalViewClient != null)
            mTermuxTerminalViewClient.onStop();

        removeTermuxActivityRootViewGlobalLayoutListener();

        unregisterTermuxActivityBroadcastReceiver();
        getDrawer().closeDrawers();
    }

    @Override
    public void onDestroy() {
        super.onDestroy();

        Logger.logDebug(LOG_TAG, "onDestroy");

        if (mIsInvalidState) return;

        if (mTermuxService != null) {
            // Do not leave service and session clients with references to activity.
            mTermuxService.unsetTermuxTerminalSessionClient();
            mTermuxService = null;
        }

        try {
            unbindService(this);
        } catch (Exception e) {
            // ignore.
        }
    }

    @Override
    public void onSaveInstanceState(@NonNull Bundle savedInstanceState) {
        Logger.logVerbose(LOG_TAG, "onSaveInstanceState");

        super.onSaveInstanceState(savedInstanceState);
        saveTerminalToolbarTextInput(savedInstanceState);
        savedInstanceState.putBoolean(ARG_ACTIVITY_RECREATED, true);
    }





    /**
     * Part of the {@link ServiceConnection} interface. The service is bound with
     * {@link #bindService(Intent, ServiceConnection, int)} in {@link #onCreate(Bundle)} which will cause a call to this
     * callback method.
     */
    @Override
    public void onServiceConnected(ComponentName componentName, IBinder service) {
        Logger.logDebug(LOG_TAG, "onServiceConnected");

        mTermuxService = ((TermuxService.LocalBinder) service).service;

        setTermuxSessionsListView();

        final Intent intent = getIntent();
        setIntent(null);

        if (mTermuxService.isTermuxSessionsEmpty()) {
            if (mIsVisible) {
                try {
                    boolean launchFailsafe = false;
                    boolean launchShellOnly = false;
                    if (intent != null && intent.getExtras() != null) {
                        launchFailsafe = intent.getExtras().getBoolean(TERMUX_ACTIVITY.EXTRA_FAILSAFE_SESSION, false);
                        launchShellOnly = intent.getExtras().getBoolean(TermuxConstants.TERMUX_PACKAGE_NAME + ".app.shell_session", false);
                    }

                    if (launchFailsafe) {
                        mTermuxTerminalSessionActivityClient.addNewSession(true, null);
                    } else if (AntigravityCliManager.repairSetupStateIfNeeded(TermuxActivity.this)) {
                        if (launchShellOnly) {
                            mTermuxTerminalSessionActivityClient.addNewSession(false, null);
                        } else {
                            mTermuxTerminalSessionActivityClient.addAntigravitySession(false);
                        }
                        setupStorageSymlinksIfAlreadyPermitted();
                        refreshAgyStatusInDrawer(true);
                    } else {
                        AntigravityCliManager.cleanupIncompleteUbuntuContainerIfUnfinished();
                        TermuxInstaller.setupBootstrapIfNeeded(TermuxActivity.this, () -> {
                            startBuiltinCommandsSetup();
                            refreshAgyStatusInDrawer(false);
                        });
                    }
                } catch (WindowManager.BadTokenException e) {
                    // Activity finished - ignore.
                }
            } else {
                // The service connected while not in foreground - just bail out.
                finishActivityIfNotFinishing();
            }
        } else {
            // If termux was started from launcher "New session" shortcut and activity is recreated,
            // then the original intent will be re-delivered, resulting in a new session being re-added
            // each time.
            if (!mIsActivityRecreated && intent != null && Intent.ACTION_RUN.equals(intent.getAction())) {
                // Android 7.1 app shortcut from res/xml/shortcuts.xml.
                boolean isFailSafe = intent.getBooleanExtra(TERMUX_ACTIVITY.EXTRA_FAILSAFE_SESSION, false);
                mTermuxTerminalSessionActivityClient.addNewSession(isFailSafe, null);
            } else {
                mTermuxTerminalSessionActivityClient.setCurrentSession(mTermuxTerminalSessionActivityClient.getCurrentStoredSessionOrLast());
            }
            if (AntigravityCommandsRunner.getInstance().isActive()) {
                TerminalSession current = getCurrentSession();
                if (current != null) {
                    AntigravityCommandsRunner.getInstance().rebindSession(current);
                }
                AntigravityCommandsRunner.getInstance().setCallback(createCommandsSetupCallback());
            }
            refreshAgyStatusInDrawer(false);
        }

        // Update the {@link TerminalSession} and {@link TerminalEmulator} clients.
        mTermuxService.setTermuxTerminalSessionClient(mTermuxTerminalSessionActivityClient);
    }

    @Override
    public void onServiceDisconnected(ComponentName name) {
        Logger.logDebug(LOG_TAG, "onServiceDisconnected");

        // Respect being stopped from the {@link TermuxService} notification action.
        finishActivityIfNotFinishing();
    }






    private void reloadProperties() {
        mProperties.loadTermuxPropertiesFromDisk();

        if (mTermuxTerminalViewClient != null)
            mTermuxTerminalViewClient.onReloadProperties();
    }



    private void setActivityTheme() {
        // Update NightMode.APP_NIGHT_MODE
        TermuxThemeUtils.setAppNightMode(mProperties.getNightMode());

        // Set activity night mode. If NightMode.SYSTEM is set, then android will automatically
        // trigger recreation of activity when uiMode/dark mode configuration is changed so that
        // day or night theme takes affect.
        AppCompatActivityUtils.setNightMode(this, NightMode.getAppNightMode().getName(), true);
    }

    private void setMargins() {
        RelativeLayout relativeLayout = findViewById(R.id.activity_termux_root_relative_layout);
        int marginHorizontal = mProperties.getTerminalMarginHorizontal();
        int marginVertical = mProperties.getTerminalMarginVertical();
        ViewUtils.setLayoutMarginsInDp(relativeLayout, marginHorizontal, marginVertical, marginHorizontal, marginVertical);
    }



    public void addTermuxActivityRootViewGlobalLayoutListener() {
        getTermuxActivityRootView().getViewTreeObserver().addOnGlobalLayoutListener(getTermuxActivityRootView());
    }

    public void removeTermuxActivityRootViewGlobalLayoutListener() {
        if (getTermuxActivityRootView() != null)
            getTermuxActivityRootView().getViewTreeObserver().removeOnGlobalLayoutListener(getTermuxActivityRootView());
    }



    private void setTermuxTerminalViewAndClients() {
        // Set termux terminal view and session clients
        mTermuxTerminalSessionActivityClient = new TermuxTerminalSessionActivityClient(this);
        mTermuxTerminalViewClient = new TermuxTerminalViewClient(this, mTermuxTerminalSessionActivityClient);

        // Set termux terminal view
        mTerminalView = findViewById(R.id.terminal_view);
        mTerminalView.setTerminalViewClient(mTermuxTerminalViewClient);

        if (mTermuxTerminalViewClient != null)
            mTermuxTerminalViewClient.onCreate();

        if (mTermuxTerminalSessionActivityClient != null)
            mTermuxTerminalSessionActivityClient.onCreate();
    }

    private void setTermuxSessionsListView() {
        ListView termuxSessionsListView = findViewById(R.id.terminal_sessions_list);
        mTermuxSessionListViewController = new TermuxSessionsListViewController(this, mTermuxService.getTermuxSessions());
        termuxSessionsListView.setAdapter(mTermuxSessionListViewController);
        termuxSessionsListView.setOnItemClickListener(mTermuxSessionListViewController);
        termuxSessionsListView.setOnItemLongClickListener(mTermuxSessionListViewController);
    }



    private void setTerminalToolbarView(Bundle savedInstanceState) {
        mTermuxTerminalExtraKeys = new TermuxTerminalExtraKeys(this, mTerminalView,
            mTermuxTerminalViewClient, mTermuxTerminalSessionActivityClient);

        final ViewPager terminalToolbarViewPager = getTerminalToolbarViewPager();
        if (mPreferences.shouldShowTerminalToolbar()) terminalToolbarViewPager.setVisibility(View.VISIBLE);

        ViewGroup.LayoutParams layoutParams = terminalToolbarViewPager.getLayoutParams();
        mTerminalToolbarDefaultHeight = layoutParams.height;

        setTerminalToolbarHeight();

        String savedTextInput = null;
        if (savedInstanceState != null)
            savedTextInput = savedInstanceState.getString(ARG_TERMINAL_TOOLBAR_TEXT_INPUT);

        terminalToolbarViewPager.setAdapter(new TerminalToolbarViewPager.PageAdapter(this, savedTextInput));
        terminalToolbarViewPager.addOnPageChangeListener(new TerminalToolbarViewPager.OnPageChangeListener(this, terminalToolbarViewPager));
    }

    private void setTerminalToolbarHeight() {
        final ViewPager terminalToolbarViewPager = getTerminalToolbarViewPager();
        if (terminalToolbarViewPager == null) return;

        ViewGroup.LayoutParams layoutParams = terminalToolbarViewPager.getLayoutParams();
        layoutParams.height = Math.round(mTerminalToolbarDefaultHeight *
            (mTermuxTerminalExtraKeys.getExtraKeysInfo() == null ? 0 : mTermuxTerminalExtraKeys.getExtraKeysInfo().getMatrix().length) *
            mProperties.getTerminalToolbarHeightScaleFactor());
        terminalToolbarViewPager.setLayoutParams(layoutParams);
    }

    public void toggleTerminalToolbar() {
        final ViewPager terminalToolbarViewPager = getTerminalToolbarViewPager();
        if (terminalToolbarViewPager == null) return;

        final boolean showNow = mPreferences.toogleShowTerminalToolbar();
        Logger.showToast(this, (showNow ? getString(R.string.msg_enabling_terminal_toolbar) : getString(R.string.msg_disabling_terminal_toolbar)), true);
        terminalToolbarViewPager.setVisibility(showNow ? View.VISIBLE : View.GONE);
        if (showNow && isTerminalToolbarTextInputViewSelected()) {
            // Focus the text input view if just revealed.
            findViewById(R.id.terminal_toolbar_text_input).requestFocus();
        }
    }

    private void saveTerminalToolbarTextInput(Bundle savedInstanceState) {
        if (savedInstanceState == null) return;

        final EditText textInputView = findViewById(R.id.terminal_toolbar_text_input);
        if (textInputView != null) {
            String textInput = textInputView.getText().toString();
            if (!textInput.isEmpty()) savedInstanceState.putString(ARG_TERMINAL_TOOLBAR_TEXT_INPUT, textInput);
        }
    }



    private void setSettingsButtonView() {
        ImageButton settingsButton = findViewById(R.id.settings_button);
        settingsButton.setOnClickListener(v -> {
            ActivityUtils.startActivity(this, new Intent(this, SettingsActivity.class));
        });
    }

    private void setInfoButtonView() {
        ImageButton infoButton = findViewById(R.id.info_button);
        if (infoButton != null) {
            infoButton.setOnClickListener(v -> {
                getDrawer().closeDrawers();
                ActivityUtils.startActivity(this, new Intent(this, InfoActivity.class));
            });
        }
    }

    private void setStoragePermissionButtonView() {
        View storagePermissionButton = findViewById(R.id.storage_permission_button);
        if (storagePermissionButton != null) {
            storagePermissionButton.setOnClickListener(v -> {
                getDrawer().closeDrawers();
                requestStoragePermission(false);
            });
        }
    }

    private void setAgyDrawerUpdaterViews() {
        mAgyVersionText = findViewById(R.id.agy_version_text);
        mAgyUpdateAvailableText = findViewById(R.id.agy_update_available_text);
        mAgyUpdateButton = findViewById(R.id.agy_update_button);
        mAgyUpdateProgressContainer = findViewById(R.id.agy_update_progress_container);
        mAgyUpdateProgressBar = findViewById(R.id.agy_update_progress_bar);
        mAgyUpdateStatusText = findViewById(R.id.agy_update_status_text);

        if (mAgyUpdateButton != null) {
            mAgyUpdateButton.setOnClickListener(v -> startAgyUpdate());
        }

        DrawerLayout drawerLayout = getDrawer();
        if (drawerLayout != null) {
            drawerLayout.addDrawerListener(new DrawerLayout.SimpleDrawerListener() {
                @Override
                public void onDrawerOpened(@NonNull View drawerView) {
                    boolean forceManifestRefresh =
                        mPendingAgyManifest == null ||
                        (System.currentTimeMillis() - mLastAgyManifestCheckMs) > 30_000L;
                    refreshAgyStatusInDrawer(forceManifestRefresh);
                }
            });
        }

        String cached = AntigravityCliManager.getCachedInstalledAgyVersion(this);
        if (mAgyVersionText != null && cached != null) {
            mAgyVersionText.setText(getString(R.string.agy_version_format, cached));
        }
    }

    private void refreshAgyStatusInDrawer(boolean fetchRemoteManifest) {
        if (mIsUpdatingAgy || mIsCheckingAgy) return;
        mIsCheckingAgy = true;

        new Thread(() -> {
            try {
                if (!AntigravityCliManager.isUbuntuAgyReady()) {
                    return;
                }

                String installedVersion = AntigravityCliManager.getInstalledAgyVersion(this, false);
                AntigravityCliManager.ManifestInfo manifest = AntigravityCliManager.getCachedLatestManifest(this);

                if (fetchRemoteManifest || manifest == null) {
                    try {
                        manifest = AntigravityCliManager.checkLatestManifest(this);
                        mLastAgyManifestCheckMs = System.currentTimeMillis();
                    } catch (Throwable e) {
                        Logger.logWarn(LOG_TAG, "Manifest check failed: " + e.getMessage());
                    }
                }

                final String finalInstalled = installedVersion;
                final AntigravityCliManager.ManifestInfo finalManifest = manifest;

                runOnUiThread(() -> {
                    if (isFinishing() || mIsUpdatingAgy) return;

                    if (mAgyVersionText != null) {
                        if (finalInstalled != null && !finalInstalled.isEmpty()) {
                            mAgyVersionText.setText(getString(R.string.agy_version_format, finalInstalled));
                        } else {
                            mAgyVersionText.setText(R.string.agy_version_checking);
                        }
                    }

                    boolean updateAvailable = finalManifest != null &&
                        AntigravityCliManager.isNewerVersion(finalManifest.version, finalInstalled);

                    if (updateAvailable) {
                        mPendingAgyManifest = finalManifest;
                        if (mAgyUpdateAvailableText != null) {
                            mAgyUpdateAvailableText.setText(
                                getString(R.string.agy_update_available_format, finalManifest.version));
                            mAgyUpdateAvailableText.setVisibility(View.VISIBLE);
                        }
                        if (mAgyUpdateButton != null) {
                            mAgyUpdateButton.setEnabled(true);
                            mAgyUpdateButton.setVisibility(View.VISIBLE);
                        }
                    } else {
                        mPendingAgyManifest = null;
                        if (mAgyUpdateAvailableText != null) {
                            mAgyUpdateAvailableText.setVisibility(View.GONE);
                        }
                        if (mAgyUpdateButton != null) {
                            mAgyUpdateButton.setVisibility(View.GONE);
                        }
                    }
                });
            } finally {
                mIsCheckingAgy = false;
            }
        }, "agy-drawer-status").start();
    }

    private void startAgyUpdate() {
        if (mIsUpdatingAgy || mPendingAgyManifest == null) return;
        mIsUpdatingAgy = true;

        final AntigravityCliManager.ManifestInfo targetManifest = mPendingAgyManifest;

        if (mAgyUpdateButton != null) {
            mAgyUpdateButton.setEnabled(false);
            mAgyUpdateButton.setVisibility(View.GONE);
        }
        if (mAgyUpdateProgressContainer != null) {
            mAgyUpdateProgressContainer.setVisibility(View.VISIBLE);
        }
        if (mAgyUpdateProgressBar != null) {
            mAgyUpdateProgressBar.setIndeterminate(false);
            mAgyUpdateProgressBar.setProgress(0);
        }
        if (mAgyUpdateStatusText != null) {
            mAgyUpdateStatusText.setText(getString(R.string.agy_updating_downloading, targetManifest.version));
        }

        AntigravityCliManager.downloadAndInstallUpdate(this, targetManifest, new AntigravityCliManager.UpdateListener() {
            @Override
            public void onProgress(@NonNull String statusText, int percent) {
                if (mAgyUpdateProgressBar != null) {
                    mAgyUpdateProgressBar.setProgress(Math.max(0, Math.min(100, percent)));
                }
                if (mAgyUpdateStatusText != null) {
                    mAgyUpdateStatusText.setText(statusText);
                }
            }

            @Override
            public void onSuccess(@NonNull String newVersion) {
                if (mAgyVersionText != null) {
                    mAgyVersionText.setText(getString(R.string.agy_version_format, newVersion));
                }
                if (mAgyUpdateAvailableText != null) {
                    mAgyUpdateAvailableText.setVisibility(View.GONE);
                }
                if (mAgyUpdateStatusText != null) {
                    mAgyUpdateStatusText.setText(R.string.agy_updating_restarting);
                }
                if (mAgyUpdateProgressBar != null) {
                    mAgyUpdateProgressBar.setProgress(100);
                }
                Toast.makeText(TermuxActivity.this, R.string.agy_updating_restarting, Toast.LENGTH_SHORT).show();
                new Handler(Looper.getMainLooper()).postDelayed(() ->
                    AntigravityCliManager.restartWholeApp(TermuxActivity.this), 300);
            }

            @Override
            public void onError(@NonNull String errorMessage) {
                mIsUpdatingAgy = false;
                if (mAgyUpdateProgressContainer != null) {
                    mAgyUpdateProgressContainer.setVisibility(View.GONE);
                }
                if (mPendingAgyManifest != null && mAgyUpdateButton != null) {
                    mAgyUpdateButton.setEnabled(true);
                    mAgyUpdateButton.setVisibility(View.VISIBLE);
                }
                Toast.makeText(
                    TermuxActivity.this,
                    getString(R.string.agy_update_failed, errorMessage),
                    Toast.LENGTH_LONG
                ).show();
            }
        });
    }

    private AntigravityCommandsRunner.SetupCallback createCommandsSetupCallback() {
        return new AntigravityCommandsRunner.SetupCallback() {
            @Override
            public void onSetupCompleted() {
                runOnUiThread(() -> {
                    if (!isFinishing()) {
                        refreshAgyStatusInDrawer(true);
                    }
                });
            }

            @Override
            public void onSetupFailed(@NonNull String reason) {
                runOnUiThread(() -> {
                    if (!isFinishing()) {
                        Toast.makeText(
                            TermuxActivity.this,
                            getString(R.string.commands_setup_failed_toast, reason),
                            Toast.LENGTH_LONG
                        ).show();
                    }
                });
            }
        };
    }

    private boolean hasStorageAccess() {
        return PermissionUtils.checkStoragePermission(this, PermissionUtils.isLegacyExternalStoragePossible(this)) ||
            (Build.VERSION.SDK_INT >= Build.VERSION_CODES.R && Environment.isExternalStorageManager());
    }

    private void setupStorageSymlinksIfAlreadyPermitted() {
        if (hasStorageAccess() && !TermuxConstants.TERMUX_STORAGE_HOME_DIR.exists()) {
            TermuxInstaller.setupStorageSymlinks(this);
        }
    }

    /**
     * Requests POST_NOTIFICATIONS on Android 13+ so the storage prompt can follow it.
     *
     * @return {@code true} if the notification prompt was launched, meaning the storage
     *         request must wait for the permission result or the next resume.
     */
    private boolean maybeRequestNotificationPermissionOnFirstLaunch() {
        if (mIsInvalidState || Build.VERSION.SDK_INT < Build.VERSION_CODES.TIRAMISU) return false;
        if (AntigravityCliManager.wasNotificationPermissionPrompted(this)) return false;

        // Mark before launching the system UI so an activity recreation cannot prompt twice.
        AntigravityCliManager.markNotificationPermissionPrompted(this);

        mWaitingForFirstLaunchNotificationPrompt = true;
        mFirstLaunchNotificationPromptShown = false;

        // Creating the channel while the activity is in the foreground makes Android 13+
        // show its native notification permission prompt for apps targeting < 33.
        NotificationUtils.setupNotificationChannel(this,
            TermuxConstants.TERMUX_APP_NOTIFICATION_CHANNEL_ID,
            TermuxConstants.TERMUX_APP_NOTIFICATION_CHANNEL_NAME,
            NotificationManager.IMPORTANCE_LOW);

        ActivityCompat.requestPermissions(this,
            new String[]{Manifest.permission.POST_NOTIFICATIONS},
            REQUEST_GRANT_NOTIFICATIONS_PERMISSION);

        // Fallback for when the framework reports the legacy notification permission as
        // already granted and no prompt is shown.
        mFirstLaunchPermissionsHandler.postDelayed(mFirstLaunchStorageFallbackRunnable, 1500);
        return true;
    }

    private void maybeRequestStoragePermissionOnFirstLaunch() {
        if (mIsInvalidState || hasStorageAccess()) return;
        if (AntigravityCliManager.wasStoragePermissionPrompted(this)) return;

        // Mark before launching the system UI so an activity recreation cannot prompt twice.
        AntigravityCliManager.markStoragePermissionPrompted(this);
        requestStoragePermission(false);
    }

    private void updateStoragePermissionStatus() {
        TextView statusView = findViewById(R.id.storage_permission_status);
        if (statusView == null) return;
        statusView.setText(hasStorageAccess()
            ? R.string.storage_permission_summary_granted
            : R.string.storage_permission_summary_not_granted);
    }

    private void startBuiltinCommandsSetup() {
        if (isFinishing() || mTermuxService == null || !mTermuxService.isTermuxSessionsEmpty()) {
            return;
        }

        setupStorageSymlinksIfAlreadyPermitted();
        try {
            List<String> commands = AntigravityCliManager.readBuiltinSetupCommands(this);
            if (commands.isEmpty()) {
                Logger.logError(LOG_TAG, "Built-in setup commands resource is empty");
                mTermuxTerminalSessionActivityClient.addNewSession(false, null);
                return;
            }
            mTermuxTerminalSessionActivityClient.addCommandsSetupSession(commands, createCommandsSetupCallback());
        } catch (Exception e) {
            Logger.logStackTraceWithMessage(LOG_TAG, "Failed reading built-in setup commands", e);
            Toast.makeText(
                this,
                getString(R.string.commands_setup_failed_toast, String.valueOf(e.getMessage())),
                Toast.LENGTH_LONG
            ).show();
            mTermuxTerminalSessionActivityClient.addNewSession(false, null);
        }
    }

    private void setNewSessionButtonView() {
        View newSessionButton = findViewById(R.id.new_session_button);
        newSessionButton.setOnClickListener(v -> mTermuxTerminalSessionActivityClient.addNewSession(false, null));
        newSessionButton.setOnLongClickListener(v -> {
            TextInputDialogUtils.textInput(TermuxActivity.this, R.string.title_create_named_session, null,
                R.string.action_create_named_session_confirm, text -> mTermuxTerminalSessionActivityClient.addNewSession(false, text),
                R.string.action_new_session_failsafe, text -> mTermuxTerminalSessionActivityClient.addNewSession(true, text),
                -1, null, null);
            return true;
        });
    }

    private void setToggleKeyboardView() {
        findViewById(R.id.toggle_keyboard_button).setOnClickListener(v -> {
            mTermuxTerminalViewClient.onToggleSoftKeyboardRequest();
            getDrawer().closeDrawers();
        });

        findViewById(R.id.toggle_keyboard_button).setOnLongClickListener(v -> {
            toggleTerminalToolbar();
            return true;
        });
    }





    @SuppressLint("RtlHardcoded")
    @Override
    public void onBackPressed() {
        if (getDrawer().isDrawerOpen(Gravity.LEFT)) {
            getDrawer().closeDrawers();
        } else {
            finishActivityIfNotFinishing();
        }
    }

    public void finishActivityIfNotFinishing() {
        // prevent duplicate calls to finish() if called from multiple places
        if (!TermuxActivity.this.isFinishing()) {
            finish();
        }
    }

    /** Show a toast and dismiss the last one if still visible. */
    public void showToast(String text, boolean longDuration) {
        if (text == null || text.isEmpty()) return;
        if (mLastToast != null) mLastToast.cancel();
        mLastToast = Toast.makeText(TermuxActivity.this, text, longDuration ? Toast.LENGTH_LONG : Toast.LENGTH_SHORT);
        mLastToast.setGravity(Gravity.TOP, 0, 0);
        mLastToast.show();
    }



    @Override
    public void onCreateContextMenu(ContextMenu menu, View v, ContextMenuInfo menuInfo) {
        TerminalSession currentSession = getCurrentSession();
        if (currentSession == null) return;

        boolean autoFillEnabled = mTerminalView.isAutoFillEnabled();

        menu.add(Menu.NONE, CONTEXT_MENU_SELECT_URL_ID, Menu.NONE, R.string.action_select_url);
        menu.add(Menu.NONE, CONTEXT_MENU_SHARE_TRANSCRIPT_ID, Menu.NONE, R.string.action_share_transcript);
        if (!DataUtils.isNullOrEmpty(mTerminalView.getStoredSelectedText()))
            menu.add(Menu.NONE, CONTEXT_MENU_SHARE_SELECTED_TEXT, Menu.NONE, R.string.action_share_selected_text);
        if (autoFillEnabled)
            menu.add(Menu.NONE, CONTEXT_MENU_AUTOFILL_USERNAME, Menu.NONE, R.string.action_autofill_username);
        if (autoFillEnabled)
            menu.add(Menu.NONE, CONTEXT_MENU_AUTOFILL_PASSWORD, Menu.NONE, R.string.action_autofill_password);
        menu.add(Menu.NONE, CONTEXT_MENU_RESET_TERMINAL_ID, Menu.NONE, R.string.action_reset_terminal);
        menu.add(Menu.NONE, CONTEXT_MENU_KILL_PROCESS_ID, Menu.NONE, getResources().getString(R.string.action_kill_process, getCurrentSession().getPid())).setEnabled(currentSession.isRunning());
        menu.add(Menu.NONE, CONTEXT_MENU_STYLING_ID, Menu.NONE, R.string.action_style_terminal);
        menu.add(Menu.NONE, CONTEXT_MENU_TOGGLE_KEEP_SCREEN_ON, Menu.NONE, R.string.action_toggle_keep_screen_on).setCheckable(true).setChecked(mPreferences.shouldKeepScreenOn());
        menu.add(Menu.NONE, CONTEXT_MENU_HELP_ID, Menu.NONE, R.string.action_open_help);
        menu.add(Menu.NONE, CONTEXT_MENU_INFO_ID, Menu.NONE, R.string.action_open_info);
        menu.add(Menu.NONE, CONTEXT_MENU_SETTINGS_ID, Menu.NONE, R.string.action_open_settings);
        menu.add(Menu.NONE, CONTEXT_MENU_REPORT_ID, Menu.NONE, R.string.action_report_issue);
    }

    /** Hook system menu to show context menu instead. */
    @Override
    public boolean onCreateOptionsMenu(Menu menu) {
        mTerminalView.showContextMenu();
        return false;
    }

    @Override
    public boolean onContextItemSelected(MenuItem item) {
        TerminalSession session = getCurrentSession();

        switch (item.getItemId()) {
            case CONTEXT_MENU_SELECT_URL_ID:
                mTermuxTerminalViewClient.showUrlSelection();
                return true;
            case CONTEXT_MENU_SHARE_TRANSCRIPT_ID:
                mTermuxTerminalViewClient.shareSessionTranscript();
                return true;
            case CONTEXT_MENU_SHARE_SELECTED_TEXT:
                mTermuxTerminalViewClient.shareSelectedText();
                return true;
            case CONTEXT_MENU_AUTOFILL_USERNAME:
                mTerminalView.requestAutoFillUsername();
                return true;
            case CONTEXT_MENU_AUTOFILL_PASSWORD:
                mTerminalView.requestAutoFillPassword();
                return true;
            case CONTEXT_MENU_RESET_TERMINAL_ID:
                onResetTerminalSession(session);
                return true;
            case CONTEXT_MENU_KILL_PROCESS_ID:
                showKillSessionDialog(session);
                return true;
            case CONTEXT_MENU_STYLING_ID:
                showStylingDialog();
                return true;
            case CONTEXT_MENU_TOGGLE_KEEP_SCREEN_ON:
                toggleKeepScreenOn();
                return true;
            case CONTEXT_MENU_HELP_ID:
                ActivityUtils.startActivity(this, new Intent(this, HelpActivity.class));
                return true;
            case CONTEXT_MENU_INFO_ID:
                ActivityUtils.startActivity(this, new Intent(this, InfoActivity.class));
                return true;
            case CONTEXT_MENU_SETTINGS_ID:
                ActivityUtils.startActivity(this, new Intent(this, SettingsActivity.class));
                return true;
            case CONTEXT_MENU_REPORT_ID:
                mTermuxTerminalViewClient.reportIssueFromTranscript();
                return true;
            default:
                return super.onContextItemSelected(item);
        }
    }

    @Override
    public void onContextMenuClosed(Menu menu) {
        super.onContextMenuClosed(menu);
        // onContextMenuClosed() is triggered twice if back button is pressed to dismiss instead of tap for some reason
        mTerminalView.onContextMenuClosed(menu);
    }

    private void showKillSessionDialog(TerminalSession session) {
        if (session == null) return;

        final AlertDialog.Builder b = new AlertDialog.Builder(this);
        b.setIcon(android.R.drawable.ic_dialog_alert);
        b.setMessage(R.string.title_confirm_kill_process);
        b.setPositiveButton(android.R.string.yes, (dialog, id) -> {
            dialog.dismiss();
            session.finishIfRunning();
        });
        b.setNegativeButton(android.R.string.no, null);
        b.show();
    }

    private void onResetTerminalSession(TerminalSession session) {
        if (session != null) {
            session.reset();
            showToast(getResources().getString(R.string.msg_terminal_reset), true);

            if (mTermuxTerminalSessionActivityClient != null)
                mTermuxTerminalSessionActivityClient.onResetTerminalSession();
        }
    }

    private void showStylingDialog() {
        Intent stylingIntent = new Intent();
        stylingIntent.setClassName(TermuxConstants.TERMUX_STYLING_PACKAGE_NAME, TermuxConstants.TERMUX_STYLING_APP.TERMUX_STYLING_ACTIVITY_NAME);
        try {
            startActivity(stylingIntent);
        } catch (ActivityNotFoundException | IllegalArgumentException e) {
            // The startActivity() call is not documented to throw IllegalArgumentException.
            // However, crash reporting shows that it sometimes does, so catch it here.
            new AlertDialog.Builder(this).setMessage(getString(R.string.error_styling_not_installed))
                .setPositiveButton(R.string.action_styling_install,
                    (dialog, which) -> ActivityUtils.startActivity(this, new Intent(Intent.ACTION_VIEW, Uri.parse(TermuxConstants.TERMUX_STYLING_FDROID_PACKAGE_URL))))
                .setNegativeButton(android.R.string.cancel, null).show();
        }
    }
    private void toggleKeepScreenOn() {
        if (mTerminalView.getKeepScreenOn()) {
            mTerminalView.setKeepScreenOn(false);
            mPreferences.setKeepScreenOn(false);
        } else {
            mTerminalView.setKeepScreenOn(true);
            mPreferences.setKeepScreenOn(true);
        }
    }



    /**
     * Requests shared-storage access with a normal runtime permission prompt
     * (READ/WRITE_EXTERNAL_STORAGE), never by opening the "All files access" settings page.
     *
     * <p>The app targets SDK 28 and enables {@code requestLegacyExternalStorage}, so granting
     * these permissions provides the same full /sdcard access that {@code termux-setup-storage}
     * uses, and the ~/storage symlinks are created afterwards.</p>
     */
    public void requestStoragePermission(boolean isPermissionCallback) {
        if (mIsInvalidState) return;

        if (hasStorageAccess()) {
            if (isPermissionCallback) {
                Logger.logInfoAndShowToast(this, LOG_TAG,
                    getString(com.termux.shared.R.string.msg_storage_permission_granted_on_request));
                TermuxInstaller.setupStorageSymlinks(this);
            } else {
                setupStorageSymlinksIfAlreadyPermitted();
            }
            updateStoragePermissionStatus();
            return;
        }

        if (isPermissionCallback) {
            Logger.logInfoAndShowToast(this, LOG_TAG,
                getString(com.termux.shared.R.string.msg_storage_permission_not_granted_on_request));
        }

        updateStoragePermissionStatus();

        if (Build.VERSION.SDK_INT < Build.VERSION_CODES.M) return;

        ActivityCompat.requestPermissions(this,
            new String[]{Manifest.permission.READ_EXTERNAL_STORAGE,
                Manifest.permission.WRITE_EXTERNAL_STORAGE},
            PermissionUtils.REQUEST_GRANT_STORAGE_PERMISSION);
    }

    @Override
    protected void onActivityResult(int requestCode, int resultCode, @Nullable Intent data) {
        super.onActivityResult(requestCode, resultCode, data);
        Logger.logVerbose(LOG_TAG, "onActivityResult: requestCode: " + requestCode + ", resultCode: "  + resultCode + ", data: "  + IntentUtils.getIntentString(data));
        if (requestCode == PermissionUtils.REQUEST_GRANT_STORAGE_PERMISSION) {
            requestStoragePermission(true);
        }
    }

    @Override
    public void onRequestPermissionsResult(int requestCode, @NonNull String[] permissions, @NonNull int[] grantResults) {
        super.onRequestPermissionsResult(requestCode, permissions, grantResults);
        Logger.logVerbose(LOG_TAG, "onRequestPermissionsResult: requestCode: " + requestCode + ", permissions: "  + Arrays.toString(permissions) + ", grantResults: "  + Arrays.toString(grantResults));
        if (requestCode == REQUEST_GRANT_NOTIFICATIONS_PERMISSION) {
            mFirstLaunchPermissionsHandler.removeCallbacks(mFirstLaunchStorageFallbackRunnable);

            if (mWaitingForFirstLaunchNotificationPrompt && mFirstLaunchNotificationPromptShown) {
                // The notification prompt is still visible; onWindowFocusChanged() will
                // continue once it has been dismissed.
                return;
            }

            mWaitingForFirstLaunchNotificationPrompt = false;
            mFirstLaunchPermissionsHandler.postDelayed(() -> {
                if (!isFinishing() && !isDestroyed())
                    maybeRequestStoragePermissionOnFirstLaunch();
            }, 300);
        } else if (requestCode == PermissionUtils.REQUEST_GRANT_STORAGE_PERMISSION) {
            requestStoragePermission(true);
        }
    }



    public int getNavBarHeight() {
        return mNavBarHeight;
    }

    public TermuxActivityRootView getTermuxActivityRootView() {
        return mTermuxActivityRootView;
    }

    public View getTermuxActivityBottomSpaceView() {
        return mTermuxActivityBottomSpaceView;
    }

    public ExtraKeysView getExtraKeysView() {
        return mExtraKeysView;
    }

    public TermuxTerminalExtraKeys getTermuxTerminalExtraKeys() {
        return mTermuxTerminalExtraKeys;
    }

    public void setExtraKeysView(ExtraKeysView extraKeysView) {
        mExtraKeysView = extraKeysView;
    }

    public DrawerLayout getDrawer() {
        return (DrawerLayout) findViewById(R.id.drawer_layout);
    }


    public ViewPager getTerminalToolbarViewPager() {
        return (ViewPager) findViewById(R.id.terminal_toolbar_view_pager);
    }

    public float getTerminalToolbarDefaultHeight() {
        return mTerminalToolbarDefaultHeight;
    }

    public boolean isTerminalViewSelected() {
        return getTerminalToolbarViewPager().getCurrentItem() == 0;
    }

    public boolean isTerminalToolbarTextInputViewSelected() {
        return getTerminalToolbarViewPager().getCurrentItem() == 1;
    }


    public void termuxSessionListNotifyUpdated() {
        mTermuxSessionListViewController.notifyDataSetChanged();
    }

    public boolean isVisible() {
        return mIsVisible;
    }

    public boolean isOnResumeAfterOnCreate() {
        return mIsOnResumeAfterOnCreate;
    }

    public boolean isActivityRecreated() {
        return mIsActivityRecreated;
    }



    public TermuxService getTermuxService() {
        return mTermuxService;
    }

    public TerminalView getTerminalView() {
        return mTerminalView;
    }

    public TermuxTerminalViewClient getTermuxTerminalViewClient() {
        return mTermuxTerminalViewClient;
    }

    public TermuxTerminalSessionActivityClient getTermuxTerminalSessionClient() {
        return mTermuxTerminalSessionActivityClient;
    }

    @Nullable
    public TerminalSession getCurrentSession() {
        if (mTerminalView != null)
            return mTerminalView.getCurrentSession();
        else
            return null;
    }

    public TermuxAppSharedPreferences getPreferences() {
        return mPreferences;
    }

    public TermuxAppSharedProperties getProperties() {
        return mProperties;
    }




    public static void updateTermuxActivityStyling(Context context, boolean recreateActivity) {
        // Make sure that terminal styling is always applied.
        Intent stylingIntent = new Intent(TERMUX_ACTIVITY.ACTION_RELOAD_STYLE);
        stylingIntent.putExtra(TERMUX_ACTIVITY.EXTRA_RECREATE_ACTIVITY, recreateActivity);
        context.sendBroadcast(stylingIntent);
    }

    private void registerTermuxActivityBroadcastReceiver() {
        IntentFilter intentFilter = new IntentFilter();
        intentFilter.addAction(TERMUX_ACTIVITY.ACTION_NOTIFY_APP_CRASH);
        intentFilter.addAction(TERMUX_ACTIVITY.ACTION_RELOAD_STYLE);
        intentFilter.addAction(TERMUX_ACTIVITY.ACTION_REQUEST_PERMISSIONS);

        registerReceiver(mTermuxActivityBroadcastReceiver, intentFilter);
    }

    private void unregisterTermuxActivityBroadcastReceiver() {
        unregisterReceiver(mTermuxActivityBroadcastReceiver);
    }

    private void fixTermuxActivityBroadcastReceiverIntent(Intent intent) {
        if (intent == null) return;

        String extraReloadStyle = intent.getStringExtra(TERMUX_ACTIVITY.EXTRA_RELOAD_STYLE);
        if ("storage".equals(extraReloadStyle)) {
            intent.removeExtra(TERMUX_ACTIVITY.EXTRA_RELOAD_STYLE);
            intent.setAction(TERMUX_ACTIVITY.ACTION_REQUEST_PERMISSIONS);
        }
    }

    class TermuxActivityBroadcastReceiver extends BroadcastReceiver {
        @Override
        public void onReceive(Context context, Intent intent) {
            if (intent == null) return;

            if (mIsVisible) {
                fixTermuxActivityBroadcastReceiverIntent(intent);

                switch (intent.getAction()) {
                    case TERMUX_ACTIVITY.ACTION_NOTIFY_APP_CRASH:
                        Logger.logDebug(LOG_TAG, "Received intent to notify app crash");
                        TermuxCrashUtils.notifyAppCrashFromCrashLogFile(context, LOG_TAG);
                        return;
                    case TERMUX_ACTIVITY.ACTION_RELOAD_STYLE:
                        Logger.logDebug(LOG_TAG, "Received intent to reload styling");
                        reloadActivityStyling(intent.getBooleanExtra(TERMUX_ACTIVITY.EXTRA_RECREATE_ACTIVITY, true));
                        return;
                    case TERMUX_ACTIVITY.ACTION_REQUEST_PERMISSIONS:
                        Logger.logDebug(LOG_TAG, "Received intent to request storage permissions");
                        requestStoragePermission(false);
                        return;
                    default:
                }
            }
        }
    }

    private void reloadActivityStyling(boolean recreateActivity) {
        if (mProperties != null) {
            reloadProperties();

            if (mExtraKeysView != null) {
                mExtraKeysView.setButtonTextAllCaps(mProperties.shouldExtraKeysTextBeAllCaps());
                mExtraKeysView.reload(mTermuxTerminalExtraKeys.getExtraKeysInfo(), mTerminalToolbarDefaultHeight);
            }

            // Update NightMode.APP_NIGHT_MODE
            TermuxThemeUtils.setAppNightMode(mProperties.getNightMode());
        }

        setMargins();
        setTerminalToolbarHeight();

        FileReceiverActivity.updateFileReceiverActivityComponentsState(this);

        if (mTermuxTerminalSessionActivityClient != null)
            mTermuxTerminalSessionActivityClient.onReloadActivityStyling();

        if (mTermuxTerminalViewClient != null)
            mTermuxTerminalViewClient.onReloadActivityStyling();

        // To change the activity and drawer theme, activity needs to be recreated.
        // It will destroy the activity, including all stored variables and views, and onCreate()
        // will be called again. Extra keys input text, terminal sessions and transcripts will be preserved.
        if (recreateActivity) {
            Logger.logDebug(LOG_TAG, "Recreating activity");
            TermuxActivity.this.recreate();
        }
    }



    public static void startTermuxActivity(@NonNull final Context context) {
        ActivityUtils.startActivity(context, newInstance(context));
    }

    public static Intent newInstance(@NonNull final Context context) {
        Intent intent = new Intent(context, TermuxActivity.class);
        intent.setFlags(Intent.FLAG_ACTIVITY_NEW_TASK);
        return intent;
    }

}
