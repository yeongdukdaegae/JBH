package com.jawbreaker.app;

import android.app.Activity;
import android.content.Intent;
import android.net.Uri;
import android.os.Bundle;
import android.view.KeyEvent;
import android.view.View;
import android.view.Window;
import android.view.WindowManager;
import android.webkit.ValueCallback;
import android.webkit.WebChromeClient;
import android.webkit.WebSettings;
import android.webkit.WebView;
import android.webkit.WebViewClient;
import java.io.InputStream;

/* JawBreaker APK 실행기 — 게임 (assets/index.html · jdh build html 과 같은 C 엔진 wasm) 을 WebView 로 띄움
 *   jdh build apk 가 이것을 컴파일한 classes.dex (SDK 의 apk/apk-tpl.json) 를 넣음 · 소스 = runtime/apk/src (CI 가 Android SDK 로 d8)
 *   Locmitt 의 일련번호 방장: WebView 는 포트를 열 수 없어 여기 (Java) 가 WebSocket 방을 엶 → 게임 (jbw.mjs 의 jbwl) 이 JBLocmitt 로 씀
 *   편집기 모드 (assets/jbeditor.txt 가 있을 때 · JawBreaker Lite): 전체 화면 숨김 없이 · 글자판이 뜨면 화면을 줄임
 *   파일 열기 · 저장 = Files (JBSave) · 바깥 주소 (http · https · mailto) 는 기본 브라우저로 */
public class MainActivity extends Activity {
    private WebView web;
    private Locmitt lm;
    private Files files;
    private Alert alert;
    private boolean editor;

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
        setContentView(web);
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
        web.setSystemUiVisibility(View.SYSTEM_UI_FLAG_FULLSCREEN | View.SYSTEM_UI_FLAG_HIDE_NAVIGATION | View.SYSTEM_UI_FLAG_IMMERSIVE_STICKY
            | View.SYSTEM_UI_FLAG_LAYOUT_FULLSCREEN | View.SYSTEM_UI_FLAG_LAYOUT_HIDE_NAVIGATION | View.SYSTEM_UI_FLAG_LAYOUT_STABLE);
    }

    @Override
    public void onWindowFocusChanged(boolean focus) {
        super.onWindowFocusChanged(focus);
        if (focus && !editor) immersive();
    }

    @Override
    public boolean onKeyDown(int code, KeyEvent e) {
        if (code == KeyEvent.KEYCODE_BACK && web != null && web.canGoBack()) { web.goBack(); return true; }
        return super.onKeyDown(code, e);
    }

    @Override
    protected void onDestroy() {
        if (lm != null) lm.shutdown();
        if (web != null) web.destroy();
        super.onDestroy();
    }
}
