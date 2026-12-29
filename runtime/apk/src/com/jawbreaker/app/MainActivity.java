package com.jawbreaker.app;

import android.app.Activity;
import android.content.Intent;
import android.graphics.Insets;
import android.net.Uri;
import android.os.Build;
import android.os.Bundle;
import android.view.InputDevice;
import android.view.KeyEvent;
import android.view.View;
import android.view.Window;
import android.view.WindowInsets;
import android.view.WindowInsetsController;
import android.view.WindowManager;
import android.webkit.ValueCallback;
import android.webkit.WebChromeClient;
import android.webkit.WebSettings;
import android.webkit.WebView;
import android.webkit.WebViewClient;
import android.widget.FrameLayout;
import android.window.OnBackInvokedCallback;
import android.window.OnBackInvokedDispatcher;
import java.io.InputStream;

/* JawBreaker APK 실행기 — 게임 (assets/index.html · jdh build html 과 같은 C 엔진 wasm) 을 WebView 로 띄움
 *   jdh build apk 가 이것을 컴파일한 classes.dex (SDK 의 apk/apk-tpl.json) 를 넣음 · 소스 = runtime/apk/src (CI 가 Android SDK 로 d8)
 *   Locmitt 의 일련번호 방장: WebView 는 포트를 열 수 없어 여기 (Java) 가 WebSocket 방을 엶 → 게임 (jbw.mjs 의 jbwl) 이 JBLocmitt 로 씀
 *   편집기 모드 (assets/jbeditor.txt 가 있을 때 · JawBreaker Lite): 전체 화면 숨김 없이 · 글자판이 뜨면 화면을 줄임
 *   파일 열기 · 저장 = Files (JBSave) · 바깥 주소 (http · https · mailto) 는 기본 브라우저로
 *   뒤로 단추: 페이지 안에서 옮겨 다녔으면 앞 페이지로 · 아니면 앱을 나감. Android 13 부터 = OnBackInvokedCallback (API 36 앱은 KEYCODE_BACK 이 오지 않음) · 그 전 = onKeyDown
 *   Android 15 부터 앱이 화면 끝까지 그려짐 (끌 수 없음) → 노치 · (편집기는 막대 · 글자판도) 자리를 여백으로 비움 */
public class MainActivity extends Activity {
    private WebView web;
    private Locmitt lm;
    private Files files;
    private Alert alert;
    private boolean editor;
    private Object back;   /* 지금 등록한 뒤로 단추 처리 (Android 13+) */

    @Override
    protected void onCreate(Bundle state) {
        super.onCreate(state);
        requestWindowFeature(Window.FEATURE_NO_TITLE);
        editor = hasAsset("jbeditor.txt");
        if (editor) getWindow().setSoftInputMode(WindowManager.LayoutParams.SOFT_INPUT_ADJUST_RESIZE);
        web = new WebView(this);
        WebSettings s = web.getSettings();
        s.setJavaScriptEnabled(true);
        s.setDomStorageEnabled(true);
        s.setAllowFileAccess(true);
        s.setAllowFileAccessFromFileURLs(true);
        s.setAllowUniversalAccessFromFileURLs(true);
        s.setMediaPlaybackRequiresUserGesture(false);
        s.setSupportZoom(false);
        files = new Files(this);
        web.setWebViewClient(new WebViewClient() {
            @Override
            public void doUpdateVisitedHistory(WebView v, String url, boolean reload) { backSync(); }
            @Override
            public void onUnhandledKeyEvent(WebView v, KeyEvent e) { if (!padKey(e)) super.onUnhandledKeyEvent(v, e); }   /* 페이지가 쓰지 않은 패드 버튼도 뒤로 단추로 바뀌지 않게 */
            @Override
            public boolean shouldOverrideUrlLoading(WebView v, String url) {
                if (url != null && (url.startsWith("http:") || url.startsWith("https:") || url.startsWith("mailto:"))) {
                    try { startActivity(new Intent(Intent.ACTION_VIEW, Uri.parse(url))); } catch (Exception e) { }
                    return true;
                }
                return false;
            }
        });
        web.setWebChromeClient(new WebChromeClient() {   /* alert · confirm · prompt 창 + 파일 고르는 창 */
            @Override
            public boolean onShowFileChooser(WebView v, ValueCallback<Uri[]> cb, FileChooserParams p) { return files.open(cb, p); }
        });
        web.addJavascriptInterface(files, "JBSave");
        web.setBackgroundColor(editor ? 0xff1e1f22 : 0xff000000);
        lm = new Locmitt();
        web.addJavascriptInterface(lm, "JBLocmitt");
        alert = new Alert(this);
        web.addJavascriptInterface(alert, "JBAlert");   /* jaw.setAlert · jaw.clearAlert */
        web.addJavascriptInterface(new Clip(this), "JBClip");   /* jaw.copyText · jaw.pasteText */
        FrameLayout root = new FrameLayout(this);
        root.setBackgroundColor(editor ? 0xff1e1f22 : 0xff000000);
        root.addView(web, new FrameLayout.LayoutParams(FrameLayout.LayoutParams.MATCH_PARENT, FrameLayout.LayoutParams.MATCH_PARENT));
        if (Build.VERSION.SDK_INT >= 35) root.setOnApplyWindowInsetsListener(new View.OnApplyWindowInsetsListener() {
            @Override
            public WindowInsets onApplyWindowInsets(View v, WindowInsets w) {
                Insets i = w.getInsets(editor ? WindowInsets.Type.systemBars() | WindowInsets.Type.displayCutout() | WindowInsets.Type.ime() : WindowInsets.Type.displayCutout());
                v.setPadding(i.left, i.top, i.right, i.bottom);
                return WindowInsets.CONSUMED;
            }
        });
        setContentView(root);
        if (!editor) immersive();
        web.loadUrl("file:///android_asset/index.html");
    }

    private boolean hasAsset(String n) {
        try { InputStream i = getAssets().open(n); i.close(); return true; } catch (Exception e) { return false; }
    }

    @Override
    protected void onActivityResult(int req, int code, Intent data) {
        if (files != null && files.result(req, code, data)) return;
        super.onActivityResult(req, code, data);
    }

    @Override
    public void onRequestPermissionsResult(int req, String[] names, int[] got) {
        super.onRequestPermissionsResult(req, names, got);
        if (alert != null) alert.permitted(req);
    }

    private void immersive() {
        if (Build.VERSION.SDK_INT >= 30) {
            WindowInsetsController c = getWindow().getInsetsController(); if (c == null) return;
            if (Build.VERSION.SDK_INT < 35) getWindow().setDecorFitsSystemWindows(false);
            c.setSystemBarsBehavior(WindowInsetsController.BEHAVIOR_SHOW_TRANSIENT_BARS_BY_SWIPE);
            c.hide(WindowInsets.Type.systemBars()); return;
        }
        web.setSystemUiVisibility(View.SYSTEM_UI_FLAG_FULLSCREEN | View.SYSTEM_UI_FLAG_HIDE_NAVIGATION | View.SYSTEM_UI_FLAG_IMMERSIVE_STICKY
            | View.SYSTEM_UI_FLAG_LAYOUT_FULLSCREEN | View.SYSTEM_UI_FLAG_LAYOUT_HIDE_NAVIGATION | View.SYSTEM_UI_FLAG_LAYOUT_STABLE);
    }

    @Override
    public void onWindowFocusChanged(boolean focus) {
        super.onWindowFocusChanged(focus);
        if (focus && !editor) immersive();
    }

    private void backSync() {   /* 돌아갈 페이지가 있을 때만 뒤로 단추를 받음 — 없으면 시스템이 앱을 나가게 함 */
        if (Build.VERSION.SDK_INT < 33 || web == null) return;
        boolean want = web.canGoBack(); if (want == (back != null)) return;
        if (want) {
            OnBackInvokedCallback c = new OnBackInvokedCallback() { @Override public void onBackInvoked() { if (web != null && web.canGoBack()) web.goBack(); } };
            getOnBackInvokedDispatcher().registerOnBackInvokedCallback(OnBackInvokedDispatcher.PRIORITY_DEFAULT, c); back = c;
        } else { getOnBackInvokedDispatcher().unregisterOnBackInvokedCallback((OnBackInvokedCallback) back); back = null; }
    }

    /* 게임패드 버튼: 게임에 넘기고 여기서 끝냄 — 처리되지 않으면 Android 가 B 를 뒤로 단추로 바꿔 앱이 나가짐 */
    private boolean padKey(KeyEvent e) {
        return !editor && (KeyEvent.isGamepadButton(e.getKeyCode()) || (e.getKeyCode() == KeyEvent.KEYCODE_BACK && (e.getSource() & InputDevice.SOURCE_GAMEPAD) == InputDevice.SOURCE_GAMEPAD));
    }

    @Override
    public boolean dispatchKeyEvent(KeyEvent e) {
        if (padKey(e)) {
            if (web != null) web.dispatchKeyEvent(e);
            return true;
        }
        return super.dispatchKeyEvent(e);
    }

    @Override
    public boolean onKeyDown(int code, KeyEvent e) {
        /* 13 부터는 콜백만 — 누름은 여기로도 와서, 먼저 돌아가 버리면 콜백이 풀리고 뗄 때 시스템이 앱을 나가게 함 */
        if (code == KeyEvent.KEYCODE_BACK && Build.VERSION.SDK_INT < 33 && web != null && web.canGoBack()) { web.goBack(); return true; }
        return super.onKeyDown(code, e);
    }

    @Override
    protected void onDestroy() {
        if (lm != null) lm.shutdown();
        if (web != null) web.destroy();
        super.onDestroy();
    }
}
