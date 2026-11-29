import unittest
from unittest.mock import Mock

from device_auth import device_token_digest, find_device_patient_id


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


if __name__ == "__main__":
    unittest.main()
