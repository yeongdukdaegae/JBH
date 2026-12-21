package com.jawbreaker.app;

import android.app.Activity;
import android.content.Intent;
import android.net.Uri;
import android.util.Base64;
import android.webkit.JavascriptInterface;
import android.webkit.ValueCallback;
import android.webkit.WebChromeClient;
import java.io.OutputStream;

/* 파일 열기 · 저장 — WebView 는 <input type=file> 과 a.download (blob) 를 스스로 처리하지 못해 여기서
 *   열기: WebChromeClient.onShowFileChooser → 시스템 파일 고르는 창 (권한 없이)
 *   저장: window.JBSave.save(이름, base64) → 시스템 저장 창 (ACTION_CREATE_DOCUMENT · 권한 없이) → 고른 곳에 씀 */
public class Files {
    static final int REQ_OPEN = 7101, REQ_SAVE = 7102;
    private final Activity act;
    private ValueCallback<Uri[]> openCb;
    private byte[] pending;

    Files(Activity a) { act = a; }

    boolean open(ValueCallback<Uri[]> cb, WebChromeClient.FileChooserParams p) {
        if (openCb != null) openCb.onReceiveValue(null);
        openCb = cb;
        Intent i;
        try { i = p.createIntent(); } catch (Exception e) { i = new Intent(Intent.ACTION_GET_CONTENT); i.setType("*/*"); }
        i.addCategory(Intent.CATEGORY_OPENABLE);
        if (p.getMode() == WebChromeClient.FileChooserParams.MODE_OPEN_MULTIPLE) i.putExtra(Intent.EXTRA_ALLOW_MULTIPLE, true);
        if (i.getType() == null || i.getType().length() == 0 || i.getType().indexOf('.') >= 0) i.setType("*/*");   /* accept=".jb" 꼴은 MIME 이 아님 */
        try { act.startActivityForResult(i, REQ_OPEN); return true; }
        catch (Exception e) { openCb = null; return false; }
    }

    @JavascriptInterface
    public void save(final String name, String b64) {
        final byte[] b;
        try { b = Base64.decode(b64, Base64.DEFAULT); } catch (Exception e) { return; }
        act.runOnUiThread(new Runnable() { public void run() {
            pending = b;
            Intent i = new Intent(Intent.ACTION_CREATE_DOCUMENT);
            i.addCategory(Intent.CATEGORY_OPENABLE);
            i.setType("application/octet-stream");
            i.putExtra(Intent.EXTRA_TITLE, name == null || name.length() == 0 ? "file" : name);
            try { act.startActivityForResult(i, REQ_SAVE); } catch (Exception e) { pending = null; }
        } });
    }

    boolean result(int req, int code, Intent data) {
        if (req == REQ_OPEN) {
            Uri[] r = null;
            if (code == Activity.RESULT_OK && data != null) {
                if (data.getClipData() != null) {
                    int n = data.getClipData().getItemCount(); r = new Uri[n];
                    for (int k = 0; k < n; k++) r[k] = data.getClipData().getItemAt(k).getUri();
                } else if (data.getData() != null) r = new Uri[] { data.getData() };
            }
            if (openCb != null) openCb.onReceiveValue(r);
            openCb = null;
            return true;
        }
        if (req == REQ_SAVE) {
            byte[] b = pending; pending = null;
            if (code == Activity.RESULT_OK && data != null && data.getData() != null && b != null) {
                try { OutputStream o = act.getContentResolver().openOutputStream(data.getData(), "w"); o.write(b); o.close(); }
                catch (Exception e) { }
            }
            return true;
        }
        return false;
    }
}
