import hashlib
from typing import Optional


def device_token_digest(token: str) -> str:
    return hashlib.sha256(token.encode("utf-8")).hexdigest()


def find_device_patient_id(token: str, db) -> Optional[int]:
    if not token or len(token) < 32 or len(token) > 128:
        return None

    cursor = db.cursor()
    try:
        cursor.execute(
            """SELECT patient_id FROM device_credentials
               WHERE token_hash = %s AND enabled = TRUE""",
            (device_token_digest(token),),
        )
        row = cursor.fetchone()
        return int(row[0]) if row else None
    finally:
        cursor.close()
