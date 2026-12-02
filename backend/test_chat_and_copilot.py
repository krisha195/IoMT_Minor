import asyncio
import os
import unittest
from unittest.mock import patch

os.environ.setdefault("SECRET_KEY", "chat-tests-only-secret")

from fastapi import HTTPException

import main
from ai_advisor import answer_caregiver_query
from models import MessageRequest


class ChatDatabase:
    def __init__(self):
        self.cursor_instance = ChatCursor()

    def cursor(self):
        return self.cursor_instance

    def commit(self):
        pass

    def close(self):
        pass


class ChatCursor:
    def __init__(self):
        self.result = None
        self.inserted_messages = []

    def execute(self, query, params=None):
        normalized_query = " ".join(query.split())
        if normalized_query.startswith("SELECT name, role FROM patients"):
            user_id = params[0]
            self.result = ("Patient One", "patient") if user_id == 42 else ("Doctor Two", "doctor")
        elif normalized_query.startswith("INSERT INTO messages"):
            self.inserted_messages.append(params)
            self.result = (len(self.inserted_messages), "2026-12-03T00:00:00")
        else:
            raise AssertionError(f"Unexpected chat query: {normalized_query}")

    def fetchone(self):
        return self.result


class AdvisorDatabase:
    def cursor(self):
        return AdvisorCursor()


class AdvisorCursor:
    def __init__(self):
        self.query = ""

    def execute(self, query, params=None):
        self.query = query

    def fetchone(self):
        if "SELECT name, care_status" in self.query:
            return ("Patient One", "RECOVERY", "knee surgery", "injury")
        if "SELECT doctor_instructions" in self.query:
            return ("Keep the dressing dry.", "Recovery instructions")
        if "SELECT hr, spo2, temperature" in self.query:
            return (75, 98, 36.8)
        return None

    def fetchall(self):
        if "FROM medications" in self.query:
            return [("Medicine A", "one tablet", "as prescribed", "")]
        return []


class ChatAndCopilotTests(unittest.TestCase):
    def test_chat_read_rejects_another_users_id_before_database_access(self):
        with patch.object(main, "get_db", side_effect=AssertionError("database should not be opened")):
            with self.assertRaises(HTTPException) as raised:
                main.get_messages(99, 42, {"sub": "42", "role": "patient"})
        self.assertEqual(raised.exception.status_code, 403)

    def test_chat_send_rejects_spoofed_sender_before_database_access(self):
        request = MessageRequest(sender_id=99, receiver_id=23, message="Hello")
        with patch.object(main, "get_db", side_effect=AssertionError("database should not be opened")):
            with self.assertRaises(HTTPException) as raised:
                asyncio.run(main.send_message(request, {"sub": "42", "role": "patient"}))
        self.assertEqual(raised.exception.status_code, 403)

    def test_offline_doctor_gets_ai_reply_regardless_of_doctor_id(self):
        db = ChatDatabase()
        request = MessageRequest(sender_id=42, receiver_id=23, message="How should I care for the wound?")
        with (
            patch.object(main, "get_db", return_value=db),
            patch.object(main, "answer_caregiver_query", return_value={"answer": "Follow the recorded care plan."}),
            patch.object(main.manager, "chat_clients", {}),
        ):
            result = asyncio.run(main.send_message(request, {"sub": "42", "role": "patient"}))

        self.assertEqual(result["sender_name"], "Patient One")
        self.assertEqual(db.cursor_instance.inserted_messages[1], (23, 42, "AI Assistant: Follow the recorded care plan."))

    def test_offline_doctor_reply_failure_is_reported_without_losing_patient_message(self):
        db = ChatDatabase()
        request = MessageRequest(sender_id=42, receiver_id=23, message="How should I care for the wound?")
        with (
            patch.object(main, "get_db", return_value=db),
            patch.object(main, "answer_caregiver_query", side_effect=RuntimeError("advisor unavailable")),
            patch.object(main.manager, "chat_clients", {}),
            self.assertLogs("main", level="ERROR"),
        ):
            result = asyncio.run(main.send_message(request, {"sub": "42", "role": "patient"}))

        self.assertEqual(len(db.cursor_instance.inserted_messages), 1)
        self.assertIn("message was sent", result["assistant_reply_error"].lower())

    def test_chest_pain_is_escalated_before_medication_keywords(self):
        response = answer_caregiver_query(42, "I have chest pain and need medication", AdvisorDatabase())
        self.assertTrue(response["escalation_recommended"])
        self.assertIn("emergency", response["answer"].lower())
        self.assertNotIn("Recorded medications", response["answer"])

    def test_chest_tightness_is_escalated(self):
        response = answer_caregiver_query(42, "I feel tightness in my chest", AdvisorDatabase())
        self.assertTrue(response["escalation_recommended"])
        self.assertIn("emergency", response["answer"].lower())

    def test_medication_answer_uses_recorded_prescription_without_dose_advice(self):
        response = answer_caregiver_query(42, "What medication is recorded?", AdvisorDatabase())
        self.assertIn("Medicine A", response["answer"])
        self.assertIn("cannot recommend a dose change", response["answer"])
        self.assertNotIn("6-8 hours", response["answer"])

    def test_empty_task_list_is_not_reported_as_completed(self):
        response = answer_caregiver_query(42, "What tasks are pending today?", AdvisorDatabase())
        self.assertIn("No pending tasks are recorded", response["answer"])
        self.assertNotIn("All tasks for today are completed", response["answer"])


if __name__ == "__main__":
    unittest.main()
