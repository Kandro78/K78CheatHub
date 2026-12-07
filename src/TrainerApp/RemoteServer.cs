using System.IO;
using System.Net;
using System.Net.NetworkInformation;
using System.Net.Sockets;
using System.Security.Cryptography;
using System.Text;
using System.Text.Json;

namespace TrainerApp;

// Opt-in local Wi-Fi phone / tablet companion server over TcpListener (needs no admin URLACL).
// Every request requires the CSPRNG session token from the QR code URL; no CORS headers are sent.
internal sealed class RemoteServer : IDisposable
{
    readonly TcpListener listener;
    readonly byte[] tokenBytes;
    readonly Action<RemoteCommand> onCommand;
    readonly CancellationTokenSource cts = new();
    volatile string snapshotJson = "{\"game\":\"K78 Cheat Hub\",\"status\":\"\",\"connected\":false,\"presets\":[],\"rows\":[]}";

    public string Token { get; }
    public int Port { get; }
    public string Url { get; }

    public sealed record RemoteCommand(string Op, string Id, double Value, string? Text, string? Key);

    public RemoteServer(Action<RemoteCommand> onCommand, bool loopbackOnly = false)
    {
        this.onCommand = onCommand;
        Token = Convert.ToHexString(RandomNumberGenerator.GetBytes(12)).ToLowerInvariant();
        tokenBytes = Encoding.ASCII.GetBytes(Token);
        listener = new TcpListener(loopbackOnly ? IPAddress.Loopback : IPAddress.Any, 0);
        listener.Start();
        Port = ((IPEndPoint)listener.LocalEndpoint).Port;
        var host = loopbackOnly ? "127.0.0.1" : LanIp() ?? "127.0.0.1";
        Url = $"http://{host}:{Port}/?t={Token}";
        _ = Task.Run(AcceptLoop);
    }

    public void UpdateSnapshot(string json) => snapshotJson = json;

    async Task AcceptLoop()
    {
        while (!cts.IsCancellationRequested)
        {
            TcpClient client;
            try { client = await listener.AcceptTcpClientAsync(cts.Token); }
            catch { break; }
            _ = Task.Run(() => HandleClient(client));
        }
    }

    async Task HandleClient(TcpClient client)
    {
        using (client)
        {
            try
            {
                using var timeout = new CancellationTokenSource(TimeSpan.FromSeconds(5));
                using var linked = CancellationTokenSource.CreateLinkedTokenSource(cts.Token, timeout.Token);
                using var stream = client.GetStream();
                var buf = new byte[8192];
                int total = 0, headerEnd = -1;
                while (total < buf.Length)
                {
                    int n = await stream.ReadAsync(buf.AsMemory(total, buf.Length - total), linked.Token);
                    if (n <= 0) return;
                    total += n;
                    headerEnd = IndexOfHeaderEnd(buf, total);
                    if (headerEnd >= 0) break;
                }
                if (headerEnd < 0) { await WriteResponse(stream, "413 Content Too Large", "text/plain", "Request too large"u8.ToArray()); return; }

                var headerText = Encoding.ASCII.GetString(buf, 0, headerEnd);
                var lines = headerText.Split("\r\n");
                var reqParts = lines[0].Split(' ');
                if (reqParts.Length < 2) return;
                string method = reqParts[0], target = reqParts[1];

                int contentLen = 0;
                string? headerToken = null;
                foreach (var h in lines.Skip(1))
                {
                    if (h.StartsWith("Content-Length:", StringComparison.OrdinalIgnoreCase))
                        int.TryParse(h.AsSpan(15).Trim(), out contentLen);
                    else if (h.StartsWith("X-K78-Token:", StringComparison.OrdinalIgnoreCase))
                        headerToken = h.Substring(12).Trim();
                }
                if (contentLen < 0 || headerEnd + 4 + contentLen > buf.Length)
                {
                    await WriteResponse(stream, "413 Content Too Large", "text/plain", "Payload too large"u8.ToArray());
                    return;
                }
                int bodyStart = headerEnd + 4;
                while (total < bodyStart + contentLen)
                {
                    int n = await stream.ReadAsync(buf.AsMemory(total, bodyStart + contentLen - total), linked.Token);
                    if (n <= 0) return;
                    total += n;
                }

                string path = target, query = "";
                int qIdx = target.IndexOf('?');
                if (qIdx >= 0) { path = target.Substring(0, qIdx); query = target.Substring(qIdx + 1); }

                if (method == "GET" && path == "/")
                {
                    var qToken = QueryParam(query, "t");
                    if (!ValidToken(qToken)) { await WriteResponse(stream, "403 Forbidden", "text/plain", "Forbidden"u8.ToArray()); return; }
                    var html = Encoding.UTF8.GetBytes(PageHtml.Replace("__TOKEN__", Token));
                    await WriteResponse(stream, "200 OK", "text/html; charset=utf-8", html);
                    return;
                }

                if (!ValidToken(headerToken))
                {
                    await WriteResponse(stream, "403 Forbidden", "application/json", "{\"error\":\"forbidden\"}"u8.ToArray());
                    return;
                }

                if (method == "GET" && path == "/state")
                {
                    await WriteResponse(stream, "200 OK", "application/json; charset=utf-8", Encoding.UTF8.GetBytes(snapshotJson));
                    return;
                }

                if (method == "POST" && path == "/cmd")
                {
                    using var doc = JsonDocument.Parse(buf.AsMemory(bodyStart, contentLen));
                    var root = doc.RootElement;
                    string op = root.TryGetProperty("op", out var opEl) ? opEl.GetString() ?? "" : "";
                    string id = root.TryGetProperty("id", out var idEl) ? idEl.GetString() ?? "" : "";
                    double val = root.TryGetProperty("value", out var vEl) && vEl.TryGetDouble(out var d) ? d : 0;
                    string? text = root.TryGetProperty("text", out var tEl) ? tEl.GetString() : null;
                    string? key = root.TryGetProperty("key", out var kEl) ? kEl.GetString() : null;
                    onCommand(new RemoteCommand(op, id, val, text, key));
                    await WriteResponse(stream, "200 OK", "application/json", "{\"ok\":true}"u8.ToArray());
                    return;
                }

                await WriteResponse(stream, "404 Not Found", "text/plain", "Not found"u8.ToArray());
            }
            catch { }
        }
    }

    bool ValidToken(string? candidate)
    {
        if (candidate == null || candidate.Length != tokenBytes.Length) return false;
        return CryptographicOperations.FixedTimeEquals(Encoding.ASCII.GetBytes(candidate), tokenBytes);
    }

    static string? QueryParam(string query, string name)
    {
        foreach (var part in query.Split('&', StringSplitOptions.RemoveEmptyEntries))
        {
            int eq = part.IndexOf('=');
            if (eq > 0 && part.Substring(0, eq) == name) return Uri.UnescapeDataString(part.Substring(eq + 1));
        }
        return null;
    }

    static int IndexOfHeaderEnd(byte[] buf, int len)
    {
        for (int i = 0; i <= len - 4; i++)
            if (buf[i] == '\r' && buf[i + 1] == '\n' && buf[i + 2] == '\r' && buf[i + 3] == '\n') return i;
        return -1;
    }

    static async Task WriteResponse(NetworkStream stream, string status, string contentType, byte[] body)
    {
        var hdr = $"HTTP/1.1 {status}\r\nContent-Type: {contentType}\r\nContent-Length: {body.Length}\r\nCache-Control: no-store\r\nContent-Security-Policy: default-src 'self' 'unsafe-inline'\r\nConnection: close\r\n\r\n";
        var hdrBytes = Encoding.ASCII.GetBytes(hdr);
        await stream.WriteAsync(hdrBytes);
        await stream.WriteAsync(body);
    }

    static string? LanIp()
    {
        try
        {
            foreach (var ni in NetworkInterface.GetAllNetworkInterfaces())
            {
                if (ni.OperationalStatus != OperationalStatus.Up || ni.NetworkInterfaceType is NetworkInterfaceType.Loopback or NetworkInterfaceType.Tunnel)
                    continue;
                foreach (var ua in ni.GetIPProperties().UnicastAddresses)
                    if (ua.Address.AddressFamily == AddressFamily.InterNetwork && !IPAddress.IsLoopback(ua.Address) && !ua.Address.ToString().StartsWith("169.254.", StringComparison.Ordinal))
                        return ua.Address.ToString();
            }
        }
        catch { }
        return null;
    }

    public void Dispose()
    {
        cts.Cancel();
        try { listener.Stop(); } catch { }
        cts.Dispose();
    }

    const string PageHtml = """
<!doctype html>
<html lang="en">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1,maximum-scale=1">
<title>K78 Cheat Hub</title>
<style>
*{box-sizing:border-box}
body{margin:0;background:#070709;color:#f4f4f5;font:15px/1.35 system-ui,-apple-system,sans-serif;padding:12px 12px 48px}
.hdr{background:#111115;border:1px solid #27272a;border-radius:18px;padding:12px 15px;margin-bottom:10px;position:sticky;top:8px;z-index:5}
.title{font-weight:800;font-size:17px}
.sub{font-size:12px;color:#a1a1aa;margin-top:3px;display:flex;align-items:center;gap:7px}
.dot{width:8px;height:8px;border-radius:50%;background:#71717a;flex:none}
.dot.Good{background:#6fd08c}.dot.Wait{background:#e0af68}
input,select,button{font:inherit;color:#f4f4f5;background:#18181b;border:1px solid #2e2e34;border-radius:14px;padding:8px 11px}
input{width:100%}
.bar{display:flex;gap:8px;margin-bottom:12px}
.grp{font-size:11px;letter-spacing:.12em;text-transform:uppercase;color:#a1a1aa;margin:16px 4px 6px;font-weight:700}
.card{background:#0d0d10;border:1px solid #1f1f24;border-radius:16px;overflow:hidden}
.row{padding:11px 13px;border-bottom:1px solid #18181c;display:flex;flex-wrap:wrap;align-items:center;justify-content:space-between;gap:8px}
.row:last-child{border-bottom:0}
.row.on{background:#1f0a0f}
.lbl{flex:1 1 160px;font-weight:500}
.note{font-size:11px;color:#8b8b94;font-weight:400}
.ctrls{display:flex;flex-wrap:wrap;gap:6px;align-items:center}
.sw{width:44px;height:25px;border-radius:13px;background:#2a2a31;position:relative;border:0;padding:0;cursor:pointer}
.sw::after{content:'';position:absolute;top:3px;left:3px;width:19px;height:19px;border-radius:50%;background:#d4d4d8;transition:.14s}
.sw.on{background:#ef233c}.sw.on::after{left:22px;background:#fff}
.btn{background:#101d38;border-color:#234278;color:#b4cfff;font-weight:600;cursor:pointer}
.pin{background:transparent;border:0;padding:4px 6px;color:#71717a;font-size:16px;cursor:pointer}
.pin.on{color:#ef233c}
.toast{position:fixed;bottom:12px;left:12px;right:12px;background:#14281b;border:1px solid #2b5439;color:#d5f2df;padding:9px 14px;border-radius:14px;font-size:13px;display:none;z-index:9}
.toast.bad{background:#2d0e14;border-color:#5c222e;color:#ffd6db}
</style>
</head>
<body>
<div class="hdr">
  <div class="title" id="game">K78 Cheat Hub</div>
  <div class="sub"><span class="dot" id="dot"></span><span id="status"></span></div>
</div>
<div class="bar"><input id="q" placeholder="Search cheats"></div>
<div id="list"></div>
<div class="toast" id="toast"></div>
<script>
const T = "__TOKEN__";
history.replaceState(null, "", "/");
let lastSig = "", q = "", draft = {};
document.getElementById("q").addEventListener("input", e => { q = e.target.value.trim().toLowerCase(); lastSig = ""; render(window._st); });
async function cmd(body) {
  await fetch("/cmd", { method: "POST", headers: { "Content-Type": "application/json", "X-K78-Token": T }, body: JSON.stringify(body) });
  poll();
}
function render(st) {
  if (!st) return;
  document.getElementById("game").textContent = st.game;
  document.getElementById("status").textContent = st.status;
  document.getElementById("dot").className = "dot " + (st.tone || "");
  const t = document.getElementById("toast");
  if (st.toast) { t.textContent = st.toast; t.className = "toast" + (st.toastBad ? " bad" : ""); t.style.display = "block"; }
  else t.style.display = "none";
  const sig = JSON.stringify([st.connected, q, st.rows]);
  if (sig === lastSig || document.activeElement && (document.activeElement.tagName === "INPUT" && document.activeElement.id !== "q" || document.activeElement.tagName === "SELECT")) return;
  lastSig = sig;
  const host = document.getElementById("list");
  host.innerHTML = "";
  const rows = (st.rows || []).filter(r => !q || r.label.toLowerCase().includes(q) || r.group.toLowerCase().includes(q) || r.en.toLowerCase().includes(q));
  const groups = [];
  const pinned = rows.filter(r => r.pinned);
  if (pinned.length) groups.push([st.pinnedTitle || "Pinned", pinned]);
  const byG = new Map();
  for (const r of rows.filter(x => !x.pinned)) { if (!byG.has(r.group)) byG.set(r.group, []); byG.get(r.group).push(r); }
  for (const [g, rs] of byG) groups.push([g, rs]);
  for (const [g, rs] of groups) {
    const h = document.createElement("div"); h.className = "grp"; h.textContent = g; host.appendChild(h);
    const card = document.createElement("div"); card.className = "card";
    for (const r of rs) {
      const row = document.createElement("div"); row.className = "row" + (r.kind === 0 && r.val ? " on" : "");
      const pin = document.createElement("button"); pin.className = "pin" + (r.pinned ? " on" : ""); pin.textContent = r.pinned ? "\u2605" : "\u2606";
      pin.onclick = () => cmd({ op: "pin", id: r.id });
      const lbl = document.createElement("div"); lbl.className = "lbl"; lbl.textContent = r.label;
      if (r.note) { const n = document.createElement("div"); n.className = "note"; n.textContent = r.note; lbl.appendChild(n); }
      const left = document.createElement("div"); left.style.display = "flex"; left.style.alignItems = "center"; left.style.flex = "1 1 170px";
      left.append(pin, lbl);
      const ctrls = document.createElement("div"); ctrls.className = "ctrls";
      const dis = !st.connected || r.broken;
      if (r.kind === 0) {
        const sw = document.createElement("button"); sw.className = "sw" + (r.val ? " on" : ""); sw.disabled = dis;
        sw.onclick = () => cmd({ op: "toggle", id: r.id, value: r.val ? 0 : 1 });
        ctrls.appendChild(sw);
      } else if (r.kind === 1) {
        if (r.opts && r.opts.length) {
          const sel = document.createElement("select"); sel.disabled = dis;
          r.opts.forEach(o => { const op = document.createElement("option"); op.value = o.v; op.textContent = o.l; if (Number(o.v) === r.val) op.selected = true; sel.appendChild(op); });
          sel.onchange = () => cmd({ op: "number", id: r.id, value: Number(sel.value) });
          ctrls.appendChild(sel);
        } else {
          const inp = document.createElement("input"); inp.style.width = "84px"; inp.value = draft[r.id] ?? r.val; inp.disabled = dis;
          inp.oninput = () => draft[r.id] = inp.value;
          const b = document.createElement("button"); b.className = "btn"; b.textContent = st.setLabel || "Set"; b.disabled = dis;
          b.onclick = () => { delete draft[r.id]; cmd({ op: "number", id: r.id, value: Number(inp.value) }); };
          ctrls.append(inp, b);
        }
      } else if (r.kind === 2 || r.kind === 3) {
        let sel = null;
        if (r.kind === 3 && r.entries && r.entries.length) {
          sel = document.createElement("select"); sel.style.maxWidth = "190px"; sel.disabled = dis;
          r.entries.slice(0, 200).forEach(e => { const op = document.createElement("option"); op.value = e.k; op.textContent = e.l; sel.appendChild(op); });
          ctrls.appendChild(sel);
        }
        (r.verbs || ["Run"]).forEach((v, idx) => {
          const b = document.createElement("button"); b.className = "btn"; b.textContent = v; b.disabled = dis;
          b.onclick = () => cmd({ op: "action", id: r.id, value: idx, key: sel ? sel.value : null });
          ctrls.appendChild(b);
        });
      }
      row.append(left, ctrls);
      card.appendChild(row);
    }
    host.appendChild(card);
  }
}
async function poll() {
  try {
    const r = await fetch("/state", { headers: { "X-K78-Token": T } });
    if (r.ok) { window._st = await r.json(); render(window._st); }
  } catch {}
}
poll(); setInterval(poll, 1500);
</script>
</body>
</html>
""";
}
