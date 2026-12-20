"""Streamlit entry point for the MESI Cache Coherence Laboratory."""

from bisect import bisect_left, bisect_right
from dataclasses import dataclass
from time import monotonic

import plotly.graph_objects as go
import streamlit as st

from analytics import Stats, TRANSACTIONS, load_baselines, rate, read_stats
from simulator_runner import WORKLOADS, Run, parse_address, run_ctest, run_simulation
from vcd_parser import Event, Waveform, derive_events, parse_vcd
from visualizer import AMBER, BLUE, STYLE, TEAL, architecture, legend, style_chart, waveform_figure

TITLE = "MESI Cache Coherence Laboratory"
st.set_page_config(page_title=TITLE, layout="wide")


@dataclass(frozen=True)
class Recording:
    stats: Stats
    wave: Waveform
    events: dict[int, tuple[Event, ...]]
    transitions: tuple[int, ...]
    label: str


def percent(value):
    return "—" if value is None else f"{value:.1f}%"


def reset_playback():
    state = st.session_state
    state.update(cycle=0, playing=False, last_step=0.0,
                 seek_revision=state.get("seek_revision", 0) + 1)


def clear_run():
    for key in ("recording", "run", "run_error"):
        st.session_state.pop(key, None)
    reset_playback()


def show_log(run: Run):
    st.caption(f"Exit code {run.returncode if run.returncode is not None else 'unavailable'}")
    if run.stdout:
        st.code(run.stdout, language=None)
    if run.stderr:
        st.code(run.stderr, language=None)


def downloads(run):
    items = [(label, path, mime) for label, path, mime in (
        ("Statistics CSV", run.csv, "text/csv"),
        ("Waveform VCD", run.vcd, "application/octet-stream"),
        ("Console log", run.log, "text/plain"),
    ) if path.is_file()]
    if not items:
        st.warning("No artifacts are available for this run.")
        return
    for col, (label, path, mime) in zip(st.columns(len(items)), items):
        col.download_button(label, path.read_bytes(), file_name=path.name, mime=mime,
                            key=f"download_{run.directory.name}_{path.name}", on_click="ignore")


def show_metrics(stats):
    counts = stats.counts
    with st.container(key="run_metrics"):
        columns = st.columns(4)
    for col, (label, value) in zip(columns, (
        ("Execution cycles", f"{counts['total_cycles']:,}"),
        ("Bus utilization", percent(stats.occupancy)),
        ("L1 hit rate", percent(stats.hit_rate)),
        ("Bus transactions", f"{stats.traffic:,}"),
    )):
        col.metric(label, value)


def show_breakdown(stats):
    counts = stats.counts
    st.dataframe([{"Core": f"Core {index}", "Hits": hits, "Misses": misses,
                   "Hit rate": percent(rate(hits, hits + misses))}
                  for index, (hits, misses) in enumerate(stats.accesses)], hide_index=True)
    st.dataframe([{key: counts[key] for key in TRANSACTIONS} | {
        "Bus busy cycles": counts["bus_busy_cycles"], "Invalidations": counts["invalidations"],
        "Cache transfers": counts["c2c"], "Memory reads": counts["mem_reads"],
        "Memory writes": counts["mem_writes"],
    }], hide_index=True)


def set_cycle(cycle):
    state = st.session_state
    if cycle != state.cycle:
        state.update(cycle=int(cycle), seek_revision=state.seek_revision + 1)


def jump_from_widget(key, revision):
    state = st.session_state
    # A delayed edit from a control replaced by playback or another seek
    # belongs to the previous position.
    if not state.playing and revision == state.seek_revision:
        set_cycle(state[key])


def toggle_playback(first, last):
    state = st.session_state
    if not state.playing and state.cycle == last:
        state.cycle = first
    state.playing = not state.playing
    state.seek_revision += 1
    state.last_step = monotonic()


def speed_changed():
    st.session_state.last_step = monotonic()


def show_playback(recording):
    wave = recording.wave
    first, last = wave.samples[0].cycle, wave.samples[-1].cycle
    state = st.session_state

    controls = st.columns([1, 1, 2, 3], vertical_alignment="bottom")
    controls[0].button("Play", type="primary", width="stretch", disabled=state.playing or first == last,
                       on_click=toggle_playback, args=(first, last))
    controls[1].button("Pause", width="stretch", disabled=not state.playing,
                       on_click=toggle_playback, args=(first, last))
    state.setdefault("speed", 4)
    controls[2].selectbox("Playback rate", [1, 2, 4, 5], key="speed",
                          format_func=lambda n: f"{n} cycles/s", on_change=speed_changed)
    view = controls[3].radio("Recording view", ["Architecture", "Waveform"], horizontal=True,
                             label_visibility="collapsed", key="recording_view")

    @st.fragment(run_every=0.2 if state.playing else None)
    def playback():
        now = monotonic()
        interval = 1 / state.speed
        if state.playing and now - state.last_step >= interval * .95:
            state.cycle = min(state.cycle + 1, last)
            state.last_step = max(state.last_step + interval, now - interval)
            if state.cycle == last:
                state.playing = False
                state.seek_revision += 1
                st.rerun()

        cycle = state.cycle
        index = cycle - first
        sample = wave.samples[index]
        if state.playing:
            fraction = (cycle - first) / (last - first)
            st.progress(fraction, text=f"Playing cycle {cycle:,} of {last:,}")
        else:
            transitions = recording.transitions
            earlier = bisect_left(transitions, cycle) - 1
            later = bisect_right(transitions, cycle)
            columns = st.columns(5)
            columns[0].button("Previous cycle", on_click=set_cycle, args=(max(first, cycle - 1),), disabled=cycle == first, width="stretch")
            columns[1].button("Next cycle", on_click=set_cycle, args=(min(last, cycle + 1),), disabled=cycle == last, width="stretch")
            columns[2].button("Reset playback", on_click=set_cycle, args=(first,), width="stretch")
            columns[3].button("Previous event", on_click=set_cycle, args=(transitions[earlier] if earlier >= 0 else cycle,), disabled=earlier < 0, width="stretch")
            columns[4].button("Next event", on_click=set_cycle, args=(transitions[later] if later < len(transitions) else cycle,), disabled=later >= len(transitions), width="stretch")
            timeline, number = st.columns([5, 1], vertical_alignment="bottom")
            if first != last:
                revision = state.seek_revision
                timeline_key = f"timeline_{revision}"
                jump_key = f"jump_{revision}"
                timeline.slider("Cycle timeline", first, last, value=cycle, key=timeline_key,
                                on_change=jump_from_widget, args=(timeline_key, revision))
                number.number_input("Jump to cycle", first, last, value=cycle, step=1, key=jump_key,
                                    on_change=jump_from_widget, args=(jump_key, revision))
            else:
                timeline.caption(f"Single sample at cycle {first}")
        if view == "Architecture":
            st.html(architecture(sample, wave.line, wave.samples[index - 1] if index else None))
            st.caption("Each L1 shows only the tracked 16-byte line. Request-valid may refer to another line. Amber identifies the bus grant, independent of Modified state.")
        else:
            full = st.toggle("Show entire capture", disabled=len(wave.samples) > 5000)
            if len(wave.samples) > 5000:
                st.caption("Large capture. The waveform shows the window around the selected cycle.")
            st.plotly_chart(waveform_figure(wave, sample, full), theme=None, key="timing",
                            config={"displaylogo": False, "scrollZoom": True})
            st.caption(f"Cursor at cycle {cycle}, VCD tick {sample.time}. Drag to zoom. The waveform retains both clock edges.")
        st.subheader("Event inspector")
        events = recording.events.get(cycle, ())
        if not events:
            st.caption(f"No bus, request or tracked state changes at cycle {cycle}.")
        for event in events:
            st.markdown(f"**{event.recorded}**")
            if event.interpretation:
                st.caption(f"Interpretation · {event.interpretation}")
        st.caption("Identical consecutive bus tuples can hide a boundary. The capture gives the granted type and request-valid bit only.")

    playback()


def simulation_page():
    st.session_state.setdefault("cycle", 0)
    st.session_state.setdefault("playing", False)
    st.session_state.setdefault("last_step", 0.0)
    st.session_state.setdefault("seek_revision", 0)
    with st.sidebar:
        st.header("Run configuration")
        st.session_state.setdefault("protocol", "MESI")
        protocol = st.segmented_control("Protocol", ["MESI", "MSI"], key="protocol")
        source = st.radio("Trace source", ["Repository", "Custom"], horizontal=True, key="source")
        workload = None
        custom = None
        if source == "Repository":
            cores = st.selectbox("Processor cores", [2, 4], key="repo_cores")
            options = [item for item in WORKLOADS if item.cores == cores]
            workload = st.selectbox("Workload", options, format_func=lambda item: item.label, key=f"workload_{cores}")
            st.caption(workload.description)
            address_key = f"address_{workload.name}"
            st.session_state.setdefault(address_key, workload.addresses[0])
            address = st.text_input("Tracked address", key=address_key,
                                    help="Hexadecimal or decimal byte address. The VCD tracks its containing 16-byte line.")
            st.caption("Suggested address" + ("es" if len(workload.addresses) > 1 else "") + " · " + " / ".join(workload.addresses))
        else:
            st.session_state.setdefault("custom_cores", 2)
            cores = st.selectbox("Processor cores", [1, 2, 3, 4], key="custom_cores")
            st.session_state.setdefault("custom_address", "0x100")
            address = st.text_input("Tracked address", key="custom_address")
        run_clicked = st.button("Run simulation", type="primary", width="stretch", disabled=protocol is None)
        st.button("Reset visualization", width="stretch", on_click=clear_run)
    if source == "Custom":
        with st.expander("Custom trace editor", expanded=True):
            st.caption("Each line uses cycle OP hex-address value-or-dash. LOAD takes an optional expected value. STORE and WAIT require an unsigned decimal value. INC and INC_NA use a dash. An idle core can use an empty trace.")
            editors = st.tabs([f"Core {core}" for core in range(cores)])
            for core in range(cores):
                st.session_state.setdefault(f"instructions_{core}", "0 INC 0x100 -" if core == 0 else "")
            custom = tuple(tab.text_area("Trace instructions",
                                         key=f"instructions_{core}", height=130)
                           for core, tab in enumerate(editors))
    if run_clicked:
        clear_run()
        with st.spinner("Executing the C++ simulator and reading its artifacts…"):
            try:
                run = run_simulation(workload, protocol.lower(), cores, address, custom_traces=custom)
                st.session_state.run = run
                if run.passed:
                    stats, = read_stats(run.csv)
                    wave = parse_vcd(run.vcd)
                    if (stats.workload != (workload.name if workload else "custom")
                            or len(wave.samples) != stats.counts["total_cycles"] or not wave.samples
                            or len(wave.samples[0].states) != stats.cores
                            or stats.cores != cores or stats.protocol != protocol.lower()
                            or wave.line != (parse_address(address) & ~0xF)):
                        raise ValueError("Waveform, requested configuration and CSV statistics disagree.")
                    events = derive_events(wave)
                    st.session_state.recording = Recording(stats, wave, events, tuple(events), workload.label if workload else "Custom traces")
                    st.session_state.cycle = wave.samples[0].cycle
            except (OSError, ValueError) as exc:
                st.session_state.run_error = str(exc)
    run = st.session_state.get("run")
    recording = st.session_state.get("recording")
    if st.session_state.get("run_error"):
        st.error(st.session_state.run_error)
    if run and not run.passed:
        st.error("Simulation failed. Inspect the simulator console below.")
    if recording:
        stats = recording.stats
        st.success(f"{recording.label} completed · {stats.protocol.upper()} · {stats.cores} cores"
                   f" · Tracked line 0x{recording.wave.line:04X}")
        show_metrics(stats)
        show_playback(recording)
        with st.expander("Detailed performance counters"):
            show_breakdown(stats)
    elif source == "Repository" and not run and not st.session_state.get("run_error"):
        st.html('<section class="lab-field lab-empty"><strong>Ready to record a simulation</strong>'
                '<span class="lab-muted">Choose a workload and tracked address in the sidebar, then select Run simulation. '
                'Use Next event to skip quiet cycles or open Waveform to inspect the same cycle.</span></section>')
        st.subheader(f"Experiments for {cores} cores")
        st.html('<div class="lab-catalog">' + "".join(
            f'<article><strong>{item.label}</strong>{item.description}</article>' for item in options
        ) + '</div>')
    if run:
        with st.expander("Run artifacts and console", expanded=not run.passed):
            downloads(run)
            show_log(run)


def bar_comparison(groups, unit):
    fig = go.Figure()
    for i, (name, values) in enumerate(groups.items()):
        fig.add_bar(
            x=list(values), y=list(values.values()), name=name,
            marker_color=(TEAL, BLUE, AMBER, "#FF7D8C")[i],
            hovertemplate=f"%{{x}} · %{{y:,.2f}} {unit}<extra>%{{fullData.name}}</extra>",
        )
    style_chart(fig)
    fig.update_layout(barmode="group", height=340, margin=dict(t=58, r=20, b=60, l=65))
    fig.update_yaxes(title=unit, rangemode="tozero")
    return fig


def plot_comparison(fig, key, export=False):
    st.plotly_chart(fig, theme=None, key=key, config={"displaylogo": False, "toImageButtonOptions": {"filename": key}})
    if export:
        st.download_button("Download interactive chart", fig.to_html(include_plotlyjs=True),
                           file_name=f"{key}.html", mime="text/html", on_click="ignore", key=f"export_{key}")


def performance_page():
    st.header("Performance analysis")
    st.caption("Measured simulator baselines from the repository’s four committed CSVs.")
    try:
        data = load_baselines()
    except (OSError, ValueError) as exc:
        st.error(str(exc))
        return
    section = st.radio("Experiment", ["MESI vs MSI", "False sharing", "Two vs four cores", "Atomicity"], horizontal=True)
    if section == "MESI vs MSI":
        workload = st.selectbox("Workload", WORKLOADS, format_func=lambda item: item.label)
        pair = [data[protocol, workload.name] for protocol in ("mesi", "msi")]
        columns = st.columns(2)
        with columns[0]:
            plot_comparison(bar_comparison({
                row.protocol.upper(): {"Execution": row.counts["total_cycles"], "Bus occupied": row.counts["bus_busy_cycles"]}
                for row in pair
            }, "cycles"), "protocol_cycles", export=True)
        with columns[1]:
            plot_comparison(bar_comparison({
                row.protocol.upper(): {"Bus utilization": row.occupancy, "L1 hit rate": row.hit_rate}
                for row in pair
            }, "%"), "protocol_rates", export=True)
        plot_comparison(bar_comparison({
            row.protocol.upper(): {key: row.counts[key] for key in TRANSACTIONS} for row in pair
        }, "transactions"), "protocol_traffic", export=True)
        st.markdown("MESI fills an unshared read into **Exclusive**, letting the first local write move to Modified without a bus transaction. MSI fills into Shared and must acquire write permission. In this simulator only Exclusive or Modified caches can supply a fill, so a read with only Shared copies uses memory.")
        return

    protocol = st.selectbox("Baseline protocol", ["mesi", "msi"], format_func=str.upper)
    if section == "False sharing":
        unpadded = data[protocol, "false_sharing"]
        padded = data[protocol, "false_sharing_padded"]
        rows = {"Unpadded": unpadded, "Padded": padded}
        for col, (label, before, after) in zip(st.columns(3), (
            ("Execution cycles", unpadded.counts["total_cycles"], padded.counts["total_cycles"]),
            ("Invalidations", unpadded.counts["invalidations"], padded.counts["invalidations"]),
            ("Bus transactions", unpadded.traffic, padded.traffic),
        )):
            change = rate(before - after, before)
            col.metric(label, f"{after:,}", f"{percent(change)} reduction" if change is not None else None, delta_color="off")
        st.markdown("The unpadded words at **0x500** and **0x504** share a 16-byte line. Padding moves the second writer to **0x510**, allowing each writer to keep ownership of its own line.")
        plot_comparison(bar_comparison({
            name: {"Invalidations": row.counts["invalidations"], "Cache transfers": row.counts["c2c"],
                   **{key: row.counts[key] for key in TRANSACTIONS}} for name, row in rows.items()
        }, "events"), "false_sharing_traffic", export=True)
    elif section == "Two vs four cores":
        st.markdown("Each core performs **100 operations**. Total work increases from **200 to 400 operations**, so these measurements show growth at constant work per core.")
        options = {"Atomic shared counter": "shared_counter", "False sharing": "false_sharing"}
        label = st.selectbox("Scaling workload", list(options))
        name = options[label]
        rows = {"2 cores · 200 ops": data[protocol, name], "4 cores · 400 ops": data[protocol, name + "_4c"]}
        plot_comparison(bar_comparison({
            label: {"Execution": row.counts["total_cycles"], "Bus occupied": row.counts["bus_busy_cycles"]}
            for label, row in rows.items()
        }, "cycles"), "scaling_cycles", export=True)
        plot_comparison(bar_comparison({
            label: {"Bus transactions": row.traffic, "Invalidations": row.counts["invalidations"]}
            for label, row in rows.items()
        }, "events"), "scaling_traffic", export=True)
    else:
        st.markdown("Coherence keeps individual reads and writes consistent. An atomic **INC** also protects the entire read–modify–write operation. With **INC_NA**, two cores can read the same value before either writes and then store the same incremented result.")
        rows = {"T3 · Atomic INC": data[protocol, "shared_counter"], "T8 · Separate LOAD and STORE": data[protocol, "counter_nonatomic"]}
        plot_comparison(bar_comparison({
            name: {"Execution": row.counts["total_cycles"], "Bus occupied": row.counts["bus_busy_cycles"]}
            for name, row in rows.items()
        }, "cycles"), "atomicity_cycles", export=True)
        st.caption("The atomic workload’s committed expectation checks a final value of 200. The project report verifies 102 for two-core MESI T8 using a temporary VALUE assertion. The VCD and baseline CSVs contain timing and coherence counters.")
    st.dataframe([{"Workload": key, "Cycles": row.counts["total_cycles"], "Bus utilization": percent(row.occupancy),
                   "Hit rate": percent(row.hit_rate), "Transactions": row.traffic, "Invalidations": row.counts["invalidations"]}
                  for key, row in rows.items()], hide_index=True)


def verification_page():
    st.header("Verification")
    st.caption("Run the project’s tests, replay both protocols, or inspect the T6 checker demonstration.")
    columns = st.columns(3)
    ctest = columns[0].button("Run CTest", width="stretch")
    regression = columns[1].button("Run workload regression", width="stretch")
    demo = columns[2].button("Run upgrade race and injection", width="stretch")
    try:
        if ctest:
            st.session_state.pop("test_result", None)
            with st.spinner("Running CTest…"):
                st.session_state.test_result = run_ctest()
        if regression:
            st.session_state.pop("regression", None)
            progress = st.progress(0.0, text="Starting workload regression…")
            runs = []
            for protocol in ("mesi", "msi"):
                for workload in WORKLOADS:
                    run = run_simulation(workload, protocol, workload.cores, workload.addresses[0], waveform=False)
                    runs.append((workload, protocol, run))
                    progress.progress(len(runs) / (2 * len(WORKLOADS)), text=f"{protocol.upper()} · {workload.label}")
            st.session_state.regression = runs
            progress.empty()
        if demo:
            st.session_state.pop("demo", None)
            workload = next(item for item in WORKLOADS if item.name == "upgrade_race")
            with st.spinner("Running normal and injected T6…"):
                st.session_state.demo = tuple(
                    run_simulation(workload, "mesi", 2, "0x100", inject=inject)
                    for inject in (False, True)
                )
    except (OSError, ValueError) as exc:
        st.error(str(exc))

    if result := st.session_state.get("test_result"):
        st.subheader("CTest results")
        if result.passed:
            st.success("CTest passed.")
        else:
            st.error("CTest reported a failure.")
        show_log(result)
    if runs := st.session_state.get("regression"):
        st.subheader("Workload regression")
        passed = sum(run.passed for _, _, run in runs)
        (st.success if passed == len(runs) else st.error)(f"{passed}/{len(runs)} workload runs passed.")
        st.dataframe([{"Workload": workload.label, "Protocol": protocol.upper(), "Cores": workload.cores,
                       "Outcome": "Passed" if run.passed else "Failed", "Exit code": run.returncode}
                      for workload, protocol, run in runs], hide_index=True)
        for workload, protocol, run in runs:
            if not run.passed:
                with st.expander(f"{workload.label} · {protocol.upper()} failure"):
                    show_log(run)
    if pair := st.session_state.get("demo"):
        st.subheader("T6 · Upgrade race")
        normal, injected = pair
        if normal.passed and "RESULT: PASS upgrade_race" in normal.stdout:
            st.success("Normal upgrade race passed.")
        else:
            st.error("The normal run failed.")
        with st.expander("Normal run console and artifacts"):
            show_log(normal)
            downloads(normal)
        if injected.expected_violation:
            st.success("Expected invariant violation detected.")
            st.markdown("Invariant 1 allows at most one Modified owner for a line. With BusRdX snooping disabled, the requester installs a Modified copy while the previous owner still holds its own. The console reports the failure cycle. The checker can abort before the VCD writer samples it.")
        else:
            st.error("Unexpected result. The injected run must exit with code 1 and report two Modified owners at 0x0100.")
        show_log(injected)
        downloads(injected)


st.html(STYLE)
st.title(TITLE)
with st.container(key="state_legend"):
    st.html(legend())

# Preserve drafts and selections while their widgets are off screen.
for key in list(st.session_state):
    if key in {"protocol", "source", "repo_cores", "custom_cores", "custom_address",
               "speed", "recording_view"} or key.startswith(("instructions_", "workload_", "address_")):
        st.session_state[key] = st.session_state[key]
with st.sidebar:
    st.caption("CS-339 · COMPUTER ARCHITECTURE")
    page = st.radio("Laboratory", ["Simulation", "Performance", "Verification"],
                    label_visibility="collapsed")
if page == "Simulation":
    simulation_page()
else:
    st.session_state.update(playing=False, last_step=0.0)
    if page == "Performance":
        performance_page()
    else:
        verification_page()
