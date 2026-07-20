#!/usr/bin/env python3
"""Generate AstraLog-HPC presentation with optimized slide layout."""

from __future__ import annotations

import subprocess
import tempfile
from pathlib import Path

from pptx import Presentation
from pptx.dml.color import RGBColor
from pptx.enum.shapes import MSO_AUTO_SHAPE_TYPE
from pptx.enum.text import MSO_ANCHOR, PP_ALIGN
from pptx.util import Inches, Pt

ROOT = Path(__file__).resolve().parent.parent
OUT = Path(__file__).resolve().parent / "AstraLog-HPC_Report.pptx"
SVG_CHART = ROOT / "benchmark" / "benchmark_speedup.svg"

# Slide geometry (16:9-ish on 10×7.5")
SW = Inches(10)
SH = Inches(7.5)
MARGIN = Inches(0.55)
CONTENT_TOP = Inches(1.15)
CONTENT_W = Inches(8.9)
FOOTER_Y = Inches(7.05)

# Palette
NAVY = RGBColor(0x0F, 0x2A, 0x44)
ACCENT = RGBColor(0x00, 0x6E, 0xB8)
LIGHT_ACCENT = RGBColor(0xE8, 0xF4, 0xFC)
DARK = RGBColor(0x2D, 0x2D, 0x2D)
MUTED = RGBColor(0x66, 0x66, 0x66)
WHITE = RGBColor(0xFF, 0xFF, 0xFF)
CODE_BG = RGBColor(0xF4, 0xF6, 0xF8)
ZEBRA = RGBColor(0xF7, 0xF9, 0xFB)
BORDER = RGBColor(0xD0, 0xD8, 0xE0)

FONT = "Calibri"
MONO = "Menlo"


def _rgb(shape, color: RGBColor) -> None:
    shape.fill.solid()
    shape.fill.fore_color.rgb = color


def _no_line(shape) -> None:
    shape.line.fill.background()


def _font(run, *, size=18, bold=False, color=DARK, name=FONT) -> None:
    run.font.size = Pt(size)
    run.font.bold = bold
    run.font.color.rgb = color
    run.font.name = name


def _chart_png() -> Path | None:
    if not SVG_CHART.exists():
        return None
    out_dir = Path(tempfile.gettempdir())
    subprocess.run(
        ["qlmanage", "-t", "-s", "1600", "-o", str(out_dir), str(SVG_CHART)],
        capture_output=True,
        check=False,
    )
    png = out_dir / f"{SVG_CHART.name}.png"
    return png if png.exists() else None


class Deck:
    def __init__(self) -> None:
        self.prs = Presentation()
        self.prs.slide_width = SW
        self.prs.slide_height = SH
        self._n = 0

    def save(self, path: Path) -> None:
        self.prs.save(path)
        print(f"Saved: {path} ({len(self.prs.slides)} slides)")

    def _blank(self):
        self._n += 1
        return self.prs.slides.add_slide(self.prs.slide_layouts[6])

    def _header(self, slide, title: str) -> None:
        bar = slide.shapes.add_shape(
            MSO_AUTO_SHAPE_TYPE.RECTANGLE, Inches(0), Inches(0), SW, Inches(0.92)
        )
        _rgb(bar, NAVY)
        _no_line(bar)

        accent = slide.shapes.add_shape(
            MSO_AUTO_SHAPE_TYPE.RECTANGLE, Inches(0), Inches(0.92), SW, Inches(0.06)
        )
        _rgb(accent, ACCENT)
        _no_line(accent)

        box = slide.shapes.add_textbox(MARGIN, Inches(0.18), Inches(8.5), Inches(0.6))
        tf = box.text_frame
        tf.vertical_anchor = MSO_ANCHOR.MIDDLE
        p = tf.paragraphs[0]
        p.text = title
        _font(p.runs[0] if p.runs else p.add_run(), size=26, bold=True, color=WHITE)

    def _footer(self, slide) -> None:
        line = slide.shapes.add_shape(
            MSO_AUTO_SHAPE_TYPE.RECTANGLE, MARGIN, Inches(6.88), CONTENT_W, Inches(0.01)
        )
        _rgb(line, BORDER)
        _no_line(line)

        left = slide.shapes.add_textbox(MARGIN, FOOTER_Y, Inches(5), Inches(0.35))
        p = left.text_frame.paragraphs[0]
        p.text = "AstraLog-HPC  ·  Software Engineering for HPC  ·  Full Track"
        _font(p.runs[0] if p.runs else p.add_run(), size=9, color=MUTED)

        right = slide.shapes.add_textbox(Inches(8.8), FOOTER_Y, Inches(0.8), Inches(0.35))
        p = right.text_frame.paragraphs[0]
        p.text = str(self._n)
        p.alignment = PP_ALIGN.RIGHT
        _font(p.runs[0] if p.runs else p.add_run(), size=9, color=MUTED)

    def content_slide(self, title: str):
        slide = self._blank()
        self._header(slide, title)
        self._footer(slide)
        return slide

    def title_slide(self, title: str, lines: list[str]) -> None:
        slide = self._blank()

        bg = slide.shapes.add_shape(MSO_AUTO_SHAPE_TYPE.RECTANGLE, 0, 0, SW, SH)
        _rgb(bg, NAVY)
        _no_line(bg)

        stripe = slide.shapes.add_shape(
            MSO_AUTO_SHAPE_TYPE.RECTANGLE, 0, Inches(4.6), SW, Inches(0.08)
        )
        _rgb(stripe, ACCENT)
        _no_line(stripe)

        tbox = slide.shapes.add_textbox(Inches(0.8), Inches(1.6), Inches(8.4), Inches(1.2))
        p = tbox.text_frame.paragraphs[0]
        p.text = title
        _font(p.runs[0] if p.runs else p.add_run(), size=44, bold=True, color=WHITE)

        body = slide.shapes.add_textbox(Inches(0.8), Inches(2.9), Inches(8.4), Inches(3.5))
        tf = body.text_frame
        for i, line in enumerate(lines):
            p = tf.paragraphs[0] if i == 0 else tf.add_paragraph()
            p.text = line
            size = 22 if i == 0 else 18
            color = RGBColor(0xCC, 0xE4, 0xF7) if i == 0 else WHITE
            _font(p.runs[0] if p.runs else p.add_run(), size=size, color=color)
            p.space_after = Pt(10)

        self._footer(slide)

    def bullets(
        self,
        slide,
        items: list[str | tuple[int, str]],
        *,
        left=MARGIN,
        top=CONTENT_TOP,
        width=CONTENT_W,
        height=Inches(5.6),
        size=17,
        spacing=6,
    ) -> None:
        box = slide.shapes.add_textbox(left, top, width, height)
        tf = box.text_frame
        tf.word_wrap = True
        for i, item in enumerate(items):
            if isinstance(item, tuple):
                level, text = item
            else:
                level, text = 0, item
            p = tf.paragraphs[0] if i == 0 else tf.add_paragraph()
            p.text = text
            p.level = level
            _font(p.runs[0] if p.runs else p.add_run(), size=size - 2 if level else size, color=DARK)
            p.space_after = Pt(spacing)

    def code_panel(
        self,
        slide,
        text: str,
        *,
        left=MARGIN,
        top=CONTENT_TOP,
        width=CONTENT_W,
        height=Inches(2.8),
        size=12,
    ) -> None:
        panel = slide.shapes.add_shape(
            MSO_AUTO_SHAPE_TYPE.ROUNDED_RECTANGLE, left, top, width, height
        )
        _rgb(panel, CODE_BG)
        panel.line.color.rgb = BORDER

        inset = slide.shapes.add_textbox(
            left + Inches(0.2), top + Inches(0.15), width - Inches(0.4), height - Inches(0.3)
        )
        tf = inset.text_frame
        tf.word_wrap = True
        for i, line in enumerate(text.split("\n")):
            p = tf.paragraphs[0] if i == 0 else tf.add_paragraph()
            p.text = line
            _font(p.runs[0] if p.runs else p.add_run(), size=size, color=DARK, name=MONO)
            p.space_after = Pt(2)

    def table(
        self,
        slide,
        headers: list[str],
        rows: list[tuple],
        *,
        left=MARGIN,
        top=CONTENT_TOP,
        width=CONTENT_W,
        col_widths: list[float] | None = None,
        row_h=0.42,
    ) -> None:
        n_rows, n_cols = len(rows) + 1, len(headers)
        shape = slide.shapes.add_table(n_rows, n_cols, left, top, width, Inches(row_h * n_rows))
        tbl = shape.table
        if col_widths:
            for i, w in enumerate(col_widths):
                tbl.columns[i].width = Inches(w)
        for j, h in enumerate(headers):
            c = tbl.cell(0, j)
            c.text = h
            c.vertical_anchor = MSO_ANCHOR.MIDDLE
            _rgb(c, NAVY)
            for p in c.text_frame.paragraphs:
                p.alignment = PP_ALIGN.CENTER
                _font(p.runs[0] if p.runs else p.add_run(), size=13, bold=True, color=WHITE)
        for i, row in enumerate(rows, 1):
            for j, val in enumerate(row):
                c = tbl.cell(i, j)
                c.text = str(val)
                c.vertical_anchor = MSO_ANCHOR.MIDDLE
                if i % 2 == 0:
                    _rgb(c, ZEBRA)
                for p in c.text_frame.paragraphs:
                    p.alignment = PP_ALIGN.CENTER if j > 0 else PP_ALIGN.LEFT
                    _font(p.runs[0] if p.runs else p.add_run(), size=12, color=DARK)

    def callout(self, slide, text: str, *, top: float, width=Inches(8.9)) -> None:
        box = slide.shapes.add_shape(
            MSO_AUTO_SHAPE_TYPE.ROUNDED_RECTANGLE, MARGIN, Inches(top), width, Inches(0.55)
        )
        _rgb(box, LIGHT_ACCENT)
        box.line.color.rgb = ACCENT
        tf = box.text_frame
        tf.vertical_anchor = MSO_ANCHOR.MIDDLE
        p = tf.paragraphs[0]
        p.text = text
        p.alignment = PP_ALIGN.CENTER
        _font(p.runs[0] if p.runs else p.add_run(), size=13, color=NAVY)

    def image(self, slide, path: Path, *, left, top, width) -> None:
        slide.shapes.add_picture(str(path), left, top, width=width)

    def two_columns(self, slide, left_title: str, right_title: str):
        """Return (left_x, right_x, col_w) for split content."""
        col_w = Inches(4.25)
        lx = MARGIN
        rx = Inches(5.2)
        for x, label in ((lx, left_title), (rx, right_title)):
            box = slide.shapes.add_textbox(x, CONTENT_TOP - Inches(0.05), col_w, Inches(0.35))
            p = box.text_frame.paragraphs[0]
            p.text = label
            _font(p.runs[0] if p.runs else p.add_run(), size=13, bold=True, color=ACCENT)
        return lx, rx, col_w


def build() -> None:
    d = Deck()

    # 1 ─ Title
    d.title_slide(
        "AstraLog-HPC",
        [
            "Software Engineering for HPC — A.Y. 2025–2026",
            "Full Track · Simulated ESA Call for Tenders",
            "",
            "Daniela Hu  ·  Junkai Ji  ·  Emiliano Liao",
        ],
    )

    # 2 ─ Problem
    s = d.content_slide("Problem & Context")
    d.bullets(
        s,
        [
            "Space missions generate massive, continuous telemetry streams.",
            "AstraLog-HPC detects anomalies in spacecraft sensor subsystems.",
            (1, "Input:  CSV / JSON-lines  +  sensors.yaml  +  rules.json"),
            (1, "Output: valid_data.csv (nominal)  +  alarms.log (violations)"),
            "Pipeline: validate packets → evaluate rules → report anomalies.",
        ],
        size=18,
    )

    # 3 ─ Workflow (two columns)
    s = d.content_slide("System Workflow")
    lx, rx, cw = d.two_columns(s, "Data flow", "Executables")
    d.code_panel(
        s,
        "CSV / JSONL\n"
        "   ↓  CsvFileSource\n"
        "   ↓  JsonValidatorFilter\n"
        "   ↓  BatchPipe (by timestamp)\n"
        "   ↓  RuleEvaluationFilter\n"
        "   ↓  CsvSink / LogSink\n"
        "valid_data.csv  |  alarms.log",
        left=lx,
        top=Inches(1.45),
        width=cw,
        height=Inches(4.6),
        size=11,
    )
    d.bullets(
        s,
        [
            "Pipe-and-filter architecture",
            (1, "One static library: astralog_core"),
            (1, "Two thin executables"),
            "",
            "astralog-seq",
            (1, "Streaming · constant memory"),
            "",
            "astralog-omp",
            (1, "Bulk load · OpenMP"),
            (1, "Bit-identical output vs seq"),
        ],
        left=rx,
        top=Inches(1.45),
        width=cw,
        size=15,
    )

    # 4 ─ Ingestion
    s = d.content_slide("Data Ingestion & Validation")
    d.bullets(
        s,
        [
            "CsvFileSource — ESA CSV rows converted to JSON telemetry packets",
            "Configuration loaded at startup:",
            (1, "sensors.yaml (optional sensor manifest)"),
            (1, "rules.json (monitoring rule definitions)"),
            "JsonValidatorFilter — invalid packets dropped immediately:",
            (1, "Malformed JSON, missing fields, wrong types"),
            (1, "Invalid timestamp / priority, unknown sensor ID"),
        ],
        size=17,
    )
    d.callout(s, "Early rejection: bad data never enters rule evaluation or state.", top=5.85)

    # 5 ─ Rules
    s = d.content_slide("Rule Engine — Four Types")
    d.table(
        s,
        ["Type", "Behavior", "Parallel?"],
        [
            ("simple", "Absolute threshold (>, <)", "Yes"),
            ("step_difference", "Delta vs previous reading", "No"),
            ("stateful", "N consecutive breaches", "No"),
            ("correlation", "AND / OR of parent rules", "Last"),
        ],
        top=Inches(1.35),
        col_widths=[2.0, 4.6, 1.3],
        row_h=0.48,
    )
    d.callout(
        s,
        "Rules sorted by priority (HIGH → LOW) · Correlation rules evaluated after all leaf rules",
        top=4.35,
    )

    # 6 ─ Output (two columns)
    s = d.content_slide("Output Formats")
    lx, rx, cw = d.two_columns(s, "Schema", "Examples")
    d.bullets(
        s,
        [
            "Nominal → valid_data.csv",
            (1, "TIMESTAMP;NOMINAL;SENSOR:VALUE|..."),
            "",
            "Violation → alarms.log",
            (1, "TIMESTAMP;RULE_ID;PRIORITY;SENSORS;VALUES"),
            (1, "One line per fired rule"),
        ],
        left=lx,
        top=Inches(1.45),
        width=cw,
        size=15,
    )
    d.code_panel(
        s,
        "2025-11-15T12:00:00Z;NOMINAL;"
        "TEMP-01:25.5|PRES-01:101.3\n\n"
        "2025-11-15T12:00:05Z;R1;MEDIUM;TEMP-01;51.2\n"
        "2025-11-15T12:00:05Z;R4;HIGH;"
        "TEMP-01,PRES-01;51.2,98.0",
        left=rx,
        top=Inches(1.45),
        width=cw,
        height=Inches(4.5),
        size=10,
    )

    # 7 ─ Seq vs Par
    s = d.content_slide("Sequential vs Parallel")
    d.table(
        s,
        ["", "astralog-seq", "astralog-omp"],
        [
            ("Memory", "Constant (streaming)", "Bulk (all in RAM)"),
            ("Validation", "One packet at a time", "validate_batch + OpenMP"),
            ("Rule eval", "evaluate_sequential()", "3-phase evaluate_parallel()"),
            ("Output", "Identical", "Verified via diff"),
        ],
        top=Inches(1.5),
        col_widths=[1.8, 3.2, 3.2],
        row_h=0.55,
    )
    d.callout(
        s,
        "Trade-off: seq scales to huge streams with bounded memory · omp trades RAM for throughput",
        top=4.55,
    )

    # 8 ─ OpenMP (phased layout)
    s = d.content_slide("OpenMP — Three-Phase Strategy")
    phases = [
        ("Phase 1", "Stateless rules (simple)", "Parallel across timestamp groups", ACCENT),
        ("Phase 2", "Stateful rules", "Sequential — preserves counters & history", NAVY),
        ("Phase 3", "Correlation + assembly", "Parallel once leaf results exist", ACCENT),
    ]
    y = 1.35
    for num, name, desc, color in phases:
        card = s.shapes.add_shape(
            MSO_AUTO_SHAPE_TYPE.ROUNDED_RECTANGLE, MARGIN, Inches(y), CONTENT_W, Inches(0.95)
        )
        _rgb(card, LIGHT_ACCENT if color == ACCENT else RGBColor(0xEE, 0xF2, 0xF6))
        card.line.color.rgb = color
        tf = card.text_frame
        tf.vertical_anchor = MSO_ANCHOR.MIDDLE
        tf.margin_left = Inches(0.2)
        p = tf.paragraphs[0]
        p.text = f"{num}  ·  {name}"
        _font(p.runs[0] if p.runs else p.add_run(), size=15, bold=True, color=color)
        p2 = tf.add_paragraph()
        p2.text = desc
        _font(p2.runs[0] if p2.runs else p.add_run(), size=13, color=MUTED)
        y += 1.15
    d.callout(
        s,
        "SoA memory layout (Structure-of-Arrays) enables SIMD auto-vectorization on hot loops",
        top=5.9,
    )

    # 9 ─ Performance (chart + table)
    s = d.content_slide("Performance — Large Dataset (1M rows)")
    lx, rx, cw = d.two_columns(s, "Results", "Speedup curve")
    d.table(
        s,
        ["Variant", "Threads", "Time", "Speedup"],
        [
            ("seq", "1", "4.08 s", "1.00×"),
            ("omp", "2", "2.96 s", "1.38×"),
            ("omp", "4", "2.30 s", "1.77×"),
            ("omp", "6", "2.12 s", "1.92×"),
            ("omp", "12", "2.11 s", "1.93×"),
        ],
        left=lx,
        top=Inches(1.45),
        width=cw,
        col_widths=[1.1, 0.9, 1.0, 1.0],
        row_h=0.44,
    )
    png = _chart_png()
    if png:
        d.image(s, png, left=rx, top=Inches(1.4), width=cw)
    else:
        d.code_panel(
            s,
            "[Insert benchmark/benchmark_speedup.svg]",
            left=rx,
            top=Inches(1.45),
            width=cw,
            height=Inches(3.5),
        )
    d.callout(
        s,
        "Benchmark platform: Intel i7-8700K (see benchmark/benchmark_report.pdf) · "
        "~1.93× ceiling from ~47% serial Phase 2",
        top=5.75,
    )

    # 10 ─ Testing
    s = d.content_slide("Testing & Quality Assurance")
    d.bullets(
        s,
        [
            "90 C++ unit tests — rules, pipeline, I/O, sensors, data structures",
            "Seq vs OpenMP identity tests — bit-identical output guaranteed",
            "End-to-end CSV fixtures for all four rule types",
            "3 Python tests — Phase 1 MQTT collector (pytest)",
            "All tests run automatically in GitHub Actions on every push / PR",
        ],
        size=17,
    )

    # 11 ─ CI/CD implementation (G100 poll watcher)
    s = d.content_slide("CI/CD Implementation")
    lx, rx, cw = d.two_columns(s, "Continuous Integration (CI.yml)", "CD on G100 — poll watcher")
    d.bullets(
        s,
        [
            "Trigger: push & pull_request on main / dev",
            "",
            "Job 1 — build-and-test",
            (1, "cmake Release build (astralog-seq + astralog-omp)"),
            (1, "ctest — 90 C++ unit tests"),
            (1, "pytest — MQTT collector tests"),
            "",
            "Job 2 — build-singularity (needs Job 1)",
            (1, "Apptainer build → astralog.sif"),
            (1, "Container smoke tests (seq + omp)"),
            (1, "Upload .sif as GitHub Actions artifact"),
            "",
            "Also: clang-format check · Doxygen docs → GitHub Pages",
        ],
        left=lx,
        top=Inches(1.42),
        width=cw,
        size=13,
        spacing=4,
    )
    d.code_panel(
        s,
        "git push (main)\n"
        "      ↓\n"
        "  CI.yml → build + test + astralog.sif artifact\n"
        "      ↓\n"
        "  g100_watch_deploy.sh  (on G100, every 30 s)\n"
        "      ↓\n"
        "  g100_auto_deploy.sh → new green CI run?\n"
        "      ↓\n"
        "  g100_pull_deploy.sh → download .sif + sbatch\n"
        "      ↓\n"
        "  SLURM runs containerized astralog-omp",
        left=rx,
        top=Inches(1.42),
        width=cw,
        height=Inches(4.2),
        size=10,
    )
    d.bullets(
        s,
        [
            "One-time setup: scripts/g100_setup_auto_deploy.sh",
            (1, "Stores GitHub PAT in ~/.astralog/gh_token"),
            (1, "Starts g100_watch_deploy.sh in background"),
            "Watcher polls GitHub API — no self-hosted runner needed",
            (1, "Skips deploy if CI run id already processed"),
            "Credentials stay on G100 (PAT file, chmod 600)",
        ],
        left=rx,
        top=Inches(5.75),
        width=cw,
        size=12,
        spacing=3,
    )
    d.callout(
        s,
        "push → CI green → G100 watcher detects new run → pull .sif → sbatch job_omp.sh",
        top=6.72,
    )

    # 12 ─ DevOps / runtime
    s = d.content_slide("Deployment on G100")
    items = [
        ("Container", "Singularity image — container/astralog.def"),
        ("SLURM", "job.sh (seq) · job_omp.sh (parallel, OMP_NUM_THREADS)"),
        ("Logs", "stdout / stderr → slurm-<jobid>.out / .err"),
        ("Bind", "Host workspace mounted into container at runtime"),
        ("Output", "valid_data.csv & alarms.log written to working dir"),
    ]
    y = 1.4
    for label, desc in items:
        tag = s.shapes.add_shape(
            MSO_AUTO_SHAPE_TYPE.ROUNDED_RECTANGLE, MARGIN, Inches(y), Inches(1.35), Inches(0.5)
        )
        _rgb(tag, NAVY)
        _no_line(tag)
        tp = tag.text_frame.paragraphs[0]
        tp.text = label
        tp.alignment = PP_ALIGN.CENTER
        _font(tp.runs[0] if tp.runs else tp.add_run(), size=12, bold=True, color=WHITE)

        desc_box = s.shapes.add_textbox(Inches(2.1), Inches(y + 0.05), Inches(7.2), Inches(0.45))
        dp = desc_box.text_frame.paragraphs[0]
        dp.text = desc
        _font(dp.runs[0] if dp.runs else dp.add_run(), size=15, color=DARK)
        y += 0.72

    # 13 ─ Team
    s = d.content_slide("Team & Contributions")
    d.table(
        s,
        ["Member", "Focus", "Effort"],
        [
            ("Junkai Ji", "Architecture & OpenMP parallel pipeline", "~80 h"),
            ("Daniela Hu", "G100 pipeline & rule implementation", "~50 h"),
            ("Emiliano Liao", "I/O, CI/CD & testing", "~50 h"),
        ],
        top=Inches(2.0),
        col_widths=[2.0, 5.2, 1.2],
        row_h=0.65,
    )

    # 14 ─ Conclusion
    s = d.content_slide("Conclusion")
    points = [
        "Complete ESA-style telemetry rule processor (Full Track)",
        "OpenMP parallelization without sacrificing correctness",
        "93 automated tests · CI/CD · container · G100 deployment",
        "Documented benchmark methodology & ~1.93× measured speedup",
    ]
    y = 2.0
    for pt in points:
        dot = s.shapes.add_shape(
            MSO_AUTO_SHAPE_TYPE.OVAL, MARGIN, Inches(y + 0.08), Inches(0.18), Inches(0.18)
        )
        _rgb(dot, ACCENT)
        _no_line(dot)
        box = s.shapes.add_textbox(Inches(1.0), Inches(y), Inches(8.2), Inches(0.55))
        p = box.text_frame.paragraphs[0]
        p.text = pt
        _font(p.runs[0] if p.runs else p.add_run(), size=20, color=DARK)
        y += 0.75
    thanks = s.shapes.add_textbox(Inches(0.8), Inches(5.5), Inches(8.4), Inches(0.8))
    p = thanks.text_frame.paragraphs[0]
    p.text = "Thank you — Questions?"
    p.alignment = PP_ALIGN.CENTER
    _font(p.runs[0] if p.runs else p.add_run(), size=28, bold=True, color=NAVY)

    # 15 ─ Demo backup
    s = d.content_slide("Demo (backup slide)")
    d.code_panel(
        s,
        "# Sequential\n"
        "./build/astralog-seq \\\n"
        "  --sensors example_data/Current_sensors_sat_alpha.yaml \\\n"
        "  --rules   example_data/Current_rules_sat_alpha.json \\\n"
        "  --input   csv_input/export_sat_alpha_small.csv\n\n"
        "# OpenMP (4 threads)\n"
        "OMP_NUM_THREADS=4 ./build/astralog-omp \\\n"
        "  --sensors ... --rules ... --input csv_input/export_sat_alpha_large.csv\n\n"
        "# Verify identical output\n"
        "diff valid_seq.csv valid_data.csv",
        top=Inches(1.35),
        height=Inches(5.2),
        size=11,
    )

    d.save(OUT)


if __name__ == "__main__":
    build()
