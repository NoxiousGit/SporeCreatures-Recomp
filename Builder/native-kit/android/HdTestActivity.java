package org.sporecreatures.recomp;

/** The manifest limits this component to privileged callers such as adb shell.
 * Never honour test intents on the regular launcher. */
public final class HdTestActivity extends MainActivity {
    static native void formats();

    // Privileged regression runs only. Never dismiss the keyguard or
    // change the system rotation setting. MainActivity remains sensor-driven.
    @Override protected void onCreate(android.os.Bundle state) {
        super.onCreate(state);
        if(state!=null || !getIntent().getBooleanExtra("hdLaunch",false))return;
        int angle=getIntent().getIntExtra("testLandscape",0);
        if(angle!=90 && angle!=270)return;
        setRequestedOrientation(angle==90
                ? android.content.pm.ActivityInfo.SCREEN_ORIENTATION_LANDSCAPE
                : android.content.pm.ActivityInfo.SCREEN_ORIENTATION_REVERSE_LANDSCAPE);
        if(android.os.Build.VERSION.SDK_INT>=27 &&
                !getSystemService(android.app.KeyguardManager.class).isDeviceLocked())
            setTurnScreenOn(true);
    }

    @Override void launchBrowser(android.content.Intent view) {
        if(getIntent().getBooleanExtra("testBrowserMissing",false))
            throw new android.content.ActivityNotFoundException();
        super.launchBrowser(view);
    }
}
