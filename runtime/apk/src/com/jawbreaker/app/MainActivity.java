package com.jawbreaker.app;

import android.app.Activity;
import android.os.Bundle;
import android.view.KeyEvent;
import android.view.View;
import android.view.Window;
import android.webkit.WebSettings;
import android.webkit.WebView;
import android.webkit.WebViewClient;

/* JawBreaker APK 실행기 — 게임 (assets/index.html · jdh build html 과 같은 C 엔진 wasm) 을 WebView 로 띄움
 *   jdh build apk 가 이것을 컴파일한 classes.dex (SDK 의 apk/apk-tpl.json) 를 넣음 · 소스 = runtime/apk/src (CI 가 Android SDK 로 d8)
 *   Locmitt 의 일련번호 방장: WebView 는 포트를 열 수 없어 여기 (Java) 가 WebSocket 방을 엶 → 게임 (jbw.mjs 의 jbwl) 이 JBLocmitt 로 씀 */
public class MainActivity extends Activity {
    private WebView web;
    private Locmitt lm;

    @Override
    protected void onCreate(Bundle state) {
        super.onCreate(state);
        requestWindowFeature(Window.FEATURE_NO_TITLE);
        web = new WebView(this);
        WebSettings s = web.getSettings();
        s.setJavaScriptEnabled(true);
        s.setDomStorageEnabled(true);
        s.setAllowFileAccess(true);
        s.setAllowFileAccessFromFileURLs(true);
        s.setAllowUniversalAccessFromFileURLs(true);
        s.setMediaPlaybackRequiresUserGesture(false);
        s.setSupportZoom(false);
        web.setWebViewClient(new WebViewClient());
        web.setBackgroundColor(0xff000000);
        lm = new Locmitt();
        web.addJavascriptInterface(lm, "JBLocmitt");
        web.addJavascriptInterface(new Clip(this), "JBClip");   /* jaw.copyText · jaw.pasteText */
        setContentView(web);
        immersive();
        web.loadUrl("file:///android_asset/index.html");
    }

    private void immersive() {
        web.setSystemUiVisibility(View.SYSTEM_UI_FLAG_FULLSCREEN | View.SYSTEM_UI_FLAG_HIDE_NAVIGATION | View.SYSTEM_UI_FLAG_IMMERSIVE_STICKY
            | View.SYSTEM_UI_FLAG_LAYOUT_FULLSCREEN | View.SYSTEM_UI_FLAG_LAYOUT_HIDE_NAVIGATION | View.SYSTEM_UI_FLAG_LAYOUT_STABLE);
    }

    @Override
    public void onWindowFocusChanged(boolean focus) {
        super.onWindowFocusChanged(focus);
        if (focus) immersive();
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
