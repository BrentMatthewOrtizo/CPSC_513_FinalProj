import csv
import json

import pytest

from scripts import plot_results


def write_run(path, smoke, values):
    path.mkdir()
    (path / "run.json").write_text(json.dumps({"smoke": smoke}), encoding="utf-8")
    fields = [field for field in plot_results.GROUP_FIELDS if field != "dataset"]
    fields += ["latency_us", *plot_results.MEASURE_FIELDS]
    with (path / "samples.csv").open("w", encoding="utf-8", newline="") as output:
        writer = csv.DictWriter(output, fieldnames=fields)
        writer.writeheader()
        for latency, fallback, recall in values:
            writer.writerow({
                "workload": "W5", "strategy": "VECTOR_FIRST", "actual_strategy": "VECTOR_FIRST",
                "modality": "image", "k": 10, "latency_us": latency, "selectivity": 0.05,
                "exact_fallback": fallback, "recall": recall,
            })


def test_summary_keeps_recall_and_fallback_separate(tmp_path):
    run = tmp_path / "run"
    write_run(run, False, [(1, 0, 0.6), (3, 1, 1.0), (2, 0, None)])
    summary, = plot_results.summarize({"D1": run})
    assert summary["samples"] == 3
    assert summary["mean_us"] == 2
    assert summary["min_us"] == 1
    assert summary["max_us"] == 3
    assert summary["p95_us"] == pytest.approx(2.9)
    assert summary["mean_recall"] == pytest.approx(0.8)
    assert summary["ann_only_recall"] == pytest.approx(0.6)
    assert summary["mean_exact_fallback"] == pytest.approx(1 / 3)


def test_summary_rejects_mixing_smoke_and_full_runs(tmp_path):
    smoke, full = tmp_path / "smoke", tmp_path / "full"
    write_run(smoke, True, [(1, 0, 1.0)])
    write_run(full, False, [(3, 0, 1.0)])
    with pytest.raises(ValueError, match="separately"):
        plot_results.summarize({"D0": smoke, "D1": full})
