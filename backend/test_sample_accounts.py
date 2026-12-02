import os
import unittest
from unittest.mock import patch

from database import seed_sample_accounts


class SampleAccountCursor:
    def __init__(self):
        self.users = {}
        self.result = None
        self.queries = []

    def execute(self, query, params=None):
        normalized = query.lstrip()
        self.queries.append(normalized)
        if normalized.startswith("SELECT"):
            self.result = (1,) if params[0] in self.users else None
            return

        name, username, password, role = params
        self.users.setdefault(username, (name, password, role))
        self.result = None

    def fetchone(self):
        return self.result


class SampleAccountTests(unittest.TestCase):
    def test_seed_is_opt_in(self):
        cursor = SampleAccountCursor()
        with patch.dict(os.environ, {"SEED_SAMPLE_ACCOUNTS": "false"}):
            seed_sample_accounts(cursor)
        self.assertEqual(cursor.users, {})

    def test_creates_synthetic_accounts_idempotently_with_hashed_passwords(self):
        cursor = SampleAccountCursor()
        with patch.dict(os.environ, {"SEED_SAMPLE_ACCOUNTS": "true"}):
            seed_sample_accounts(cursor)
            seed_sample_accounts(cursor)

        self.assertEqual(len(cursor.users), 5)
        self.assertEqual(
            sum(role == "doctor" for _, _, role in cursor.users.values()),
            2,
        )
        self.assertEqual(
            sum(role == "patient" for _, _, role in cursor.users.values()),
            3,
        )
        self.assertTrue(
            all(password.startswith("$2") for _, password, _ in cursor.users.values())
        )
        self.assertFalse(any(query.startswith("DELETE") for query in cursor.queries))


if __name__ == "__main__":
    unittest.main()
