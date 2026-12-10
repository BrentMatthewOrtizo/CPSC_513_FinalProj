"""Summarize PokéDB benchmark samples and render comparison plots."""

import argparse
from collections import defaultdict
import csv
import json
from pathlib import Path
import statistics

import numpy as np


GROUP_FIELDS = (
    "dataset", "workload", "strategy", "actual_strategy", "modality",
    "k", "target_pct", "tree_order", "m", "ef_construction", "ef_search", "index_size_kind",
)
MEASURE_FIELDS = (
    "selectivity", "recall", "completeness", "candidates", "ann_rounds",
    "exact_fallback", "index_bytes", "process_rss_bytes",
)


def default_build_component(sample):
    strategy = sample["strategy"]
    if strategy == "BPLUS_BUILD" and sample["tree_order"] == "32":
        return strategy
    if strategy == "VECTOR_PREP" or (
            strategy == "HNSW_BUILD" and sample["m"] == "16" and sample["ef_construction"] == "200"):
        return f"{strategy}_{sample['modality']}"
    return None


def summarize(runs):
    """Pool samples only within the same dataset and configuration."""
    groups = defaultdict(list)
    modes = set()
    for label, root in runs.items():
        info = json.loads((root / "run.json").read_text(encoding="utf-8"))
        modes.add(info["smoke"])
        build_components = defaultdict(dict)
        with (root / "samples.csv").open(encoding="utf-8", newline="") as source:
            for sample in csv.DictReader(source):
                if sample["workload"] in {"W10", "W11"}:
                    continue
                sample["dataset"] = label
                group = tuple(sample[field] for field in GROUP_FIELDS)
                groups[group].append(sample)
                if sample["workload"] == "W8":
                    component = default_build_component(sample)
                    if component is not None:
                        build_components[sample["repeat"]][component] = float(sample["latency_us"])
        for components in build_components.values():
            if len(components) != 5:
                raise ValueError(f"Incomplete default build sample for {label}")
            total = dict.fromkeys((*GROUP_FIELDS, *MEASURE_FIELDS), "")
            total.update(dataset=label, workload="W8", strategy="TOTAL_COMPONENT_TIME", modality="all",
                         latency_us=sum(components.values()))
            groups[tuple(total[field] for field in GROUP_FIELDS)].append(total)
    if len(modes) != 1:
        raise ValueError("Summarize smoke and full runs separately")
    if not groups:
        raise ValueError("No benchmark timing samples found")

    rows = []
    for group, samples in sorted(groups.items()):
        times = np.array([float(sample["latency_us"]) for sample in samples])
        if not np.isfinite(times).all() or np.any(times < 0):
            raise ValueError(f"Invalid latency in {group}")
        p50, p95 = np.percentile(times, [50, 95])
        row = dict(zip(GROUP_FIELDS, group, strict=True), samples=len(samples),
                   mean_us=float(times.mean()), min_us=float(times.min()), max_us=float(times.max()),
                   p50_us=float(p50), p95_us=float(p95), stddev_us=float(times.std()))
        for field in MEASURE_FIELDS:
            values = [float(sample[field]) for sample in samples if sample[field] != ""]
            row[f"mean_{field}"] = statistics.fmean(values) if values else None
        ann_recalls = [float(sample["recall"]) for sample in samples
                       if sample["recall"] and (sample["strategy"] == "ANN" or
                           sample["actual_strategy"] == "VECTOR_FIRST" and sample["exact_fallback"] == "0")]
        row["ann_only_recall"] = statistics.fmean(ann_recalls) if ann_recalls else None
        rows.append(row)
    return rows


def write_summary(path, rows):
    with path.open("w", encoding="utf-8", newline="") as output:
        writer = csv.DictWriter(output, fieldnames=list(rows[0]))
        writer.writeheader()
        writer.writerows(rows)


def line_series(ax, rows, grouping, x_key, y_key):
    series = defaultdict(list)
    for row in rows:
        if row[x_key] is not None and row[y_key] is not None:
            series[tuple(row[field] for field in grouping)].append((row[x_key], row[y_key]))
    for name, pairs in sorted(series.items()):
        x, y = zip(*sorted(pairs), strict=True)
        ax.plot(x, y, marker="o", label=" / ".join(name))
    if series:
        ax.legend(fontsize="small", ncols=2)


def plot(output, rows, runs):
    import matplotlib
    matplotlib.use("Agg")
    import matplotlib.pyplot as plt

    datasets = {}
    for label, root in runs.items():
        counts = json.loads((root / "run.json").read_text(encoding="utf-8"))["dataset"]["record_counts"]
        datasets[label] = counts["images"] + counts["audio"]
    for row in rows:
        row["objects"] = datasets[row["dataset"]]
        row["selectivity_pct"] = (None if row["mean_selectivity"] is None else row["mean_selectivity"] * 100)

    fig, axes = plt.subplots(1, 3, figsize=(13, 4), layout="constrained")
    for ax, workload, title in zip(axes, ["W1", "W2", "W3"],
                                  ["Point lookup", "Metadata retrieval", "Exact similarity"], strict=True):
        subset = [row for row in rows if row["workload"] == workload
                  and (workload != "W2" or row["target_pct"] == "10")
                  and (workload != "W3" or row["k"] == "10")]
        line_series(ax, subset, ("strategy", "modality"), "objects", "p50_us")
        ax.set(title=title, xlabel="Media objects", ylabel="Median latency (µs)", xscale="log", yscale="log")
    fig.savefig(output / "scalability.png", dpi=160)
    plt.close(fig)

    fig, axes = plt.subplots(1, 2, figsize=(12, 4), layout="constrained")
    ann = [row for row in rows if row["workload"] == "W4" and row["k"] == "10"
           and row["m"] == "16" and row["ef_construction"] == "200"]
    for ax, modality in zip(axes, ("image", "audio"), strict=True):
        line_series(ax, [row for row in ann if row["modality"] == modality], ("dataset",),
                    "p50_us", "ann_only_recall")
        ax.set(title=f"ANN Recall@10 / {modality}", xlabel="Median latency (µs)", ylabel="Recall@10", xscale="log")
    fig.savefig(output / "ann_recall_latency.png", dpi=160)
    plt.close(fig)

    fig, axes = plt.subplots(2, len(datasets), figsize=(max(5, 4 * len(datasets)), 8),
                             squeeze=False, layout="constrained")
    for column, dataset in enumerate(datasets):
        for index, modality in enumerate(("image", "audio")):
            ax = axes[index][column]
            subset = [row for row in rows if row["workload"] in {"W5", "W7"}
                      and row["dataset"] == dataset and row["modality"] == modality]
            line_series(ax, subset, ("strategy",), "selectivity_pct", "p50_us")
            ax.set(title=f"{dataset} / {modality}", xlabel="Actual predicate selectivity (%)",
                   ylabel="Median latency (µs)", yscale="log")
    fig.savefig(output / "hybrid_selectivity.png", dpi=160)
    plt.close(fig)

    fig, ax = plt.subplots(figsize=(7, 4), layout="constrained")
    builds = [row for row in rows if row["workload"] == "W8"
              and (row["tree_order"] == "32" or row["m"] == "16" and row["ef_construction"] == "200"
                   or row["strategy"] == "TOTAL_COMPONENT_TIME")]
    line_series(ax, builds, ("strategy", "modality"), "objects", "p50_us")
    ax.set(title="Index construction", xlabel="Media objects", ylabel="Median build time (µs)",
           xscale="log", yscale="log")
    fig.savefig(output / "index_construction.png", dpi=160)
    plt.close(fig)


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--run", action="append", required=True, metavar="LABEL=DIR")
    parser.add_argument("--output-dir", required=True, type=Path)
    args = parser.parse_args(argv)
    runs = {}
    for spec in args.run:
        label, sep, path = spec.partition("=")
        if not sep or not label or not path or label in runs:
            parser.error("each --run needs a unique LABEL=DIR")
        runs[label] = Path(path)
    try:
        rows = summarize(runs)
        args.output_dir.mkdir(parents=True)
        write_summary(args.output_dir / "summary.csv", rows)
        plot(args.output_dir, rows, runs)
    except (OSError, ValueError, KeyError) as error:
        parser.exit(1, f"Analysis failed: {error}\n")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
