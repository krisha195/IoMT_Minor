import unittest

from pydantic import ValidationError

from models import SignupRequest


class SignupRequestTests(unittest.TestCase):
    def test_requires_strong_password(self):
        with self.assertRaises(ValidationError):
            SignupRequest(username="patient", password="shortpass")

    def test_rejects_client_selected_roles(self):
        with self.assertRaises(ValidationError):
            SignupRequest(username="patient", password="strong-password-123", role="doctor")


if __name__ == "__main__":
    unittest.main()
