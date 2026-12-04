#include "experiment/visual_report.hpp"

#include <algorithm>
#include <cstdio>
#include <fstream>
#include <stdexcept>

namespace arq {

namespace {

std::string htmlEscape(const std::string& s) {
    std::string out;
    out.reserve(s.size());
    for (char c : s) {
        switch (c) {
            case '&': out += "&amp;"; break;
            case '<': out += "&lt;"; break;
            case '>': out += "&gt;"; break;
            case '"': out += "&quot;"; break;
            default: out.push_back(c); break;
        }
    }
    return out;
}

std::string fmtNum(double v, int prec = 1) {
    char b[64];
    std::snprintf(b, sizeof(b), "%.*f", prec, v);
    return b;
}

std::string fmtLoss(double probability) {
    char b[64];
    std::snprintf(b, sizeof(b), "%.8g%%", probability * 100.0);
    return b;
}

std::string shortHash(const std::string& h) {
    return h.size() > 16 ? h.substr(0, 16) + "..." : h;
}

double barPct(double v, double maxV) {
    if (maxV <= 0.0) return 0.0;
    return std::max(3.0, std::min(100.0, (v / maxV) * 100.0));
}

void writeLossPreview(std::ostream& out, const VisualCompareEntry& entry) {
    auto losses = entry.droppedData;
    std::sort(losses.begin(), losses.end());
    std::size_t affected = 0;
    for (std::size_t i = 0; i < losses.size(); ++i) {
        if (i == 0 || losses[i] != losses[i - 1]) ++affected;
    }

    const auto packets = entry.result.packets;
    const auto tiles = std::min<std::uint64_t>(packets, 126);
    const auto columns = std::min<std::uint64_t>(tiles, packets <= 63 ? 9 : 14);
    const auto id = htmlEscape(entry.shortName);
    const auto path = htmlEscape(entry.receivedImageRel);
    out << "<div class=\"loss-preview\">\n"
        << "  <input type=\"checkbox\" id=\"loss-" << id << "\" checked>\n"
        << "  <label for=\"loss-" << id << "\">Show packet loss</label>\n"
        << "  <div class=\"img-frame\"><img src=\"" << path << "\" alt=\"Image reassembled by Server 2\">\n";
    if (tiles > 0) {
        out << "<div class=\"loss-overlay\" aria-hidden=\"true\" data-drop-events=\"" << losses.size()
            << "\" style=\"--columns:" << columns << "\">\n";
        auto firstDrop = losses.begin();
        for (std::uint64_t cell = 0; cell < tiles; ++cell) {
            const auto first = cell * packets / tiles;
            const auto end = (cell + 1) * packets / tiles;
            const auto nextDrop = std::lower_bound(firstDrop, losses.end(), end);
            const auto count = nextDrop - firstDrop;
            firstDrop = nextDrop;
            out << "<span class=\"loss-tile";
            if (count > 0) out << " dropped";
            out << "\" data-drops=\"" << count << "\" title=\"DATA " << first;
            if (end > first + 1) out << "&ndash;" << end - 1;
            out << ": " << count << " lost attempts\"></span>\n";
        }
        out << "</div>\n";
    }
    out << "  </div>\n"
        << "  <p class=\"loss-summary\"><strong>" << affected << '/' << packets
        << " DATA sequences affected</strong> &middot; " << losses.size() << " lost DATA attempts"
        << " &middot; <a href=\"" << path << "\">View recovered image</a></p>\n"
        << "</div>\n";
}

}  // namespace

void writeVisualCompareHtml(const std::string& htmlPath, const VisualCompareReportSpec& spec) {
    std::ofstream f(htmlPath);
    if (!f) throw std::runtime_error("cannot write visual report " + htmlPath);

    const auto& r1 = spec.proto1.result;
    const auto& r2 = spec.proto2.result;
    const auto dataLoss = fmtLoss(r1.spec.channel.dataLoss);
    const auto ackLoss = fmtLoss(r1.spec.channel.ackLoss);
    const double rttMs = r1.spec.channel.rttMs;
    const double rateMbps = r1.linkRateBps / 1e6;
    const bool bothPass = r1.integrityPass && r2.integrityPass;

    const double maxThr = std::max(r1.throughputKbps, r2.throughputKbps);
    const double maxTime = std::max(r1.transferMs, r2.transferMs);
    const double maxRetx = std::max(double(r1.retransmissions), double(r2.retransmissions));
    const double maxEff = std::max(r1.efficiency * 100.0, r2.efficiency * 100.0);

    std::string speedupStr = "1.00x";
    std::string winnerLabel = "Tie";
    std::string verdict;
    if (r1.completed && r2.completed) {
        if (r2.throughputKbps > r1.throughputKbps && r1.throughputKbps > 0) {
            speedupStr = fmtNum(r2.throughputKbps / r1.throughputKbps, 2) + "x";
            winnerLabel = spec.proto2.label;
            verdict = spec.proto2.label + " achieved " + speedupStr + " higher throughput than " + spec.proto1.label +
                      " (" + fmtNum(r2.transferMs, 1) + " ms vs " + fmtNum(r1.transferMs, 1) + " ms) at " +
                      dataLoss + " packet loss.";
        } else if (r1.throughputKbps > r2.throughputKbps && r2.throughputKbps > 0) {
            speedupStr = fmtNum(r1.throughputKbps / r2.throughputKbps, 2) + "x";
            winnerLabel = spec.proto1.label;
            verdict = spec.proto1.label + " achieved " + speedupStr + " higher throughput than " + spec.proto2.label +
                      " (" + fmtNum(r1.transferMs, 1) + " ms vs " + fmtNum(r2.transferMs, 1) + " ms) at " +
                      dataLoss + " packet loss.";
        } else {
            verdict = "Both protocols achieved equivalent throughput at " + dataLoss + " packet loss.";
        }
    } else {
        verdict = "One or more transfers did not complete within the timeout guard.";
    }

    auto pill = [](const RunResult& r) -> std::string {
        if (r.integrityPass) return "<span class=\"pill ok\">PASS · bit-exact</span>";
        if (r.completed) return "<span class=\"pill bad\">FAIL · mismatch</span>";
        return "<span class=\"pill bad\">ABORTED</span>";
    };

    f << R"HTML(<!doctype html>
<html lang="en">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<title>arqsim - Two-Server Protocol Comparison</title>
<style>
:root {
  --primary:#3970ff; --primary-10:rgba(57,112,255,.1);
  --p2:#15803d; --p2-10:rgba(21,128,61,.1);
  --ink:#181a1e; --heading:#101828; --text:#404146; --text-2:#515357; --mute:#717377; --faint:#a0a1a6;
  --line:#eff1f5; --card-line:rgba(3,7,18,.1); --fill:rgba(3,7,18,.03); --fill-hover:rgba(3,7,18,.06);
  --ok:#15803d; --ok-bg:#f0fdf4; --bad:#b91c1c; --bad-bg:#fef2f2;
  --sans:Inter, "Segoe UI Variable Text", "Segoe UI", system-ui, -apple-system, Roboto, Helvetica, Arial, sans-serif;
  --display:var(--sans);
  --mono:Consolas, "Cascadia Mono", Menlo, "DejaVu Sans Mono", monospace;
  --header:68px; --sidebar:16.5rem;
}
* { box-sizing:border-box }
html { scroll-padding-top:calc(var(--header) + 24px); scroll-behavior:smooth }
body { margin:0; font:15px/24px var(--sans); color:var(--text); background:#fff; -webkit-font-smoothing:antialiased; }
a { color:inherit; text-decoration:none }
.ic { width:16px; height:16px; flex:none }

/* ---------- header (matches diagrams.html) */
.top { position:sticky; top:0; z-index:30; background:rgba(255,255,255,.92); backdrop-filter:blur(8px);
       border-bottom:1px solid var(--line); }
.top .bar { height:var(--header); display:flex; align-items:center; gap:14px; padding:0 32px 0 28px; }
.brand { display:flex; align-items:center; gap:10px; margin-right:12px; font:600 17px/24px var(--display); color:var(--ink); letter-spacing:-.3px; white-space:nowrap }
.brand .ic { width:22px; height:22px; color:var(--primary) }
.bar .mid { flex:1; display:flex; justify-content:center; gap:10px; flex-wrap:wrap }
.chip { height:34px; display:flex; align-items:center; gap:6px; padding:0 12px; border-radius:8px; background:#fff;
        border:1px solid var(--card-line); font-size:13.5px; color:var(--mute); white-space:nowrap }
.chip b { color:var(--ink); font-weight:600 }
.bar .right { display:flex; align-items:center; gap:10px }
.btn { display:flex; align-items:center; gap:8px; white-space:nowrap; font:500 13.5px/20px var(--sans); padding:7px 14px;
       border-radius:8px; color:#27282d; background:var(--fill) }
.btn.primary { background:var(--primary); color:#fff }
.btn.primary.ok { background:var(--ok) }
.btn.primary.bad { background:var(--bad) }

/* ---------- layout */
.layout { display:flex; padding:0 20px }
.sidebar { position:sticky; top:var(--header); height:calc(100vh - var(--header)); width:var(--sidebar); flex:none;
           overflow-y:auto; border-right:1px solid var(--line); padding:24px 18px 40px 4px; }
.group + .group { border-top:1px solid var(--line); margin-top:16px; padding-top:18px }
.group h3 { display:flex; align-items:center; gap:8px; margin:0 0 10px; padding-left:12px;
            font:700 12px/16px var(--sans); color:var(--ink); text-transform:uppercase; letter-spacing:.3px }
.group a { display:block; padding:6px 12px; border-radius:8px; font-size:14px; line-height:20px; color:var(--text) }
.group a:hover { background:var(--fill) }
.group a.on { background:var(--primary-10); color:var(--primary); font-weight:500 }
.content { flex:1; min-width:0; max-width:1180px; padding:36px 40px 88px 56px }

/* ---------- hero & stats */
.hero { max-width:52rem }
h1 { margin:0; font:600 30px/36px var(--display); letter-spacing:-.75px; color:var(--ink) }
.lead { margin:8px 0 0; font-size:15.5px; line-height:26px; color:var(--text) }
.meta { margin:6px 0 0; font-size:13px; line-height:20px; color:var(--mute) }
.card { background:#fff; border:1px solid var(--card-line); border-radius:8px; overflow:hidden }
.stats { margin:24px 0 0; display:grid; grid-template-columns:repeat(6,1fr); gap:1px; background:var(--line) }
.stats > div { background:#fff; padding:14px 16px }
.stats dt { font-size:12.5px; line-height:18px; color:var(--mute) }
.stats dd { margin:3px 0 0; font:600 19px/26px var(--display); letter-spacing:-.3px; color:var(--ink);
            font-variant-numeric:tabular-nums }
.stats .ok dd { color:var(--ok) } .stats .bad dd { color:var(--bad) } .stats .hi dd { color:var(--primary) }

.keys { margin:14px 0 0; display:flex; flex-wrap:wrap; align-items:center; gap:8px 18px; font-size:13px; line-height:20px; color:var(--mute) }
.keys code, td code { font:12.5px/18px var(--mono); color:var(--ink); background:var(--fill); border:1px solid var(--line);
                      border-radius:6px; padding:1px 6px }
.callout { margin-top:20px; padding:14px 18px; border-radius:8px; background:var(--primary-10);
           border:1px solid rgba(57,112,255,.22); color:var(--ink); font-size:14.5px }
.callout b { color:var(--primary) }

/* ---------- sections */
section { margin-top:44px }
section > header { display:flex; align-items:flex-end; gap:16px; margin-bottom:16px; flex-wrap:wrap }
section h2 { margin:0; font:600 22px/30px var(--display); letter-spacing:-.5px; color:var(--heading) }
.note { margin:3px 0 0; font-size:14px; line-height:22px; color:var(--mute) }

/* ---------- image cards */
.img-grid { display:grid; grid-template-columns:repeat(3, 1fr); gap:18px }
.img-card { display:flex; flex-direction:column }
.img-card .hd { display:flex; align-items:center; justify-content:space-between; gap:8px;
                padding:12px 16px; border-bottom:1px solid var(--line) }
.img-card .hd h3 { margin:0; font:600 15px/20px var(--display); color:var(--ink) }
.img-frame { background:#f8fafc; border-bottom:1px solid var(--line); aspect-ratio:16 / 9; overflow:hidden;
             display:flex; align-items:center; justify-content:center }
.img-frame img { width:100%; height:100%; object-fit:cover; display:block }
.loss-preview input { margin:10px 4px 10px 16px; accent-color:var(--primary) }
.loss-preview label { font-size:13px; color:var(--ink); cursor:pointer }
.loss-preview .img-frame { position:relative }
.loss-overlay { position:absolute; inset:0; display:grid; grid-template-columns:repeat(var(--columns), 1fr);
                grid-auto-rows:1fr }
.loss-preview input:not(:checked) ~ .img-frame .loss-overlay { display:none }
.loss-tile.dropped { background:rgba(193, 17, 42, .72); box-shadow:inset 0 0 0 1px rgba(255, 235, 237, .85) }
.loss-summary { font-size:13px; line-height:1.5; padding:0 16px; color:var(--mute) }
.loss-summary a { color:var(--primary) }
.kv { padding:12px 16px; font-size:13px }
.kv > div { display:flex; justify-content:space-between; gap:10px; padding:5px 0; border-bottom:1px solid var(--line) }
.kv > div:last-child { border-bottom:0 }
.kv span:first-child { color:var(--mute) }
.kv span:last-child { color:var(--ink); font-family:var(--mono); font-size:12.5px; text-align:right }

/* ---------- bars */
.bars-grid { display:grid; grid-template-columns:repeat(2, 1fr); gap:18px }
.bar-card { padding:16px 18px }
.bar-card h3 { margin:0 0 12px; font:600 15px/20px var(--display); color:var(--ink) }
.bar-row { margin:10px 0 }
.bar-head { display:flex; justify-content:space-between; font-size:13.5px; margin-bottom:5px; color:var(--text-2) }
.bar-head b { font-family:var(--mono); color:var(--ink); font-weight:600 }
.track { background:var(--fill); border:1px solid var(--line); border-radius:6px; height:12px; overflow:hidden }
.fill1 { height:100%; background:var(--primary); border-radius:5px }
.fill2 { height:100%; background:var(--p2); border-radius:5px }

/* ---------- tables (matches diagrams.html) */
table.grid { border-collapse:collapse; width:100%; font-size:14px; line-height:22px }
table.grid th { background:#fff; text-align:left; font-weight:600; color:var(--ink);
                padding:11px 16px; border-bottom:1px solid var(--card-line); white-space:nowrap }
table.grid td { padding:10px 16px; border-bottom:1px solid var(--line); color:var(--text-2); vertical-align:top }
table.grid td.num { font-family:var(--mono); color:var(--ink); font-variant-numeric:tabular-nums }
table.grid tr:last-child td { border-bottom:0 }
table.grid tbody tr:hover td { background:#fafbfc }
.pill { display:inline-block; font:600 11.5px/20px var(--sans); padding:1px 9px; border-radius:999px; white-space:nowrap }
.pill.ok { color:var(--ok); background:var(--ok-bg) }
.pill.bad { color:var(--bad); background:var(--bad-bg) }
.pill.src { color:var(--primary); background:var(--primary-10) }
.dot { display:inline-block; width:8px; height:8px; border-radius:50%; margin-right:8px; vertical-align:1px }

@media (max-width:1080px) {
  .sidebar { display:none }
  .layout { padding:0 } .content { padding:24px 18px 64px }
  .stats { grid-template-columns:repeat(3,1fr) }
  .img-grid { grid-template-columns:1fr }
  .bars-grid { grid-template-columns:1fr }
}
</style>
</head>
<body>
<header class="top">
 <div class="bar">
  <a class="brand" href="#top">
    <svg class="ic" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="1.8" stroke-linecap="round" stroke-linejoin="round"><rect x="2" y="4" width="8" height="16" rx="2"/><rect x="14" y="4" width="8" height="16" rx="2"/><path d="M10 10h4M10 14h4"/></svg>
    <span>arqsim · Two-Server ARQ Lab</span>
  </a>
  <div class="mid">
   <span class="chip">packet loss <b>)HTML" << dataLoss << R"HTML(</b></span>
   <span class="chip">RTT <b>)HTML" << fmtNum(rttMs, 0) << R"HTML( ms</b></span>
   <span class="chip">link <b>)HTML" << htmlEscape(spec.server1Addr) << " &rarr; " << htmlEscape(spec.server2Addr) << R"HTML(</b></span>
  </div>
  <div class="right">
   <span class="btn">UDP · 2 Servers</span>
   <a class="btn primary )HTML" << (bothPass ? "ok" : "bad") << R"HTML(" href="#images">)HTML"
      << (bothPass ? "SHA-256 Match 2/2" : "Integrity Check") << R"HTML(</a>
  </div>
 </div>
</header>

<div class="layout">
<aside class="sidebar">
  <div class="group">
    <h3>Overview</h3>
    <a class="on" href="#top">Summary &amp; KPIs</a>
    <a href="#images">Visual Image Comparison</a>
    <a href="#charts">Performance Charts</a>
    <a href="#metrics">Detailed Metrics Table</a>
  </div>
  <div class="group">
    <h3>Protocols</h3>
    <a href="#images"><span class="dot" style="background:var(--primary)"></span>)HTML" << htmlEscape(spec.proto1.label) << R"HTML(</a>
    <a href="#images"><span class="dot" style="background:var(--p2)"></span>)HTML" << htmlEscape(spec.proto2.label) << R"HTML(</a>
  </div>
</aside>

<main class="content" id="top">
<div class="hero">
  <h1>Two-Server Protocol Comparison</h1>
  <p class="lead">Direct UDP transfer of a real image between separate sender and receiver processes comparing <b>)HTML"
      << htmlEscape(spec.proto1.label) << "</b> vs <b>" << htmlEscape(spec.proto2.label) << R"HTML(</b> in a single fair run per protocol.</p>
  <p class="meta">Image: <b>)HTML" << htmlEscape(spec.originalImageName) << "</b> (" << r1.spec.fileBytes
      << " bytes, " << r1.packets << " packets) &middot; Loss source: <b>" << htmlEscape(spec.lossSource) << R"HTML(</b></p>
</div>

<dl class="card stats">
  <div><dt>DATA / ACK loss</dt><dd>)HTML" << dataLoss << " / " << ackLoss << R"HTML(</dd></div>
  <div><dt>RTT</dt><dd>)HTML" << fmtNum(rttMs, 0) << R"HTML( ms</dd></div>
  <div><dt>Image Size</dt><dd>)HTML" << fmtNum(double(r1.spec.fileBytes) / 1000.0, 1) << R"HTML( kB</dd></div>
  <div><dt>Packets</dt><dd>)HTML" << r1.packets << R"HTML(</dd></div>
  <div class="hi"><dt>Speedup</dt><dd>)HTML" << htmlEscape(speedupStr) << R"HTML(</dd></div>
  <div class=")HTML" << (bothPass ? "ok" : "bad") << R"HTML("><dt>Integrity</dt><dd>)HTML" << (bothPass ? "2/2 PASS" : "CHECK") << R"HTML(</dd></div>
</dl>

<div class="keys">
  <span>Server 1 (Sender): <code>)HTML" << htmlEscape(spec.server1Addr) << R"HTML(</code></span>
  <span>Server 2 (Receiver): <code>)HTML" << htmlEscape(spec.server2Addr) << R"HTML(</code></span>
  <span>Link rate: <code>)HTML" << fmtNum(rateMbps, 1) << R"HTML( Mbit/s</code></span>
  <span>Faster: <code>)HTML" << htmlEscape(winnerLabel) << R"HTML(</code></span>
</div>

<div class="callout"><b>Conclusion:</b> )HTML" << htmlEscape(verdict) << R"HTML(</div>

<section id="images">
  <header>
    <div>
      <h2>Visual Image Comparison</h2>
      <p class="note">Red tiles mark measured DATA losses in file order. The grid maps packet sequence numbers schematically onto the image. Uncheck <b>Show packet loss</b> to see the image after retransmission.</p>
    </div>
  </header>
  <div class="img-grid">
    <div class="card img-card">
      <div class="hd">
        <h3>Original (Server 1)</h3>
        <span class="pill src">SOURCE</span>
      </div>
      <div class="img-frame"><img src=")HTML" << htmlEscape(spec.originalImageRel) << R"HTML(" alt="Original image"></div>
      <div class="kv">
        <div><span>Filename</span><span>)HTML" << htmlEscape(spec.originalImageName) << R"HTML(</span></div>
        <div><span>Size</span><span>)HTML" << r1.spec.fileBytes << R"HTML( B</span></div>
        <div><span>Packets</span><span>)HTML" << r1.packets << " (&times; " << r1.spec.arq.payloadBytes << R"HTML( B)</span></div>
        <div><span>SHA-256</span><span>)HTML" << shortHash(r1.sha256Sent) << R"HTML(</span></div>
      </div>
    </div>

    <div class="card img-card">
      <div class="hd">
        <h3><span class="dot" style="background:var(--primary)"></span>)HTML" << htmlEscape(spec.proto1.label) << R"HTML(</h3>
        )HTML" << pill(r1) << R"HTML(
      </div>
      )HTML";
    writeLossPreview(f, spec.proto1);
    f << R"HTML(
      <div class="kv">
        <div><span>Transfer Time</span><span>)HTML" << fmtNum(r1.transferMs, 1) << R"HTML( ms</span></div>
        <div><span>Throughput</span><span>)HTML" << fmtNum(r1.throughputKbps, 1) << R"HTML( kbit/s</span></div>
        <div><span>Retransmissions / Timeouts</span><span>)HTML" << r1.retransmissions << " / " << r1.timeouts << R"HTML(</span></div>
        <div><span>Dropped (DATA / ACK)</span><span>)HTML" << r1.chDataDropped << " / " << r1.chAckDropped << R"HTML(</span></div>
        <div><span>SHA-256</span><span>)HTML" << shortHash(r1.sha256Received) << R"HTML(</span></div>
      </div>
    </div>

    <div class="card img-card">
      <div class="hd">
        <h3><span class="dot" style="background:var(--p2)"></span>)HTML" << htmlEscape(spec.proto2.label) << R"HTML(</h3>
        )HTML" << pill(r2) << R"HTML(
      </div>
      )HTML";
    writeLossPreview(f, spec.proto2);
    f << R"HTML(
      <div class="kv">
        <div><span>Transfer Time</span><span>)HTML" << fmtNum(r2.transferMs, 1) << R"HTML( ms</span></div>
        <div><span>Throughput</span><span>)HTML" << fmtNum(r2.throughputKbps, 1) << R"HTML( kbit/s</span></div>
        <div><span>Retransmissions / Timeouts</span><span>)HTML" << r2.retransmissions << " / " << r2.timeouts << R"HTML(</span></div>
        <div><span>Dropped (DATA / ACK)</span><span>)HTML" << r2.chDataDropped << " / " << r2.chAckDropped << R"HTML(</span></div>
        <div><span>SHA-256</span><span>)HTML" << shortHash(r2.sha256Received) << R"HTML(</span></div>
      </div>
    </div>
  </div>
</section>

<section id="charts">
  <header>
    <div>
      <h2>Performance Charts</h2>
      <p class="note">Direct comparison under identical packet loss ()HTML" << dataLoss << R"HTML() and random seed</p>
    </div>
  </header>
  <div class="bars-grid">
    <div class="card bar-card">
      <h3>Throughput (kbit/s) &mdash; higher is better</h3>
      <div class="bar-row">
        <div class="bar-head"><span>)HTML" << htmlEscape(spec.proto1.label) << "</span><b>" << fmtNum(r1.throughputKbps, 1) << R"HTML( kb/s</b></div>
        <div class="track"><div class="fill1" style="width:)HTML" << fmtNum(barPct(r1.throughputKbps, maxThr), 1) << R"HTML(%"></div></div>
      </div>
      <div class="bar-row">
        <div class="bar-head"><span>)HTML" << htmlEscape(spec.proto2.label) << "</span><b>" << fmtNum(r2.throughputKbps, 1) << R"HTML( kb/s</b></div>
        <div class="track"><div class="fill2" style="width:)HTML" << fmtNum(barPct(r2.throughputKbps, maxThr), 1) << R"HTML(%"></div></div>
      </div>
    </div>

    <div class="card bar-card">
      <h3>Transfer Time (ms) &mdash; lower is better</h3>
      <div class="bar-row">
        <div class="bar-head"><span>)HTML" << htmlEscape(spec.proto1.label) << "</span><b>" << fmtNum(r1.transferMs, 1) << R"HTML( ms</b></div>
        <div class="track"><div class="fill1" style="width:)HTML" << fmtNum(barPct(r1.transferMs, maxTime), 1) << R"HTML(%"></div></div>
      </div>
      <div class="bar-row">
        <div class="bar-head"><span>)HTML" << htmlEscape(spec.proto2.label) << "</span><b>" << fmtNum(r2.transferMs, 1) << R"HTML( ms</b></div>
        <div class="track"><div class="fill2" style="width:)HTML" << fmtNum(barPct(r2.transferMs, maxTime), 1) << R"HTML(%"></div></div>
      </div>
    </div>

    <div class="card bar-card">
      <h3>Retransmitted Packets &mdash; lower is better</h3>
      <div class="bar-row">
        <div class="bar-head"><span>)HTML" << htmlEscape(spec.proto1.label) << "</span><b>" << r1.retransmissions << R"HTML(</b></div>
        <div class="track"><div class="fill1" style="width:)HTML" << fmtNum(barPct(double(r1.retransmissions), std::max(1.0, maxRetx)), 1) << R"HTML(%"></div></div>
      </div>
      <div class="bar-row">
        <div class="bar-head"><span>)HTML" << htmlEscape(spec.proto2.label) << "</span><b>" << r2.retransmissions << R"HTML(</b></div>
        <div class="track"><div class="fill2" style="width:)HTML" << fmtNum(barPct(double(r2.retransmissions), std::max(1.0, maxRetx)), 1) << R"HTML(%"></div></div>
      </div>
    </div>

    <div class="card bar-card">
      <h3>Transmission Efficiency (%) &mdash; higher is better</h3>
      <div class="bar-row">
        <div class="bar-head"><span>)HTML" << htmlEscape(spec.proto1.label) << "</span><b>" << fmtNum(r1.efficiency * 100.0, 1) << R"HTML(%</b></div>
        <div class="track"><div class="fill1" style="width:)HTML" << fmtNum(barPct(r1.efficiency * 100.0, std::max(1.0, maxEff)), 1) << R"HTML(%"></div></div>
      </div>
      <div class="bar-row">
        <div class="bar-head"><span>)HTML" << htmlEscape(spec.proto2.label) << "</span><b>" << fmtNum(r2.efficiency * 100.0, 1) << R"HTML(%</b></div>
        <div class="track"><div class="fill2" style="width:)HTML" << fmtNum(barPct(r2.efficiency * 100.0, std::max(1.0, maxEff)), 1) << R"HTML(%"></div></div>
      </div>
    </div>
  </div>
</section>

<section id="metrics">
  <header>
    <div>
      <h2>Detailed Metrics Table</h2>
      <p class="note">Complete protocol and UDP link measurements collected during the two-server image transfer</p>
    </div>
  </header>
  <div class="card">
    <table class="grid">
      <thead>
        <tr>
          <th>Metric</th>
          <th><span class="dot" style="background:var(--primary)"></span>)HTML" << htmlEscape(spec.proto1.label) << R"HTML(</th>
          <th><span class="dot" style="background:var(--p2)"></span>)HTML" << htmlEscape(spec.proto2.label) << R"HTML(</th>
        </tr>
      </thead>
      <tbody>
        <tr><td>Integrity (SHA-256)</td><td>)HTML" << pill(r1) << R"HTML(</td><td>)HTML" << pill(r2) << R"HTML(</td></tr>
        <tr><td>Received File Size</td><td class="num">)HTML" << r1.bytesReceived << R"HTML( bytes</td><td class="num">)HTML" << r2.bytesReceived << R"HTML( bytes</td></tr>
        <tr><td>Transfer Time</td><td class="num">)HTML" << fmtNum(r1.transferMs, 1) << R"HTML( ms</td><td class="num">)HTML" << fmtNum(r2.transferMs, 1) << R"HTML( ms</td></tr>
        <tr><td>Throughput (Goodput)</td><td class="num">)HTML" << fmtNum(r1.throughputKbps, 1) << R"HTML( kbit/s</td><td class="num">)HTML" << fmtNum(r2.throughputKbps, 1) << R"HTML( kbit/s</td></tr>
        <tr><td>Total DATA Packets Sent</td><td class="num">)HTML" << r1.dataTx << R"HTML(</td><td class="num">)HTML" << r2.dataTx << R"HTML(</td></tr>
        <tr><td>Retransmitted Packets</td><td class="num">)HTML" << r1.retransmissions << R"HTML(</td><td class="num">)HTML" << r2.retransmissions << R"HTML(</td></tr>
        <tr><td>Timeout Events</td><td class="num">)HTML" << r1.timeouts << R"HTML(</td><td class="num">)HTML" << r2.timeouts << R"HTML(</td></tr>
        <tr><td>Efficiency (useful / total payload)</td><td class="num">)HTML" << fmtNum(r1.efficiency * 100.0, 1) << R"HTML(%</td><td class="num">)HTML" << fmtNum(r2.efficiency * 100.0, 1) << R"HTML(%</td></tr>
        <tr><td>Link Utilization</td><td class="num">)HTML" << fmtNum(r1.utilization * 100.0, 1) << R"HTML(%</td><td class="num">)HTML" << fmtNum(r2.utilization * 100.0, 1) << R"HTML(%</td></tr>
        <tr><td>Packets Dropped by Link (DATA / ACK)</td><td class="num">)HTML" << r1.chDataDropped << " / " << r1.chAckDropped << R"HTML(</td><td class="num">)HTML" << r2.chDataDropped << " / " << r2.chAckDropped << R"HTML(</td></tr>
      </tbody>
    </table>
  </div>
</section>
</main>
</div>
</body>
</html>
)HTML";
}

}  // namespace arq
