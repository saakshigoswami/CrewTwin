"""Tests for the vitals channel (encode/decode, sanitising, sources)."""

import json
from pathlib import Path

import pytest

from bridge.vitals import (
    ASTRO_FIELDS,
    COMMON_FIELDS,
    PILOT_FIELDS,
    ReplayVitals,
    SyntheticVitals,
    decode_vitals,
    encode_vitals,
    sanitize,
)


def test_roundtrip() -> None:
    msg = decode_vitals(encode_vitals({"hr": 72.0, "spo2": 98.4, "gz": 1.2}, 12.5))
    assert msg["type"] == "vitals"
    assert msg["t"] == 12.5
    assert msg["hr"] == 72.0 and msg["spo2"] == 98.4 and msg["gz"] == 1.2


def test_sanitize_drops_unknown_out_of_range_and_bad_types() -> None:
    out = sanitize({"hr": 72, "bogus": 1, "spo2": 150, "rr": "abc", "eda": float("nan"), "core": True, "hrv": "55"})
    assert out == {"hr": 72.0, "hrv": 55.0}


def test_decode_rejects_other_messages() -> None:
    with pytest.raises(ValueError):
        decode_vitals(json.dumps({"type": "state", "hr": 70}).encode())
    with pytest.raises(ValueError):
        decode_vitals(b"[1,2,3]")


def test_decode_ignores_untrusted_extra_fields() -> None:
    msg = decode_vitals(json.dumps({"type": "vitals", "t": 1, "hr": 70, "html": "<script>"}).encode())
    assert "html" not in msg and msg["hr"] == 70.0


@pytest.mark.parametrize("profile,extra", [("pilot", PILOT_FIELDS), ("astro", ASTRO_FIELDS)])
def test_synthetic_profiles_have_expected_fields(profile: str, extra: tuple[str, ...]) -> None:
    s = SyntheticVitals(profile=profile).sample(10.0)
    for f in COMMON_FIELDS + extra:
        assert f in s, f
    other = ASTRO_FIELDS if profile == "pilot" else PILOT_FIELDS
    assert not any(f in s for f in other)


def test_synthetic_follows_eeg_phases() -> None:
    s = SyntheticVitals(profile="astro")
    base, work, drowsy = s.sample(30.0), s.sample(120.0), s.sample(180.0)
    assert work["hr"] > base["hr"] > drowsy["hr"]
    assert work["hrv"] < base["hrv"] < drowsy["hrv"]


def test_replay_csv(tmp_path: Path) -> None:
    p = tmp_path / "v.csv"
    p.write_text("timestamp_s,hr,spo2,ignored\n0,70,98,x\n1,71,,x\n2,300,97,x\n", encoding="utf-8")
    rows = list(ReplayVitals(p).iter_samples())
    assert [t for t, _ in rows] == [0.0, 1.0, 2.0]
    assert rows[0][1] == {"hr": 70.0, "spo2": 98.0}
    assert rows[1][1] == {"hr": 71.0}  # blank cell skipped
    assert rows[2][1] == {"spo2": 97.0}  # hr=300 out of range


def test_replay_requires_known_columns(tmp_path: Path) -> None:
    p = tmp_path / "bad.csv"
    p.write_text("timestamp_s,foo\n0,1\n", encoding="utf-8")
    with pytest.raises(ValueError):
        ReplayVitals(p)
