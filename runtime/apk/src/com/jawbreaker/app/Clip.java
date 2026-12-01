package com.jawbreaker.app;

import android.content.ClipData;
import android.content.ClipboardManager;
import android.content.Context;
import android.webkit.JavascriptInterface;

/* 클립보드 (jaw.copyText · jaw.pasteText) — WebView 의 navigator.clipboard 는 막혀 있어 여기서 (window.JBClip) */
public class Clip {
    private final ClipboardManager cm;
    Clip(Context ctx) { cm = (ClipboardManager) ctx.getSystemService(Context.CLIPBOARD_SERVICE); }

    @JavascriptInterface
    public void copy(String s) { try { cm.setPrimaryClip(ClipData.newPlainText("JawBreaker", s)); } catch (Exception e) { } }

    @JavascriptInterface
    public String paste() {
        try {
            ClipData c = cm.getPrimaryClip();
            if (c == null || c.getItemCount() < 1) return "";
            CharSequence t = c.getItemAt(0).getText();
            return t == null ? "" : t.toString();
        } catch (Exception e) { return ""; }
    }
}
