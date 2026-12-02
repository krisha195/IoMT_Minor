import unittest
from unittest.mock import Mock, patch

from device_auth import device_token_digest, find_device_patient_id
from provision_device import create_device


class DeviceAuthTests(unittest.TestCase):
    def test_device_token_is_stored_as_a_digest(self):
        self.assertEqual(
            device_token_digest("a" * 32),
            "3ba3f5f43b92602683c19aee62a20342b084dd5971ddd33808d81a328879a547",
        )

    def test_finds_patient_for_enabled_device_credential(self):
        cursor = Mock()
        cursor.fetchone.return_value = (42,)
        db = Mock()
        db.cursor.return_value = cursor

        patient_id = find_device_patient_id("t" * 32, db)

        self.assertEqual(patient_id, 42)
        cursor.execute.assert_called_once_with(
            """SELECT patient_id FROM device_credentials
               WHERE token_hash = %s AND enabled = TRUE""",
            (device_token_digest("t" * 32),),
        )
        cursor.close.assert_called_once()

    def test_rejects_missing_or_short_tokens_without_database_lookup(self):
        db = Mock()

        self.assertIsNone(find_device_patient_id("", db))
        self.assertIsNone(find_device_patient_id("short", db))
        db.cursor.assert_not_called()

    @patch("provision_device.secrets.token_urlsafe", return_value="t" * 43)
    @patch("provision_device.get_db")
    def test_provisions_patient_bound_digest_and_returns_one_time_token(self, get_db, token):
        cursor = Mock()
        cursor.fetchone.side_effect = [(42,), (7,)]
        db = Mock()
        db.cursor.return_value = cursor
        get_db.return_value = db

        credential_id, raw_token = create_device(42)

        self.assertEqual((credential_id, raw_token), (7, "t" * 43))
        token.assert_called_once_with(32)
        cursor.execute.assert_any_call("SELECT id FROM patients WHERE id = %s", (42,))
        cursor.execute.assert_any_call(
            """INSERT INTO device_credentials (patient_id, token_hash)
               VALUES (%s, %s) RETURNING id""",
            (42, device_token_digest("t" * 43)),
        )
        db.commit.assert_called_once()
        db.close.assert_called_once()


if __name__ == "__main__":
    unittest.main()
