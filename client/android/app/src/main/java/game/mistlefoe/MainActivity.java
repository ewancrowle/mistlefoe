package game.mistlefoe;

import android.app.Activity;
import android.app.AlertDialog;
import android.content.ClipData;
import android.content.ClipboardManager;
import android.content.Intent;
import android.graphics.Color;
import android.graphics.Insets;
import android.graphics.Rect;
import android.hardware.input.InputManager;
import android.net.Uri;
import android.os.Build;
import android.os.Bundle;
import android.text.Editable;
import android.text.InputFilter;
import android.text.InputType;
import android.text.TextWatcher;
import android.view.DisplayCutout;
import android.view.InputDevice;
import android.view.KeyEvent;
import android.view.MotionEvent;
import android.view.Surface;
import android.view.SurfaceHolder;
import android.view.SurfaceView;
import android.view.View;
import android.view.WindowInsets;
import android.view.WindowInsetsController;
import android.view.WindowManager;
import android.view.inputmethod.EditorInfo;
import android.view.inputmethod.InputMethodManager;
import android.widget.EditText;
import android.widget.FrameLayout;
import android.window.OnBackInvokedDispatcher;
import java.util.Collections;
import java.util.HashMap;
import java.util.Locale;
import java.util.Map;

/** One full-screen surface that the game draws on, with invisible text fields over it. */
public final class MainActivity extends Activity implements SurfaceHolder.Callback, InputManager.InputDeviceListener {
    private FrameLayout root;
    private SurfaceView view;
    private boolean keyboard;
    private final Map<String, EditText> fields = new HashMap<>();
    private boolean settingText;

    @Override
    protected void onCreate(Bundle saved) {
        super.onCreate(saved);
        if (Build.VERSION.SDK_INT >= 28) {
            WindowManager.LayoutParams p = getWindow().getAttributes();
            p.layoutInDisplayCutoutMode = Build.VERSION.SDK_INT >= 30
                    ? WindowManager.LayoutParams.LAYOUT_IN_DISPLAY_CUTOUT_MODE_ALWAYS
                    : WindowManager.LayoutParams.LAYOUT_IN_DISPLAY_CUTOUT_MODE_SHORT_EDGES;
            getWindow().setAttributes(p);
        }
        setVolumeControlStream(android.media.AudioManager.STREAM_MUSIC);

        view = new SurfaceView(this);
        view.setFocusable(true);
        view.setFocusableInTouchMode(true);
        view.setDefaultFocusHighlightEnabled(false);
        view.setOnTouchListener((v, e) -> onFingers(e));
        view.getHolder().addCallback(this);
        root = new FrameLayout(this);
        root.addView(view, new FrameLayout.LayoutParams(-1, -1));
        root.setOnApplyWindowInsetsListener((v, insets) -> {
            measure(insets);
            return insets;
        });
        root.addOnLayoutChangeListener((v, l, t, r, b, ol, ot, or, ob) -> showPlaying());
        setContentView(root);
        view.requestFocus();
        fullScreen();
        if (Build.VERSION.SDK_INT >= 33) {
            getOnBackInvokedDispatcher().registerOnBackInvokedCallback(OnBackInvokedDispatcher.PRIORITY_DEFAULT, this::back);
        }
        // A rebuilt activity still has the link it was first opened with.
        String server = BuildConfig.DEBUG ? getIntent().getStringExtra("server") : null;
        Bridge.attach(this, saved == null ? roomIn(getIntent()) : "", server);
        getSystemService(InputManager.class).registerInputDeviceListener(this, null);
        findController();
    }

    @Override
    protected void onStart() {
        super.onStart();
        StayService.stop();
    }

    @Override
    protected void onStop() {
        super.onStop();
        if (Bridge.playing && !isFinishing()) StayService.start(this);
    }

    @Override
    protected void onDestroy() {
        getSystemService(InputManager.class).unregisterInputDeviceListener(this);
        Bridge.detach(this);
        super.onDestroy();
    }

    @Override
    protected void onNewIntent(Intent intent) {
        super.onNewIntent(intent);
        String room = roomIn(intent);
        if (!room.isEmpty()) Bridge.link(Bridge.utf8(room));
    }

    /** The room code of an invite link, or nothing. */
    private static String roomIn(Intent intent) {
        Uri u = intent.getData();
        String room = u == null || !u.isHierarchical() ? null : u.getQueryParameter("room");
        if (room == null) return "";
        room = room.replaceAll("[^A-Za-z]", "").toUpperCase(Locale.ROOT);
        return room.substring(0, Math.min(4, room.length()));
    }

    // --- screen

    @Override
    public void surfaceCreated(SurfaceHolder h) {}

    @Override
    public void surfaceChanged(SurfaceHolder h, int format, int w, int hgt) {
        if (h.getSurface() == shown) return;  // only turned or resized
        shown = h.getSurface();
        if (Build.VERSION.SDK_INT >= 30) shown.setFrameRate(60, Surface.FRAME_RATE_COMPATIBILITY_DEFAULT);
        Bridge.surface(shown);
    }

    private Surface shown;

    @Override
    public void surfaceDestroyed(SurfaceHolder h) {
        shown = null;
        Bridge.surface(null);
    }

    @Override
    public void onWindowFocusChanged(boolean focused) {
        super.onWindowFocusChanged(focused);
        if (focused) fullScreen();
    }

    @SuppressWarnings("deprecation")
    private void fullScreen() {
        if (Build.VERSION.SDK_INT >= 30) {
            getWindow().setDecorFitsSystemWindows(false);
            WindowInsetsController c = getWindow().getInsetsController();
            if (c == null) return;
            c.setSystemBarsBehavior(WindowInsetsController.BEHAVIOR_SHOW_TRANSIENT_BARS_BY_SWIPE);
            c.hide(WindowInsets.Type.systemBars());
        } else {
            root.setSystemUiVisibility(View.SYSTEM_UI_FLAG_IMMERSIVE_STICKY | View.SYSTEM_UI_FLAG_FULLSCREEN
                    | View.SYSTEM_UI_FLAG_HIDE_NAVIGATION | View.SYSTEM_UI_FLAG_LAYOUT_STABLE
                    | View.SYSTEM_UI_FLAG_LAYOUT_FULLSCREEN | View.SYSTEM_UI_FLAG_LAYOUT_HIDE_NAVIGATION);
        }
    }

    private void measure(WindowInsets insets) {
        int l = 0, t = 0, r = 0, b = 0;
        if (Build.VERSION.SDK_INT >= 30) {
            Insets i = insets.getInsets(WindowInsets.Type.displayCutout() | WindowInsets.Type.systemBars());
            l = i.left;
            t = i.top;
            r = i.right;
            b = i.bottom;
            boolean open = insets.isVisible(WindowInsets.Type.ime());
            if (keyboard && !open) blur();  // put away with its own button
            keyboard = open;
        } else if (Build.VERSION.SDK_INT >= 28) {
            DisplayCutout c = insets.getDisplayCutout();
            if (c != null) {
                l = c.getSafeInsetLeft();
                t = c.getSafeInsetTop();
                r = c.getSafeInsetRight();
                b = c.getSafeInsetBottom();
            }
        }
        Bridge.screen(getResources().getDisplayMetrics().density, l, t, r, b);
    }

    /** In a room the screen stays on, and a thumb near the edge must not mean Back. */
    void showPlaying() {
        if (Bridge.playing) getWindow().addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON);
        else getWindow().clearFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON);
        if (Build.VERSION.SDK_INT >= 29) {
            root.setSystemGestureExclusionRects(Bridge.playing
                    ? Collections.singletonList(new Rect(0, 0, root.getWidth(), root.getHeight()))
                    : Collections.emptyList());
        }
    }

    // --- fingers and keys

    private boolean onFingers(MotionEvent e) {
        int i = e.getActionIndex();
        switch (e.getActionMasked()) {
            case MotionEvent.ACTION_DOWN:
            case MotionEvent.ACTION_POINTER_DOWN:
                Bridge.touch(0, e.getPointerId(i), e.getX(i), e.getY(i));
                break;
            case MotionEvent.ACTION_UP:
            case MotionEvent.ACTION_POINTER_UP:
                Bridge.touch(1, e.getPointerId(i), e.getX(i), e.getY(i));
                blur();  // a tap beside a text field puts the keyboard away
                break;
            case MotionEvent.ACTION_MOVE:
            case MotionEvent.ACTION_CANCEL:
                int action = e.getActionMasked() == MotionEvent.ACTION_MOVE ? 2 : 3;
                for (int k = 0; k < e.getPointerCount(); k++) Bridge.touch(action, e.getPointerId(k), e.getX(k), e.getY(k));
                break;
            default:
                break;
        }
        return true;
    }

    // --- controllers

    private int controller = -1;  // its device id

    /** Some phones list a fingerprint reader as a gamepad, so it needs sticks and an A button too. */
    private static boolean isController(InputDevice d) {
        return d != null && !d.isVirtual() && d.supportsSource(InputDevice.SOURCE_GAMEPAD) && d.supportsSource(InputDevice.SOURCE_JOYSTICK)
                && d.getMotionRange(MotionEvent.AXIS_X, InputDevice.SOURCE_JOYSTICK) != null && d.hasKeys(KeyEvent.KEYCODE_BUTTON_A)[0];
    }

    private void findController() {
        InputDevice found = null;
        for (int id : InputDevice.getDeviceIds()) {
            InputDevice d = InputDevice.getDevice(id);
            if (isController(d) && (found == null || id == controller)) found = d;
        }
        int id = found == null ? -1 : found.getId();
        if (id == controller) return;
        controller = id;
        Bridge.controller(found != null, found != null && found.getVendorId() == 0x054c);
    }

    @Override
    public void onInputDeviceAdded(int id) {
        findController();
    }

    @Override
    public void onInputDeviceRemoved(int id) {
        findController();
    }

    @Override
    public void onInputDeviceChanged(int id) {
        findController();
    }

    @Override
    public boolean dispatchGenericMotionEvent(MotionEvent e) {
        if (controller < 0 || !e.isFromSource(InputDevice.SOURCE_JOYSTICK) || e.getAction() != MotionEvent.ACTION_MOVE) return super.dispatchGenericMotionEvent(e);
        Bridge.controllerAxes(e.getAxisValue(MotionEvent.AXIS_X), e.getAxisValue(MotionEvent.AXIS_Y),
                e.getAxisValue(MotionEvent.AXIS_Z), e.getAxisValue(MotionEvent.AXIS_RZ),
                Math.max(e.getAxisValue(MotionEvent.AXIS_LTRIGGER), e.getAxisValue(MotionEvent.AXIS_BRAKE)),
                Math.max(e.getAxisValue(MotionEvent.AXIS_RTRIGGER), e.getAxisValue(MotionEvent.AXIS_GAS)),
                e.getAxisValue(MotionEvent.AXIS_HAT_X), e.getAxisValue(MotionEvent.AXIS_HAT_Y));
        return true;
    }

    private boolean onController(KeyEvent e) {
        boolean press = e.getAction() == KeyEvent.ACTION_DOWN;
        if (press && typing() && e.getKeyCode() != KeyEvent.KEYCODE_BACK) {
            blur();  // typing is done on the screen; any button finishes it
            return true;
        }
        return press && e.getRepeatCount() > 0 ? e.getKeyCode() != KeyEvent.KEYCODE_BACK : Bridge.controllerButton(e.getKeyCode(), press);
    }

    @Override
    public boolean dispatchKeyEvent(KeyEvent e) {
        boolean press = e.getAction() == KeyEvent.ACTION_DOWN;
        if (controller >= 0 && (press || e.getAction() == KeyEvent.ACTION_UP) && isController(e.getDevice()) && onController(e)) return true;
        if (!typing() && (press || e.getAction() == KeyEvent.ACTION_UP)) {
            if (press && e.getRepeatCount() > 0 && e.getKeyCode() != KeyEvent.KEYCODE_BACK) return super.dispatchKeyEvent(e);
            if (Bridge.key(e.getKeyCode(), press)) return true;
        }
        return super.dispatchKeyEvent(e);
    }

    @Override
    @SuppressWarnings("deprecation")
    public void onBackPressed() {  // before Android 13
        back();
    }

    private void back() {
        if (typing()) blur();
        else Bridge.back();
    }

    // --- text fields

    private boolean typing() {
        return getCurrentFocus() instanceof EditText;
    }

    void blur() {
        if (!typing()) return;
        getSystemService(InputMethodManager.class).hideSoftInputFromWindow(root.getWindowToken(), 0);
        view.requestFocus();
    }

    void placeField(String id, int x, int y, int w, int h, String text, int max, boolean upper) {
        EditText f = fields.get(id);
        if (f == null) fields.put(id, f = makeField(id, max, upper));
        FrameLayout.LayoutParams p = (FrameLayout.LayoutParams) f.getLayoutParams();
        if (p.leftMargin != x || p.topMargin != y || p.width != w || p.height != h) {
            p.leftMargin = x;
            p.topMargin = y;
            p.width = w;
            p.height = h;
            f.setLayoutParams(p);
        }
        if (text != null && !f.isFocused() && !text.contentEquals(f.getText())) {
            settingText = true;
            f.setText(text);
            settingText = false;
        }
        f.setVisibility(View.VISIBLE);
    }

    void openField(String id) {
        EditText f = fields.get(id);
        if (f != null && f.requestFocus()) getSystemService(InputMethodManager.class).showSoftInput(f, 0);
    }

    void hideField(String id) {
        EditText f = fields.get(id);
        if (f == null) return;
        if (f.isFocused()) blur();
        f.setVisibility(View.GONE);
    }

    private EditText makeField(String id, int max, boolean upper) {
        byte[] key = Bridge.utf8(id);
        EditText f = new EditText(this);
        f.setBackground(null);
        f.setPadding(0, 0, 0, 0);
        f.setTextColor(Color.TRANSPARENT);
        f.setHighlightColor(Color.TRANSPARENT);
        f.setCursorVisible(false);
        f.setDefaultFocusHighlightEnabled(false);
        f.setLongClickable(false);
        f.setSingleLine(true);
        f.setInputType(InputType.TYPE_CLASS_TEXT | (upper
                ? InputType.TYPE_TEXT_FLAG_CAP_CHARACTERS | InputType.TYPE_TEXT_FLAG_NO_SUGGESTIONS
                : InputType.TYPE_TEXT_FLAG_CAP_SENTENCES));
        f.setImeOptions(EditorInfo.IME_FLAG_NO_EXTRACT_UI | EditorInfo.IME_FLAG_NO_FULLSCREEN
                | (id.equals("chat") ? EditorInfo.IME_ACTION_SEND : id.equals("code") ? EditorInfo.IME_ACTION_GO : EditorInfo.IME_ACTION_DONE));
        f.setFilters(new InputFilter[] {new InputFilter.LengthFilter(max)});
        int name = id.equals("name") ? R.string.field_name : id.equals("room") ? R.string.field_room
                : id.equals("code") ? R.string.field_code : R.string.field_chat;
        f.setContentDescription(getString(name));
        f.setOnFocusChangeListener((v, on) -> {
            if (on) f.setSelection(f.length());
            Bridge.fieldState(key, on, false);
        });
        f.setOnEditorActionListener((v, action, e) -> {
            if (e != null && e.getAction() != KeyEvent.ACTION_DOWN) return true;
            Bridge.fieldState(key, false, true);
            blur();
            return true;
        });
        f.addTextChangedListener(new TextWatcher() {
            @Override
            public void beforeTextChanged(CharSequence s, int a, int b, int c) {}

            @Override
            public void onTextChanged(CharSequence s, int a, int b, int c) {}

            @Override
            public void afterTextChanged(Editable s) {
                // Phones type curly apostrophes, which the game font lacks.
                if (!settingText) Bridge.fieldText(key, Bridge.utf8(s.toString().replace('\u2018', '\'').replace('\u2019', '\'')));
            }
        });
        root.addView(f, new FrameLayout.LayoutParams(0, 0));
        return f;
    }

    // --- the rest of what the game asks for

    void copy(String text) {
        getSystemService(ClipboardManager.class).setPrimaryClip(ClipData.newPlainText(getString(R.string.app_name), text));
    }

    void share(String link) {
        Intent send = new Intent(Intent.ACTION_SEND).setType("text/plain").putExtra(Intent.EXTRA_TEXT, getString(R.string.invitation, link));
        startActivity(Intent.createChooser(send, null));
    }

    void failed() {
        new AlertDialog.Builder(this).setMessage(R.string.failed).setPositiveButton(android.R.string.ok, null)
                .setOnDismissListener(d -> finish()).show();
    }
}
