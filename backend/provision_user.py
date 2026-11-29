import argparse
import getpass
import sys

import psycopg2

from database import get_db
from security import hash_password


def main() -> int:
    parser = argparse.ArgumentParser(description="Create a clinician account without public self-registration.")
    parser.add_argument("username")
    parser.add_argument("--name", required=True)
    args = parser.parse_args()

    password = getpass.getpass("Clinician password (at least 12 characters): ")
    if len(password) < 12:
        print("Password must be at least 12 characters.", file=sys.stderr)
        return 1

    db = get_db()
    try:
        cursor = db.cursor()
        cursor.execute(
            """INSERT INTO patients (name, username, password, role)
               VALUES (%s, %s, %s, 'doctor')""",
            (args.name, args.username, hash_password(password)),
        )
        db.commit()
    except psycopg2.Error as exc:
        db.rollback()
        print(f"Clinician account creation failed: {exc}", file=sys.stderr)
        return 1
    finally:
        db.close()

    print(f"Created clinician account {args.username}.")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
