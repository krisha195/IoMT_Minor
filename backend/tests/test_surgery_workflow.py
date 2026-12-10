import json
import os
import sys
from datetime import date
from pathlib import Path

import pytest
from fastapi.testclient import TestClient

BACKEND_DIR = Path(__file__).resolve().parents[1]
if str(BACKEND_DIR) not in sys.path:
    sys.path.insert(0, str(BACKEND_DIR))

os.environ.setdefault("SECRET_KEY", "test-secret-key-for-pulsenet-surgery-tests")

import main  # noqa: E402


class FakeCursor:
    def __init__(self, state):
        self.state = state
        self._result = []

    def execute(self, query, params=()):
        q = " ".join(query.split())
        if q.startswith("SELECT id FROM patients WHERE id=%s"):
            pid = params[0]
            self._result = [(pid,)] if pid in self.state["patients"] else []
        elif q.startswith("SELECT care_status FROM patients WHERE id=%s"):
            pid = params[0]
            p = self.state["patients"].get(pid)
            self._result = [(p["care_status"],)] if p else []
        elif q.startswith("INSERT INTO surgery_history"):
            (
                patient_id,
                procedure_name,
                procedure_date,
                diagnosis,
                indication,
                hospital_name,
                admission_date,
                discharge_date,
                discharge_summary,
                doctor_instructions,
                medication_changes,
                followup_json,
                milestones_json,
                outcomes,
            ) = params
            new_id = self.state["next_history_id"]
            self.state["next_history_id"] += 1
            self.state["surgery_history"].append(
                {
                    "id": new_id,
                    "patient_id": patient_id,
                    "procedure_name": procedure_name,
                    "procedure_date": procedure_date,
                    "diagnosis": diagnosis,
                    "indication": indication,
                    "hospital_name": hospital_name,
                    "admission_date": admission_date,
                    "discharge_date": discharge_date,
                    "discharge_summary": discharge_summary,
                    "doctor_instructions": doctor_instructions,
                    "medication_changes": medication_changes,
                    "followup_appointments": json.loads(followup_json),
                    "recovery_milestones": json.loads(milestones_json),
                    "outcomes": outcomes,
                }
            )
            self._result = [(new_id,)]
        elif q.startswith("UPDATE patients SET care_status = %s"):
            care_status, surgery_name, surgery_date, discharge_date, primary_diagnosis, pid = params
            p = self.state["patients"][pid]
            p["care_status"] = care_status
            p["surgery_name"] = surgery_name
            p["surgery_date"] = surgery_date
            if discharge_date is not None:
                p["discharge_date"] = discharge_date
            if primary_diagnosis is not None:
                p["primary_diagnosis"] = primary_diagnosis
            self._result = []
        elif q.startswith("SELECT id, patient_id, procedure_name, procedure_date, diagnosis, indication"):
            pid = params[0]
            rows = [r for r in self.state["surgery_history"] if r["patient_id"] == pid]
            rows.sort(key=lambda r: (r["procedure_date"], r["id"]), reverse=True)
            self._result = [
                (
                    r["id"],
                    r["patient_id"],
                    r["procedure_name"],
                    r["procedure_date"],
                    r["diagnosis"],
                    r["indication"],
                    r["hospital_name"],
                    r["admission_date"],
                    r["discharge_date"],
                    r["discharge_summary"],
                    r["doctor_instructions"],
                    r["medication_changes"],
                    r["followup_appointments"],
                    r["recovery_milestones"],
                    r["outcomes"],
                )
                for r in rows
            ]
        else:
            raise AssertionError(f"Unexpected SQL in test: {q}")

    def fetchone(self):
        return self._result[0] if self._result else None

    def fetchall(self):
        return list(self._result)


class FakeConnection:
    def __init__(self, state):
        self.state = state
        self.committed = False

    def cursor(self):
        return FakeCursor(self.state)

    def commit(self):
        self.committed = True

    def close(self):
        pass


@pytest.fixture
def client_and_state(monkeypatch):
    state = {
        "patients": {
            1: {
                "id": 1,
                "care_status": "STANDARD_MONITORING",
                "surgery_name": None,
                "surgery_date": None,
                "discharge_date": None,
                "primary_diagnosis": None,
            },
            2: {
                "id": 2,
                "care_status": "STANDARD_MONITORING",
                "surgery_name": None,
                "surgery_date": None,
                "discharge_date": None,
                "primary_diagnosis": None,
            },
        },
        "surgery_history": [],
        "next_history_id": 1,
    }

    monkeypatch.setattr(main, "init_db", lambda: None)
    monkeypatch.setattr(main, "get_db", lambda: FakeConnection(state))

    with TestClient(main.app) as client:
        yield client, state


def auth_headers(sub: int, role: str, name: str):
    token = main.create_token({"sub": str(sub), "role": role, "name": name})
    return {"Authorization": f"Bearer {token}"}


def test_first_time_surgery_entry_and_persistence(client_and_state):
    client, state = client_and_state
    doctor_headers = auth_headers(99, "doctor", "Dr. Sharma")
    patient_headers = auth_headers(1, "patient", "Priya Singh")

    # Patient with no prior surgery starts with empty history (not 403)
    empty_res = client.get("/api/recovery/1/history", headers=patient_headers)
    assert empty_res.status_code == 200
    assert empty_res.json() == []

    # Doctor records patient's first surgery
    payload = {
        "procedure_name": "Laparoscopic Appendectomy",
        "procedure_date": "2026-12-09",
        "diagnosis": "Acute Uncomplicated Appendicitis",
        "indication": "Right lower quadrant pain with CT-confirmed appendicitis",
        "admission_date": "2026-12-08",
        "discharge_date": "2026-12-10",
        "hospital_name": "PulseNet General Hospital",
    }
    create_res = client.post("/api/recovery/1/history", json=payload, headers=doctor_headers)
    assert create_res.status_code == 200
    body = create_res.json()
    assert body["status"] == "created"
    assert body["history_id"] == 1
    assert body["care_status"] == "POST_TREATMENT_RECOVERY"
    assert state["patients"][1]["care_status"] == "POST_TREATMENT_RECOVERY"
    assert state["patients"][1]["surgery_name"] == "Laparoscopic Appendectomy"
    assert state["patients"][1]["primary_diagnosis"] == "Acute Uncomplicated Appendicitis"

    # Saved record is visible in patient's surgery history for both doctor and patient
    for headers in (doctor_headers, patient_headers):
        hist_res = client.get("/api/recovery/1/history", headers=headers)
        assert hist_res.status_code == 200
        records = hist_res.json()
        assert len(records) == 1
        rec = records[0]
        assert rec["procedure_name"] == "Laparoscopic Appendectomy"
        assert rec["procedure_date"] == "2026-12-09"
        assert rec["diagnosis"] == "Acute Uncomplicated Appendicitis"
        assert rec["indication"] == "Right lower quadrant pain with CT-confirmed appendicitis"
        assert rec["admission_date"] == "2026-12-08"
        assert rec["discharge_date"] == "2026-12-10"


@pytest.mark.parametrize(
    "bad_payload, expected_detail",
    [
        (
            {
                "procedure_name": "   ",
                "procedure_date": "2026-12-09",
                "indication": "Appendicitis",
            },
            "Procedure name is required",
        ),
        (
            {
                "procedure_name": "Appendectomy",
                "procedure_date": "2026-12-09",
                "indication": "  ",
            },
            "Surgical indication is required",
        ),
        (
            {
                "procedure_name": "Appendectomy",
                "procedure_date": "12/09/2026",
                "indication": "Appendicitis",
            },
            "Invalid procedure_date",
        ),
        (
            {
                "procedure_name": "Appendectomy",
                "procedure_date": "2026-12-09",
                "indication": "Appendicitis",
                "admission_date": "2026-12-10",
                "discharge_date": "2026-12-08",
            },
            "Discharge date cannot be earlier than admission date",
        ),
    ],
)
def test_surgery_entry_validation(client_and_state, bad_payload, expected_detail):
    client, state = client_and_state
    doctor_headers = auth_headers(99, "doctor", "Dr. Sharma")
    res = client.post("/api/recovery/1/history", json=bad_payload, headers=doctor_headers)
    assert res.status_code == 400
    assert expected_detail in res.json()["detail"]
    assert state["surgery_history"] == []


def test_surgery_access_controls(client_and_state):
    client, _ = client_and_state
    patient1_headers = auth_headers(1, "patient", "Priya Singh")
    patient2_headers = auth_headers(2, "patient", "Ananya Iyer")
    doctor_headers = auth_headers(99, "doctor", "Dr. Sharma")

    payload = {
        "procedure_name": "Hernia Repair",
        "procedure_date": "2026-12-09",
        "indication": "Inguinal hernia",
    }

    # Unauthenticated request rejected
    assert client.post("/api/recovery/1/history", json=payload).status_code == 401
    assert client.get("/api/recovery/1/history").status_code == 401

    # Patient cannot author surgery records
    p_create = client.post("/api/recovery/1/history", json=payload, headers=patient1_headers)
    assert p_create.status_code == 403

    # Another patient cannot view patient 1's surgery history
    other_get = client.get("/api/recovery/1/history", headers=patient2_headers)
    assert other_get.status_code == 403

    # Missing patient returns 404
    missing_post = client.post("/api/recovery/999/history", json=payload, headers=doctor_headers)
    assert missing_post.status_code == 404
    missing_get = client.get("/api/recovery/999/history", headers=doctor_headers)
    assert missing_get.status_code == 404
