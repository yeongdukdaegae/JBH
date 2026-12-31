// JdhBridge.cs — JawBreaker 게임과 주고받는 C# 백엔드 도우미 (.NET 6+ · 따로 설치할 것 없음)
//
//   게임 쪽:  zer.connect("p", "ws://127.0.0.1:7000");          (웹 · EXE)
//             zer.spawn("p", "back.exe", ["--stdio"]);           (EXE 만 · 표준 입출력)
//
//   Program.cs:
//     var b = args.Contains("--stdio") ? JdhBridge.Stdio() : JdhBridge.Serve(7000);
//     b.Expose("score", a => a[0].GetInt32() * a[1].GetInt32());     // 게임의 zer.ask 에 답함 (돌려준 값은 JSON 으로)
//     b.On("hit", (v, peer) => b.Send("boom", v[0].GetInt32() + v[1].GetInt32(), peer));   // 게임의 zer.emit
//     b.Run();                                                          // 끝날 때까지 (표준 입출력이면 게임이 끝날 때 같이 끝남)
//
//   규약은 jdh_bridge.js 와 같음 (JSON 한 줄 = 메시지 하나 · call / ret / err / ev)
//   값: 숫자 · 문자열 · 배열 · bool (→ 1/0) · null (→ 0) — 객체 { } 는 게임이 받지 않음
using System;
using System.Collections.Concurrent;
using System.Collections.Generic;
using System.IO;
using System.Net;
using System.Net.WebSockets;
using System.Text;
using System.Text.Json;
using System.Threading;
using System.Threading.Tasks;

public interface IJdhPeer { void Write(string line); }

public sealed class JdhBridge
{
    readonly Dictionary<string, Func<JsonElement[], object?>> fns = new();
    readonly Dictionary<string, Action<JsonElement, IJdhPeer>> evs = new();
    readonly ConcurrentDictionary<IJdhPeer, bool> peers = new();
    Action? run;

    public JdhBridge Expose(string name, Func<JsonElement[], object?> fn) { fns[name] = fn; return this; }
    public JdhBridge On(string name, Action<JsonElement, IJdhPeer> fn) { evs[name] = fn; return this; }
    public JdhBridge Send(string name, object? v = null, IJdhPeer? peer = null)
    {
        string m = JsonSerializer.Serialize(new Dictionary<string, object?> { ["t"] = "ev", ["name"] = name, ["v"] = v ?? 0 });
        if (peer != null) peer.Write(m); else foreach (var p in peers.Keys) p.Write(m);
        return this;
    }
    public void Run() => run?.Invoke();

    void Msg(IJdhPeer peer, string line)
    {
        JsonDocument doc; try { doc = JsonDocument.Parse(line); } catch { return; }
        using (doc)
        {
            var m = doc.RootElement; if (m.ValueKind != JsonValueKind.Object || !m.TryGetProperty("t", out var t)) return;
            if (t.GetString() == "ping")   // 게임의 zer.ping (받은 시각을 그대로)
            {
                var pv = m.TryGetProperty("v", out var pvv) && pvv.ValueKind == JsonValueKind.Number ? pvv.GetDouble() : 0;
                peer.Write(JsonSerializer.Serialize(new Dictionary<string, object> { ["t"] = "pong", ["v"] = pv })); return;
            }
            if (t.GetString() == "call")
            {
                var id = m.TryGetProperty("id", out var idv) ? idv.GetInt32() : 0;
                var fn = m.TryGetProperty("fn", out var fv) ? fv.GetString() ?? "" : "";
                if (!fns.TryGetValue(fn, out var f)) { peer.Write(JsonSerializer.Serialize(new { t = "err", id, msg = $"'{fn}' 함수가 없습니다" })); return; }
                var a = new List<JsonElement>();
                if (m.TryGetProperty("args", out var av) && av.ValueKind == JsonValueKind.Array) foreach (var x in av.EnumerateArray()) a.Add(x.Clone());
                try { var v = f(a.ToArray()); peer.Write(JsonSerializer.Serialize(new Dictionary<string, object?> { ["t"] = "ret", ["id"] = id, ["v"] = v ?? 0 })); }
                catch (Exception e) { peer.Write(JsonSerializer.Serialize(new { t = "err", id, msg = e.Message })); }
            }
            else if (t.GetString() == "ev")
            {
                var name = m.TryGetProperty("name", out var nv) ? nv.GetString() ?? "" : "";
                var v = m.TryGetProperty("v", out var vv) ? vv.Clone() : default;
                if (evs.TryGetValue(name, out var f) || evs.TryGetValue("*", out f)) f(v, peer);
            }
        }
    }

    sealed class StdioPeer : IJdhPeer
    {
        readonly object lk = new();
        public void Write(string line) { lock (lk) { Console.Out.Write(line + "\n"); Console.Out.Flush(); } }
    }
    // 표준 입출력 (zer.spawn 으로 띄웠을 때) — 한 줄 = 메시지 하나 · 로그는 Console.Error 로 (stdout 은 규약 전용)
    public static JdhBridge Stdio()
    {
        var b = new JdhBridge(); var peer = new StdioPeer(); b.peers[peer] = true;
        Console.OutputEncoding = new UTF8Encoding(false); Console.InputEncoding = new UTF8Encoding(false);
        b.run = () => { string? line; while ((line = Console.In.ReadLine()) != null) if (line.Trim().Length > 0) b.Msg(peer, line); };
        return b;
    }

    sealed class WsPeer : IJdhPeer
    {
        readonly WebSocket ws; readonly SemaphoreSlim lk = new(1, 1);
        public WsPeer(WebSocket ws) { this.ws = ws; }
        public void Write(string line)
        {
            var bytes = Encoding.UTF8.GetBytes(line);
            lk.Wait(); try { ws.SendAsync(bytes, WebSocketMessageType.Text, true, CancellationToken.None).Wait(); } catch { } finally { lk.Release(); }
        }
    }
    // localhost WebSocket 서버 (zer.connect) — 127.0.0.1 에서만 받음
    public static JdhBridge Serve(int port = 7000)
    {
        var b = new JdhBridge(); var http = new HttpListener();
        http.Prefixes.Add($"http://127.0.0.1:{port}/"); http.Start();
        b.run = () =>
        {
            for (;;)
            {
                var ctx = http.GetContext();
                if (!ctx.Request.IsWebSocketRequest) { ctx.Response.StatusCode = 426; ctx.Response.Close(); continue; }
                Task.Run(async () =>
                {
                    var ws = (await ctx.AcceptWebSocketAsync(null)).WebSocket; var peer = new WsPeer(ws); b.peers[peer] = true;
                    var buf = new byte[65536]; var acc = new MemoryStream();
                    try
                    {
                        while (ws.State == WebSocketState.Open)
                        {
                            var r = await ws.ReceiveAsync(buf, CancellationToken.None);
                            if (r.MessageType == WebSocketMessageType.Close) break;
                            if (acc.Length + r.Count > 16777216) break;   // 메시지 하나 16MB 까지
                            acc.Write(buf, 0, r.Count);
                            if (r.EndOfMessage) { var s = Encoding.UTF8.GetString(acc.ToArray()); acc.SetLength(0); b.Msg(peer, s); }
                        }
                    }
                    catch { }
                    finally { b.peers.TryRemove(peer, out _); }
                });
            }
        };
        return b;
    }
}
