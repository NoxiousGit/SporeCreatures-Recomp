package org.sporecreatures.recomp;

import android.app.Activity;
import android.content.Intent;
import android.graphics.Bitmap;
import android.graphics.BitmapFactory;
import android.graphics.drawable.GradientDrawable;
import android.net.Uri;
import android.os.Build;
import android.os.Bundle;
import android.util.Log;
import android.view.Display;
import android.view.Gravity;
import android.view.MotionEvent;
import android.view.Surface;
import android.view.SurfaceHolder;
import android.view.SurfaceView;
import android.view.View;
import android.view.WindowInsets;
import android.widget.Button;
import android.widget.CheckBox;
import android.widget.FrameLayout;
import android.widget.ImageView;
import android.widget.LinearLayout;
import android.widget.RadioButton;
import android.widget.RadioGroup;
import android.widget.ScrollView;
import android.widget.TextView;
import java.io.IOException;
import java.io.InputStream;
import java.nio.file.Files;
import java.nio.file.Path;
import java.util.concurrent.ExecutorService;
import java.util.concurrent.Executors;

public class MainActivity extends Activity implements SurfaceHolder.Callback {
    private Living living;

    private static final String TAG = "SporeRecomp";
    private static final int PICK_IPA = 1;
    private static final int PICK_PACK = 2;
    private GraphicsPackStore packs;
    private Button importPack, verifyPack, removePack;
    private CheckBox hd;
    private TextView title;
    private ImageView logo, icon;
    private boolean installed, packValid, testing, autoLaunch;
    private Button languageButton;
    private int languageIndex;
    private Path profile;
    // A single queue also serializes imports across Activity recreation.
    private static final ExecutorService WORK = Executors.newSingleThreadExecutor();
    private static volatile TouchQueue active;
    private final TouchQueue touches = new TouchQueue();
    private GameFiles files;
    private Button start, select;
    private TextView status;
    private ScrollView panel;
    private volatile Surface surface;
    private static final Object LIFECYCLE = new Object();
    private volatile boolean resumed;
    private boolean registered;
    private GameSurface display;
    private int surfaceWidth, surfaceHeight, requestedHz;
    private RadioButton original, sixty, fast;
    private CheckBox expanded;
    // Keep the exact 3:2 drawable in historical mode. Wide mode gives
    // the native renderer the full window and its raw touch coordinates.
    private static final class GameSurface extends SurfaceView {
        private boolean wide;
        GameSurface(Activity activity){super(activity);}
        void setWide(boolean value){
            wide=value;
            requestLayout();
        }
        boolean ready(int width,int height) {
            View parent=(View)getParent();
            if(parent==null || width<=0 || height<=0)return false;
            int w=parent.getWidth(),h=parent.getHeight(),u=Math.min(w/3,h/2);
            return width==(wide?w:3*u) && height==(wide?h:2*u);
        }
        @Override protected void onMeasure(int widthSpec,int heightSpec){
            int w=MeasureSpec.getSize(widthSpec),h=MeasureSpec.getSize(heightSpec);
            int u=Math.min(w/3,h/2);
            setMeasuredDimension(wide?w:3*u,wide?h:2*u);
        }
    }
    public static Surface awaitSurface() {
        synchronized(LIFECYCLE) {
            while(running!=null){
                MainActivity owner=running;
                Surface s=owner.surface;
                if(owner.launcherRequested)owner.runOnUiThread(owner::showHeldLauncher);
                if(owner.resumed && !owner.launcherRequested && s!=null && s.isValid()){
                    owner.touches.reset();
                    active=owner.touches;
                    return s;
                }
                try {LIFECYCLE.wait();} catch(InterruptedException e){
                    Thread.currentThread().interrupt();return null;
                }
            }
            return null;
        }
    }
    private void changed(){
        synchronized(LIFECYCLE) {LIFECYCLE.notifyAll();}
    }
    private boolean busy;
    private volatile boolean launcherRequested;
    private boolean heldSession;
    private void showHeldLauncher() {
        if(!launcherRequested||running!=this||isDestroyed())return;
        heldSession=true;
        stopSensors();preferRate(0);side.release();side.setVisibility(View.GONE);
        getWindow().clearFlags(android.view.WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON);
        panel.setVisibility(View.VISIBLE);
        refresh();
    }
    @Override @SuppressWarnings("deprecation") public void onBackPressed() {
        if(busy && running==this && !heldSession){
            // Ask the existing native lifecycle to detach and suspend. Keep its
            // state alive; neither reload a profile nor synthesize a game input.
            launcherRequested=true;active=null;changed();
            return;
        }
        super.onBackPressed();
    }
    private SidePad side;
    private CheckBox lateral;
    private volatile boolean useSide;

    private static native String run(String gameDir, String saveDir, Surface surface, int hz, boolean wide,
                                     String language);

    public static boolean isActive() { return active != null; }

    public static int readTouch(float[] xywh) {
        TouchQueue queue = active;
        return queue == null ? -1 : queue.read(xywh);
    }

    private static final class TouchQueue {
        private static final int N = 128;
        private final int[] action = new int[N];
        private final float[] coords = new float[N * 4];
        private int head, size, pointer=-1, slop;
        private float originX,originY;
        private boolean dragging;

        synchronized void reset() { head = size = 0; pointer=-1; }
        // Tricky cancels a press on a move event, even inside the same button.
        // Suppress sensor jitter only up to Android's normal gesture threshold.
        // Once a real drag begins every sample is in the original view space.

        synchronized boolean offer(View view, MotionEvent event) {
            int kind = event.getActionMasked();
            if(kind==MotionEvent.ACTION_DOWN){
                pointer=event.getPointerId(0);
                originX=event.getX();originY=event.getY();dragging=false;
            } else if(kind==MotionEvent.ACTION_POINTER_UP &&
                    pointer==event.getPointerId(event.getActionIndex())) kind=MotionEvent.ACTION_UP;
            else if(kind>MotionEvent.ACTION_CANCEL)return true;
            if(pointer<0)return true;
            int index=event.findPointerIndex(pointer);
            if(index<0)kind=MotionEvent.ACTION_CANCEL;
            float x=index<0?originX:event.getX(index);
            float y=index<0?originY:event.getY(index);
            if(!dragging){
                float dx=x-originX,dy=y-originY;
                if(dx*dx+dy*dy>slop*slop)dragging=true;
                else {
                    if(kind==MotionEvent.ACTION_MOVE)return true;
                    x=originX;y=originY;
                }
            }
            if(kind==MotionEvent.ACTION_UP||kind==MotionEvent.ACTION_CANCEL)pointer=-1;
            if (size == N) {
                // Reset a stale gesture instead of leaving a stuck finger on overflow.
                head = 0;
                size = 1;
                action[0] = MotionEvent.ACTION_CANCEL;
                if(kind!=MotionEvent.ACTION_DOWN){pointer=-1;return true;}
            }
            int i = (head + size++) % N;
            action[i] = kind;
            coords[i * 4] = x;
            coords[i * 4 + 1] = y;
            coords[i * 4 + 2] = view.getWidth();
            coords[i * 4 + 3] = view.getHeight();
            return true;
        }

        synchronized int read(float[] output) {
            if (size == 0) return -1;
            int i = head;
            head = (head + 1) % N;
            size--;
            System.arraycopy(coords, 4 * i, output, 0, 4);
            return action[i];
        }
    }

    @Override protected void onCreate(Bundle state) {
        super.onCreate(state);
        touches.slop=android.view.ViewConfiguration.get(this).getScaledTouchSlop();
        FrameLayout root = new FrameLayout(this);
        root.setBackgroundColor(0xff000000);
        root.setMotionEventSplittingEnabled(true);
        display = new GameSurface(this);
        display.getHolder().addCallback(this);
        display.setOnTouchListener((v, event) -> active == touches && touches.offer(v, event));
        root.addView(display,new FrameLayout.LayoutParams(-1,-1,Gravity.CENTER));
        side=new SidePad(this);
        var layout=new FrameLayout.LayoutParams(-1,-1,Gravity.BOTTOM | Gravity.LEFT);
        root.addView(side,layout);
        panel = new ScrollView(this);
        panel.setFillViewport(true);
        panel.setBackground(new GradientDrawable(GradientDrawable.Orientation.TL_BR,
                new int[]{0xff0a2847,0xff0e3d56,0xff0a253f,0xff07192d}));
        panel.setOnApplyWindowInsetsListener((view, insets) -> {
            if (Build.VERSION.SDK_INT >= 30) {
                var safe = insets.getInsets(WindowInsets.Type.systemBars() | WindowInsets.Type.displayCutout());
                view.setPadding(safe.left, safe.top, safe.right, safe.bottom);
            }
            return insets;
        });
        testing = this instanceof HdTestActivity;
        LinearLayout content = new LinearLayout(this);
        var config = getResources().getConfiguration();
        boolean columns = config.screenWidthDp >= 556 * Math.max(1f, config.fontScale);
        content.setOrientation(columns ? LinearLayout.HORIZONTAL : LinearLayout.VERTICAL);
        content.setGravity(Gravity.CENTER);
        content.setBaselineAligned(false);
        content.setPadding(dp(10),dp(4),dp(10),dp(4));
        panel.addView(content);
        LinearLayout left = card(), right = card(), game = card(), hdCard = card();
        Living.Menu stack = new Living.Menu(this);
        left.setPadding(dp(5),dp(6),dp(5),dp(5));
        left.setGravity(Gravity.CENTER_HORIZONTAL|Gravity.TOP);
        content.addView(left,columns ? new LinearLayout.LayoutParams(0,-1,46) :
                new LinearLayout.LayoutParams(-1,-2));
        var second = columns ? new LinearLayout.LayoutParams(0,-1,54) : new LinearLayout.LayoutParams(-1,-2);
        if (columns) second.setMarginStart(dp(12)); else second.topMargin = dp(10);
        content.addView(stack,second);
        stack.above.addView(game);
        stack.above.addView(right);
        stack.below.addView(hdCard);
        logo = new ImageView(this);
        logo.setScaleType(ImageView.ScaleType.FIT_CENTER);
        logo.setContentDescription("Spore Creatures");
        logo.setVisibility(View.INVISIBLE);
        left.addView(logo,new LinearLayout.LayoutParams(-1,dp(74)));
        title = label("Spore Creatures",23,0xffffffff);
        title.setGravity(Gravity.CENTER);title.setVisibility(View.GONE);left.addView(title,new LinearLayout.LayoutParams(-1,dp(74)));
        TextView version = label(testing ? LauncherText.TEST_PROFILE.text() : "RECOMP   ·   1.0",13,0xffa5ed6d);
        version.setLetterSpacing(.12f);
        version.setGravity(Gravity.CENTER);
        version.setGravity(Gravity.START);version.setPadding(dp(8),0,0,dp(2));left.addView(version,0,new LinearLayout.LayoutParams(-1,-2));
        living=new Living(this);living.setVisibility(View.GONE);
        living.setMinimumHeight(dp(148));
        left.addView(living,columns ? new LinearLayout.LayoutParams(-1,dp(150),1) :
                new LinearLayout.LayoutParams(-1,dp(185)));
        status = label("",14,0xffcce5f5);
        status.setGravity(Gravity.START|Gravity.CENTER_VERTICAL);
        status.setPadding(dp(3),0,dp(3),dp(4));
        status.setAccessibilityLiveRegion(View.ACCESSIBILITY_LIVE_REGION_POLITE);

        LinearLayout primary = new LinearLayout(this);
        primary.setBaselineAligned(false);

        start = action(LauncherText.PLAY.text(),v -> launch());
        styleButton(start,true);
        start.setTextColor(0xff092647);
        start.setTextSize(18);
        stack.action(start,dp(9));
        LinearLayout.LayoutParams importLine=new LinearLayout.LayoutParams(-1,-2);
        importLine.bottomMargin=dp(4);
        primary.setGravity(Gravity.CENTER_VERTICAL);
        game.addView(primary,importLine);
        select = action(LauncherText.IPA.text(),v -> pick(PICK_IPA));
        var pickLayout = new LinearLayout.LayoutParams(0,-2,1);

        primary.addView(select,pickLayout);
        status.setGravity(Gravity.CENTER);status.setPadding(dp(6),0,0,0);
        primary.addView(status,new LinearLayout.LayoutParams(0,-2,1));
        TextView legal = label(LauncherText.NOTICE.text(),12,0xffcce5f5);
        legal.setGravity(Gravity.CENTER);
        legal.setPadding(0,dp(5),0,0);
        left.addView(legal,new LinearLayout.LayoutParams(-1,-2));

        RadioGroup rates = new RadioGroup(this);
        rates.setOrientation(LinearLayout.HORIZONTAL);
        original=rate(rates,"36 FPS");
        sixty=rate(rates,"60 FPS");
        fast=rate(rates,"120 FPS");
        right.addView(rates);
        boolean stacked = config.screenWidthDp < 480 * Math.max(1f, config.fontScale);
        LinearLayout controls = new LinearLayout(this);
        if (stacked) controls.setOrientation(LinearLayout.VERTICAL);
        lateral = option(LauncherText.PAD.text());
        expanded = option(LauncherText.WIDE.text());
        controls.addView(lateral,stacked ? new LinearLayout.LayoutParams(-1,-2) : new LinearLayout.LayoutParams(0,-2,1));
        controls.addView(expanded,stacked ? new LinearLayout.LayoutParams(-1,-2) : new LinearLayout.LayoutParams(0,-2,1));
        hdCard.addView(controls);
        languageButton = action("",v -> new android.app.AlertDialog.Builder(this)
                .setTitle(LauncherText.LANGUAGE.text())
                .setSingleChoiceItems(LauncherText.languageNames(),languageIndex,(dialog,choice) -> {
                    dialog.dismiss();
                    selectLanguage(choice);
                    if (!testing) getSharedPreferences("display",MODE_PRIVATE).edit()
                            .putString("language",GameLanguage.CODES[choice]).apply();
                }).setNegativeButton(LauncherText.CANCEL.text(),null).show());
        right.addView(languageButton,0,new LinearLayout.LayoutParams(-1,-2));

        LinearLayout pack = new LinearLayout(this);
        pack.setGravity(Gravity.CENTER_VERTICAL);
        hd = option("HD");
        hd.setOnClickListener(v -> {
            boolean next = hd.isChecked();
            updatePack(next ? LauncherText.ENABLING.text() : LauncherText.DISABLING.text(), () -> {
                packs.toggle(next);
                return next ? LauncherText.ENABLED.text() : LauncherText.ORIGINAL.text();
            });
        });
        hd.setAccessibilityLiveRegion(View.ACCESSIBILITY_LIVE_REGION_POLITE);
        pack.addView(hd,new LinearLayout.LayoutParams(0,-2,1));
        icon = new ImageView(this);
        icon.setVisibility(View.GONE);
        icon.setScaleType(ImageView.ScaleType.FIT_CENTER);
        icon.setImportantForAccessibility(View.IMPORTANT_FOR_ACCESSIBILITY_NO);
        icon.setOutlineProvider(new android.view.ViewOutlineProvider() {
            @Override public void getOutline(View view, android.graphics.Outline outline) {
                outline.setRoundRect(0,0,view.getWidth(),view.getHeight(),dp(7));
            }
        });
        icon.setClipToOutline(true);
        var thumbnail = new LinearLayout.LayoutParams(dp(32),dp(32));
        thumbnail.setMarginStart(dp(12));
        thumbnail.setMarginEnd(dp(8));
        pack.addView(icon,thumbnail);
        hdCard.addView(pack);
        LinearLayout actions = new LinearLayout(this);
        if (stacked) actions.setOrientation(LinearLayout.VERTICAL);
        importPack = action(LauncherText.ZIP.text(), v -> pick(PICK_PACK));
        verifyPack = action(LauncherText.VERIFY.text(), v -> updatePack(LauncherText.VERIFYING.text(),() -> {
            if (packs.inspect(true) == null) throw new LauncherText.Failure(LauncherText.ABSENT.text());
            return LauncherText.VERIFIED.text();
        }));
        removePack = action(LauncherText.REMOVE.text(), v -> new android.app.AlertDialog.Builder(this)
                .setTitle(LauncherText.CONFIRM.text())
                .setMessage(LauncherText.KEEP.text())
                .setNegativeButton(LauncherText.CANCEL.text(),null)
                .setPositiveButton(LauncherText.REMOVE.text(),(dialog,which) -> updatePack(LauncherText.REMOVING.text(),() -> {
                    packs.remove();
                    return LauncherText.REMOVED.text();
                })).show());
        actions.addView(importPack,stacked ? new LinearLayout.LayoutParams(-1,-2) : new LinearLayout.LayoutParams(0,-2,4));
        actions.addView(verifyPack,stacked ? new LinearLayout.LayoutParams(-1,-2) : new LinearLayout.LayoutParams(0,-2,3));
        actions.addView(removePack,stacked ? new LinearLayout.LayoutParams(-1,-2) : new LinearLayout.LayoutParams(0,-2,3));
        if(!stacked){
            for(int i=1;i<actions.getChildCount();i++)
                ((LinearLayout.LayoutParams)actions.getChildAt(i).getLayoutParams()).setMarginStart(dp(6));
        }
        hdCard.addView(actions);
        root.addOnLayoutChangeListener((v,l,t,r,b,ol,ot,or,ob)->refresh());
        root.addView(panel,new FrameLayout.LayoutParams(-1,-1,Gravity.CENTER));
        busy = true;
        setContentView(root);
        immersive(true);
        // An active game may be suspended in awaitSurface(). Do not queue a
        // second profile behind that game or inspect its live save files.
        if (running != null && running != this) {
            Log.w(TAG,"Close the current game before switching profiles");
            finish();
            return;
        }
        expanded.setOnCheckedChangeListener((button,checked)->{
            display.setWide(checked);
            side.setOverlay(checked);
            refresh();
        });
        Intent args = testing ? getIntent() : new Intent();
        var settings = getSharedPreferences("display",MODE_PRIVATE);
        String override = testing && state == null ? args.getStringExtra("setLanguage") : null;
        int selected = GameLanguage.index(override);
        selectLanguage(selected >= 0 ? selected :
                Math.max(0,GameLanguage.index(settings.getString("language","auto"))));
        int hz = testing ? args.getIntExtra("hdRate",36) : settings.getInt("hz",36);
        (hz == 120 ? fast : hz == 60 ? sixty : original).setChecked(true);
        expanded.setChecked(testing ? args.getBooleanExtra("hdWide",false) : settings.getBoolean("wide",false));
        lateral.setChecked(testing ? args.getBooleanExtra("hdPad",false) : settings.getBoolean("pad",false));
        Path base = getFilesDir().toPath();
        packs = new GraphicsPackStore(base);
        try (InputStream props = getAssets().open("ipa.properties")) {
            files = new GameFiles(base,props);
            if (testing) {
                boolean on = args.getBooleanExtra("hdOn",false);
                profile = base.resolve(on ? "hd-test-on" : "hd-test-off");
                autoLaunch = state == null && args.getBooleanExtra("hdLaunch",false);
            } else {
                profile = files.saves;
                SaveVault.snapshot(profile,base.resolve("pre-20"));
            }
        } catch (IOException error) {
            files = null;
            showLogo(null);
            status.setText(LauncherText.PROFILE.describe(error));
            refresh();
            return;
        }
        updatePack(LauncherText.CHECK.text(), () -> {
            if (override != null) {
                if (selected < 0 || !settings.edit().putString("language",override).commit())
                    throw new LauncherText.Failure(LauncherText.SAVE_LANGUAGE.text());
                Log.i(TAG,"setLanguage="+override+" saved");
            }
            if (testing && state == null && args.getBooleanExtra("hdFormats",false)) {
                System.loadLibrary("spore");
                HdTestActivity.formats();
            }
            packs.recover();
            if (testing && state == null && args.getBooleanExtra("hdImport",false)) {
                java.io.File external = getExternalFilesDir(null);
                if (external == null) throw new LauncherText.Failure(LauncherText.STORAGE.text());
                try (InputStream input = Files.newInputStream(external.toPath().resolve("test.zip"))) {
                    packs.install(input);
                }
            }
            if (testing && args.getBooleanExtra("hdOn",false)) {
                GraphicsPackStore.Installed current = packs.inspect(false);
                if (current == null || !current.enabled) throw new LauncherText.Failure(LauncherText.ACTIVATE.text());
            }
            return files.ready() ? LauncherText.READY.text() : LauncherText.NEED_IPA.text();
        }, true);
    }

    private int dp(int value) { return Math.round(value*getResources().getDisplayMetrics().density); }
    private String gameLanguage() {
        android.os.LocaleList locales = getResources().getConfiguration().getLocales();
        String[] codes = new String[locales.size()];
        for (int i=0;i<codes.length;i++) codes[i]=locales.get(i).getLanguage();
        return GameLanguage.resolve(languageIndex,codes);
    }
    private void selectLanguage(int choice) {
        languageIndex = choice;
        String name = LauncherText.languageNames()[choice];
        if (choice == 0) name += " ("+LauncherText.languageNames()[GameLanguage.index(gameLanguage())]+")";
        languageButton.setText(LauncherText.LANGUAGE.text()+" · "+name);
    }
    private LinearLayout card() {
        LinearLayout view = new LinearLayout(this);
        view.setOrientation(LinearLayout.VERTICAL);
        view.setPadding(dp(9),dp(2),dp(9),dp(2));
        return view;
    }
    private TextView label(String text, int size, int color) {
        TextView view = new TextView(this);
        view.setText(text);
        view.setTextSize(size);
        view.setTextColor(color);
        return view;
    }
    private void styleButton(Button button, boolean primary) {
        GradientDrawable face = new GradientDrawable();
        face.setColor(primary ? 0xffa5ed6d : 0xff123752);
        face.setCornerRadius(dp(11));

        button.setBackground(new android.graphics.drawable.RippleDrawable(
                android.content.res.ColorStateList.valueOf(0x448deaff),face,null));
        button.setTextColor(new android.content.res.ColorStateList(
                new int[][]{new int[]{-android.R.attr.state_enabled},new int[]{}},
                new int[]{primary ? 0xff416544 : 0xff7995aa,primary ? 0xff092647 : 0xffc2ebff}));
        button.setPadding(dp(5),dp(5),dp(5),dp(5));
        button.setMinimumHeight(dp(42));
        button.setMinHeight(dp(42));
        button.setTextSize(14);
    }
    private Button action(String label, View.OnClickListener onClick) {
        Button button = new Button(this);
        button.setAllCaps(false);
        button.setSingleLine(false);
        button.setEllipsize(null);
        button.setText(label);
        styleButton(button,false);
        button.setOnClickListener(onClick);
        return button;
    }
    private CheckBox option(String text) {
        CheckBox box = new CheckBox(this);
        box.setMinHeight(dp(40));
        box.setText(text);
        return box;
    }
    private void pick(int kind) {
        Intent picker = new Intent(Intent.ACTION_OPEN_DOCUMENT)
                .setType(kind == PICK_IPA ? "*/*" : "application/zip")
                .addCategory(Intent.CATEGORY_OPENABLE).putExtra(Intent.EXTRA_LOCAL_ONLY,true);
        try {
            startActivityForResult(picker,kind);
        } catch (android.content.ActivityNotFoundException | SecurityException unavailable) {
            status.setText(LauncherText.FILE_ACCESS.text());
        }
    }

    private interface Change { String apply() throws IOException; }

    private static Bitmap artwork(GraphicsPackStore.Installed pack, String name, int maxWidth) {
        if (pack == null || (!pack.enabled && !"logo.png".equals(name))) return null;
        Path file = pack.directory.resolve(name);
        if (!Files.isRegularFile(file)) return null;
        BitmapFactory.Options options = new BitmapFactory.Options();
        options.inJustDecodeBounds = true;
        BitmapFactory.decodeFile(file.toString(),options);
        if (options.outWidth < 1 || options.outWidth > 2048 || options.outHeight < 1 || options.outHeight > 2048)
            return null;
        options.inJustDecodeBounds = false;
        options.inSampleSize = 1;
        while (options.outWidth/options.inSampleSize > maxWidth) options.inSampleSize *= 2;
        return BitmapFactory.decodeFile(file.toString(),options);
    }

    // Same internal texture and crop as the pack producer. No game HD preference is changed.
    private Bitmap launcherLogo(GraphicsPackStore.Installed pack) {
        try {
            Bitmap hdLogo = artwork(pack,"logo.png",1024);
            if (hdLogo != null) return hdLogo;
            if (files == null || !files.ready()) return null;
            byte[] raw = new byte[256*128*4];
            try (java.io.RandomAccessFile source = new java.io.RandomAccessFile(
                    files.game.resolve("Data/basetexpack1.dat").toFile(),"r")) {
                source.seek(680905);
                source.readFully(raw);
            }
            byte[] sum = java.security.MessageDigest.getInstance("SHA-256").digest(raw);
            String expected = "a3e5577ed9374f8c90143af9e580d6f57e19d0e194b9b1ccdbb0c01c041f964e";
            for (int k=0;k<sum.length;k++) {
                if ((sum[k]&255) != Integer.parseInt(expected.substring(2*k,2*k+2),16)) return null;
            }
            int[] pixels = new int[256*100];
            for (int y=0;y<100;y++) for (int x=0;x<256;x++) {
                int k = ((114-y)*256+x)*4;
                pixels[y*256+x] = (raw[k+3]<<24) | ((raw[k]&255)<<16) | ((raw[k+1]&255)<<8) | (raw[k+2]&255);
            }
            return Bitmap.createBitmap(pixels,256,100,Bitmap.Config.ARGB_8888);
        } catch (IOException | java.security.NoSuchAlgorithmException | RuntimeException | OutOfMemoryError e) {
            return null;
        }
    }

    private void showLogo(Bitmap mark) {
        logo.setImageBitmap(mark);
        logo.setVisibility(mark == null ? View.GONE : View.VISIBLE);
        title.setVisibility(mark == null ? View.VISIBLE : View.GONE);
    }

    private void updatePack(String notice, Change operation) {
        updatePack(notice,operation,false);
    }
    private void updatePack(String notice, Change operation, boolean opening) {
        busy = true;
        status.setText(notice);
        refresh();
        WORK.execute(() -> {
            String message;
            boolean failed = false;
            GraphicsPackStore.Installed current = null;
            Bitmap[] preview = new Bitmap[1];
            try {
                message = operation.apply();
                current = packs.inspect(opening, opening ? checked -> {
                    Bitmap immediate = artwork(checked,"logo.png",1024);
                    preview[0] = immediate;
                    if (immediate != null) runOnUiThread(() -> {
                        if (!isDestroyed()) showLogo(immediate);
                    });
                } : null);
            } catch (IOException | RuntimeException error) {
                failed = true;
                Log.w(TAG,"HD operation failed",error);
                message = LauncherText.HD_ERROR.describe(error);
                try {
                    // Failed replacement must preserve the working pack. If the
                    // installed copy itself is corrupt, disable it before play.
                    current = packs.inspect(true);
                } catch (IOException | RuntimeException corrupt) {
                    try { packs.toggle(false); }
                    catch (IOException unavailable) {
                        runOnUiThread(() -> status.setText(LauncherText.DISABLE_ERROR.text()));
                        return;
                    }
                    message = LauncherText.RESTORED.text();
                }
            }
            boolean present = packs.present();
            Bitmap mark = !failed && preview[0] != null ? preview[0] : launcherLogo(current);
            Bitmap picture = artwork(current,"icon.png",256);
            GraphicsPackStore.Installed loaded = current;
            String result = message;
            boolean success = !failed;
            Log.i(TAG,"HD ready " + (loaded == null ? "none" : loaded.title+" enabled="+loaded.enabled)
                    + " test=" + testing + " success=" + success);
            runOnUiThread(() -> {
                if (isDestroyed()) return;
                installed = present;
                packValid = loaded != null;
                hd.setChecked(packValid && loaded.enabled);
                hd.setText(packValid ? loaded.title : "HD · " +
                        (present ? LauncherText.DAMAGED.text() : LauncherText.NO_PACK.text()));
                importPack.setText(present ? LauncherText.REPLACE.text() : LauncherText.ZIP.text());
                showLogo(mark);
                icon.setImageBitmap(picture);
                icon.setVisibility(picture == null ? View.GONE : View.VISIBLE);
                if (!success) autoLaunch = false;
                busy = false;
                status.setText(result);
                refresh();
            });
        });
    }

    private RadioButton rate(RadioGroup group,String label){
        RadioButton option=new RadioButton(this);
        option.setId(View.generateViewId());
        option.setText(label);
        option.setMinHeight(dp(40));
        group.addView(option,new RadioGroup.LayoutParams(0,-2,1));
        return option;
    }

    // Nitro Kart 2 mode selection keeps the current physical panel resolution.
    private int modeFor(int hz){
        Display panelDisplay=display.getDisplay();
        if(panelDisplay==null || hz==0 || hz==36)return 0;
        Display.Mode current=panelDisplay.getMode();
        for(Display.Mode mode:panelDisplay.getSupportedModes()){
            if(mode.getPhysicalWidth()==current.getPhysicalWidth()
                    && mode.getPhysicalHeight()==current.getPhysicalHeight()
                    && Math.abs(mode.getRefreshRate()-hz)<1f)return mode.getModeId();
        }
        return 0;
    }

    private void applySurfaceRate(){
        Surface target=surface;
        if(Build.VERSION.SDK_INT<30 || target==null || !target.isValid())return;
        try{
            if(Build.VERSION.SDK_INT>=31){
                target.setFrameRate(requestedHz,Surface.FRAME_RATE_COMPATIBILITY_DEFAULT,
                        Surface.CHANGE_FRAME_RATE_ONLY_IF_SEAMLESS);
            }else target.setFrameRate(requestedHz,Surface.FRAME_RATE_COMPATIBILITY_DEFAULT);
        }catch(IllegalStateException|IllegalArgumentException error){
            Log.w(TAG,"Display preference unavailable",error);
        }
    }

    private void preferRate(int hz){
        // Zero releases a previous request. Never request a 36 Hz display mode.
        int next=hz==60||hz==120?hz:0;
        if(next==requestedHz)return;
        requestedHz=next;
        var attributes=getWindow().getAttributes();
        attributes.preferredDisplayModeId=modeFor(next);
        getWindow().setAttributes(attributes);
        applySurfaceRate();
    }

    private void refresh() {
        boolean available=files!=null && !busy;
        select.setEnabled(available);
        importPack.setEnabled(available);
        verifyPack.setEnabled(available && installed);
        removePack.setEnabled(available && installed);
        hd.setEnabled(available && packValid);
        languageButton.setEnabled(available);
        boolean showHabitat=files!=null && files.ready() && panel.getVisibility()==View.VISIBLE;
        living.setVisibility(showHabitat?View.VISIBLE:View.GONE);
        living.enable(showHabitat);
        start.setEnabled((available || heldSession) && resumed && surface!=null && files.ready()
                && display.ready(surfaceWidth,surfaceHeight));
        original.setEnabled(!busy);
        sixty.setEnabled(!busy && modeFor(60)!=0);
        fast.setEnabled(!busy && modeFor(120)!=0);
        if(!busy && display.getDisplay()!=null &&
                (sixty.isChecked()&&!sixty.isEnabled() || fast.isChecked()&&!fast.isEnabled())){
            original.setChecked(true);
        }
        lateral.setEnabled(!busy);
        expanded.setEnabled(!busy);
        if (autoLaunch && start.isEnabled()) {
            autoLaunch = false;
            start.post(this::launch);
        }
    }

    private void finishTask(String message) {
        runOnUiThread(() -> {
            if (active == touches) active = null;
            if (running == this) running = null;
            if (isDestroyed()) return;
            stopSensors();
            preferRate(0);
            getWindow().clearFlags(android.view.WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON);
            busy = false;
            heldSession=launcherRequested=false;
            useSide=false;side.setVisibility(View.GONE);
            panel.setVisibility(View.VISIBLE);
            status.setText(message);
            refresh();
        });
    }

    @Override protected void onActivityResult(int code, int result, Intent data) {
        super.onActivityResult(code, result, data);
        if (busy || (code != PICK_IPA && code != PICK_PACK) || result != RESULT_OK
                || data == null || data.getData() == null) return;
        Uri selected = data.getData();
        if (!"content".equals(selected.getScheme())) return;
        if (code == PICK_PACK) {
            updatePack(LauncherText.CHECK_ZIP.text(), () -> {
                try (InputStream stream = getContentResolver().openInputStream(selected)) {
                    if (stream == null) throw new LauncherText.Failure(LauncherText.ZIP_ACCESS.text());
                    packs.install(stream);
                }
                return LauncherText.INSTALLED.text();
            });
            return;
        }
        busy = true;
        refresh();
        status.setText(LauncherText.INSTALLING.text());
        WORK.execute(() -> {
            try (InputStream stream = getContentResolver().openInputStream(selected)) {
                if (stream == null) throw new LauncherText.Failure(LauncherText.FILE_ACCESS.text());
                files.install(stream);
                Log.i(TAG, "Verified IPA 1.0.1 installed");
                runOnUiThread(() -> {
                    if (!isDestroyed()) updatePack(LauncherText.IMPORTED.text(), () -> LauncherText.IMPORTED.text());
                });
            } catch (IOException | RuntimeException error) {
                finishTask(LauncherText.IMPORT_ERROR.describe(error));
            }
        });
    }

    private static volatile MainActivity running;
    private final TiltSample gravity = new TiltSample();
    private volatile boolean legacyTilt;
    private long sensorStart;
    private int sensorCount;
    private android.hardware.SensorManager sensors;
    private final android.hardware.SensorEventListener tilt = new android.hardware.SensorEventListener() {
        @Override public void onAccuracyChanged(android.hardware.Sensor s,int accuracy) {}
        @Override public void onSensorChanged(android.hardware.SensorEvent e) {
            var display=panel.getDisplay();
            if(!registered||display==null)return;
            int rot=display.getRotation();
            gravity.offer(e.timestamp,rot,e.values[0],e.values[1],e.values[2],
                    android.hardware.SensorManager.GRAVITY_EARTH);
            if(testing){
                if(sensorStart==0)sensorStart=e.timestamp;
                else ++sensorCount;
                if(e.timestamp-sensorStart>=2000000000L){
                    Log.i(TAG,"Tilt21 rot="+(rot*90)+" hardware_hz="+(sensorCount*1e9/(e.timestamp-sensorStart)));
                    sensorStart=e.timestamp;sensorCount=0;
                }
            }
        }
    };
    // The editor uses the left edge for its primary palette. A hidden pad
    // must also relinquish the pointer, including a drag spanning the switch.
    public static void setEditor(boolean editing) {
        MainActivity owner=running;
        if(owner==null || !owner.useSide)return;
        owner.runOnUiThread(() -> {
            if(owner!=running || !owner.useSide)return;
            if(editing)owner.side.release();
            owner.side.setVisibility(editing ? View.INVISIBLE : View.VISIBLE);
        });
    }
    public static int tiltMode() {
        MainActivity owner=running;
        if(owner==null||owner.useSide)return 0;
        return (owner.legacyTilt?1:2)|(owner.testing?4:0);
    }
    public static long readTilt(float[] axis) {
        MainActivity owner=running;
        if(owner==null)return 0;
        if(owner.useSide){owner.side.read(axis);return -1;}
        long stamp=owner.gravity.read(axis);
        if(stamp!=0)return stamp;
        // Preserve the original face-up fallback before registration or on
        // sensorless devices. A synthetic pose has no measurable sample age.
        axis[0]=axis[1]=0;
        axis[2]=-1;
        return -2;
    }
    private void stopSensors() {
        if(sensors!=null && registered)sensors.unregisterListener(tilt);
        registered=false;
        gravity.clear();
        sensorStart=0;sensorCount=0;
    }
    private void startSensors(){
        if(registered || running!=this || !resumed || useSide)return;
        sensors=(android.hardware.SensorManager)getSystemService(SENSOR_SERVICE);
        if(sensors==null)return;
        android.hardware.Sensor s=sensors.getDefaultSensor(android.hardware.Sensor.TYPE_ACCELEROMETER);
        legacyTilt=testing&&getIntent().getBooleanExtra("hdTiltLegacy",false);
        if(s!=null){
            int period=Math.max(s.getMinDelay(),legacyTilt?33333:8333);
            registered=sensors.registerListener(tilt,s,period,0);
            if(testing)Log.i(TAG,"Tilt21 period_us="+period+" registered="+registered);
        }
    }
    @SuppressWarnings("deprecation") // Legacy API 26–29.
    private void immersive(boolean enabled) {
        if (Build.VERSION.SDK_INT>=30) {
            var control=getWindow().getInsetsController();
            if(control!=null){
                control.setSystemBarsBehavior(android.view.WindowInsetsController.BEHAVIOR_SHOW_TRANSIENT_BARS_BY_SWIPE);
                if(enabled)control.hide(WindowInsets.Type.systemBars());
                else control.show(WindowInsets.Type.systemBars());
                return;
            }
        }
        getWindow().getDecorView().setSystemUiVisibility(enabled ?
                View.SYSTEM_UI_FLAG_HIDE_NAVIGATION | View.SYSTEM_UI_FLAG_FULLSCREEN |
                View.SYSTEM_UI_FLAG_IMMERSIVE_STICKY | View.SYSTEM_UI_FLAG_LAYOUT_STABLE |
                View.SYSTEM_UI_FLAG_LAYOUT_HIDE_NAVIGATION | View.SYSTEM_UI_FLAG_LAYOUT_FULLSCREEN : 0);
    }
    private android.widget.VideoView clip;

    private boolean openingProjects;

    void launchBrowser(Intent view) {
        startActivity(view);
    }

    public static void openProjects() {
        MainActivity owner=running;
        if(owner==null)return;
        owner.runOnUiThread(()->{
            if(owner!=running || !owner.resumed || active!=owner.touches ||
                    owner.isFinishing() || owner.isDestroyed() || owner.openingProjects)return;
            owner.openingProjects=true;
            Intent view=new Intent(Intent.ACTION_VIEW, Uri.parse("https://github.com/NoxiousGit"))
                    .addCategory(Intent.CATEGORY_BROWSABLE);
            // Resolve a generic HTTPS browser, avoiding domain-specific deep links.
            view.setSelector(new Intent(Intent.ACTION_VIEW, Uri.parse("https://"))
                    .addCategory(Intent.CATEGORY_BROWSABLE));
            try {
                owner.launchBrowser(view);
                if(owner.testing)Log.i(TAG,"Projects ACTION_VIEW dispatched");
            } catch(android.content.ActivityNotFoundException | SecurityException unavailable) {
                owner.openingProjects=false;
                String[] messages={"No browser available.","Aucun navigateur disponible.",
                        "No browser available.","Kein Browser verfügbar.","No hay navegador disponible.",
                        "Nessun browser disponibile.","利用できるブラウザがありません。"};
                android.widget.Toast.makeText(owner,messages[GameLanguage.index(owner.gameLanguage())],
                        android.widget.Toast.LENGTH_SHORT).show();
                if(owner.testing)Log.i(TAG,"Projects browser unavailable");
            }
        });
    }

    // The only movie in this version is cut1.mov. Completion is delivered
    // on the native worker so UIKit callbacks never race a simulation tick.
    public static void playCutscene() {
        MainActivity owner = running;
        if (owner == null) return;
        java.util.concurrent.CountDownLatch done = new java.util.concurrent.CountDownLatch(1);
        owner.runOnUiThread(() -> {
            if (owner != running || !owner.resumed) { done.countDown(); return; }
            var video = new android.widget.VideoView(owner);
            owner.clip = video;
            video.setZOrderMediaOverlay(true);
            // VideoView fits the original aspect inside an opaque full-window
            // backdrop. The expanded world and the joystick stay behind it.
            FrameLayout backdrop=new FrameLayout(owner);
            backdrop.setBackgroundColor(0xff000000);
            backdrop.setOnClickListener(v->done.countDown());
            owner.side.release();
            video.setOnCompletionListener(p -> { Log.i(TAG, "Movie ended"); done.countDown(); });
            video.setOnErrorListener((p,w,e) -> {
                Log.w(TAG, "Movie unavailable " + w + "/" + e);
                done.countDown();
                return true;
            });
            video.setOnPreparedListener(p -> Log.i(TAG, "Movie ready " + p.getDuration()));
            video.setOnTouchListener((v,e) -> { if(e.getAction()==MotionEvent.ACTION_UP) done.countDown(); return true; });
            backdrop.addView(video, new FrameLayout.LayoutParams(-1,-1,Gravity.CENTER));
            owner.addContentView(backdrop,new FrameLayout.LayoutParams(-1,-1));
            video.setVideoPath(owner.files.game.resolve("Data/Movies/cut1.mov").toString());
            video.start();
        });
        try {
            for (int n=0;n<1200 && owner==running && active==owner.touches;n++)
                if (done.await(100,java.util.concurrent.TimeUnit.MILLISECONDS)) break;
        } catch (InterruptedException e) { Thread.currentThread().interrupt(); }
        owner.runOnUiThread(() -> {
            if (owner.clip == null) return;
            owner.clip.stopPlayback();
            View backdrop=(View)owner.clip.getParent();
            if(backdrop!=null && backdrop.getParent() instanceof android.view.ViewGroup)
                ((android.view.ViewGroup)backdrop.getParent()).removeView(backdrop);
            owner.clip = null;
        });
    }

    private void launch() {
        if(heldSession && running==this && resumed && surface!=null && surface.isValid()){
            heldSession=false;launcherRequested=false;touches.reset();active=touches;
            living.stop();panel.setVisibility(View.GONE);
            if(useSide)side.setVisibility(View.VISIBLE);
            preferRate(fast.isChecked()?120:sixty.isChecked()?60:36);
            getWindow().addFlags(android.view.WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON);
            startSensors();refresh();changed();return;
        }
        final Surface target = surface;
        if (busy || !resumed || target == null || !target.isValid()
                || !display.ready(surfaceWidth,surfaceHeight)) return;
        final int hz=fast.isChecked()?120:sixty.isChecked()?60:36;
        final boolean wide=expanded.isChecked();
        String language = gameLanguage();
        if (!testing) getSharedPreferences("display",MODE_PRIVATE).edit()
                .putInt("hz",hz).putBoolean("wide",wide).putBoolean("pad",lateral.isChecked()).apply();
        busy = true;
        refresh();
        living.stop();panel.setVisibility(View.GONE);
        touches.reset();
        useSide=lateral.isChecked();
        if(useSide){side.release();side.setVisibility(View.VISIBLE);}
        active = touches;
        running = this;
        preferRate(hz);
        Log.i(TAG,"Launch target="+hz+" wide="+wide+" joystick="+useSide
                +" profile="+profile.getFileName()+" surface="+surfaceWidth+"x"+surfaceHeight+" mode="+modeFor(hz));
        getWindow().addFlags(android.view.WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON);
        startSensors();
        WORK.execute(() -> {
            try {
                Files.createDirectories(profile);
                System.loadLibrary("spore");
                if (active != touches || !target.isValid()) {
                    finishTask(LauncherText.SURFACE.text());
                    return;
                }
                String result = run(files.game.toString(), profile.toString(), target,hz,wide,language);
                Log.i(TAG, "Native result " + result);
                if (result == null) finishTask(LauncherText.END.text());
                else if ("Pause".equals(result)) finishTask(LauncherText.PAUSED.text());
                else if ("RAM".equals(result)) finishTask(LauncherText.RAM.text());
                else finishTask(LauncherText.LAUNCH_ERROR.text());
            } catch (IOException | RuntimeException | LinkageError error) {
                Log.e(TAG, "Native launch failed", error);
                finishTask(LauncherText.LAUNCH_ERROR.text());
            }
        });
    }

    @Override public void surfaceCreated(SurfaceHolder holder) {}
    @Override public void surfaceChanged(SurfaceHolder holder, int format, int w, int h) {
        surfaceWidth=w;
        surfaceHeight=h;
        surface = holder.getSurface();
        if(requestedHz!=0)applySurfaceRate();
        changed();
        refresh();
    }
    @Override public void surfaceDestroyed(SurfaceHolder holder) {
        if (active == touches) active = null;
        surface = null;
        changed();
        refresh();
    }
    @Override public void onWindowFocusChanged(boolean hasFocus) {
        super.onWindowFocusChanged(hasFocus);
        if (hasFocus && resumed) immersive(true);
    }
    @Override protected void onResume() {
        super.onResume();
        openingProjects=false;
        resumed = true;
        startSensors();
        changed();
        immersive(true);
        refresh();
    }
    @Override protected void onPause() {
        resumed = false;
        if (active == touches) active = null;
        refresh();
        stopSensors();
        side.release();
        changed();
        super.onPause();
    }
    @Override protected void onDestroy() {
        if(running==this){running=null;active=null;changed();}
        super.onDestroy();
    }
}

