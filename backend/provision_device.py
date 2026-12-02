import argparse
import secrets
import sys

import psycopg2

from database import get_db
from device_auth import device_token_digest


def create_device(patient_id: int) -> tuple[int, str, str, str]:
    token = secrets.token_urlsafe(32)
    setup_ssid = f"PulseNet-{secrets.token_hex(3).upper()}"
    setup_password = secrets.token_urlsafe(12)
    db = get_db()
    try:
        cursor = db.cursor()
        cursor.execute("SELECT id FROM patients WHERE id = %s", (patient_id,))
        if cursor.fetchone() is None:
            raise ValueError(f"Patient {patient_id} does not exist.")
        cursor.execute(
            """INSERT INTO device_credentials (patient_id, token_hash)
               VALUES (%s, %s) RETURNING id""",
            (patient_id, device_token_digest(token)),
        )
        credential_id = cursor.fetchone()[0]
        db.commit()
        return credential_id, token, setup_ssid, setup_password
    except (ValueError, psycopg2.Error):
        db.rollback()
        raise
    finally:
        db.close()


def revoke_device(credential_id: int) -> None:
    db = get_db()
    try:
        cursor = db.cursor()
        cursor.execute(
            """UPDATE device_credentials SET enabled = FALSE
               WHERE id = %s AND enabled = TRUE RETURNING id""",
            (credential_id,),
        )
        if cursor.fetchone() is None:
            raise ValueError(f"Active device credential {credential_id} was not found.")
        db.commit()
    except (ValueError, psycopg2.Error):
        db.rollback()
        raise
    finally:
        db.close()


def main() -> int:
    parser = argparse.ArgumentParser(description="Provision or revoke an ESP32 upload credential.")
    subparsers = parser.add_subparsers(dest="action", required=True)
    create_parser = subparsers.add_parser("create", help="create a credential for a patient")
    create_parser.add_argument("patient_id", type=int)
    revoke_parser = subparsers.add_parser("revoke", help="disable an active credential")
    revoke_parser.add_argument("credential_id", type=int)
    args = parser.parse_args()

    try:
        if args.action == "create":
            credential_id, token, setup_ssid, setup_password = create_device(args.patient_id)
            print(f"Credential ID: {credential_id}")
            print(f"Patient ID: {args.patient_id}")
            print("Device token (shown once; enter it in the ESP32 Serial Monitor):")
            print(token)
            print(f"Setup Wi-Fi name (shown once): {setup_ssid}")
            print(f"Setup Wi-Fi password (shown once): {setup_password}")
        else:
            revoke_device(args.credential_id)
            print(f"Revoked device credential {args.credential_id}.")
    except (ValueError, psycopg2.Error) as exc:
        print(f"Device credential operation failed: {exc}", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
