package com.jawbreaker.app;

import android.webkit.JavascriptInterface;
import java.io.ByteArrayOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.io.OutputStream;
import java.net.Inet4Address;
import java.net.InetAddress;
import java.net.InetSocketAddress;
import java.net.NetworkInterface;
import java.net.ServerSocket;
import java.net.Socket;
import java.nio.charset.Charset;
import java.security.MessageDigest;
import java.util.ArrayList;
import java.util.Collections;
import java.util.HashMap;
import java.util.Map;

/* Locmitt 의 일련번호 방장 (APK) — 작은 WebSocket 서버 · 게임 (jbw.mjs) 이 window.JBLocmitt 로 부름
 *   listen(포트) → 번호 (0 = 실패) · poll() → JSON [{"e":"open","s":번호,"c":연결,"a":"주소"} · {"e":"msg","c":연결,"d":"글자"} · {"e":"close","c":연결}]
 *   send(연결, 글자) · close(연결) · unlisten(번호) · lan() → 이 기기의 같은 네트워크 주소 ("192.168.…" · 없으면 "")
 *   메시지 하나 = 글자 틀 하나 (16MB 까지 · 넘으면 1009 로 닫음) · 받는 쪽 (참가자) 은 EXE (net.c) · 브라우저의 WebSocket */
public class Locmitt {
    private static final Charset UTF8 = Charset.forName("UTF-8");
    private static final int MAXMSG = 16 * 1024 * 1024;
    private final Object mu = new Object();
    private final ArrayList<String> evs = new ArrayList<String>();
    private final HashMap<Integer, ServerSocket> srvs = new HashMap<Integer, ServerSocket>();
    private final HashMap<Integer, Conn> conns = new HashMap<Integer, Conn>();
    private int nextS = 1, nextC = 1, live;

    private long evN;   /* 게임이 아직 꺼내지 않은 글자 수 */
    private void push(String ev) { synchronized (mu) { if (evs.size() < 100000 && (evN + ev.length() < 32 * 1024 * 1024 || !ev.startsWith("{\"e\":\"msg\""))) { evs.add(ev); evN += ev.length(); } } }

    static String q(String s) {   /* JSON 문자열 */
        StringBuilder b = new StringBuilder(s.length() + 8); b.append('"');
        for (int i = 0; i < s.length(); i++) {
            char c = s.charAt(i);
            if (c == '"' || c == '\\') { b.append('\\').append(c); }
            else if (c < 0x20) { b.append(String.format("\\u%04x", (int) c)); }
            else b.append(c);
        }
        return b.append('"').toString();
    }

    @JavascriptInterface
    public int listen(int port) {
        try {
            final ServerSocket ss = new ServerSocket();
            ss.setReuseAddress(true);
            ss.bind(new InetSocketAddress(port));
            final int sid;
            synchronized (mu) { sid = nextS++; srvs.put(sid, ss); }
            Thread t = new Thread(new Runnable() { public void run() { acceptLoop(sid, ss); } }, "locmitt-accept");
            t.setDaemon(true); t.start();
            return sid;
        } catch (Exception e) { return 0; }
    }

    @JavascriptInterface
    public String poll() {
        synchronized (mu) {
            if (evs.isEmpty()) return "[]";
            StringBuilder b = new StringBuilder("[");
            for (int i = 0; i < evs.size(); i++) { if (i > 0) b.append(','); b.append(evs.get(i)); }
            evs.clear(); evN = 0;
            return b.append(']').toString();
        }
    }

    @JavascriptInterface
    public void send(int c, String s) { Conn k; synchronized (mu) { k = conns.get(c); } if (k != null) k.sendText(s); }

    @JavascriptInterface
    public void close(int c) { Conn k; synchronized (mu) { k = conns.get(c); } if (k != null) k.shut(1000); }

    @JavascriptInterface
    public void unlisten(int s) {
        ServerSocket ss; synchronized (mu) { ss = srvs.remove(s); }
        if (ss != null) try { ss.close(); } catch (IOException e) { }
    }

    @JavascriptInterface
    public String lan() {   /* 사설 IPv4 — 192.168 → 10 → 172.16~31 차례로 */
        String best = ""; int rank = 9;
        try {
            for (NetworkInterface ni : Collections.list(NetworkInterface.getNetworkInterfaces())) {
                if (!ni.isUp() || ni.isLoopback()) continue;
                for (InetAddress a : Collections.list(ni.getInetAddresses())) {
                    if (!(a instanceof Inet4Address)) continue;
                    byte[] b = a.getAddress(); int b0 = b[0] & 255, b1 = b[1] & 255;
                    int r = b0 == 192 && b1 == 168 ? 0 : b0 == 10 ? 1 : b0 == 172 && b1 >= 16 && b1 <= 31 ? 2 : 9;
                    if (r < rank) { rank = r; best = a.getHostAddress(); }
                }
            }
        } catch (Exception e) { }
        return best;
    }

    void shutdown() {
        synchronized (mu) {
            for (ServerSocket ss : srvs.values()) try { ss.close(); } catch (IOException e) { }
            srvs.clear();
            for (Conn k : new ArrayList<Conn>(conns.values())) k.shut(1001);
        }
    }

    private void acceptLoop(int sid, ServerSocket ss) {
        while (!ss.isClosed()) {
            try {
                final Socket so = ss.accept();
                synchronized (mu) { if (live >= 96) { try { so.close(); } catch (IOException e) { } continue; } live++; }   /* 자리만 잡는 접속이 스레드를 쌓지 못하게 */
                final int s2 = sid;
                Thread t = new Thread(new Runnable() { public void run() { try { serve(s2, so); } finally { synchronized (mu) { live--; } } } }, "locmitt-conn");
                t.setDaemon(true); t.start();
            } catch (IOException e) { break; }
        }
    }

    private void serve(int sid, Socket so) {
        Conn k = null;
        try {
            so.setTcpNoDelay(true);
            so.setSoTimeout(15000);   /* 악수는 15 초 안에 */
            InputStream in = so.getInputStream(); OutputStream out = so.getOutputStream();
            String req = readHead(in);
            String key = null;
            if (req != null) for (String ln : req.split("\r\n")) { int i = ln.indexOf(':'); if (i > 0 && ln.substring(0, i).trim().equalsIgnoreCase("Sec-WebSocket-Key")) key = ln.substring(i + 1).trim(); }
            if (key == null) {   /* WebSocket 이 아니면 426 */
                out.write("HTTP/1.1 426 Upgrade Required\r\nContent-Type: text/plain\r\nContent-Length: 7\r\nConnection: close\r\n\r\nLocmitt".getBytes(UTF8)); out.flush(); so.close(); return;
            }
            MessageDigest sha = MessageDigest.getInstance("SHA-1");
            String acc = b64(sha.digest((key + "258EAFA5-E914-47DA-95CA-C5AB0DC85B11").getBytes(UTF8)));
            out.write(("HTTP/1.1 101 Switching Protocols\r\nUpgrade: websocket\r\nConnection: Upgrade\r\nSec-WebSocket-Accept: " + acc + "\r\n\r\n").getBytes(UTF8)); out.flush();
            so.setSoTimeout(0);
            synchronized (mu) { k = new Conn(nextC++, so, out); conns.put(k.id, k); }
            push("{\"e\":\"open\",\"s\":" + sid + ",\"c\":" + k.id + ",\"a\":" + q(so.getInetAddress().getHostAddress() + ":" + so.getPort()) + "}");
            ByteArrayOutputStream msg = new ByteArrayOutputStream(); int msgOp = 0;
            for (;;) {
                int h0 = in.read(), h1 = in.read(); if (h0 < 0 || h1 < 0) break;
                boolean fin = (h0 & 0x80) != 0; int op = h0 & 15; boolean masked = (h1 & 0x80) != 0; long len = h1 & 127;
                if (len == 126) len = (readN(in, 1) << 8) | readN(in, 1);
                else if (len == 127) { len = 0; for (int i = 0; i < 8; i++) len = (len << 8) | readN(in, 1); }
                if (len < 0 || len > MAXMSG || msg.size() + len > MAXMSG) { k.shut(1009); break; }
                byte[] mk = new byte[4]; if (masked) readFully(in, mk);
                byte[] pl = new byte[(int) len]; readFully(in, pl);
                if (masked) for (int i = 0; i < pl.length; i++) pl[i] ^= mk[i & 3];
                if (op == 8) { k.shut(1000); break; }
                if (op == 9) { k.frame(10, pl); continue; }
                if (op == 10) continue;
                if (op == 1 || op == 2) { msg.reset(); msgOp = op; }
                else if (op != 0) { k.shut(1002); break; }
                msg.write(pl, 0, pl.length);
                if (fin && msgOp != 0) {
                    String text = new String(msg.toByteArray(), UTF8);
                    push("{\"e\":\"msg\",\"c\":" + k.id + ",\"d\":" + q(text) + "}");
                    msg.reset(); msgOp = 0;
                }
            }
        } catch (Exception e) {
        } finally {
            try { so.close(); } catch (IOException e) { }
            if (k != null) { synchronized (mu) { conns.remove(k.id); } push("{\"e\":\"close\",\"c\":" + k.id + "}"); }
        }
    }

    private static String readHead(InputStream in) throws IOException {
        ByteArrayOutputStream b = new ByteArrayOutputStream(); int m = 0;
        while (b.size() < 16384) {
            int c = in.read(); if (c < 0) return null; b.write(c);
            m = (c == '\r' && (m == 0 || m == 2)) ? m + 1 : (c == '\n' && (m == 1 || m == 3)) ? m + 1 : 0;
            if (m == 4) return new String(b.toByteArray(), UTF8);
        }
        return null;
    }
    private static long readN(InputStream in, int n) throws IOException { int c = in.read(); if (c < 0) throw new IOException("eof"); return c; }
    private static void readFully(InputStream in, byte[] b) throws IOException { int o = 0; while (o < b.length) { int r = in.read(b, o, b.length - o); if (r < 0) throw new IOException("eof"); o += r; } }
    private static String b64(byte[] d) {
        final String T = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
        StringBuilder b = new StringBuilder();
        for (int i = 0; i < d.length; i += 3) {
            int v = (d[i] & 255) << 16 | (i + 1 < d.length ? (d[i + 1] & 255) << 8 : 0) | (i + 2 < d.length ? d[i + 2] & 255 : 0);
            b.append(T.charAt(v >> 18 & 63)).append(T.charAt(v >> 12 & 63)).append(i + 1 < d.length ? T.charAt(v >> 6 & 63) : '=').append(i + 2 < d.length ? T.charAt(v & 63) : '=');
        }
        return b.toString();
    }

    static class Conn {
        final int id; final Socket so; final OutputStream out; boolean closed;
        Conn(int id, Socket so, OutputStream out) { this.id = id; this.so = so; this.out = out; }
        synchronized void frame(int op, byte[] d) {
            if (closed) return;
            try {
                ByteArrayOutputStream b = new ByteArrayOutputStream(d.length + 10);
                b.write(0x80 | op);
                if (d.length < 126) b.write(d.length);
                else if (d.length < 65536) { b.write(126); b.write(d.length >> 8); b.write(d.length & 255); }
                else { b.write(127); for (int i = 7; i >= 0; i--) b.write(i >= 4 ? 0 : (d.length >>> (8 * i)) & 255); }
                b.write(d, 0, d.length);
                out.write(b.toByteArray()); out.flush();
            } catch (IOException e) { closed = true; try { so.close(); } catch (IOException x) { } }
        }
        void sendText(String s) { frame(1, s.getBytes(UTF8)); }
        void shut(int code) { frame(8, new byte[] { (byte) (code >> 8), (byte) (code & 255) }); synchronized (this) { closed = true; } try { so.close(); } catch (IOException e) { } }
    }
}
