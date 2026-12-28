import json

import pytest

from src.db import EnvMetric
from src.processor import MessageProcessor


class FakeDB:
    def __init__(self, error: Exception | None = None) -> None:
        self.error = error
        self.calls: list[dict] = []

    def insert(self, row: dict) -> None:
        if self.error is not None:
            raise self.error

        self.calls.append(row)


def valid_payload() -> dict:
    return {
        "node_id": "lit-cordoba-01",
        "timestamp": "2026-10-25T07:00:00Z",
        "source": "real",
        "producer": "bme280",
        "schema_version": "1.0",
        "metrics": {
            "temperature_c": 22.8,
            "humidity_pct": 55.4,
            "pressure_hpa": 972.1,
            "sensor_uid": "bme280-01",
        },
    }


def test_valid_message_is_persisted_and_acked() -> None:
    db = FakeDB()
    processor = MessageProcessor(db)

    should_ack = processor.process(json.dumps(valid_payload()))

    assert should_ack is True
    assert len(db.calls) == 1
    assert db.calls[0]["producer"] == "bme280"


def test_invalid_json_is_acked_without_persisting() -> None:
    db = FakeDB()
    processor = MessageProcessor(db)

    should_ack = processor.process(b"{esto no es json")

    assert should_ack is True
    assert db.calls == []


def test_invalid_schema_is_acked_without_persisting() -> None:
    db = FakeDB()
    processor = MessageProcessor(db)

    payload = valid_payload()
    payload["source"] = "api_omixom"

    should_ack = processor.process(json.dumps(payload))

    assert should_ack is True
    assert db.calls == []


def test_database_error_withholds_ack() -> None:
    db = FakeDB(ConnectionError("meteo_data unavailable"))
    processor = MessageProcessor(db)

    should_ack = processor.process(json.dumps(valid_payload()))

    assert should_ack is False
    assert db.calls == []


def test_three_producers_share_one_timestamp_and_preserve_zero_and_false() -> None:
    db = FakeDB()
    processor = MessageProcessor(db)
    payload = valid_payload()
    for producer, metrics in (
        ("bme280", payload["metrics"]),
        ("rain_sensor", {"rain_raw": 0, "rain_detected": False}),
        ("battery_monitor", {"battery_voltage_v": 3.815}),
    ):
        payload.update(producer=producer, metrics=metrics)
        assert processor.process(json.dumps(payload)) is True

    keys = [c.name for c in EnvMetric.__table__.primary_key]
    assert len({tuple(row[k] for k in keys) for row in db.calls}) == 3
    bme, rain, battery = db.calls
    assert bme["rain_raw"] is None
    assert rain["rain_raw"] == 0
    assert rain["rain_detected"] is False
    assert rain["precipitation_mm"] is None
    assert rain["battery_voltage_v"] is None
    assert battery["battery_voltage_v"] == 3.815
    assert battery["temperature_c"] is None
    for column in ("rain_raw", "rain_detected", "battery_voltage_v"):
        assert EnvMetric.__table__.c[column].nullable


@pytest.mark.parametrize(
    "metrics",
    [
        {"rain_raw": 4095},
        {"rain_detected": False},
        {"rain_detected": True, "rain_raw": None},
    ],
)
def test_rain_channels_are_independent(metrics: dict) -> None:
    db = FakeDB()
    payload = dict(valid_payload(), producer="rain_sensor", metrics=metrics)
    assert MessageProcessor(db).process(json.dumps(payload)) is True
    assert len(db.calls) == 1
    assert db.calls[0]["rain_raw"] == metrics.get("rain_raw")
    assert db.calls[0]["rain_detected"] is metrics.get("rain_detected")


@pytest.mark.parametrize(
    ("producer", "metrics"),
    [
        ("rain_sensor", {}),
        ("rain_sensor", {"rain_raw": -1}),
        ("rain_sensor", {"rain_raw": 4096}),
        ("rain_sensor", {"rain_raw": 1.5}),
        ("rain_sensor", {"rain_raw": True}),
        ("rain_sensor", {"rain_detected": 0}),
        ("rain_sensor", {"rain_detected": "false"}),
        ("battery_monitor", {"battery_voltage_v": None}),
        ("battery_monitor", {"battery_voltage_v": 0}),
        ("battery_monitor", {"battery_voltage_v": -1.0}),
        ("battery_monitor", {"battery_voltage_v": True}),
        ("battery_monitor", {"battery_voltage_v": float("nan")}),
        ("battery_monitor", {"battery_voltage_v": float("inf")}),
    ],
)
def test_invalid_sensor_message_is_discarded_and_acked(producer: str, metrics: dict) -> None:
    db = FakeDB()
    payload = dict(valid_payload(), producer=producer, metrics=metrics)
    assert MessageProcessor(db).process(json.dumps(payload)) is True
    assert db.calls == []
