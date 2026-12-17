// JawBreaker Dev. (맥) — 웹 Dev. (lite/out/jbdev.html) 를 띄우는 작은 셸
//   진짜 폴더 열기 · 저장 · jdh 명령 (실행 파일 내보내기) 만 맥이 맡음 (나머지 편집 · ▶ 실행은 웹 Dev. 그대로)
//   다리: window.webkit.messageHandlers.jdh.postMessage({op: "open" | "save" | "jdh", …}) ↔ jdhNativeOpen · jdhNativeSaved · jdhNativeLog
//   빌드: tools/mac/devapp/build.sh (swiftc · 맥에서)
import Cocoa
import WebKit

final class Bridge: NSObject, WKScriptMessageHandler, WKUIDelegate, WKNavigationDelegate {
    weak var web: WKWebView?
    var proc: Process?

    func js(_ fn: String, _ args: [Any]) {
        guard let d = try? JSONSerialization.data(withJSONObject: args), let a = String(data: d, encoding: .utf8) else { return }
        let src = "\(fn)(...\(a))"
        DispatchQueue.main.async { self.web?.evaluateJavaScript(src, completionHandler: nil) }
    }
    func log(_ t: String, _ kind: String = "sys") { js("jdhNativeLog", [t, kind]) }

    func userContentController(_ uc: WKUserContentController, didReceive msg: WKScriptMessage) {
        guard let m = msg.body as? [String: Any], let op = m["op"] as? String else { return }
        switch op {
        case "open": openFolder()
        case "save": save(m)
        case "jdh": runJdh(m)
        default: break
        }
    }

    // ---------- 폴더 열기: 프로젝트 파일을 모두 읽어 웹 Dev. 로 (build · .git · 숨은 파일 빼고 · 큰 파일 빼고) ----------
    func openFolder() {
        let p = NSOpenPanel(); p.canChooseDirectories = true; p.canChooseFiles = false; p.allowsMultipleSelection = false
        p.message = "프로젝트 폴더 (project.jbs 가 있는 곳) 를 고르십시오"
        guard p.runModal() == .OK, let url = p.url else { return }
        var list: [[String: Any]] = []; var total = 0
        let fm = FileManager.default
        if let en = fm.enumerator(at: url, includingPropertiesForKeys: [.isDirectoryKey, .fileSizeKey], options: [.skipsHiddenFiles]) {
            for case let f as URL in en {
                let rel = String(f.path.dropFirst(url.path.count + 1))
                let top = rel.split(separator: "/").first.map(String.init) ?? rel
                if top == "build" || top == "recordings" { en.skipDescendants(); continue }
                let v = try? f.resourceValues(forKeys: [.isDirectoryKey, .fileSizeKey])
                if v?.isDirectory == true { list.append(["path": rel, "dir": true]); continue }
                let sz = v?.fileSize ?? 0
                if sz > 16 << 20 || total + sz > 200 << 20 { continue }
                guard let d = try? Data(contentsOf: f) else { continue }
                total += sz; list.append(["path": rel, "b64": d.base64EncodedString()])
            }
        }
        js("jdhNativeOpen", [url.path, url.lastPathComponent, list])
    }

    // ---------- 저장: files = {경로: 글자 | data:…;base64,…} · 지운 파일은 그대로 둠 (안전) ----------
    func save(_ m: [String: Any]) {
        guard let dir = m["dir"] as? String, let files = m["files"] as? [String: String] else { return }
        let root = URL(fileURLWithPath: dir, isDirectory: true); let fm = FileManager.default
        var bad = ""
        func safe(_ p: String) -> Bool { !p.hasPrefix("/") && !p.split(separator: "/").contains("..") && !p.isEmpty }
        for d in (m["dirs"] as? [String]) ?? [] where safe(d) { try? fm.createDirectory(at: root.appendingPathComponent(d), withIntermediateDirectories: true) }
        for (p, v) in files {
            guard safe(p) else { bad = p; continue }
            let u = root.appendingPathComponent(p)
            try? fm.createDirectory(at: u.deletingLastPathComponent(), withIntermediateDirectories: true)
            var data: Data?
            if v.hasPrefix("data:"), let c = v.firstIndex(of: ","), v[..<c].hasSuffix(";base64") { data = Data(base64Encoded: String(v[v.index(after: c)...])) }
            else { data = v.data(using: .utf8) }
            if let d = data, let old = try? Data(contentsOf: u), old == d { continue }   // 같으면 쓰지 않음 (고친 때 유지)
            do { try data?.write(to: u, options: .atomic) } catch { bad = p }
        }
        js("jdhNativeSaved", [bad.isEmpty, bad])
    }

    // ---------- jdh 명령: 출력 줄을 로그로 ----------
    func jdhPath() -> String {
        let besides = Bundle.main.bundleURL.deletingLastPathComponent().appendingPathComponent("bin/jdh").path
        if FileManager.default.isExecutableFile(atPath: besides) { return besides }
        let home = NSHomeDirectory()
        for c in ["\(home)/.local/bin/jdh", "\(home)/Library/Application Support/jdh/bin/jdh", "/usr/local/bin/jdh", "/opt/homebrew/bin/jdh"] where FileManager.default.isExecutableFile(atPath: c) { return c }
        return "jdh"
    }
    func runJdh(_ m: [String: Any]) {
        guard let dir = m["dir"] as? String, let args = m["args"] as? [String] else { return }
        if let p = proc, p.isRunning { log("⏳ 앞의 jdh 명령이 아직 돌고 있습니다"); return }
        let p = Process(); p.executableURL = URL(fileURLWithPath: jdhPath()); p.arguments = args
        p.currentDirectoryURL = URL(fileURLWithPath: dir, isDirectory: true)
        var env = ProcessInfo.processInfo.environment
        env["PATH"] = "\(NSHomeDirectory())/.local/bin:/opt/homebrew/bin:/usr/local/bin:" + (env["PATH"] ?? "/usr/bin:/bin")
        p.environment = env
        let pipe = Pipe(); p.standardOutput = pipe; p.standardError = pipe
        var buf = Data()
        pipe.fileHandleForReading.readabilityHandler = { h in
            let d = h.availableData; if d.isEmpty { return }
            buf.append(d)
            while let nl = buf.firstIndex(of: 10) {
                let line = String(decoding: buf[..<nl], as: UTF8.self); buf.removeSubrange(...nl)
                self.log(line, line.hasPrefix("✖") ? "err" : "sys")
            }
        }
        p.terminationHandler = { q in
            pipe.fileHandleForReading.readabilityHandler = nil
            if !buf.isEmpty { self.log(String(decoding: buf, as: UTF8.self)) }
            self.log(q.terminationStatus == 0 ? "✔ jdh 끝" : "✖ jdh 실패 (종료 코드 \(q.terminationStatus))", q.terminationStatus == 0 ? "sys" : "err")
            if q.terminationStatus == 0 { DispatchQueue.main.async { NSWorkspace.shared.activateFileViewerSelecting([URL(fileURLWithPath: dir)]) } }
        }
        do { try p.run(); proc = p } catch { log("✖ jdh 를 실행하지 못했습니다 (\(jdhPath())) — JDH 맥판을 설치하십시오", "err") }
    }

    // ---------- alert · confirm · 새 창 링크 ----------
    func webView(_ w: WKWebView, runJavaScriptAlertPanelWithMessage t: String, initiatedByFrame f: WKFrameInfo, completionHandler done: @escaping () -> Void) {
        let a = NSAlert(); a.messageText = t; a.runModal(); done()
    }
    func webView(_ w: WKWebView, runJavaScriptConfirmPanelWithMessage t: String, initiatedByFrame f: WKFrameInfo, completionHandler done: @escaping (Bool) -> Void) {
        let a = NSAlert(); a.messageText = t; a.addButton(withTitle: "확인"); a.addButton(withTitle: "취소"); done(a.runModal() == .alertFirstButtonReturn)
    }
    func webView(_ w: WKWebView, createWebViewWith c: WKWebViewConfiguration, for a: WKNavigationAction, windowFeatures wf: WKWindowFeatures) -> WKWebView? {
        if let u = a.request.url { NSWorkspace.shared.open(u) }   // 링크 = 기본 브라우저
        return nil
    }
    func webView(_ w: WKWebView, runOpenPanelWith p: WKOpenPanelParameters, initiatedByFrame f: WKFrameInfo, completionHandler done: @escaping ([URL]?) -> Void) {
        let o = NSOpenPanel(); o.allowsMultipleSelection = p.allowsMultipleSelection; o.canChooseDirectories = p.allowsDirectories
        done(o.runModal() == .OK ? o.urls : nil)
    }
}

final class AppDelegate: NSObject, NSApplicationDelegate {
    var win: NSWindow!; let bridge = Bridge()
    func applicationDidFinishLaunching(_ n: Notification) {
        buildMenu()
        let cfg = WKWebViewConfiguration()
        cfg.userContentController.add(bridge, name: "jdh")
        cfg.preferences.setValue(true, forKey: "developerExtrasEnabled")
        let web = WKWebView(frame: .zero, configuration: cfg)
        web.uiDelegate = bridge; web.navigationDelegate = bridge; bridge.web = web
        win = NSWindow(contentRect: NSRect(x: 0, y: 0, width: 1280, height: 820), styleMask: [.titled, .closable, .miniaturizable, .resizable], backing: .buffered, defer: false)
        win.title = "JawBreaker Dev."; win.center(); win.setFrameAutosaveName("JawBreakerDev"); win.contentView = web
        win.makeKeyAndOrderFront(nil)
        if let res = Bundle.main.resourceURL { web.loadFileURL(res.appendingPathComponent("jbdev.html"), allowingReadAccessTo: res) }
        NSApp.activate(ignoringOtherApps: true)
    }
    func applicationShouldTerminateAfterLastWindowClosed(_ s: NSApplication) -> Bool { true }
    func buildMenu() {
        let main = NSMenu()
        let app = NSMenuItem(); main.addItem(app)
        let am = NSMenu(); am.addItem(withTitle: "JawBreaker Dev. 끝내기", action: #selector(NSApplication.terminate(_:)), keyEquivalent: "q"); app.submenu = am
        let edit = NSMenuItem(); main.addItem(edit)
        let em = NSMenu(title: "편집")   // ⌘C · ⌘V · ⌘X · ⌘A · ⌘Z 가 웹 편집기에 가게
        em.addItem(withTitle: "되돌리기", action: Selector(("undo:")), keyEquivalent: "z")
        em.addItem(withTitle: "다시 하기", action: Selector(("redo:")), keyEquivalent: "Z")
        em.addItem(.separator())
        em.addItem(withTitle: "잘라내기", action: #selector(NSText.cut(_:)), keyEquivalent: "x")
        em.addItem(withTitle: "복사", action: #selector(NSText.copy(_:)), keyEquivalent: "c")
        em.addItem(withTitle: "붙여넣기", action: #selector(NSText.paste(_:)), keyEquivalent: "v")
        em.addItem(withTitle: "모두 선택", action: #selector(NSText.selectAll(_:)), keyEquivalent: "a")
        edit.submenu = em
        NSApp.mainMenu = main
    }
}

let app = NSApplication.shared
let delegate = AppDelegate()
app.delegate = delegate
app.setActivationPolicy(.regular)
app.run()
