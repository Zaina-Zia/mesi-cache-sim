"""Architecture and timing views driven by a single recorded waveform."""

from bisect import bisect_right

import plotly.graph_objects as go

from vcd_parser import BUS_TYPES, STATES, Sample, Waveform

STATE_COLORS = {0: "#A0ADC0", 1: "#70B9FF", 2: "#66E0A1", 3: "#FF7D8C", None: "#A0ADC0"}
AMBER = "#FFBD67"
TEAL = "#67DFD2"
BLUE = "#81A7FF"
SURFACE = "#101A28"

STYLE = """
<style>
.block-container {max-width: 1650px; padding-inline:clamp(1rem,2.6vw,3rem); padding-top: 3.5rem; padding-bottom: 4rem;}
[data-testid="stMainBlockContainer"] h1 {font-size:clamp(1.45rem,2.3vw,2rem); padding:.25rem 0;}
[data-testid="stCaptionContainer"] p {color:#BDCCE0; font-size:.95rem;}
[data-testid="stMainBlockContainer"] [data-testid="stVerticalBlock"] {gap:.65rem;}
[data-testid="stSidebar"] {border-right: 1px solid #28394C;}
button[kind="primary"]:not(:disabled) {color:#0B111B; font-weight:650;}
[data-testid="stMetric"] {background: #101A28; border: 1px solid #28394C; padding: .4rem .8rem; border-radius: .6rem;}
[data-testid="stMetricValue"] {font-variant-numeric: tabular-nums; font-size: 1.65rem;}
.lab-field {border: 1px solid #29394D; border-radius: 14px; padding: clamp(10px,1.3vw,20px);
    background-color: #0E1826;
    background-image: radial-gradient(#2A3A50 1px, transparent 1px);
    background-size: 17px 17px;}
.lab-head {display:flex; flex-wrap:wrap; justify-content:space-between; gap:.5rem; margin-bottom:1rem;}
.lab-head strong {font-size:1.05rem;}
.lab-mono {font-family: ui-monospace, Consolas, monospace; font-variant-numeric:tabular-nums;}
.lab-muted {color:#C3D2E6; font-size:1rem;}
.lab-grid {display:grid; grid-template-columns:repeat(var(--cores), minmax(0,1fr)); gap:clamp(5px,1.4vw,18px);}
.lab-node {min-width:0; background:#142235; border:1px solid #334A65; border-radius:9px; overflow:hidden;}
.lab-node.active {border-color:#FFBD67; box-shadow:0 0 0 1px #FFBD67;}
.lab-cpu {padding:.45rem .8rem; font-weight:700; background:#223C5B; font-size:1.12rem;}
.lab-cache {padding:.55rem .8rem; display:flex; flex-wrap:wrap; align-items:center; gap:.25rem 1rem;}
.lab-cache small {width:100%; color:#C3D2E6; font-size:.95rem;}
.lab-state,.lab-key {display:flex; align-items:center; gap:.65rem; font-weight:650; color:var(--state);}
.lab-state {font-size:1.2rem;}
.lab-state b,.lab-key b {background:color-mix(in srgb,var(--state) 13%,transparent);
    border:1px solid var(--state); border-radius:7px; text-align:center; width:1.25em; line-height:1.15;}
.lab-state b {font-size:2.6rem;}
.lab-key b {font-size:1.35rem;}
.st-key-state_legend {position:sticky; top:3.75rem; z-index:5; background:#0B111B;}
.lab-legend {display:flex; flex-wrap:wrap; gap:.4rem 1rem; justify-content:space-around;
    padding:.45rem; border-block:1px solid #334A65; background:#101A28;}
.lab-wire {height:18px; background:#738DAA; width:3px; margin:auto;}
.lab-wire.active {background:#FFBD67; width:6px;}
.lab-bus {padding:.55rem .85rem; border:2px solid #59718C; border-radius:7px; background:#19283A;
    display:flex; flex-wrap:wrap; align-items:center; justify-content:space-between; gap:.3rem 1rem; font-size:1.1rem;}
.lab-bus.active {border-color:#FFBD67; background:#31281F; color:#FFCD86;}
.lab-memory {background:#163036; border:1px solid #529D99; border-radius:7px; padding:.45rem 1.1rem;
    width:fit-content; margin:auto; text-align:center;}
.lab-empty {display:grid; gap:.5rem; font-size:1.1rem;}
.lab-empty strong {font-size:1.4rem;}
.lab-catalog {display:grid; grid-template-columns:repeat(auto-fit,minmax(min(100%,23rem),1fr)); gap:.7rem;}
.lab-catalog article {padding:.85rem 1rem; border-radius:8px; background:#142235; color:#CDDBED;}
.lab-catalog strong {display:block; color:#83E5DB; margin-bottom:.25rem; font-size:1.08rem;}
.lab-scroll {overflow-x:auto; container-type:inline-size;}
.lab-topology {min-width:calc(var(--cores) * 11rem); padding:2px;}
@container (max-width: 745px) {
  .lab-topology {min-width:calc(var(--cores) * 6.75rem);}
  .lab-grid {gap:5px;}
  .lab-cpu,.lab-cache {padding:.4rem .25rem; justify-content:center; text-align:center;}
  .lab-state {flex-direction:column; gap:.15rem; font-size:1rem;}
  .lab-cache .lab-muted {width:100%;}
  .lab-cache small {font-size:.85rem;}
}
@media(min-width:641px) and (max-width:1050px) {
  .st-key-run_metrics [data-testid="stColumn"] {flex:1 1 43%; min-width:43%;}
  [data-testid="stMainBlockContainer"] button {padding-inline:.3rem;}
}
@media(max-width:700px) {
  .lab-key {width:44%; font-size:.9rem; gap:.3rem;}
  .lab-state b {font-size:2rem;}
}
</style>
"""


def state_badge(state, css_class):
    name = STATES.get(state, "Unknown")
    letter = name[0] if state in STATES else "?"
    return (f'<span class="{css_class}" style="--state:{STATE_COLORS.get(state, STATE_COLORS[None])}">'
            f'<b>{letter}</b>{name}</span>')


def legend():
    return '<div class="lab-legend">' + "".join(state_badge(i, "lab-key") for i in (3, 2, 1, 0)) + '</div>'


def address_label(value):
    return f"0x{value:04X}" if value is not None else "Unknown"


def architecture(sample: Sample, line: int | None, previous: Sample | None) -> str:
    busy = sample.busy == 1
    owner = sample.owner if busy else None
    cards = []
    for core, (state, request) in enumerate(zip(sample.states, sample.requests)):
        active = " active" if core == owner else ""
        request_label = {0: "Request-valid 0", 1: "Request-valid 1"}.get(request, "Request-valid X")
        cards.append(
            f'<div><div class="lab-node{active}"><div class="lab-cpu">Core {core}</div>'
            f'<div class="lab-cache"><span class="lab-muted">Private L1</span>'
            f'{state_badge(state, "lab-state")}<small>{request_label}</small>'
            f'</div></div><div class="lab-wire{active}"></div></div>'
        )
    bus_class = " active" if busy else ""
    if busy:
        owner_label = f"Core {owner}" if owner is not None else "Unknown owner"
        bus_label = f"{owner_label} &middot; {BUS_TYPES.get(sample.kind, 'Unknown')} &middot; {address_label(sample.address)}"
    else:
        bus_label = "Idle" if sample.busy == 0 else "Unknown activity"
    if previous is not None and previous.owner != sample.owner:
        bus_label += " &middot; owner changed"
    return (
        '<section class="lab-field" aria-label="Cache coherence architecture"><div class="lab-head">'
        '<strong>One tracked line per L1</strong>'
        f'<span class="lab-muted lab-mono">TRACKED LINE {address_label(line)} &nbsp; / &nbsp; CYCLE {sample.cycle:,}</span></div>'
        f'<div class="lab-scroll"><div class="lab-topology" style="--cores:{len(cards)}"><div class="lab-grid">{"".join(cards)}</div>'
        f'<div class="lab-bus{bus_class}"><strong>Shared snooping bus</strong>'
        f'<span class="lab-mono">{bus_label}</span></div><div class="lab-wire"></div>'
        '<div class="lab-memory"><strong>Main memory</strong> · <span class="lab-muted">Shared · 64 KiB</span></div></div></div></section>'
    )


def style_chart(fig):
    fig.update_layout(
        template="plotly_dark", paper_bgcolor=SURFACE, plot_bgcolor=SURFACE,
        font=dict(color="#E6EDF6", size=15), margin=dict(t=30, r=20, b=45, l=54),
        xaxis=dict(gridcolor="#263951"), yaxis=dict(gridcolor="#263951"),
        legend=dict(orientation="h", y=1.12),
    )
    return fig


def _track_style(name, value):
    if value is None:
        return 0.12, "X · unknown", "#A0ADC0"
    if name.endswith("_state"):
        return value / 3, STATES.get(value, "Unknown"), STATE_COLORS.get(value, "#A0ADC0")
    if name == "bus_type":
        return value / 4, BUS_TYPES.get(value, "Unknown"), AMBER
    if name == "bus_owner":
        return (0 if value == 7 else (value + 1) / 4), ("Idle (7)" if value == 7 else f"Core {value}"), AMBER
    if name == "bus_addr":
        return 0.5, address_label(value), AMBER
    if name == "cycle":
        return 0.35, str(value), TEAL
    return value, str(value), AMBER if name == "bus_busy" else TEAL


def waveform_figure(wave: Waveform, sample: Sample, full_capture: bool):
    low = 0 if full_capture else max(0, sample.time - 300)
    high = wave.end_time if full_capture else min(wave.end_time, sample.time + 305)
    signals = list(wave.changes)
    fig = go.Figure()
    tick_labels = []
    guides = []
    for index, name in enumerate(signals):
        offset = (len(signals) - 1 - index) * 1.4
        changes = wave.changes[name]
        at_cursor = bisect_right(changes, sample.time, key=lambda pair: pair[0]) - 1
        tick_labels.append(f"{name} · {_track_style(name, changes[at_cursor][1])[1]}")
        first = bisect_right(changes, low, key=lambda pair: pair[0])
        last = bisect_right(changes, high, key=lambda pair: pair[0])
        points = [(low, changes[first - 1][1]), *changes[first:last]]
        if points[-1][0] < high:
            points.append((high, points[-1][1]))
        heights, labels, colors = zip(*(_track_style(name, value) for _, value in points))
        guides.append(dict(type="line", x0=low, x1=high, y0=offset, y1=offset,
                           layer="below", line=dict(color="#283A50", width=1)))
        fig.add_trace(go.Scatter(
            x=[time for time, _ in points], y=[offset + .85 * height for height in heights],
            text=labels, name=name, mode="lines+markers", line_shape="hv",
            line=dict(color=AMBER if name.startswith("bus_") else TEAL, width=1.4),
            marker=dict(color=colors, size=4),
            hovertemplate="%{text} at tick %{x}<extra>%{fullData.name}</extra>",
        ))
    fig.update_layout(shapes=guides)
    fig.add_vline(x=sample.time, line_color="#F4F7FB", line_dash="dot")
    style_chart(fig)
    fig.update_layout(height=max(410, len(signals) * 40), showlegend=False, hovermode="x",
                      margin=dict(t=14, r=24, b=50, l=235), uirevision=str(low) + ":" + str(high))
    fig.update_xaxes(title=f"VCD timestamp (tick = {wave.timescale})", range=[low, high], fixedrange=False)
    fig.update_yaxes(
        tickmode="array", tickvals=[1.4 * index + .26 for index in range(len(signals))],
        ticktext=list(reversed(tick_labels)), range=[-.25, 1.4 * len(signals)], fixedrange=True, showgrid=False,
    )
    return fig
